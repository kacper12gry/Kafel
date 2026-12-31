// bez tłumaczenia: początek – powody trafiają tylko do dziennika
#include "directscanout.h"
#include "scanout.h"
#include "../dmabuf/kafeldmabuf.h"
#include "../surfacehints.h"
#ifdef KAFEL_HAVE_PIXEL
#include "../pixel/kafelpixel.h"
#endif

#include <QGuiApplication>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QColor>
#include <QImage>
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

// Elementy rysowane w obrębie okna, od wierzchu; visit zwraca true, gdy dalej nie trzeba szukać
template <typename Visit> bool walkDown(QQuickItem *item, const QRectF &screen, const Visit &visit, bool self = true)
{
    if (self && (!item->isVisible() || item->opacity() <= 0)) return false;
    QList<QQuickItem *> children = item->childItems();
    std::stable_sort(children.begin(), children.end(), [](QQuickItem *a, QQuickItem *b) { return a->z() < b->z(); });
    qsizetype i = children.size() - 1;
    for (; i >= 0 && children.at(i)->z() >= 0; --i)
        if (walkDown(children.at(i), screen, visit)) return true;
    if (self && (item->flags() & QQuickItem::ItemHasContents) && item->width() > 0 && item->height() > 0) {
        auto *client = qobject_cast<QWaylandQuickItem *>(item);
        const bool empty = client && (!client->surface() || !client->surface()->hasContent());
        if (!empty && item->mapRectToScene(QRectF(0, 0, item->width(), item->height())).intersects(screen) && visit(item, client)) return true;
    }
    for (; i >= 0; --i)
        if (walkDown(children.at(i), screen, visit)) return true;
    return false;
}

QRectF inScene(QQuickItem *item) { return item->mapRectToScene(QRectF(0, 0, item->width(), item->height())); }
bool covers(const QRectF &at, const QRectF &screen)
{
    return qAbs(at.left() - screen.left()) <= 0.5 && qAbs(at.top() - screen.top()) <= 0.5 && qAbs(at.right() - screen.right()) <= 1
        && qAbs(at.bottom() - screen.bottom()) <= 1;
}
bool inEffect(QQuickItem *item, QQuickItem *root)
{
    for (QQuickItem *i = item; i && i != root; i = i->parentItem())
        if (i->opacity() < 1 || i->rotation() != 0 || QQmlProperty(i, QStringLiteral("layer.enabled")).read().toBool()) return true;
    return false;
}
}

DirectScanout::DirectScanout(QQuickWindow *window) : QObject(window), m_window(window)
{
    connect(window, &QQuickWindow::afterAnimating, this, &DirectScanout::decide);
    connect(window, &QQuickWindow::beforeSynchronizing, this, [this] { kafelDmabufSkipConversion(m_direct); }, Qt::DirectConnection);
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
    connect(window, &QWindow::screenChanged, this, [this, watch](QScreen *s) {
        show(false);
        // Okno odłączonego ekranu (kms.cpp: abandon) Qt przenosi na chwilę na główny. Przejęłoby zdarzenia jego okna
        // i zniknęło, a bufory programów pokazywanych tam wprost nie wracałyby już do nich – program stawał w miejscu.
        if (s && !m_window->property("kafelGone").toBool()) watch(s);
    });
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
    QWaylandQuickItem *found = nullptr;
    QString why;
    // od dzieci: sam contentItem jest przezroczysty, gdy obraz programu idzie wprost
    walkDown(m_window->contentItem(), screen, [&](QQuickItem *item, QWaylandQuickItem *client) {
        const QRectF at = inScene(item);
        if (!found) {
            if (!client) why = QStringLiteral("na górze jest %1 %2").arg(QString::fromLatin1(item->metaObject()->className()), item->objectName());
            else if (inEffect(item, m_window->contentItem())) why = QStringLiteral("okno w trakcie efektu");
            else found = client;
            return !found || covers(at, screen);
        }
        // film mniejszy niż ekran: karta pokaże obok niego czerń, więc pod spodem też musi być czerń
        if (inScene(found).contains(at)) return false;
        if (!covers(at, screen) || inEffect(item, m_window->contentItem()) || !black(item)) {
            why = QStringLiteral("obok obrazu jest coś innego niż czerń");
            found = nullptr;
        }
        return true;
    }, false);
    if (!found && !why.isEmpty()) note(why);
    return found;
}

bool DirectScanout::black(QQuickItem *item)
{
    auto *client = qobject_cast<QWaylandQuickItem *>(item);
    if (!client) return item->inherits("QQuickRectangle") && item->property("color").value<QColor>() == QColor(Qt::black);
    QWaylandSurface *s = client->surface();
    if (s != m_ground) {
        disconnect(m_groundWatch);
        m_ground = s;
        m_groundKnown = false;
        m_groundWatch = connect(s, &QWaylandSurface::redraw, this, [this] { m_groundDirty = true; });
    }
    if (m_groundKnown && !m_groundDirty) return m_groundBlack;
    m_groundKnown = true;
    m_groundBlack = false;
    const QWaylandBufferRef ref = client->view()->currentBuffer();
    if (!ref.hasBuffer() || ref.isDestroyed()) return false;
#ifdef KAFEL_HAVE_PIXEL
    uchar pixel[4];
    if (kafelPixelColor(ref.wl_buffer(), pixel)) return m_groundBlack = !pixel[0] && !pixel[1] && !pixel[2] && pixel[3] == 255;
#endif
    if (!ref.isSharedMemory()) return false;
    const QImage img = ref.image();
    if (img.isNull() || img.depth() != 32) return false;
    const QRgb mask = img.hasAlphaChannel() ? 0xffffffff : 0x00ffffff, want = img.hasAlphaChannel() ? 0xff000000 : 0;
    for (int y = 0; y < img.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x)
            if ((line[x] & mask) != want) return false;
    }
    return m_groundBlack = true;
}

bool DirectScanout::fits(QWaylandQuickItem *item, Kms::ScanoutPlace *place, quint64 *key, QString *why) const
{
    QWaylandSurface *s = item->surface();
    QWaylandView *v = item->view();
    const QWaylandBufferRef ref = v ? v->currentBuffer() : QWaylandBufferRef();
    const KafelDmabufAttributes *a = ref.hasBuffer() && !ref.isDestroyed() ? kafelDmabufAttributes(ref.wl_buffer()) : nullptr;
    if (!s || !a) { *why = QStringLiteral("bufor nie z GPU"); return false; }
    if (a->flags || s->contentOrientation() != Qt::PrimaryOrientation) { *why = QStringLiteral("obrócony bufor"); return false; }
    if (hasAlpha(a->format)
        && !QRegion(QRect(QPoint(0, 0), s->destinationSize())).subtracted(QWaylandSurfacePrivate::get(s)->opaqueRegion).isEmpty()) {
        *why = QStringLiteral("powierzchnia przezroczysta");
        return false;
    }
    const QSize panel = Kms::panelSize(m_window->screen());
    const QRect whole(QPoint(0, 0), panel);
    const QRectF screen(0, 0, m_window->width(), m_window->height()), at = inScene(item);
    // wycinek bufora (wp_viewport.set_source) i miejsce na panelu
    const QRectF part = s->sourceGeometry();
    place->source = QRectF(part.topLeft() * s->bufferScale(), part.size() * s->bufferScale()) & QRectF(QPointF(0, 0), a->size);
    if (covers(at, screen)) place->target = whole;
    else {
        const qreal kx = panel.width() / screen.width(), ky = panel.height() / screen.height();
        place->target = QRect(QPoint(qRound(at.left() * kx), qRound(at.top() * ky)), QPoint(qRound(at.right() * kx) - 1, qRound(at.bottom() * ky) - 1));
    }
    if (place->source.isEmpty() || !whole.contains(place->target)) { *why = QStringLiteral("obraz wystaje poza ekran"); return false; }
    const bool yuv = kafelIsYuvFormat(a->format);
    place->custom = yuv || place->target != whole || a->size != panel || place->source != QRectF(QPointF(0, 0), a->size);
    if (yuv) {
        const KafelYuvColors c = kafelYuvColors(a->color ? a->color->key.load(std::memory_order_relaxed) : 0, a->size);
        place->matrix = c.matrix;
        place->fullRange = c.fullRange;
    }
    *key = keyOf(*a);
    if (place->custom)
        *key ^= size_t(qHashMulti(1, place->target.x(), place->target.y(), place->target.width(), place->target.height(), place->source.width(), place->source.height()));
    if (m_refused.contains(*key)) { *why = QStringLiteral("karta tego nie wyświetli"); return false; }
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
    if (item != m_last) m_backoff = 5000;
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
    Kms::ScanoutPlace place;
    quint64 key = 0;
    const bool ok = fits(item, &place, &key, &why);
    note(ok ? QStringLiteral("tak") : why);
    if (ok) m_item = item;
    show(ok);
}

void DirectScanout::latch()
{
    const quint64 serial = ++m_serial;
    QScreen *screen = m_window->screen();
    kafelDmabufSkipConversion(false);
    if (!m_direct) {
        kafelDmabufConvertSkipped();
        Kms::setScanout(screen, Kms::ScanoutMode::Scene, nullptr, serial);
        return;
    }
    // Między decyzją a tą chwilą mógł przyjść inny bufor albo coś stanąć nad oknem. Scena tej klatki jest już pusta,
    // więc wtedy na ekranie zostaje poprzedni obraz, a następna klatka jest zwyczajna.
    QString why;
    Kms::ScanoutPlace place;
    quint64 key = 0;
    if (m_item && candidate() == m_item && fits(m_item, &place, &key, &why)) {
        m_lastKey = key;
        m_lastCustom = place.custom;
        m_lastWhat = !place.custom ? QString() : QStringLiteral(", %1×%2 → %3×%4 w %5,%6%7").arg(place.source.width()).arg(place.source.height())
                .arg(place.target.width()).arg(place.target.height()).arg(place.target.x()).arg(place.target.y())
                .arg(place.matrix < 0 ? QString() : QStringLiteral(", YUV"));
        m_groundDirty = false;               // sprawdzone tło to już to z tej klatki
        const QWaylandBufferRef ref = m_item->view()->currentBuffer();
        const KafelDmabufAttributes &a = *kafelDmabufAttributes(ref.wl_buffer());
        if (!a.scanout->buffer) a.scanout->buffer = Kms::importScanout(screen, a);
        if (a.scanout->buffer) {
            QMutexLocker lock(&m_lock);
            m_held.append({ serial, ref });
            lock.unlock();
            Kms::setScanout(screen, Kms::ScanoutMode::Buffer, std::static_pointer_cast<Kms::ScanoutBuffer>(a.scanout->buffer), serial, place,
                             SurfaceHints::tearing(m_item->surface()));
            return;
        }
        QMetaObject::invokeMethod(this, [this, key] { refused(key, EINVAL); }, Qt::QueuedConnection);
    } else {
        QMetaObject::invokeMethod(this, &DirectScanout::retry, Qt::QueuedConnection);
    }
    Kms::setScanout(screen, Kms::ScanoutMode::Repeat, nullptr, serial);
}

void DirectScanout::retry() { compose(m_window); }

void DirectScanout::refused(quint64 key, int error)
{
    if (!key) key = m_lastKey;                 // odmowa przy page flip: winny jest ostatni bufor
    m_refused.insert(key);
    // Błąd przejściowy (zmiana konsoli, ekran zajęty) – za chwilę można spróbować znowu. Skalowanie: też, coraz
    // rzadziej – karta potrafi odmówić tylko dlatego, że na ekranie jest kursor.
    const bool final = error == EINVAL || error == ERANGE || error == ENOSPC || error == EOPNOTSUPP;
    if (!final || m_lastCustom) {
        QTimer::singleShot(final ? m_backoff : 3000, this, [this, key] { m_refused.remove(key); });
        if (final) m_backoff = qMin(m_backoff * 2, 60000);
    }
    qInfo("kafel: KMS: karta nie wyświetla wprost bufora programu (%s%s) – składanie", strerror(error), qPrintable(m_lastWhat));
    compose(m_window);
}

void DirectScanout::flipped(quint64 serial)
{
    // na ekranie jest klatka `serial`; bufory starszych wracają do programu (wl_buffer.release)
    QList<Held> done;
    QMutexLocker lock(&m_lock);
    while (!m_held.isEmpty() && m_held.first().serial < serial) done << m_held.takeFirst();
}
