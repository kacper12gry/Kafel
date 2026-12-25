#include "screenshots.h"
#include "translator.h"
#include "kms/kms.h"
#include "clipboard.h"
#include "cursortheme.h"
#include "xdgoutputs.h"

#include <QBuffer>
#include <QCursor>
#include <QDateTime>
#include <QDir>
#include <QGuiApplication>
#include <QMimeData>
#include <QPainter>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QQuickWindow>
#include <QSaveFile>
#include <QStandardPaths>

Screenshots *Screenshots::instance()
{
    static Screenshots *s = new Screenshots(qApp);
    return s;
}

// ================= ekrany =================

// okna powłoki: ShellWindow (ekran główny) i ExtraScreen – rozpoznajemy po właściwości screenName
QList<QQuickWindow *> Screenshots::screens() const
{
    QList<QQuickWindow *> out;
    for (QWindow *w : QGuiApplication::topLevelWindows()) {
        auto *q = qobject_cast<QQuickWindow *>(w);
        if (q && q->isVisible() && q->property("screenName").isValid()) out << q;
    }
    return out;
}

QQuickWindow *Screenshots::screenNamed(const QString &name) const
{
    for (QQuickWindow *w : screens()) {
        if (w->property("screenName").toString() == name) return w;
        if (KafelXdgOutput::nameFor(w->property("output").value<QObject *>()) == name) return w;
    }
    return nullptr;
}

QQuickWindow *Screenshots::pointerScreen() const
{
    const QPoint p = QCursor::pos();
    QQuickWindow *primary = nullptr;
    for (QQuickWindow *w : screens()) {
        if (w->geometry().contains(p)) return w;
        if (!primary || w->property("isPrimary").toBool()) primary = w;
    }
    return primary;
}

QImage Screenshots::grab(QQuickWindow *w, const Options &o)
{
    // okna programu proszącego o zrzut i kursor programu (element sceny) – na czas zrzutu schowane
    if (m_shell) QMetaObject::invokeMethod(m_shell, "beginCapture", Q_ARG(QVariant, QVariant::fromValue(o.hidePid)));
#ifdef KAFEL_HAVE_KMS
    Kms::composeScene(w);          // program wyświetlany wprost: scena jest wtedy pusta
#endif
    QImage img = w->grabWindow();
    if (m_shell) QMetaObject::invokeMethod(m_shell, "endCapture");
    if (img.isNull()) return img;
    img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(w->devicePixelRatio());
    if (o.cursor) drawCursor(img, w->geometry().topLeft());
    if (!o.nativeResolution && !qFuzzyCompare(img.devicePixelRatio(), 1.0)) {
        img = img.scaled(w->size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        img.setDevicePixelRatio(1.0);
    }
    return img;
}

QImage Screenshots::grabAll(const Options &o, QRect *bounds)
{
    const auto list = screens();
    QRect all;
    qreal dpr = 1.0;
    for (QQuickWindow *w : list) { all |= w->geometry(); dpr = qMax(dpr, w->devicePixelRatio()); }
    if (bounds) *bounds = all;
    if (list.size() == 1) return grab(list.first(), o);
    if (!bounds && o.nativeResolution) {
        // cały pulpit piksel w piksel, każdy ekran w swojej skali (położenia ekranów Qt i tak podaje w pikselach)
        QList<std::pair<QPoint, QImage>> parts;
        QRect px;
        for (QQuickWindow *w : list) {
            parts.append({ w->geometry().topLeft(), grab(w, o) });
            px |= QRect(parts.last().first, parts.last().second.size());
        }
        QImage out(px.size(), QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::black);
        QPainter p(&out);
        for (auto &[at, img] : parts) { img.setDevicePixelRatio(1.0); p.drawImage(at - px.topLeft(), img); }
        p.end();
        out.setDevicePixelRatio(dpr);
        return out;
    }
    const qreal scale = o.nativeResolution ? dpr : 1.0;
    QImage out((QSizeF(all.size()) * scale).toSize(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::black);
    QPainter p(&out);
    for (QQuickWindow *w : list) {
        const QImage img = grab(w, o);
        p.drawImage(QRectF(QPointF(w->geometry().topLeft() - all.topLeft()) * scale, QSizeF(w->size()) * scale), img);
    }
    p.end();
    out.setDevicePixelRatio(scale);
    return out;
}

void Screenshots::drawCursor(QImage &img, const QPoint &origin) const
{
    const qreal dpr = img.devicePixelRatio();
    int shape = m_shell ? m_shell->property("effectiveCursor").toInt() : -1;
    if (shape < 0) shape = Qt::ArrowCursor;
    const int px = qMin(64, qRound(CursorTheme::baseSize() * dpr));
    QImage cursor;
    QPoint hot;
    if (!CursorTheme::load(shape, px, &cursor, &hot) && !CursorTheme::load(Qt::ArrowCursor, px, &cursor, &hot)) return;
    const QPointF pos = QPointF(QCursor::pos() - origin) * dpr - QPointF(hot);
    QImage target = img;
    target.setDevicePixelRatio(1.0);
    QPainter p(&target);
    p.drawImage(pos, cursor);
    p.end();
    target.setDevicePixelRatio(dpr);
    img = target;
}

// ================= rodzaje zrzutów =================

void Screenshots::captureWorkspace(const Options &o, Done done, Fail)
{
    done(grabAll(o, nullptr), {});
}

void Screenshots::captureScreen(const QString &name, const Options &o, Done done, Fail fail)
{
    QQuickWindow *w = name.isEmpty() ? pointerScreen() : screenNamed(name);
    if (!w) { fail(QString::fromLatin1(InvalidScreen), QStringLiteral("Invalid screen requested")); return; }
    done(grab(w, o), { { QStringLiteral("screen"), w->property("screenName").toString() } });
}

void Screenshots::captureArea(const QRect &logical, const Options &o, Done done, Fail fail)
{
    QRect all;
    QImage img;
    for (QQuickWindow *w : screens())                       // na jednym ekranie: dokładnie w jego skali
        if (w->geometry().contains(logical)) { all = w->geometry(); img = grab(w, o); break; }
    if (img.isNull()) img = grabAll(o, &all);
    const QRect area = logical & all;
    if (area.isEmpty() || img.isNull()) { fail(QString::fromLatin1(InvalidArea), QStringLiteral("Invalid area requested")); return; }
    const qreal s = img.devicePixelRatio();
    const QRect px((QPointF(area.topLeft() - all.topLeft()) * s).toPoint(), (QSizeF(area.size()) * s).toSize());
    QImage out = img.copy(px);
    out.setDevicePixelRatio(s);
    done(out, {});
}

QQuickItem *Screenshots::windowItem(const QVariant &chrome) const
{
    return qobject_cast<QQuickItem *>(chrome.value<QObject *>());
}

void Screenshots::captureActiveWindow(const Options &o, Done done, Fail fail)
{
    QQuickItem *w = m_shell ? windowItem(m_shell->property("activeWindow")) : nullptr;
    if (!w || w->property("minimized").toBool()) {
        fail(QString::fromLatin1(NoActiveWindow), QStringLiteral("No active window"));
        return;
    }
    grabItem(w, o, std::move(done), std::move(fail));
}

void Screenshots::captureWindow(const QString &handle, const Options &o, Done done, Fail fail)
{
    QVariant found;
    if (m_shell) QMetaObject::invokeMethod(m_shell, "windowByUid", Q_RETURN_ARG(QVariant, found), Q_ARG(QVariant, handle));
    QQuickItem *w = windowItem(found);
    if (!w) { fail(QString::fromLatin1(InvalidWindow), QStringLiteral("Invalid window requested")); return; }
    grabItem(w, o, std::move(done), std::move(fail));
}

// Okno z rysowania samego okna (bez okien, które je zasłaniają); bez ramki – wycięta treść
void Screenshots::grabItem(QQuickItem *chrome, const Options &o, Done done, Fail fail)
{
    const qreal dpr = chrome->window() ? chrome->window()->devicePixelRatio() : 1.0;
    const qreal scale = o.nativeResolution ? dpr : 1.0;
    const QSize target = (chrome->size() * scale).toSize();
    QSharedPointer<QQuickItemGrabResult> r = chrome->grabToImage(target);
    if (!r) { fail(QString::fromLatin1(InvalidWindow), QStringLiteral("Window cannot be grabbed")); return; }
    QPointer<QQuickItem> guard(chrome);
    connect(r.data(), &QQuickItemGrabResult::ready, this, [r, guard, o, scale, done = std::move(done)] {
        QImage img = r->image().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QVariantMap meta;
        if (guard) {
            meta.insert(QStringLiteral("caption"), guard->property("title").toString());
            meta.insert(QStringLiteral("windowId"), guard->property("uid").toString());
            if (!o.decoration && guard->property("decorated").toBool()) {
                const qreal b = guard->property("border").toReal(), t = guard->property("titleHeight").toReal();
                const QRectF content(b, t, guard->property("contentWidth").toReal(), guard->property("contentHeight").toReal());
                img = img.copy(QRectF(content.topLeft() * scale, content.size() * scale).toRect());
            }
        }
        img.setDevicePixelRatio(scale);
        done(img, meta);
    });
}

// ================= wybór na ekranie =================

int Screenshots::requestPick(const QString &mode, std::function<void(const QVariantMap &)> cb)
{
    const int id = m_nextPick++;
    m_picks.insert(id, std::move(cb));
    QString source;
    if (mode == QLatin1String("area") || mode == QLatin1String("color")) {
        // zamrożony obraz ekranu (bez kursora) – wybór na nim, okna mogą się w tym czasie zmieniać
        if (QQuickWindow *w = pointerScreen()) m_frozen = grab(w, Options());
        source = QStringLiteral("image://shot/%1").arg(++m_frozenSeq);
    }
    emit pickRequested(id, mode, source);
    return id;
}

void Screenshots::pickFinished(int id, const QVariantMap &result)
{
    auto cb = m_picks.take(id);
    if (cb) cb(result);
}

QColor Screenshots::frozenColorAt(qreal x, qreal y) const
{
    const qreal s = m_frozen.devicePixelRatio();
    const QPoint p(qFloor(x * s), qFloor(y * s));
    return m_frozen.valid(p) ? m_frozen.pixelColor(p) : QColor();
}

void Screenshots::captureInteractive(uint kind, const Options &o, Done done, Fail fail)
{
    const QString mode = kind == 0 ? QStringLiteral("window") : kind == 1 ? QStringLiteral("screen") : QStringLiteral("area");
    requestPick(mode, [this, kind, o, done = std::move(done), fail = std::move(fail)](const QVariantMap &r) {
        if (r.value(QStringLiteral("cancelled")).toBool()) {
            fail(QString::fromLatin1(Cancelled), QStringLiteral("Screenshot got cancelled"));
            return;
        }
        if (kind == 0) {
            QQuickItem *w = windowItem(r.value(QStringLiteral("window")));
            if (!w) { fail(QString::fromLatin1(Cancelled), QStringLiteral("Screenshot got cancelled")); return; }
            grabItem(w, o, done, fail);
        } else if (kind == 1) {
            captureScreen(r.value(QStringLiteral("screen")).toString(), o, done, fail);
        } else {
            // obszar z zamrożonego obrazu (to, co użytkownik widział); bez prostokąta – cały ekran
            const QRectF rect = r.value(QStringLiteral("rect")).toRectF();
            const qreal s = m_frozen.devicePixelRatio();
            // krawędzie zaokrąglone osobno (położenia z tabletu/dotyku bywają ułamkowe; toAlignedRect dodałby piksel)
            const QRect px(QPoint(qRound(rect.left() * s), qRound(rect.top() * s)),
                           QPoint(qRound(rect.right() * s) - 1, qRound(rect.bottom() * s) - 1));
            QImage img = rect.isEmpty() ? m_frozen : m_frozen.copy(px);
            img.setDevicePixelRatio(s);
            done(img, {});
        }
    });
}

void Screenshots::pickColor(std::function<void(const QColor &)> done, Fail fail)
{
    requestPick(QStringLiteral("color"), [this, done = std::move(done), fail = std::move(fail)](const QVariantMap &r) {
        if (r.value(QStringLiteral("cancelled")).toBool()) { fail(QString::fromLatin1(Cancelled), QStringLiteral("Cancelled")); return; }
        done(frozenColorAt(r.value(QStringLiteral("x")).toReal(), r.value(QStringLiteral("y")).toReal()));
    });
}

// ================= zrzuty Kafla (Print) =================

QString Screenshots::newFile()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (base.isEmpty()) base = QDir::homePath();
    const QString dir = base + QLatin1Char('/') + tl("Zrzuty ekranu");
    QDir().mkpath(dir);
    const QString name = dir + QLatin1Char('/') + tl("Zrzut ekranu ") + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH-mm-ss"));
    QString path = name + QStringLiteral(".png");
    for (int i = 2; QFile::exists(path); ++i) path = name + QStringLiteral(" (%1).png").arg(i);
    return path;
}

void Screenshots::saveImage(const QImage &img)
{
    const QString path = newFile();
    QImage plain = img;
    plain.setDevicePixelRatio(1.0);
    QByteArray png;
    QBuffer buf(&png);
    QSaveFile file(path);
    const bool ok = buf.open(QIODevice::WriteOnly) && plain.save(&buf, "PNG") && file.open(QIODevice::WriteOnly)
                    && file.write(png) == png.size() && file.commit();
    if (ok) {
        // od razu w schowku (wklejenie do komunikatora) – jak skopiowany obraz
        QMimeData mime;
        mime.setData(QStringLiteral("image/png"), png);
        ClipboardHistory::instance()->received(&mime);
    }
    emit saved(path, ok);
}

void Screenshots::captureToFile(bool activeWindow)
{
    auto fail = [this](const QString &, const QString &) { emit saved(QString(), false); };
    auto done = [this](const QImage &img, const QVariantMap &) { saveImage(img); };
    Options o;
    if (activeWindow) captureActiveWindow(o, done, fail);
    else captureScreen(QString(), o, done, fail);
}

void Screenshots::captureRegionToFile()
{
    captureInteractive(2, Options(), [this](const QImage &img, const QVariantMap &) { saveImage(img); },
                       [](const QString &, const QString &) {});
}

QImage ShotImageProvider::requestImage(const QString &, QSize *size, const QSize &)
{
    QImage img = Screenshots::instance()->frozen();
    if (size) *size = img.size();
    return img;
}
