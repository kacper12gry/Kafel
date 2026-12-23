#include "directscanout.h"
#include "scanout.h"
#include "../dmabuf/kafeldmabuf.h"

#include <QGuiApplication>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>
#include <QtWaylandCompositor/QWaylandQuickItem>
#include <QtWaylandCompositor/QWaylandSurface>
#include <QtWaylandCompositor/QWaylandView>
#include <QtWaylandCompositor/private/qwaylandsurface_p.h>

#include <algorithm>
#include <cerrno>
#include <drm_fourcc.h>

namespace {
constexpr int kStableFrames = 3;        // zmiana trybu okna, przejścia – bez skakania tam i z powrotem

bool hasAlpha(uint32_t format)
{
    return format == DRM_FORMAT_ARGB8888 || format == DRM_FORMAT_ABGR8888 || format == DRM_FORMAT_ARGB2101010
        || format == DRM_FORMAT_ABGR2101010;
}
quint64 keyOf(const KafelDmabufAttributes &a) { return a.modifier * 1099511628211ull ^ a.format; }

struct Top { QQuickItem *item = nullptr; bool client = false; };

// Element rysowany na samej górze w obrębie okna (od końca kolejności rysowania)
bool findTop(QQuickItem *item, const QRectF &screen, Top *top)
{
    if (!item->isVisible() || item->opacity() <= 0) return false;
    QList<QQuickItem *> children = item->childItems();
    std::stable_sort(children.begin(), children.end(), [](QQuickItem *a, QQuickItem *b) { return a->z() < b->z(); });
    qsizetype i = children.size() - 1;
    for (; i >= 0 && children.at(i)->z() >= 0; --i)
        if (findTop(children.at(i), screen, top)) return true;
    if ((item->flags() & QQuickItem::ItemHasContents) && item->width() > 0 && item->height() > 0) {
        auto *client = qobject_cast<QWaylandQuickItem *>(item);
        const bool empty = client && (!client->surface() || !client->surface()->hasContent());
        if (!empty && item->mapRectToScene(QRectF(0, 0, item->width(), item->height())).intersects(screen)) {
            *top = { item, client != nullptr };
            return true;
        }
    }
    for (; i >= 0; --i)
        if (findTop(children.at(i), screen, top)) return true;
    return false;
}
}

DirectScanout::DirectScanout(QQuickWindow *window) : QObject(window), m_window(window)
{
    connect(window, &QQuickWindow::afterAnimating, this, &DirectScanout::decide);
    connect(window, &QQuickWindow::afterSynchronizing, this, &DirectScanout::latch, Qt::DirectConnection);
    const auto watch = [this](QScreen *screen) {
        QPointer<DirectScanout> self(this);
        Kms::setScanoutEvents(screen, {
            [self](quint64 serial) {
                QMetaObject::invokeMethod(qApp, [self, serial] { if (self) self->flipped(serial); }, Qt::QueuedConnection);
            },
            [self](int error) {
                QMetaObject::invokeMethod(qApp, [self, error] { if (self) self->refused(0, error); }, Qt::QueuedConnection);
            } });
    };
    watch(window->screen());
    connect(window, &QWindow::screenChanged, this, [this, watch](QScreen *s) { show(false); if (s) watch(s); });
}

void DirectScanout::note(const QString &why)
{
    static const bool debug = qEnvironmentVariableIsSet("KAFEL_SCANOUT_DEBUG");
    if (!debug || why == m_note) return;
    m_note = why;
    qInfo("kafel: wprost na ekran: %s: %s", qPrintable(m_window->screen() ? m_window->screen()->name() : QString()), qPrintable(why));
}

void DirectScanout::compose(QQuickWindow *window)
{
    if (auto *d = window ? window->findChild<DirectScanout *>(QString(), Qt::FindDirectChildrenOnly) : nullptr) {
        d->m_stable = 0;
        d->show(false);
        window->update();
    }
}

QWaylandQuickItem *DirectScanout::candidate()
{
    if (!Kms::canScanout(m_window->screen())) return nullptr;
    if (m_window->property("kafelCaptures").toInt() > 0) { note(QStringLiteral("obraz jest przechwytywany")); return nullptr; }
    const QRectF screen(0, 0, m_window->width(), m_window->height());
    Top top;
    // od dzieci: sam contentItem jest przezroczysty, gdy obraz programu idzie wprost
    QList<QQuickItem *> roots = m_window->contentItem()->childItems();
    std::stable_sort(roots.begin(), roots.end(), [](QQuickItem *a, QQuickItem *b) { return a->z() < b->z(); });
    for (qsizetype i = roots.size() - 1; i >= 0 && !top.item; --i) findTop(roots.at(i), screen, &top);
    if (!top.client) {
        if (top.item) note(QStringLiteral("na górze jest %1 %2").arg(QString::fromLatin1(top.item->metaObject()->className()), top.item->objectName()));
        return nullptr;
    }
    auto *item = static_cast<QWaylandQuickItem *>(top.item);
    const QRectF at = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    if (qAbs(at.x()) > 0.5 || qAbs(at.y()) > 0.5 || qAbs(at.width() - screen.width()) > 1 || qAbs(at.height() - screen.height()) > 1) {
        note(QStringLiteral("okno nie na cały ekran"));
        return nullptr;
    }
    for (QQuickItem *i = item; i && i != m_window->contentItem(); i = i->parentItem())
        if (i->opacity() < 1 || i->rotation() != 0 || QQmlProperty(i, QStringLiteral("layer.enabled")).read().toBool()) {
            note(QStringLiteral("okno w trakcie efektu"));
            return nullptr;
        }
    return item;
}

bool DirectScanout::fits(QWaylandQuickItem *item, QString *why) const
{
    QWaylandSurface *s = item->surface();
    QWaylandView *v = item->view();
    const QWaylandBufferRef ref = v ? v->currentBuffer() : QWaylandBufferRef();
    const KafelDmabufAttributes *a = ref.hasBuffer() && !ref.isDestroyed() ? kafelDmabufAttributes(ref.wl_buffer()) : nullptr;
    if (!s || !a) { *why = QStringLiteral("bufor nie z GPU"); return false; }
    if (a->size != Kms::panelSize(m_window->screen())) {
        *why = QStringLiteral("bufor %1×%2 – inny niż ekran").arg(a->size.width()).arg(a->size.height());
        return false;
    }
    if (kafelIsYuvFormat(a->format) || a->flags || s->contentOrientation() != Qt::PrimaryOrientation) { *why = QStringLiteral("format albo orientacja"); return false; }
    // cały bufor, bez wycinania (wp_viewport.set_source)
    const QSizeF shown = s->sourceGeometry().size() * s->bufferScale();
    if (!s->sourceGeometry().topLeft().isNull() || qAbs(shown.width() - a->size.width()) > 0.01 || qAbs(shown.height() - a->size.height()) > 0.01) {
        *why = QStringLiteral("wycinek bufora");
        return false;
    }
    if (hasAlpha(a->format)
        && !QRegion(QRect(QPoint(0, 0), s->destinationSize())).subtracted(QWaylandSurfacePrivate::get(s)->opaqueRegion).isEmpty()) {
        *why = QStringLiteral("powierzchnia przezroczysta");
        return false;
    }
    if (m_refused.contains(keyOf(*a))) { *why = QStringLiteral("karta nie wyświetli tego formatu"); return false; }
    return true;
}

void DirectScanout::show(bool direct)
{
    if (direct == m_direct) return;
    m_direct = direct;
    m_window->contentItem()->setOpacity(direct ? 0 : 1);
    if (!direct) m_item = nullptr;
    qInfo("kafel: KMS: %s: %s", qPrintable(m_window->screen() ? m_window->screen()->name() : QString()),
          direct ? "pełny ekran wprost z bufora programu" : "składanie obrazu");
}

void DirectScanout::decide()
{
    QWaylandQuickItem *item = candidate();
    m_stable = item && item == m_last ? m_stable + 1 : 0;
    m_last = item;
    if (m_stable < kStableFrames) { show(false); return; }
    // Program na pełnym ekranie dowiaduje się raz, w jakich formatach bufor może iść wprost (inaczej sterownik mógłby
    // wybrać kompresję, której wyświetlacz nie czyta). Zostaje na stałe: do składania te formaty też są dobre.
    if (QWaylandSurface *s = item->surface(); s && !s->property("kafelScanout").toBool()) {
        s->setProperty("kafelScanout", true);
        const Kms::ScanoutFormats f = Kms::scanoutFormats(m_window->screen());
        if (!f.formats.isEmpty()) kafelDmabufPreferScanout(s, f.device, f.formats);
    }
    QString why;
    const bool ok = fits(item, &why);
    note(ok ? QStringLiteral("tak") : why);
    if (ok) m_item = item;
    show(ok);
}

void DirectScanout::latch()
{
    const quint64 serial = ++m_serial;
    QScreen *screen = m_window->screen();
    if (!m_direct) { Kms::setScanout(screen, Kms::ScanoutMode::Scene, nullptr, serial); return; }
    // Między decyzją a tą chwilą mógł przyjść inny bufor albo coś stanąć nad oknem. Scena tej klatki jest już pusta,
    // więc wtedy na ekranie zostaje poprzedni obraz, a następna klatka jest zwyczajna.
    QString why;
    if (m_item && candidate() == m_item && fits(m_item, &why)) {
        const QWaylandBufferRef ref = m_item->view()->currentBuffer();
        const KafelDmabufAttributes &a = *kafelDmabufAttributes(ref.wl_buffer());
        if (!a.scanout->buffer) a.scanout->buffer = Kms::importScanout(screen, a);
        if (a.scanout->buffer) {
            QMutexLocker lock(&m_lock);
            m_held.append({ serial, ref });
            lock.unlock();
            Kms::setScanout(screen, Kms::ScanoutMode::Buffer, std::static_pointer_cast<Kms::ScanoutBuffer>(a.scanout->buffer), serial);
            return;
        }
        const quint64 key = keyOf(a);
        QMetaObject::invokeMethod(this, [this, key] { refused(key, EINVAL); }, Qt::QueuedConnection);
    } else {
        QMetaObject::invokeMethod(this, &DirectScanout::retry, Qt::QueuedConnection);
    }
    Kms::setScanout(screen, Kms::ScanoutMode::Repeat, nullptr, serial);
}

void DirectScanout::retry() { compose(m_window); }

void DirectScanout::refused(quint64 key, int error)
{
    if (!key) {
        // odmowa przy page flip: winny jest ostatni bufor
        QMutexLocker lock(&m_lock);
        if (!m_held.isEmpty() && !m_held.last().buffer.isDestroyed())
            if (const auto *a = kafelDmabufAttributes(m_held.last().buffer.wl_buffer())) key = keyOf(*a);
    }
    if (key) {
        m_refused.insert(key);
        // błąd przejściowy (zmiana konsoli, ekran zajęty) – za chwilę można spróbować znowu
        if (error != EINVAL && error != ERANGE && error != ENOSPC && error != EOPNOTSUPP)
            QTimer::singleShot(3000, this, [this, key] { m_refused.remove(key); });
    }
    qInfo("kafel: KMS: karta nie wyświetla wprost bufora programu (%s) – składanie", strerror(error));
    compose(m_window);
}

void DirectScanout::flipped(quint64 serial)
{
    // na ekranie jest klatka `serial`; bufory starszych wracają do programu (wl_buffer.release)
    QList<Held> done;
    QMutexLocker lock(&m_lock);
    while (!m_held.isEmpty() && m_held.first().serial < serial) done << m_held.takeFirst();
}
