#include "idleinhibit.h"
#include "portal/screencastportal.h"

#include <algorithm>

#include <QDateTime>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QTimer>
#include <QtWaylandCompositor/QWaylandCompositor>

// ================= Wayland: zwp_idle_inhibit_manager_v1 =================

IdleInhibitor::IdleInhibitor(IdleInhibit *owner, wl_client *client, uint32_t id, QWaylandSurface *surface)
    : QtWaylandServer::zwp_idle_inhibitor_v1(client, id, 1), m_owner(owner), m_surface(surface)
{
    // powierzchnia zniszczona przed wstrzymaniem – wstrzymanie przestaje działać (protokół: bez skutku)
    connect(surface, &QObject::destroyed, this, [this] { m_owner->remove(this); });
}

void IdleInhibitor::zwp_idle_inhibitor_v1_destroy(Resource *resource)
{
    wl_resource_destroy(resource->handle);
}

void IdleInhibitor::zwp_idle_inhibitor_v1_destroy_resource(Resource *)
{
    m_owner->remove(this);
    delete this;
}

IdleInhibit::IdleInhibit(QWaylandObject *container) : QWaylandCompositorExtensionTemplate<IdleInhibit>(container) {}

void IdleInhibit::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: IdleInhibit bez kompozytora"); return; }
    init(compositor->display(), 1);
}

void IdleInhibit::zwp_idle_inhibit_manager_v1_create_inhibitor(Resource *resource, uint32_t id, wl_resource *surface)
{
    auto *s = QWaylandSurface::fromResource(surface);
    if (!s) return;
    auto *inh = new IdleInhibitor(this, resource->client(), id, s);
    m_inhibitors.append(inh);
    emit surfacesChanged();
}

void IdleInhibit::remove(IdleInhibitor *inhibitor)
{
    if (m_inhibitors.removeAll(inhibitor)) emit surfacesChanged();
}

QVariantList IdleInhibit::surfaces() const
{
    QVariantList out;
    for (auto *i : m_inhibitors)
        if (i->surface()) out.append(QVariant::fromValue<QObject *>(i->surface()));
    return out;
}

// ================= D-Bus: org.freedesktop.ScreenSaver + portal Inhibit =================

ScreenSaverService::ScreenSaverService(QObject *portalHost, QObject *parent) : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return;

    m_watcher = new QDBusServiceWatcher(this);
    m_watcher->setConnection(bus);
    m_watcher->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, &ScreenSaverService::ownerGone);

    // ta sama usługa pod dwiema ścieżkami: KDE używa /ScreenSaver, specyfikacja /org/freedesktop/ScreenSaver
    for (const char *path : { "/ScreenSaver", "/org/freedesktop/ScreenSaver" }) {
        auto *host = new QObject(this);
        new ScreenSaverAdaptor(host, this);
        bus.registerObject(QString::fromLatin1(path), host, QDBusConnection::ExportAdaptors);
    }
    if (bus.registerService(QStringLiteral("org.freedesktop.ScreenSaver")))
        qInfo("kafel: usługa org.freedesktop.ScreenSaver (wstrzymywanie blokady ekranu)");
    else
        qWarning("kafel: nazwa org.freedesktop.ScreenSaver zajęta – programy nie wstrzymają blokady przez D-Bus");

    auto *pm = new QObject(this);
    new PowerManagementAdaptor(pm, this);
    bus.registerObject(QStringLiteral("/org/freedesktop/PowerManagement/Inhibit"), pm, QDBusConnection::ExportAdaptors);
    bus.registerService(QStringLiteral("org.freedesktop.PowerManagement"));
    bus.registerService(QStringLiteral("org.freedesktop.PowerManagement.Inhibit"));      // tej nazwy używa KIO przy kopiowaniu

    if (portalHost) new InhibitPortalAdaptor(portalHost, this);
}

QStringList ScreenSaverService::names(bool sleepOnly) const
{
    QStringList out;
    auto add = [&out, sleepOnly](const Entry &e) {
        if (e.sleepOnly != sleepOnly) return;
        const QString name = e.app.isEmpty() ? QStringLiteral("program") : e.app;
        if (!out.contains(name)) out.append(name);
    };
    for (const auto &e : m_cookies) add(e);
    for (const auto &e : m_portal) add(e);
    return out;
}

void ScreenSaverService::setLocked(bool l)
{
    if (l == m_locked) return;
    m_locked = l;
    m_lockedSince = l ? QDateTime::currentMSecsSinceEpoch() : 0;
    emit lockedChanged();
    tellMonitors();
}

// ---------- programy śledzące stan sesji (portal: CreateMonitor) ----------
QVariantMap ScreenSaverService::monitorState() const
{
    return { { QStringLiteral("screensaver-active"), m_locked }, { QStringLiteral("session-state"), uint(m_sessionState) } };
}

void ScreenSaverService::tellMonitors()
{
    const QStringList sessions = m_monitors.keys();
    for (const QString &session : sessions) emit monitorChanged(session);
}

void ScreenSaverService::setSessionState(int state)
{
    if (state == m_sessionState || state < Running || state > Ending) return;
    m_sessionState = state;
    for (Monitor &m : m_monitors) m.answered = state != QueryEnd;
    tellMonitors();
    emit sessionStateChanged();
}

bool ScreenSaverService::endAnswersPending() const
{
    return m_sessionState == QueryEnd && std::any_of(m_monitors.begin(), m_monitors.end(), [](const Monitor &m) { return !m.answered; });
}

bool ScreenSaverService::createMonitor(const QString &session, const QString &owner, const QString &appId)
{
    if (m_monitors.contains(session)) return false;
    auto *host = new QObject(this);
    new PortalSessionAdaptor(host, this, [this, session] { closeMonitor(session); });
    if (!QDBusConnection::sessionBus().registerObject(session, host, QDBusConnection::ExportAdaptors)) {
        delete host;
        return false;
    }
    m_monitors.insert(session, { owner, host, true });
    if (m_watcher && !owner.isEmpty()) m_watcher->addWatchedService(owner);
    qInfo("kafel: %s śledzi stan sesji przez portal", qUtf8Printable(appId.isEmpty() ? QStringLiteral("program") : appId));
    // stan początkowy: dopiero gdy portal odbierze odpowiedź i zna już tę sesję – wcześniejszy by przepadł
    QTimer::singleShot(200, this, [this, session] { if (m_monitors.contains(session)) emit monitorChanged(session); });
    return true;
}

void ScreenSaverService::closeMonitor(const QString &session)
{
    const auto it = m_monitors.find(session);
    if (it == m_monitors.end()) return;
    QObject *host = it->host;
    m_monitors.erase(it);
    QDBusConnection::sessionBus().unregisterObject(session);
    host->deleteLater();
    emit sessionStateChanged();         // na jego odpowiedź już nie czekamy
}

void ScreenSaverService::endAnswer(const QString &session, const QString &owner)
{
    const auto it = m_monitors.find(session);
    if (it == m_monitors.end() || it->owner != owner || it->answered) return;
    it->answered = true;
    emit sessionStateChanged();
}

uint ScreenSaverService::activeSeconds() const
{
    return m_locked ? uint((QDateTime::currentMSecsSinceEpoch() - m_lockedSince) / 1000) : 0;
}

uint ScreenSaverService::inhibit(const QString &owner, const QString &app, const QString &reason, bool sleepOnly)
{
    const uint cookie = m_next++;
    m_cookies.insert(cookie, { owner, app, reason, sleepOnly });
    if (m_watcher && !owner.isEmpty()) m_watcher->addWatchedService(owner);
    qInfo("kafel: %s wstrzymuje %s (%s)", qUtf8Printable(app), sleepOnly ? "uśpienie" : "blokadę ekranu", qUtf8Printable(reason));
    emit appsChanged();
    return cookie;
}

void ScreenSaverService::uninhibit(const QString &owner, uint cookie)
{
    auto it = m_cookies.find(cookie);
    if (it == m_cookies.end() || it->owner != owner) return;      // cudzego wstrzymania nie zdejmujemy
    m_cookies.erase(it);
    emit appsChanged();
}

void ScreenSaverService::ownerGone(const QString &owner)
{
    bool changed = false;
    for (auto it = m_cookies.begin(); it != m_cookies.end();) {
        if (it->owner == owner) { it = m_cookies.erase(it); changed = true; }
        else ++it;
    }
    const QStringList sessions = m_monitors.keys();
    for (const QString &session : sessions)
        if (m_monitors.value(session).owner == owner) closeMonitor(session);        // portal uruchomił się od nowa
    if (m_watcher) m_watcher->removeWatchedService(owner);
    if (changed) emit appsChanged();
}

void ScreenSaverService::portalInhibit(const QDBusObjectPath &handle, const QString &appId, uint flags, const QString &reason)
{
    constexpr uint kSuspend = 4, kIdle = 8;     // wylogowanie i przełączanie użytkownika nas tu nie dotyczą
    if (!(flags & (kSuspend | kIdle))) return;
    const QString path = handle.path();
    auto *host = new QObject(this);
    new InhibitRequestAdaptor(host, this, path);
    if (!QDBusConnection::sessionBus().registerObject(path, host, QDBusConnection::ExportAdaptors)) {
        delete host;
        return;
    }
    host->setObjectName(path);
    m_portal.insert(path, { QString(), appId, reason, !(flags & kIdle) });
    qInfo("kafel: %s wstrzymuje %s przez portal (%s)", qUtf8Printable(appId), flags & kIdle ? "blokadę ekranu" : "uśpienie", qUtf8Printable(reason));
    emit appsChanged();
}

void ScreenSaverService::portalClose(const QString &handle)
{
    if (!m_portal.remove(handle)) return;
    QDBusConnection::sessionBus().unregisterObject(handle);
    for (QObject *o : children())
        if (o->objectName() == handle) { o->deleteLater(); break; }
    emit appsChanged();
}

// --- adaptory ---

ScreenSaverAdaptor::ScreenSaverAdaptor(QObject *host, ScreenSaverService *service)
    : QDBusAbstractAdaptor(host), m_service(service)
{
    connect(service, &ScreenSaverService::lockedChanged, this, [this] { emit ActiveChanged(m_service->locked()); });
}

uint ScreenSaverAdaptor::Inhibit(const QString &applicationName, const QString &reasonForInhibit, const QDBusMessage &message)
{
    return m_service->inhibit(message.service(), applicationName, reasonForInhibit);
}

void ScreenSaverAdaptor::UnInhibit(uint cookie, const QDBusMessage &message)
{
    m_service->uninhibit(message.service(), cookie);
}

void ScreenSaverAdaptor::Lock() { emit m_service->lockRequested(); }
void ScreenSaverAdaptor::SimulateUserActivity() { emit m_service->activity(); }
bool ScreenSaverAdaptor::GetActive() { return m_service->locked(); }

bool ScreenSaverAdaptor::SetActive(bool active)
{
    // włączenie = zablokowanie; odblokować można tylko hasłem na ekranie blokady
    if (active) emit m_service->lockRequested();
    return active;
}

uint ScreenSaverAdaptor::GetActiveTime() { return m_service->activeSeconds(); }
uint ScreenSaverAdaptor::GetSessionIdleTime() { return m_service->idleMs ? uint(m_service->idleMs() / 1000) : 0; }

PowerManagementAdaptor::PowerManagementAdaptor(QObject *host, ScreenSaverService *service) : QDBusAbstractAdaptor(host), m_service(service)
{
    connect(service, &ScreenSaverService::appsChanged, this, [this] { emit HasInhibitChanged(HasInhibit()); });
}

uint PowerManagementAdaptor::Inhibit(const QString &application, const QString &reason, const QDBusMessage &message)
{
    return m_service->inhibit(message.service(), application, reason, true);
}

void PowerManagementAdaptor::UnInhibit(uint cookie, const QDBusMessage &message) { m_service->uninhibit(message.service(), cookie); }
bool PowerManagementAdaptor::HasInhibit() { return !m_service->sleepApps().isEmpty() || !m_service->apps().isEmpty(); }

InhibitPortalAdaptor::InhibitPortalAdaptor(QObject *host, ScreenSaverService *service)
    : QDBusAbstractAdaptor(host), m_service(service)
{
    connect(service, &ScreenSaverService::monitorChanged, this,
            [this](const QString &session) { emit StateChanged(QDBusObjectPath(session), m_service->monitorState()); });
}

uint InhibitPortalAdaptor::CreateMonitor(const QDBusObjectPath &, const QDBusObjectPath &session_handle, const QString &app_id,
                                         const QString &, const QDBusMessage &message)
{
    return m_service->createMonitor(session_handle.path(), message.service(), app_id) ? 0 : 2;     // 2 = błąd
}

void InhibitPortalAdaptor::QueryEndResponse(const QDBusObjectPath &session_handle, const QDBusMessage &message)
{
    m_service->endAnswer(session_handle.path(), message.service());
}

void InhibitPortalAdaptor::Inhibit(const QDBusObjectPath &handle, const QString &appId, const QString &,
                                   uint flags, const QVariantMap &options)
{
    m_service->portalInhibit(handle, appId, flags, options.value(QStringLiteral("reason")).toString());
}

InhibitRequestAdaptor::InhibitRequestAdaptor(QObject *host, ScreenSaverService *service, const QString &path)
    : QDBusAbstractAdaptor(host), m_service(service), m_path(path) {}

void InhibitRequestAdaptor::Close() { m_service->portalClose(m_path); }
