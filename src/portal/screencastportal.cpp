#include "screencastportal.h"
#include "translator.h"
#include "framegrabber.h"
#include "pipewirestream.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QGuiApplication>
#include <QPainter>
#include "../cursortheme.h"
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>

// --- typy D-Bus: a(ua{sv}) strumieni i (ii) rozmiaru/położenia ---
struct PortalPair {
    int a = 0, b = 0;
};
Q_DECLARE_METATYPE(PortalPair)
struct PortalStream {
    uint node = 0;
    QVariantMap props;
};
Q_DECLARE_METATYPE(PortalStream)

QDBusArgument &operator<<(QDBusArgument &arg, const PortalPair &p)
{
    arg.beginStructure();
    arg << p.a << p.b;
    arg.endStructure();
    return arg;
}
const QDBusArgument &operator>>(const QDBusArgument &arg, PortalPair &p)
{
    arg.beginStructure();
    arg >> p.a >> p.b;
    arg.endStructure();
    return arg;
}
QDBusArgument &operator<<(QDBusArgument &arg, const PortalStream &s)
{
    arg.beginStructure();
    arg << s.node << s.props;
    arg.endStructure();
    return arg;
}
const QDBusArgument &operator>>(const QDBusArgument &arg, PortalStream &s)
{
    arg.beginStructure();
    arg >> s.node >> s.props;
    arg.endStructure();
    return arg;
}

namespace {
constexpr uint kResponseOk = 0, kResponseCancelled = 1, kResponseOther = 2;
constexpr uint kSourceMonitor = 1, kSourceWindow = 2;
constexpr uint kCursorEmbedded = 2;
constexpr int kMaxFps = 30;

constexpr int kScreenGraceMs = 4000;       // monitor bywa odłączony na chwilę (wybudzenie, zmiana trybu)
}

struct PortalSession {
    QString path;
    QString appId;
    uint types = kSourceMonitor;
    QObject *host = nullptr;                 // obiekt D-Bus sesji
    PortalSessionAdaptor *adaptor = nullptr;
    QDBusMessage pending;                    // Start czekający na wybór i strumień
    bool waiting = false;
    uint sourceType = kSourceMonitor;
    bool embedCursor = false;                // cursor_mode=2: kursor wrysowany w klatki
    QString screen;                          // nazwa udostępnianego monitora (pusta = okno programu)
    QPoint position;                         // jego położenie w układzie ekranów
    FrameGrabber *grabber = nullptr;
    PipeWireStream *stream = nullptr;
};

// ================= portal =================

ScreenCastPortal::ScreenCastPortal(QObject *parent) : QObject(parent)
{
    m_auto = qEnvironmentVariable("KAFEL_SCREENCAST_AUTO").split(QLatin1Char(';'), Qt::SkipEmptyParts);
    qDBusRegisterMetaType<PortalPair>();
    qDBusRegisterMetaType<PortalStream>();
    qDBusRegisterMetaType<QList<PortalStream>>();
    auto *host = m_host = new QObject(this);
    new ScreenCastAdaptor(host, this);
    QDBusConnection bus = QDBusConnection::sessionBus();
    m_registered = bus.registerObject(QStringLiteral("/org/freedesktop/portal/desktop"), host, QDBusConnection::ExportAdaptors)
                   && bus.registerService(QStringLiteral("org.freedesktop.impl.portal.desktop.kafel"));
    if (m_registered)
        qInfo("kafel: portal udostępniania ekranu Kafla (org.freedesktop.impl.portal.desktop.kafel)");
    else
        qWarning("kafel: portal udostępniania ekranu: nazwa D-Bus zajęta albo brak magistrali");
}

ScreenCastPortal::~ScreenCastPortal()
{
    const auto sessions = m_sessions;
    for (PortalSession *s : sessions)
        closeSession(s->path);
}

void ScreenCastPortal::setBlocked(bool b)
{
    if (b == m_blocked)
        return;
    m_blocked = b;
    for (PortalSession *s : std::as_const(m_sessions))
        if (s->grabber)
            s->grabber->setPaused(b);      // ekran zablokowany: strumień stoi na ostatniej klatce sprzed blokady
    if (b && !m_queue.isEmpty()) {         // okna wyboru nie pokazujemy na ekranie blokady: odmowa dla wszystkich czekających
        for (qsizetype n = m_queue.size(); n > 0; --n)
            cancel();
        emit chooseCancelled();
    }
    emit blockedChanged();
}

bool ScreenCastPortal::capturing() const
{
    for (PortalSession *s : std::as_const(m_sessions))
        if (s->stream)
            return true;
    return false;
}

QString ScreenCastPortal::capturingBy() const
{
    QStringList apps;
    for (PortalSession *s : std::as_const(m_sessions))
        if (s->stream)
            apps << (s->appId.isEmpty() ? QStringLiteral("program") : s->appId);
    return apps.join(QStringLiteral(", "));
}

QString ScreenCastPortal::takeAutoChoice()
{
    // KAFEL_SCREENCAST_ALLOW_ANY=1 (dawny przełącznik testów) = zawsze cały ekran
    if (qEnvironmentVariableIntValue("KAFEL_SCREENCAST_ALLOW_ANY") == 1)
        return QStringLiteral("screen");
    return m_auto.isEmpty() ? QString() : m_auto.takeFirst();
}

uint ScreenCastPortal::createSession(const QDBusObjectPath &session, const QString &appId)
{
    const QString path = session.path();
    if (m_sessions.contains(path))
        return kResponseOther;
    auto *s = new PortalSession;
    s->path = path;
    s->appId = appId;
    s->host = new QObject(this);
    s->adaptor = new PortalSessionAdaptor(s->host, this, [this, path] { closeSession(path); });
    if (!QDBusConnection::sessionBus().registerObject(path, s->host, QDBusConnection::ExportAdaptors)) {
        delete s->host;
        delete s;
        return kResponseOther;
    }
    m_sessions.insert(path, s);
    return kResponseOk;
}

uint ScreenCastPortal::selectSources(const QDBusObjectPath &session, const QVariantMap &options)
{
    PortalSession *s = m_sessions.value(session.path());
    if (!s)
        return kResponseOther;
    const uint types = options.value(QStringLiteral("types"), kSourceMonitor).toUInt() & (kSourceMonitor | kSourceWindow);
    s->types = types ? types : kSourceMonitor;
    s->embedCursor = options.value(QStringLiteral("cursor_mode")).toUInt() == kCursorEmbedded;
    return kResponseOk;
}

void ScreenCastPortal::start(const QDBusObjectPath &session, const QString &appId, const QDBusMessage &message)
{
    PortalSession *s = m_sessions.value(session.path());
    const char *refusal = !s ? "nieznana sesja portalu"
                        : s->waiting ? "wybór już trwa"    // bez tłumaczenia
                        : s->stream ? "sesja już udostępnia"    // bez tłumaczenia
                        : m_blocked ? "ekran zablokowany"
                        : !PipeWireStream::available() ? "PipeWire niedostępny" : nullptr;    // bez tłumaczenia
    const QString who = !appId.isEmpty() ? appId : (s && !s->appId.isEmpty() ? s->appId : QStringLiteral("program"));
    if (refusal) {
        qWarning("kafel: udostępnianie ekranu dla %s odrzucone: %s", qPrintable(who), refusal);
        QDBusConnection::sessionBus().send(message.createReply(QVariantList { kResponseOther, QVariantMap() }));
        return;
    }
    qInfo("kafel: %s prosi o udostępnienie ekranu – okno wyboru", qPrintable(who));
    if (!appId.isEmpty())
        s->appId = appId;
    s->pending = message;
    s->waiting = true;
    m_queue.append(s->path);
    if (m_queue.size() == 1)
        nextRequest();
}

void ScreenCastPortal::nextRequest()
{
    if (m_queue.isEmpty())
        return;
    PortalSession *s = m_sessions.value(m_queue.first());
    if (!s) {
        m_queue.removeFirst();
        nextRequest();
        return;
    }
    emit chooseRequested(s->appId, s->types & kSourceMonitor, s->types & kSourceWindow);
}

void ScreenCastPortal::choose(QObject *target)
{
    if (m_queue.isEmpty())
        return;
    PortalSession *s = m_sessions.value(m_queue.first());
    if (!s || !target) {
        cancel();
        return;
    }
    auto *window = qobject_cast<QQuickWindow *>(target);
    QObject *chrome = window ? nullptr : target;
    QQuickItem *item = chrome ? chrome->property("clientItem").value<QQuickItem *>() : nullptr;
    if (item)
        window = item->window();
    if (!window || (chrome && !item)) {
        finishStart(s, kResponseOther);
        return;
    }
    s->screen = item ? QString() : window->property("screenName").toString();
    s->position = item || !window->screen() ? QPoint() : window->screen()->geometry().topLeft();
    s->sourceType = item ? kSourceWindow : kSourceMonitor;
    s->grabber = new FrameGrabber(window, item, this);
    s->grabber->setMaxFps(kMaxFps);
    if (chrome)
        s->grabber->setCropSource(chrome);
    const QString title = chrome ? chrome->property("title").toString() : tl("Ekran %1").arg(s->screen);
    s->stream = new PipeWireStream(QStringLiteral("Kafel: %1").arg(title), s->grabber->currentSize(), kMaxFps, this);
    if (!s->stream->isValid()) {
        stopSession(s);
        finishStart(s, kResponseOther);
        return;
    }
    // kontekst = strumień: klatki czekające w kolejce znikają razem z nim (sesja mogła już zostać usunięta)
    connect(s->grabber, &FrameGrabber::frame, s->stream, [this, s](QByteArray pixels, QSize size, int stride, bool bottomUp) {
        deliver(s, std::move(pixels), size, stride, bottomUp);
    });
    connect(s->stream, &PipeWireStream::ready, this, [this, s] { if (s->waiting) finishStart(s, kResponseOk); });
    connect(s->stream, &PipeWireStream::frameNeeded, s->grabber, [g = s->grabber] { if (QQuickWindow *w = g->window()) w->update(); });
    const QString path = s->path;
    auto end = [this, path] { endSession(path); };
    connect(s->stream, &PipeWireStream::closed, this, end);
    connect(s->grabber, &FrameGrabber::sourceGone, this, end);
    s->grabber->setPaused(m_blocked);
    qInfo("kafel: udostępnianie %s dla %s", qPrintable(item ? QStringLiteral("okna „%1”").arg(title) : QStringLiteral("całego ekranu %1").arg(s->screen)),
          qPrintable(s->appId.isEmpty() ? QStringLiteral("programu") : s->appId));
    emit capturingChanged();
}

void ScreenCastPortal::endSession(const QString &path)
{
    PortalSession *s = m_sessions.value(path);
    if (!s)
        return;
    qInfo("kafel: udostępnianie ekranu zakończone (%s)", qPrintable(s->appId));
    if (s->waiting)
        finishStart(s, kResponseOther);
    emit s->adaptor->Closed();
    closeSession(path);
}

void ScreenCastPortal::refreshScreens(const QVariantList &hosts)
{
    QHash<QString, QQuickWindow *> windows;
    for (const QVariant &h : hosts)
        if (auto *w = qobject_cast<QQuickWindow *>(h.value<QObject *>()))
            windows.insert(w->property("screenName").toString(), w);
    for (PortalSession *s : std::as_const(m_sessions)) {
        if (!s->grabber || s->screen.isEmpty())
            continue;
        QQuickWindow *w = windows.value(s->screen);
        if (w == s->grabber->window() && w)
            continue;
        s->grabber->setWindow(w);
        if (w)
            continue;
        QTimer::singleShot(kScreenGraceMs, this, [this, path = s->path, grabber = QPointer<FrameGrabber>(s->grabber)] {
            PortalSession *ss = m_sessions.value(path);
            if (!ss || !grabber || ss->grabber != grabber || grabber->window())
                return;                        // skończone wcześniej albo monitor wrócił
            const QString name = ss->screen;
            qInfo("kafel: udostępniany ekran %s odłączony", qPrintable(name));
            endSession(path);
            emit screenLost(name);
        });
    }
}

void ScreenCastPortal::cancel()
{
    if (m_queue.isEmpty())
        return;
    if (PortalSession *s = m_sessions.value(m_queue.first()))
        finishStart(s, kResponseCancelled);
    else {
        m_queue.removeFirst();
        nextRequest();
    }
}

void ScreenCastPortal::stopAll()
{
    const QStringList paths = m_sessions.keys();
    for (const QString &path : paths) {
        PortalSession *s = m_sessions.value(path);
        if (!s || !s->stream)
            continue;
        emit s->adaptor->Closed();
        closeSession(path);
    }
}

void ScreenCastPortal::finishStart(PortalSession *s, uint response)
{
    if (!s->waiting)
        return;
    s->waiting = false;
    QVariantMap results;
    if (response == kResponseOk && s->stream) {
        const QSize size = s->stream->size();
        QVariantMap props {
            { QStringLiteral("size"), QVariant::fromValue(PortalPair { size.width(), size.height() }) },
            { QStringLiteral("source_type"), QVariant::fromValue(s->sourceType) },
        };
        if (s->sourceType == kSourceMonitor)
            props.insert(QStringLiteral("position"), QVariant::fromValue(PortalPair { s->position.x(), s->position.y() }));
        results.insert(QStringLiteral("streams"),
                       QVariant::fromValue(QList<PortalStream> { PortalStream { s->stream->nodeId(), props } }));
        results.insert(QStringLiteral("persist_mode"), QVariant::fromValue(uint(0)));
    } else if (response != kResponseOk) {
        stopSession(s);
    }
    QDBusConnection::sessionBus().send(s->pending.createReply(QVariantList { response, results }));
    s->pending = QDBusMessage();
    m_queue.removeAll(s->path);
    nextRequest();
}

void ScreenCastPortal::stopSession(PortalSession *s)
{
    const bool was = s->stream != nullptr;
    delete s->grabber;
    s->grabber = nullptr;
    delete s->stream;
    s->stream = nullptr;
    if (was)
        emit capturingChanged();
}

void ScreenCastPortal::closeSession(const QString &path)
{
    PortalSession *s = m_sessions.value(path);
    if (!s)
        return;
    const bool shown = !m_queue.isEmpty() && m_queue.first() == path;
    if (s->waiting) {
        s->waiting = false;
        QDBusConnection::sessionBus().send(s->pending.createReply(QVariantList { kResponseOther, QVariantMap() }));
    }
    m_queue.removeAll(path);
    stopSession(s);
    m_sessions.remove(path);
    QDBusConnection::sessionBus().unregisterObject(path);
    s->host->deleteLater();
    delete s;
    if (shown) {
        emit chooseCancelled();
        nextRequest();
    }
}

// ================= kursor w obrazie (cursor_mode=embedded) =================

void ScreenCastPortal::setPointer(QObject *screen, qreal x, qreal y, int shape, bool clientCursor)
{
    const QPointF p(x, y);
    auto *window = qobject_cast<QQuickWindow *>(screen);
    const QPointer<QQuickWindow> before = m_pointerWindow;
    const bool changed = window != before || p != m_pointer || shape != m_pointerShape || clientCursor != m_clientCursor;
    m_pointerWindow = window;
    m_pointer = p;
    m_pointerShape = shape < 0 ? int(Qt::ArrowCursor) : shape;
    m_clientCursor = clientCursor;
    if (!changed)
        return;
    // kursor sprzętowy nie przerysowuje sceny – bez tego strumień pokazywałby go dopiero przy innej zmianie
    // (także monitor, z którego kursor właśnie zszedł)
    for (PortalSession *s : std::as_const(m_sessions))
        if (QQuickWindow *w = s->embedCursor && s->grabber ? s->grabber->window() : nullptr; w && (w == window || w == before))
            w->update();
}

void ScreenCastPortal::deliver(PortalSession *s, QByteArray pixels, QSize size, int stride, bool bottomUp)
{
    if (!s->stream)
        return;
    if (s->embedCursor)
        drawCursor(s, pixels, size, stride, bottomUp);
    s->stream->pushFrame(pixels, size, stride, bottomUp);
}

bool ScreenCastPortal::drawCursor(PortalSession *s, QByteArray &pixels, QSize size, int stride, bool bottomUp)
{
    QQuickWindow *window = s->grabber ? s->grabber->window() : nullptr;
    if (!window || window != m_pointerWindow || m_pointer.x() < 0)
        return false;                              // kursor na innym monitorze
    const qreal dpr = window->devicePixelRatio();
    QPointF pos = m_pointer;                       // współrzędne sceny
    int shape = m_pointerShape;
    if (s->sourceType == kSourceMonitor) {
        if (m_clientCursor)
            return false;                          // kursor programu jest elementem sceny – już na obrazie
    } else {
        QQuickItem *item = s->grabber->sourceItem();
        if (!item)
            return false;
        pos = item->mapFromScene(pos) - QPointF(s->grabber->crop().topLeft());
        if (m_clientCursor)
            shape = Qt::ArrowCursor;               // obrazu kursora programu nie mamy w warstwie okna
    }
    const int px = qMin(64, qRound(CursorTheme::baseSize() * dpr));
    const int key = shape << 8 | px;
    auto it = m_cursorCache.find(key);
    if (it == m_cursorCache.end()) {
        QImage img;
        QPoint hot;
        if (!CursorTheme::load(shape, px, &img, &hot) && !CursorTheme::load(Qt::ArrowCursor, px, &img, &hot)) {
            // brak motywu: prosta strzałka
            img = QImage(px * 2 / 3, px, QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::transparent);
            QPainter p(&img);
            p.setRenderHint(QPainter::Antialiasing);
            const qreal u = px / 24.0;
            const QPointF arrow[] = { { 1 * u, 1 * u }, { 1 * u, 18 * u }, { 6 * u, 13 * u }, { 13 * u, 13 * u } };
            p.setPen(QPen(Qt::white, 1.5 * u));
            p.setBrush(Qt::black);
            p.drawPolygon(arrow, 4);
            hot = QPoint(1, 1);
        }
        it = m_cursorCache.insert(key, qMakePair(img, hot));
    }
    const QImage &cursor = it->first;
    const QPoint topLeft = (pos * dpr).toPoint() - it->second;
    if (!QRect(QPoint(0, 0), size).intersects(QRect(topLeft, cursor.size())))
        return false;
    QImage frame(reinterpret_cast<uchar *>(pixels.data()), size.width(), size.height(), stride, QImage::Format_RGB32);
    QPainter p(&frame);
    if (bottomUp) {    // wiersze od dołu (bufor OpenGL): rysujemy w odbiciu
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
        const QImage flipped = cursor.flipped(Qt::Vertical);
#else
        const QImage flipped = cursor.mirrored(false, true);
#endif
        p.drawImage(QPoint(topLeft.x(), size.height() - topLeft.y() - cursor.height()), flipped);
    }
    else
        p.drawImage(topLeft, cursor);
    return true;
}

// ================= adaptory D-Bus =================

ScreenCastAdaptor::ScreenCastAdaptor(QObject *host, ScreenCastPortal *portal)
    : QDBusAbstractAdaptor(host), m_portal(portal)
{
}

uint ScreenCastAdaptor::CreateSession(const QDBusObjectPath &, const QDBusObjectPath &session_handle,
                                      const QString &app_id, const QVariantMap &, QVariantMap &)
{
    return m_portal->createSession(session_handle, app_id);
}

uint ScreenCastAdaptor::SelectSources(const QDBusObjectPath &, const QDBusObjectPath &session_handle, const QString &,
                                      const QVariantMap &options, QVariantMap &)
{
    return m_portal->selectSources(session_handle, options);
}

uint ScreenCastAdaptor::Start(const QDBusObjectPath &, const QDBusObjectPath &session_handle, const QString &app_id,
                              const QString &, const QVariantMap &, const QDBusMessage &message, QVariantMap &)
{
    // odpowiedź dopiero po wyborze użytkownika i utworzeniu strumienia
    message.setDelayedReply(true);
    m_portal->start(session_handle, app_id, message);
    return 0;
}

PortalSessionAdaptor::PortalSessionAdaptor(QObject *host, QObject *owner, std::function<void()> close)
    : QDBusAbstractAdaptor(host), m_owner(owner), m_close(std::move(close))
{
}

void PortalSessionAdaptor::Close()
{
    // po bieżącym wywołaniu D-Bus – zamknięcie usuwa ten obiekt
    QTimer::singleShot(0, m_owner, m_close);
}
