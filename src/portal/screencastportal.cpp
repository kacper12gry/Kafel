#include "screencastportal.h"
#include "framegrabber.h"
#include "pipewirestream.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickWindow>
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
constexpr int kMaxFps = 30;

QQuickWindow *shellWindow()
{
    for (QWindow *w : QGuiApplication::topLevelWindows())
        if (auto *qw = qobject_cast<QQuickWindow *>(w))
            return qw;
    return nullptr;
}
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
    if (b && !m_queue.isEmpty())
        cancel();                          // okna wyboru nie pokazujemy na ekranie blokady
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
    s->adaptor = new PortalSessionAdaptor(s->host, this, path);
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
    return kResponseOk;
}

void ScreenCastPortal::start(const QDBusObjectPath &session, const QString &appId, const QDBusMessage &message)
{
    PortalSession *s = m_sessions.value(session.path());
    const char *refusal = !s ? "nieznana sesja portalu"
                        : s->waiting ? "wybór już trwa"
                        : s->stream ? "sesja już udostępnia"
                        : m_blocked ? "ekran zablokowany"
                        : !PipeWireStream::available() ? "PipeWire niedostępny" : nullptr;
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

void ScreenCastPortal::choose(QObject *chrome)
{
    if (m_queue.isEmpty())
        return;
    PortalSession *s = m_sessions.value(m_queue.first());
    QQuickWindow *window = shellWindow();
    if (!s || !window) {
        cancel();
        return;
    }
    QQuickItem *item = chrome ? chrome->property("clientItem").value<QQuickItem *>() : nullptr;
    if (chrome && !item) {
        finishStart(s, kResponseOther);
        return;
    }
    s->sourceType = item ? kSourceWindow : kSourceMonitor;
    s->grabber = new FrameGrabber(window, item, this);
    s->grabber->setMaxFps(kMaxFps);
    if (chrome)
        s->grabber->setCropSource(chrome);
    const QString title = chrome ? chrome->property("title").toString() : QStringLiteral("Ekran");
    s->stream = new PipeWireStream(QStringLiteral("Kafel: %1").arg(title), s->grabber->currentSize(), kMaxFps, this);
    if (!s->stream->isValid()) {
        stopSession(s);
        finishStart(s, kResponseOther);
        return;
    }
    connect(s->grabber, &FrameGrabber::frame, s->stream, &PipeWireStream::pushFrame);
    connect(s->stream, &PipeWireStream::ready, this, [this, s] { if (s->waiting) finishStart(s, kResponseOk); });
    const QString path = s->path;
    auto end = [this, path] {
        if (PortalSession *ss = m_sessions.value(path)) {
            qInfo("kafel: udostępnianie ekranu zakończone (%s)", qPrintable(ss->appId));
            if (ss->waiting)
                finishStart(ss, kResponseOther);
            emit ss->adaptor->Closed();
            closeSession(path);
        }
    };
    connect(s->stream, &PipeWireStream::closed, this, end);
    connect(s->grabber, &FrameGrabber::sourceGone, this, end);
    s->grabber->setPaused(m_blocked);
    qInfo("kafel: udostępnianie %s dla %s", item ? qPrintable(QStringLiteral("okna „%1”").arg(title)) : "całego ekranu",
          qPrintable(s->appId.isEmpty() ? QStringLiteral("programu") : s->appId));
    emit capturingChanged();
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
            props.insert(QStringLiteral("position"), QVariant::fromValue(PortalPair { 0, 0 }));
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

PortalSessionAdaptor::PortalSessionAdaptor(QObject *host, ScreenCastPortal *portal, const QString &path)
    : QDBusAbstractAdaptor(host), m_portal(portal), m_path(path)
{
}

void PortalSessionAdaptor::Close()
{
    // po bieżącym wywołaniu D-Bus – zamknięcie usuwa ten obiekt
    QTimer::singleShot(0, m_portal, [p = m_portal, path = m_path] { p->closeSession(path); });
}
