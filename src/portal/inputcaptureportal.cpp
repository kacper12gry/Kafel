#include "inputcaptureportal.h"
#include "../displays.h"
#include "../inputcapture.h"
#include "eisserver.h"
#include "screencastportal.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QGuiApplication>
#include <QScreen>

struct CapturePoint { double x = 0, y = 0; };
struct CaptureZone { uint width = 0, height = 0; int x = 0, y = 0; };
struct CaptureLine { int x1 = 0, y1 = 0, x2 = 0, y2 = 0; };
Q_DECLARE_METATYPE(CapturePoint)
Q_DECLARE_METATYPE(CaptureZone)
Q_DECLARE_METATYPE(CaptureLine)

QDBusArgument &operator<<(QDBusArgument &a, const CapturePoint &p) { a.beginStructure(); a << p.x << p.y; a.endStructure(); return a; }
const QDBusArgument &operator>>(const QDBusArgument &a, CapturePoint &p) { a.beginStructure(); a >> p.x >> p.y; a.endStructure(); return a; }
QDBusArgument &operator<<(QDBusArgument &a, const CaptureZone &z) { a.beginStructure(); a << z.width << z.height << z.x << z.y; a.endStructure(); return a; }
const QDBusArgument &operator>>(const QDBusArgument &a, CaptureZone &z) { a.beginStructure(); a >> z.width >> z.height >> z.x >> z.y; a.endStructure(); return a; }
QDBusArgument &operator<<(QDBusArgument &a, const CaptureLine &l) { a.beginStructure(); a << l.x1 << l.y1 << l.x2 << l.y2; a.endStructure(); return a; }
const QDBusArgument &operator>>(const QDBusArgument &a, CaptureLine &l) { a.beginStructure(); a >> l.x1 >> l.y1 >> l.x2 >> l.y2; a.endStructure(); return a; }

namespace {
QList<QRect> currentZones()
{
    QList<QRect> out;
    for (const QScreen *s : QGuiApplication::screens())
        if (ActiveScreens::isUsed(s)) out << s->geometry();
    return out;
}
}

InputCapturePortal::InputCapturePortal(ScreenCastPortal *sessions, QObject *parent)
    : QObject(parent), m_sessions(sessions), m_adaptor(new InputCaptureAdaptor(sessions->dbusHost(), this, sessions)), m_zones(currentZones())
{
    qDBusRegisterMetaType<CapturePoint>();
    qDBusRegisterMetaType<CaptureZone>();
    qDBusRegisterMetaType<QList<CaptureZone>>();
    qDBusRegisterMetaType<CaptureLine>();
    qDBusRegisterMetaType<QList<QVariantMap>>();
    connect(sessions, &ScreenCastPortal::sessionClosed, this, [this](const QString &path) {
        if (!m_captures.contains(path)) return;
        if (m_active == path) finish(m_edge);
        delete m_captures.take(path).eis;
        emit changed();
    });
    connect(sessions, &ScreenCastPortal::blockedChanged, this, [this] { if (m_sessions->blocked()) giveBack(); });
    connect(sessions, &ScreenCastPortal::inputChanged, this, &InputCapturePortal::screensChanged);
    InputCapture &c = InputCapture::instance();
    c.crossed = [this](const QPointF &edge, const QPointF &wanted) { return crossed(edge, wanted); };
    c.motion = [this](const QPointF &d) { if (EisServer *e = receiver()) e->sendMotion(d); };
    c.button = [this](uint b, bool on) { if (EisServer *e = receiver()) e->sendButton(b, on); };
    c.key = [this](uint k, bool on) { if (EisServer *e = receiver()) e->sendKey(k, on); };
    c.modifiers = [this](uint d, uint la, uint lo, uint g) { if (EisServer *e = receiver()) e->sendModifiers(d, la, lo, g); };
    c.scroll = [this](const QPointF &d, bool stop) { if (EisServer *e = receiver()) e->sendScroll(d, stop); };
    c.wheel = [this](int x, int y) { if (EisServer *e = receiver()) e->sendWheel(x, y); };
    c.giveBack = [this] { giveBack(); };
}

InputCapturePortal::~InputCapturePortal()
{
    InputCapture &c = InputCapture::instance();
    const auto warp = c.warp;
    c = {};
    c.warp = warp;
}

EisServer *InputCapturePortal::receiver()
{
    emit activity();
    return m_active.isEmpty() ? nullptr : m_captures.value(m_active).eis;
}

QStringList InputCapturePortal::programs() const
{
    QStringList out;
    for (auto it = m_captures.cbegin(); it != m_captures.cend(); ++it)
        if (it->enabled) out << m_sessions->sessionApp(it.key());
    out.removeDuplicates();
    return out;
}

QVariantMap InputCapturePortal::zones(const QString &)
{
    QList<CaptureZone> out;
    for (const QRect &r : std::as_const(m_zones)) out << CaptureZone { uint(r.width()), uint(r.height()), r.x(), r.y() };
    return { { QStringLiteral("zones"), QVariant::fromValue(out) }, { QStringLiteral("zone_set"), m_zoneSet } };
}

QVariantMap InputCapturePortal::setBarriers(const QString &path, const QList<QVariantMap> &barriers, uint zoneSet)
{
    if (m_active == path) finish(m_edge);
    Session &s = m_captures[path];
    s.barriers.clear();
    s.enabled = false;                                               // po zmianie barier program woła Enable jeszcze raz
    QList<uint> failed;
    for (const QVariantMap &map : barriers) {
        const uint id = map.value(QStringLiteral("barrier_id")).toUInt();
        CaptureLine l = qdbus_cast<CaptureLine>(map.value(QStringLiteral("position")));
        if (l.x1 > l.x2) std::swap(l.x1, l.x2);
        if (l.y1 > l.y2) std::swap(l.y1, l.y2);
        // bariera leży na zewnętrznej krawędzi jednego ekranu
        const bool good = id && zoneSet == m_zoneSet && s.barriers.size() < 64 && std::any_of(m_zones.cbegin(), m_zones.cend(), [&](const QRect &r) {
            const int right = r.x() + r.width(), bottom = r.y() + r.height();
            const auto outside = [&](const QPoint &p) { return std::none_of(m_zones.cbegin(), m_zones.cend(), [&](const QRect &o) { return o.contains(p); }); };
            if (l.x1 == l.x2 && l.y1 != l.y2)
                return l.y1 >= r.y() && l.y2 <= bottom && ((l.x1 == r.x() && outside({ l.x1 - 1, l.y1 })) || (l.x1 == right && outside({ l.x1, l.y1 })));
            return l.y1 == l.y2 && l.x1 >= r.x() && l.x2 <= right && ((l.y1 == r.y() && outside({ l.x1, l.y1 - 1 })) || (l.y1 == bottom && outside({ l.x1, l.y1 })));
        });
        if (good) s.barriers << Barrier { id, { l.x1, l.y1 }, { l.x2, l.y2 } };
        else failed << id;
    }
    emit changed();
    return { { QStringLiteral("failed_barriers"), QVariant::fromValue(failed) } };
}

bool InputCapturePortal::enable(const QString &path)
{
    const auto s = m_captures.find(path);
    if (s == m_captures.end() || !s->eis || !m_sessions->captureGranted(path)) return false;
    s->enabled = true;
    emit changed();
    return true;
}

void InputCapturePortal::disable(const QString &path)
{
    if (m_active == path) finish(m_edge);
    if (const auto s = m_captures.find(path); s != m_captures.end()) s->enabled = false;
    emit changed();
}

void InputCapturePortal::release(const QString &path, const QVariantMap &options)
{
    if (m_active != path || options.value(QStringLiteral("activation_id"), m_activation).toUInt() != m_activation) return;
    QPointF at = m_edge;
    if (const QVariant v = options.value(QStringLiteral("cursor_position")); v.isValid()) {
        const auto p = qdbus_cast<CapturePoint>(v);
        if (std::isfinite(p.x) && std::isfinite(p.y) && std::abs(p.x) < 1e6 && std::abs(p.y) < 1e6) at = { p.x, p.y };
    }
    finish(at);
}

int InputCapturePortal::connectEis(const QString &path)
{
    if (!m_sessions->captureGranted(path)) return -1;
    Session &s = m_captures[path];
    if (m_active == path) finish(m_edge);
    delete s.eis;
    EisServer *server = s.eis = new EisServer(m_sessions, path, m_sessions->sessionDevices(path), EisServer::Receiver, this);
    connect(server, &EisServer::closed, this, [this, path, server] {
        const auto it = m_captures.find(path);
        if (it == m_captures.end() || it->eis != server) return;
        if (m_active == path) finish(m_edge);
        it->eis = nullptr;
        it->enabled = false;
        server->deleteLater();
        emit m_adaptor->Disabled(QDBusObjectPath(path), {});
        emit changed();
    });
    return server->takeClientFd();
}

bool InputCapturePortal::crossed(const QPointF &edge, const QPointF &wanted)
{
    if (active() || m_sessions->blocked()) return false;
    const QPoint at(qFloor(edge.x()), qFloor(edge.y()));
    const auto zone = std::find_if(m_zones.cbegin(), m_zones.cend(), [&](const QRect &r) { return r.contains(at); });
    if (zone == m_zones.cend()) return false;
    const int x = wanted.x() > edge.x() ? zone->x() + zone->width() : wanted.x() < edge.x() ? zone->x() : INT_MIN;
    const int y = wanted.y() > edge.y() ? zone->y() + zone->height() : wanted.y() < edge.y() ? zone->y() : INT_MIN;
    for (auto s = m_captures.begin(); s != m_captures.end(); ++s) {
        if (!s->enabled || !s->eis || !s->eis->ready()) continue;
        for (const Barrier &b : std::as_const(s->barriers)) {
            const bool vertical = b.a.x() == b.b.x() && b.a.y() != b.b.y();
            if (vertical ? b.a.x() != x || at.y() < b.a.y() || at.y() > b.b.y() : b.a.y() != y || at.x() < b.a.x() || at.x() > b.b.x()) continue;
            m_active = s.key();
            m_edge = edge;
            InputCapture::instance().active = true;
            emit m_adaptor->Activated(QDBusObjectPath(m_active), { { QStringLiteral("activation_id"), ++m_activation }, { QStringLiteral("barrier_id"), b.id },
                                                                    { QStringLiteral("cursor_position"), QVariant::fromValue(CapturePoint { wanted.x(), wanted.y() }) } });
            s->eis->startCapture(m_activation);
            emit changed();
            return true;
        }
    }
    return false;
}

void InputCapturePortal::finish(const QPointF &at)
{
    if (!active()) return;
    const QString path = std::exchange(m_active, QString());
    InputCapture &c = InputCapture::instance();
    c.active = false;
    if (EisServer *e = m_captures.value(path).eis) e->stopCapture();
    emit m_adaptor->Deactivated(QDBusObjectPath(path), { { QStringLiteral("activation_id"), m_activation }, { QStringLiteral("cursor_position"), QVariant::fromValue(CapturePoint { at.x(), at.y() }) } });
    if (c.warp) c.warp(at);
    emit changed();
}

void InputCapturePortal::giveBack() { finish(m_edge); }

void InputCapturePortal::stop()
{
    const QStringList paths = m_captures.keys();
    for (const QString &path : paths) m_sessions->endSession(path);
}

void InputCapturePortal::screensChanged()
{
    const QList<QRect> now = currentZones();
    const bool moved = now != m_zones;
    if (active()) giveBack();
    m_zones = now;
    if (moved) ++m_zoneSet;
    for (auto s = m_captures.begin(); s != m_captures.end(); ++s) {
        if (s->eis) s->eis->refresh();                               // nowa mapa klawiszy
        if (!moved) continue;
        s->barriers.clear();                                         // program poda nowe po GetZones
        emit m_adaptor->ZonesChanged(QDBusObjectPath(s.key()), {});
    }
}

// ================= D-Bus =================

uint InputCaptureAdaptor::CreateSession(const QDBusObjectPath &, const QDBusObjectPath &session, const QString &app, const QString &, const QVariantMap &options,
                                        const QDBusMessage &message, QVariantMap &)
{
    if (const uint r = m_sessions->createSession(session, app)) return r;
    m_sessions->setCapture(session, options);
    message.setDelayedReply(true);
    m_sessions->start(session, app, message);
    return 0;
}

QVariantMap InputCaptureAdaptor::CreateSession2(const QDBusObjectPath &session, const QString &app, const QVariantMap &, const QDBusMessage &message)
{
    if (m_sessions->createSession(session, app)) {
        message.setDelayedReply(true);
        QDBusConnection::sessionBus().send(message.createErrorReply(QDBusError::Failed, QStringLiteral("could not create the session")));
    } else {
        m_sessions->setCapture(session, {});
    }
    return {};
}

uint InputCaptureAdaptor::Start(const QDBusObjectPath &, const QDBusObjectPath &session, const QString &app, const QString &, const QVariantMap &options, const QDBusMessage &message, QVariantMap &)
{
    if (!m_sessions->isCapture(session.path())) return 2;
    m_sessions->setCapture(session, options);
    message.setDelayedReply(true);
    m_sessions->start(session, app, message);
    return 0;
}

uint InputCaptureAdaptor::GetZones(const QDBusObjectPath &, const QDBusObjectPath &session, const QString &, const QVariantMap &, QVariantMap &results)
{
    if (!m_sessions->captureGranted(session.path())) return 2;
    results = m_portal->zones(session.path());
    return 0;
}

uint InputCaptureAdaptor::SetPointerBarriers(const QDBusObjectPath &, const QDBusObjectPath &session, const QString &, const QVariantMap &, const QList<QVariantMap> &barriers, uint zone_set, QVariantMap &results)
{
    if (!m_sessions->captureGranted(session.path())) return 2;
    results = m_portal->setBarriers(session.path(), barriers, zone_set);
    return 0;
}

uint InputCaptureAdaptor::Enable(const QDBusObjectPath &session, const QString &, const QVariantMap &, QVariantMap &) { return m_portal->enable(session.path()) ? 0 : 2; }
uint InputCaptureAdaptor::Disable(const QDBusObjectPath &session, const QString &, const QVariantMap &, QVariantMap &) { m_portal->disable(session.path()); return 0; }
uint InputCaptureAdaptor::Release(const QDBusObjectPath &session, const QString &, const QVariantMap &options, QVariantMap &) { m_portal->release(session.path(), options); return 0; }

QDBusUnixFileDescriptor InputCaptureAdaptor::ConnectToEIS(const QDBusObjectPath &session, const QString &, const QVariantMap &, const QDBusMessage &message)
{
    QDBusUnixFileDescriptor out;
    if (const int fd = m_portal->connectEis(session.path()); fd >= 0) {
        out.giveFileDescriptor(fd);
    } else {
        message.setDelayedReply(true);
        QDBusConnection::sessionBus().send(message.createErrorReply(QDBusError::AccessDenied, QStringLiteral("no active input capture session")));
    }
    return out;
}
