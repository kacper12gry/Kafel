#include "screencastportal.h"
#include "../osk.h"
#include "eisserver.h"
#include "../remoteinput.h"
#include "../sysconfig.h"

#include <QFile>
#include <QGuiApplication>
#include <QScreen>
#include <QSet>
#include <QUuid>
#include <cmath>
#include <xkbcommon/xkbcommon-keysyms.h>
#include <xkbcommon/xkbcommon.h>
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

// restore_data (suv): kto zapisał, wersja, identyfikator zgody w system.json (remoteControl)
struct PortalRestore { QString vendor; uint version = 0; QDBusVariant data; };
Q_DECLARE_METATYPE(PortalRestore)
QDBusArgument &operator<<(QDBusArgument &arg, const PortalRestore &r)
{
    arg.beginStructure();
    arg << r.vendor << r.version << r.data;
    arg.endStructure();
    return arg;
}
const QDBusArgument &operator>>(const QDBusArgument &arg, PortalRestore &r)
{
    arg.beginStructure();
    arg >> r.vendor >> r.version >> r.data;
    arg.endStructure();
    return arg;
}

namespace {
constexpr qint64 kQuietMs = 30000;         // tyle po ostatnim zdalnym ruchu widać wskaźnik sterowania (KDE Connect trzyma sesję cały czas)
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
    // zdalne sterowanie
    bool capture = false;                    // InputCapture zamiast RemoteDesktop
    bool remote = false, sources = true;     // sources: program chce też obrazu
    uint devices = 0;                        // o co prosi
    bool granted = false;
    uint persist = 0;
    QString restore;                         // identyfikator zapamiętanej zgody
    qint64 lastInput = -1;
    QSet<uint> keys;                         // wciśnięte zdalnie (evdev)
    QSet<int> buttons;
    EisServer *eis = nullptr;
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
    qDBusRegisterMetaType<PortalRestore>();
    new RemoteDesktopAdaptor(host, this);
    m_clock.start();
    m_quiet.setSingleShot(true);
    // nowy układ klawiatury albo ekrany: urządzenia EI od nowa; razem, bo ekrany zmieniają się seriami
    auto *again = new QTimer(this);
    again->setSingleShot(true);
    again->setInterval(300);
    connect(again, &QTimer::timeout, this, [this] { for (PortalSession *s : std::as_const(m_sessions)) if (s->eis) s->eis->refresh(); emit inputChanged(); });
    RemoteInput::instance().changed = [again] { again->start(); };
    const auto watch = [again](QScreen *screen) { connect(screen, &QScreen::geometryChanged, again, qOverload<>(&QTimer::start)); again->start(); };
    for (QScreen *screen : QGuiApplication::screens()) watch(screen);
    connect(qGuiApp, &QGuiApplication::screenAdded, again, watch);
    connect(qGuiApp, &QGuiApplication::screenRemoved, again, qOverload<>(&QTimer::start));
    connect(&m_quiet, &QTimer::timeout, this, &ScreenCastPortal::controllersChanged);
    if (const QString log = qEnvironmentVariable("KAFEL_TEST_REMOTE"); !log.isEmpty()) {       // testy bez KMS: zdarzenia do pliku
        const auto write = [log](const QString &line) { QFile f(log); if (f.open(QIODevice::Append)) f.write((line + QLatin1Char('\n')).toUtf8()); };
        RemoteInput &r = RemoteInput::instance();
        r.key = [write](uint c, bool on) { write(QStringLiteral("key %1 %2").arg(c).arg(int(on))); };
        r.keymap = [] {
            xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
            const xkb_rule_names names { "evdev", "pc105", "pl", "", "" };
            xkb_keymap *map = xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
            char *text = map ? xkb_keymap_get_as_string(map, XKB_KEYMAP_FORMAT_TEXT_V1) : nullptr;
            const QByteArray out(text);
            free(text);
            xkb_keymap_unref(map);
            xkb_context_unref(context);
            return out;
        };
        r.codes = [](uint sym) { return sym == 'a' ? QList<uint> { 30 } : sym == 'A' ? QList<uint> { 42, 30 } : QList<uint>(); };
        r.move = [write](const QPointF &d) { write(QStringLiteral("move %1 %2").arg(d.x()).arg(d.y())); };
        r.moveTo = [write](const QPointF &p) { write(QStringLiteral("to %1 %2").arg(p.x()).arg(p.y())); };
        r.button = [write](int b, bool on) { write(QStringLiteral("button %1 %2").arg(b).arg(int(on))); };
        r.scroll = [write](const QPointF &d, bool stop) { write(QStringLiteral("scroll %1 %2 %3").arg(d.x()).arg(d.y()).arg(int(stop))); };
        r.wheel = [write](int x, int y) { write(QStringLiteral("wheel %1 %2").arg(x).arg(y)); };
    }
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
        if (b) letGo(s);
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
    if (s->remote) { s->types = kSourceMonitor; s->sources = true; }      // położenie myszy podaje się względem obrazu całego monitora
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
                        : s->remote && (!s->devices || !RemoteInput::instance().available()) ? "sterowanie działa tylko w sesji Kafla"    // bez tłumaczenia
                        : s->granted ? "sesja już steruje"    // bez tłumaczenia
                        : s->sources && !PipeWireStream::available() ? "PipeWire niedostępny" : nullptr;    // bez tłumaczenia
    const QString who = !appId.isEmpty() ? appId : (s && !s->appId.isEmpty() ? s->appId : QStringLiteral("program"));
    if (refusal) {
        qWarning("kafel: udostępnianie ekranu dla %s odrzucone: %s", qPrintable(who), refusal);
        QDBusConnection::sessionBus().send(message.createReply(QVariantList { kResponseOther, QVariantMap() }));
        return;
    }
    if (!appId.isEmpty())
        s->appId = appId;
    s->pending = message;
    s->waiting = true;
    if (s->remote && !s->sources && m_config && !s->restore.isEmpty()) {
        const QVariantMap saved = m_config->remoteApps().value(s->restore).toMap();
        if (!saved.isEmpty() && saved.value(QStringLiteral("app")).toString() == s->appId && !(s->devices & ~saved.value(QStringLiteral("devices")).toUInt())
            && saved.value(QStringLiteral("capture")).toBool() == s->capture) {
            grant(s);
            return;
        }
    }
    s->restore.clear();
    qInfo("kafel: %s prosi o %s – okno wyboru", qPrintable(who), s->capture ? "mysz i klawiaturę dla innego komputera" : s->remote ? "zdalne sterowanie" : "udostępnienie ekranu");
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
    emit chooseRequested(s->appId, s->sources && (s->types & kSourceMonitor), s->sources && (s->types & kSourceWindow), s->remote,
                         s->remote && !s->sources && s->persist > 0, s->capture);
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
        if (!s || s->capture || !(s->stream || s->granted))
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
        if (s->remote && !s->screen.isEmpty())
            props.insert(QStringLiteral("mapping_id"), s->screen);       // obszar tego ekranu w EI
        if (s->sourceType == kSourceMonitor)
            props.insert(QStringLiteral("position"), QVariant::fromValue(PortalPair { s->position.x(), s->position.y() }));
        results.insert(QStringLiteral("streams"),
                       QVariant::fromValue(QList<PortalStream> { PortalStream { s->stream->nodeId(), props } }));
        results.insert(QStringLiteral("persist_mode"), QVariant::fromValue(uint(0)));
        if (s->remote) {
            s->granted = true;
            results.insert(QStringLiteral("devices"), s->devices);
            results.insert(QStringLiteral("clipboard_enabled"), false);
            emit controllersChanged();
        }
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
    letGo(s);
    stopSession(s);
    m_sessions.remove(path);
    delete std::exchange(s->eis, nullptr);
    if (s->capture) emit sessionClosed(path);
    if (s->granted) emit controllersChanged();
    QDBusConnection::sessionBus().unregisterObject(path);
    s->host->deleteLater();
    delete s;
    if (shown) {
        emit chooseCancelled();
        nextRequest();
    }
}

// ================= zdalne sterowanie =================

void ScreenCastPortal::setConfig(SystemConfig *config)
{
    m_config = config;
    connect(config, &SystemConfig::remoteAppsChanged, this, [this] {       // zgoda cofnięta w Ustawieniach: sesja też się kończy
        QStringList gone;
        for (const PortalSession *s : std::as_const(m_sessions))
            if (s->granted && !s->restore.isEmpty() && !m_config->remoteApps().contains(s->restore)) gone << s->path;
        for (const QString &path : std::as_const(gone)) endSession(path);
    });
}

void ScreenCastPortal::setRemote(const QDBusObjectPath &session)
{
    if (PortalSession *s = m_sessions.value(session.path())) { s->remote = true; s->sources = false; s->devices = Keyboard | Pointer; }
}

void ScreenCastPortal::setCapture(const QDBusObjectPath &session, const QVariantMap &options)
{
    PortalSession *s = m_sessions.value(session.path());
    if (!s || s->granted || s->waiting) return;
    setRemote(session);
    s->capture = true;
    QVariantMap o = options;
    if (o.contains(QStringLiteral("capabilities"))) o.insert(QStringLiteral("types"), o.value(QStringLiteral("capabilities")));
    selectDevices(session, o);
}

bool ScreenCastPortal::isCapture(const QString &path) const { const PortalSession *s = m_sessions.value(path); return s && s->capture; }
bool ScreenCastPortal::captureGranted(const QString &path) const { const PortalSession *s = m_sessions.value(path); return s && s->capture && s->granted; }
QString ScreenCastPortal::sessionApp(const QString &path) const { const PortalSession *s = m_sessions.value(path); return s ? s->appId : QString(); }
uint ScreenCastPortal::sessionDevices(const QString &path) const { const PortalSession *s = m_sessions.value(path); return s ? s->devices : 0; }

void ScreenCastPortal::selectDevices(const QDBusObjectPath &session, const QVariantMap &options)
{
    PortalSession *s = m_sessions.value(session.path());
    if (!s || !s->remote || s->granted) return;
    s->devices = options.value(QStringLiteral("types"), uint(Keyboard | Pointer)).toUInt() & (Keyboard | Pointer);
    s->persist = options.value(QStringLiteral("persist_mode")).toUInt();
    const auto r = qdbus_cast<PortalRestore>(options.value(QStringLiteral("restore_data")));
    s->restore = r.vendor == QLatin1String("Kafel") && r.version == 1 ? r.data.variant().toString() : QString();
}

void ScreenCastPortal::allowControl(bool remember)
{
    PortalSession *s = m_queue.isEmpty() ? nullptr : m_sessions.value(m_queue.first());
    if (!s || !s->remote || s->sources) { cancel(); return; }
    if (remember && s->persist && m_config) {
        s->restore = QUuid::createUuid().toString(QUuid::WithoutBraces);
        m_config->setRemoteApp(s->restore, s->appId, s->devices, s->capture);
    }
    grant(s);
}

void ScreenCastPortal::grant(PortalSession *s)
{
    s->waiting = false;
    s->granted = true;
    QVariantMap results { { QStringLiteral("devices"), s->devices }, { QStringLiteral("clipboard_enabled"), false },
                          { QStringLiteral("persist_mode"), s->restore.isEmpty() ? 0u : s->persist } };
    if (!s->restore.isEmpty())
        results.insert(QStringLiteral("restore_data"), QVariant::fromValue(PortalRestore { QStringLiteral("Kafel"), 1, QDBusVariant(s->restore) }));
    if (s->capture) {
        results.remove(QStringLiteral("devices"));
        results.insert(QStringLiteral("capabilities"), s->devices);
        results.insert(QStringLiteral("session_id"), s->path.section(QLatin1Char('/'), -1));
    }
    QDBusConnection::sessionBus().send(s->pending.createReply(QVariantList { kResponseOk, results }));
    s->pending = QDBusMessage();
    qInfo("kafel: %s dla %s", s->capture ? "wspólna mysz i klawiatura" : "zdalne sterowanie", qPrintable(s->appId.isEmpty() ? QStringLiteral("programu") : s->appId));
    if (m_queue.removeAll(s->path)) nextRequest();
    emit controllersChanged();
}

QStringList ScreenCastPortal::controllers() const
{
    QStringList out;
    for (const PortalSession *s : m_sessions)
        if (s->granted && (s->stream || (s->lastInput >= 0 && m_clock.elapsed() - s->lastInput < kQuietMs)) && !out.contains(s->appId)) out << s->appId;
    return out;
}

bool ScreenCastPortal::mayControl(const QDBusObjectPath &session, Device device)
{
    PortalSession *s = m_sessions.value(session.path());
    if (!s || !s->granted || s->capture || m_blocked || !(s->devices & device) || !RemoteInput::instance().available()) return false;
    const bool quiet = s->lastInput < 0 || m_clock.elapsed() - s->lastInput >= kQuietMs;
    s->lastInput = m_clock.elapsed();
    m_quiet.start(int(kQuietMs) + 50);
    if (quiet) emit controllersChanged();
    return true;
}

void ScreenCastPortal::letGo(PortalSession *s)
{
    const RemoteInput &in = RemoteInput::instance();
    const auto keys = std::exchange(s->keys, {});
    const auto buttons = std::exchange(s->buttons, {});
    if (!in.available()) return;
    for (uint k : keys) in.key(k, false);
    for (int b : buttons) in.button(b, false);
}

void ScreenCastPortal::remoteMove(const QDBusObjectPath &session, uint stream, const QPointF &at)
{
    if (!mayControl(session, Pointer)) return;
    const PortalSession *s = m_sessions.value(session.path());
    QQuickWindow *w = s->stream && s->stream->nodeId() == stream && s->grabber ? s->grabber->window() : nullptr;
    const QSize size = w ? s->stream->size() : QSize();
    if (!w || size.isEmpty()) return;
    const QRectF screen = w->geometry();
    if (!std::isfinite(at.x()) || !std::isfinite(at.y())) return;
    RemoteInput::instance().moveTo({ screen.x() + std::clamp(at.x() / size.width(), 0.0, 0.99999) * screen.width(),
                                     screen.y() + std::clamp(at.y() / size.height(), 0.0, 0.99999) * screen.height() });
}

void ScreenCastPortal::remoteMotion(const QDBusObjectPath &session, const QPointF &d)
{
    if (std::isfinite(d.x()) && std::isfinite(d.y()) && mayControl(session, Pointer)) RemoteInput::instance().move(d);
}

void ScreenCastPortal::remoteMoveTo(const QDBusObjectPath &session, const QPointF &p)
{
    if (std::isfinite(p.x()) && std::isfinite(p.y()) && QGuiApplication::screenAt(p.toPoint()) && mayControl(session, Pointer)) RemoteInput::instance().moveTo(p);
}

void ScreenCastPortal::remoteScroll(const QDBusObjectPath &session, const QPointF &d, bool stop)
{
    if (!std::isfinite(d.x()) || !std::isfinite(d.y()) || !mayControl(session, Pointer)) return;
    RemoteInput::instance().scroll({ std::clamp(d.x(), -10000.0, 10000.0), std::clamp(d.y(), -10000.0, 10000.0) }, stop);
}

void ScreenCastPortal::remoteWheel(const QDBusObjectPath &session, int x, int y)
{
    if (mayControl(session, Pointer)) RemoteInput::instance().wheel(std::clamp(x, -6000, 6000), std::clamp(y, -6000, 6000));
}

// Każdy znak jak naciśnięty klawisz, więc działa też w programach bez pól tekstowych (gry, terminal); spoza układu – jako tekst
void ScreenCastPortal::remoteText(const QDBusObjectPath &session, const QString &text)
{
    const auto chars = text.toUcs4();
    for (uint c : chars) {
        const uint sym = c == '\n' || c == '\r' ? uint(XKB_KEY_Return) : c == '\t' ? uint(XKB_KEY_Tab) : c < 0x20 ? 0u : xkb_utf32_to_keysym(c);
        if (!sym) continue;
        remoteSymbol(session, sym, true);
        remoteSymbol(session, sym, false);
    }
}

void ScreenCastPortal::remoteRelease(const QDBusObjectPath &session)
{
    if (PortalSession *s = m_sessions.value(session.path())) letGo(s);
}

int ScreenCastPortal::connectEis(const QDBusObjectPath &session)
{
    PortalSession *s = m_sessions.value(session.path());
    if (!s || !s->granted || s->capture) return -1;
    delete s->eis;
    s->eis = new EisServer(this, s->path, s->devices, EisServer::Sender, this);
    connect(s->eis, &EisServer::closed, this, [this, path = s->path, server = s->eis] {
        PortalSession *s = m_sessions.value(path);
        if (!s || s->eis != server) return;
        s->eis = nullptr;
        letGo(s);
        server->deleteLater();
    });
    return s->eis->takeClientFd();
}

QDBusUnixFileDescriptor RemoteDesktopAdaptor::ConnectToEIS(const QDBusObjectPath &session, const QString &, const QVariantMap &, const QDBusMessage &message)
{
    QDBusUnixFileDescriptor out;
    const int fd = m_portal->connectEis(session);
    if (fd >= 0) out.giveFileDescriptor(fd);
    else {
        message.setDelayedReply(true);
        QDBusConnection::sessionBus().send(message.createErrorReply(QDBusError::AccessDenied, QStringLiteral("no active remote control session")));
    }
    return out;
}

void ScreenCastPortal::remoteButton(const QDBusObjectPath &session, int button, bool pressed)
{
    if (!mayControl(session, Pointer)) return;
    PortalSession *s = m_sessions.value(session.path());
    if (pressed == s->buttons.contains(button)) return;                // puszczenie bez wciśnięcia albo powtórzenie
    if (pressed) s->buttons.insert(button);
    else s->buttons.remove(button);
    RemoteInput::instance().button(button, pressed);
}

void ScreenCastPortal::remoteKey(const QDBusObjectPath &session, uint code, bool pressed)
{
    if (!mayControl(session, Keyboard) || !code || code > 247) return;
    PortalSession *s = m_sessions.value(session.path());
    if (pressed == s->keys.contains(code)) return;
    if (pressed) s->keys.insert(code);
    else s->keys.remove(code);
    RemoteInput::instance().key(code, pressed);
}

void ScreenCastPortal::remoteSymbol(const QDBusObjectPath &session, uint sym, bool pressed)
{
    if (!mayControl(session, Keyboard)) return;
    const RemoteInput &in = RemoteInput::instance();
    QList<uint> codes = in.codes(sym);
    if (codes.isEmpty()) {                                            // znaku nie ma w układzie: sam tekst
        const char32_t c = xkb_keysym_to_utf32(sym);                  // także stare numery, np. 0x1bf = ż
        if (!pressed || c < 0x20 || c == 0x7f) return;
        if (in.flush) in.flush();                                     // klawisze idą kolejką Qt, a tekst od razu
        Osk::instance()->typeText(QString::fromUcs4(&c, 1));
        return;
    }
    const uint code = codes.takeLast();
    if (pressed) for (uint mod : std::as_const(codes)) in.key(mod, true);
    remoteKey(session, code, pressed);
    if (pressed) for (qsizetype i = codes.size(); i > 0; --i) in.key(codes.at(i - 1), false);
}

uint RemoteDesktopAdaptor::CreateSession(const QDBusObjectPath &, const QDBusObjectPath &session, const QString &app, const QVariantMap &, QVariantMap &)
{
    const uint r = m_portal->createSession(session, app);
    if (r == kResponseOk) m_portal->setRemote(session);
    return r;
}

uint RemoteDesktopAdaptor::SelectDevices(const QDBusObjectPath &, const QDBusObjectPath &session, const QString &, const QVariantMap &options, QVariantMap &)
{
    m_portal->selectDevices(session, options);
    return kResponseOk;
}

uint RemoteDesktopAdaptor::Start(const QDBusObjectPath &, const QDBusObjectPath &session, const QString &app, const QString &, const QVariantMap &, const QDBusMessage &message, QVariantMap &)
{
    message.setDelayedReply(true);
    m_portal->start(session, app, message);
    return kResponseOk;
}

void RemoteDesktopAdaptor::NotifyPointerMotion(const QDBusObjectPath &session, const QVariantMap &, double dx, double dy)
{
    m_portal->remoteMotion(session, { dx, dy });
}

void RemoteDesktopAdaptor::NotifyPointerMotionAbsolute(const QDBusObjectPath &session, const QVariantMap &, uint stream, double x, double y) { m_portal->remoteMove(session, stream, { x, y }); }
void RemoteDesktopAdaptor::NotifyPointerButton(const QDBusObjectPath &session, const QVariantMap &, int button, uint state) { m_portal->remoteButton(session, button, state); }

void RemoteDesktopAdaptor::NotifyPointerAxis(const QDBusObjectPath &session, const QVariantMap &options, double dx, double dy)
{
    m_portal->remoteScroll(session, { dx, dy }, options.value(QStringLiteral("finish")).toBool());
}

void RemoteDesktopAdaptor::NotifyPointerAxisDiscrete(const QDBusObjectPath &session, const QVariantMap &, uint axis, int steps)
{
    steps = std::clamp(steps, -50, 50) * 120;
    m_portal->remoteWheel(session, axis == 1 ? steps : 0, axis == 0 ? steps : 0);
}

void RemoteDesktopAdaptor::NotifyKeyboardKeycode(const QDBusObjectPath &session, const QVariantMap &, int keycode, uint state) { m_portal->remoteKey(session, uint(keycode), state); }
void RemoteDesktopAdaptor::NotifyKeyboardKeysym(const QDBusObjectPath &session, const QVariantMap &, int keysym, uint state) { m_portal->remoteSymbol(session, uint(keysym), state); }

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
