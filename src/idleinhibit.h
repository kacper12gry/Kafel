#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusContext>
#include <QDBusObjectPath>
#include <functional>
#include <QHash>
#include <QPointer>
#include <QVariantList>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>
#include <QtWaylandCompositor/QWaylandSurface>

#include "qwayland-server-idle-inhibit-unstable-v1.h"

class QDBusServiceWatcher;
class IdleInhibit;

// Jeden zwp_idle_inhibitor_v1: dopóki istnieje, a jego powierzchnia jest widoczna, ekran się nie blokuje.
class IdleInhibitor : public QObject, public QtWaylandServer::zwp_idle_inhibitor_v1
{
    Q_OBJECT
public:
    IdleInhibitor(IdleInhibit *owner, wl_client *client, uint32_t id, QWaylandSurface *surface);
    QWaylandSurface *surface() const { return m_surface; }

protected:
    void zwp_idle_inhibitor_v1_destroy(Resource *resource) override;
    void zwp_idle_inhibitor_v1_destroy_resource(Resource *resource) override;

private:
    IdleInhibit *m_owner;
    QPointer<QWaylandSurface> m_surface;
};

// Serwer zwp_idle_inhibit_manager_v1 (Firefox, Chromium, mpv przy odtwarzaniu wideo).
// O widoczności powierzchni decyduje powłoka (QML) – tu tylko lista powierzchni z aktywnym wstrzymaniem.
class IdleInhibit : public QWaylandCompositorExtensionTemplate<IdleInhibit>,
                    public QtWaylandServer::zwp_idle_inhibit_manager_v1
{
    Q_OBJECT
    Q_PROPERTY(QVariantList surfaces READ surfaces NOTIFY surfacesChanged)
public:
    explicit IdleInhibit(QWaylandObject *container = nullptr);
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::zwp_idle_inhibit_manager_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::zwp_idle_inhibit_manager_v1::interfaceName(); }

    QVariantList surfaces() const;
    void remove(IdleInhibitor *inhibitor);

signals:
    void surfacesChanged();

protected:
    void zwp_idle_inhibit_manager_v1_create_inhibitor(Resource *resource, uint32_t id, wl_resource *surface) override;

private:
    QList<IdleInhibitor *> m_inhibitors;
};

// Wstrzymania z D-Bus: org.freedesktop.ScreenSaver (VLC, Kodi, starsze programy) i portal
// org.freedesktop.impl.portal.Inhibit (programy we Flatpaku). Wstrzymanie znika razem z programem.
class ScreenSaverService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList apps READ apps NOTIFY appsChanged)        // programy wstrzymujące blokadę
    // …a te wstrzymują tylko uśpienie (pobieranie pliku, nagrywanie płyty): ekran się blokuje, komputer nie zasypia
    Q_PROPERTY(QStringList sleepApps READ sleepApps NOTIFY appsChanged)
    Q_PROPERTY(bool locked READ locked WRITE setLocked NOTIFY lockedChanged)
    // stan sesji dla programów, które go śledzą (portal CreateMonitor); ustawia qml/SessionEnd.qml
    Q_PROPERTY(int sessionState READ sessionState WRITE setSessionState NOTIFY sessionStateChanged)
    // koniec sesji zapowiedziany, a któryś z nich jeszcze nie odpowiedział (QueryEndResponse)
    Q_PROPERTY(bool endAnswersPending READ endAnswersPending NOTIFY sessionStateChanged)
public:
    enum SessionState { Running = 1, QueryEnd = 2, Ending = 3 };       // wartości z opisu portalu
    Q_ENUM(SessionState)
    // portalHost: obiekt /org/freedesktop/portal/desktop portalu Kafla (nullptr = bez portalu Inhibit)
    explicit ScreenSaverService(QObject *portalHost, QObject *parent = nullptr);

    QStringList apps() const { return names(false); }
    QStringList sleepApps() const { return names(true); }
    bool locked() const { return m_locked; }
    void setLocked(bool l);

    // wywołania adaptorów
    uint inhibit(const QString &owner, const QString &app, const QString &reason, bool sleepOnly = false);
    void uninhibit(const QString &owner, uint cookie);
    void portalInhibit(const QDBusObjectPath &handle, const QString &appId, uint flags, const QString &reason);
    void portalClose(const QString &handle);
    int sessionState() const { return m_sessionState; }
    void setSessionState(int state);
    bool endAnswersPending() const;
    bool createMonitor(const QString &session, const QString &owner, const QString &appId);
    void closeMonitor(const QString &session);
    void endAnswer(const QString &session, const QString &owner);
    QVariantMap monitorState() const;
    uint activeSeconds() const;
    std::function<qint64()> idleMs;     // czas bezczynności użytkownika (ShellKeys)

signals:
    void appsChanged();
    void lockedChanged();
    void sessionStateChanged();
    void monitorChanged(const QString &session);        // wyślij temu programowi bieżący stan
    void lockRequested();       // ScreenSaver.Lock
    void activity();            // ScreenSaver.SimulateUserActivity – jak ruch myszą

private:
    void ownerGone(const QString &owner);

    struct Entry { QString owner; QString app; QString reason; bool sleepOnly = false; };
    QStringList names(bool sleepOnly) const;
    QHash<uint, Entry> m_cookies;              // ScreenSaver.Inhibit
    QHash<QString, Entry> m_portal;            // ścieżka żądania portalu → wstrzymanie
    struct Monitor { QString owner; QObject *host = nullptr; bool answered = true; };
    QHash<QString, Monitor> m_monitors;        // ścieżka sesji portalu → program śledzący stan
    void tellMonitors();
    int m_sessionState = Running;
    uint m_next = 1;
    bool m_locked = false;
    qint64 m_lockedSince = 0;
    QDBusServiceWatcher *m_watcher = nullptr;
};

// org.freedesktop.ScreenSaver na /ScreenSaver i /org/freedesktop/ScreenSaver
class ScreenSaverAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.ScreenSaver")
public:
    ScreenSaverAdaptor(QObject *host, ScreenSaverService *service);

public slots:
    uint Inhibit(const QString &applicationName, const QString &reasonForInhibit, const QDBusMessage &message);
    void UnInhibit(uint cookie, const QDBusMessage &message);
    void Lock();
    void SimulateUserActivity();
    bool GetActive();
    bool SetActive(bool active);
    uint GetActiveTime();
    uint GetSessionIdleTime();

signals:
    void ActiveChanged(bool active);

private:
    ScreenSaverService *m_service;
};

// org.freedesktop.PowerManagement.Inhibit na /org/freedesktop/PowerManagement/Inhibit: wstrzymanie samego uśpienia
class PowerManagementAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.PowerManagement.Inhibit")
public:
    PowerManagementAdaptor(QObject *host, ScreenSaverService *service);

public slots:
    uint Inhibit(const QString &application, const QString &reason, const QDBusMessage &message);
    void UnInhibit(uint cookie, const QDBusMessage &message);
    bool HasInhibit();

signals:
    void HasInhibitChanged(bool has_inhibit);

private:
    ScreenSaverService *m_service;
};

// org.freedesktop.impl.portal.Inhibit na /org/freedesktop/portal/desktop (obok ScreenCast)
class InhibitPortalAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Inhibit")
public:
    InhibitPortalAdaptor(QObject *host, ScreenSaverService *service);

public slots:
    void Inhibit(const QDBusObjectPath &handle, const QString &appId, const QString &window, uint flags,
                 const QVariantMap &options);
    uint CreateMonitor(const QDBusObjectPath &handle, const QDBusObjectPath &session_handle, const QString &app_id,
                       const QString &window, const QDBusMessage &message);
    void QueryEndResponse(const QDBusObjectPath &session_handle, const QDBusMessage &message);

signals:
    void StateChanged(const QDBusObjectPath &session_handle, const QVariantMap &state);

private:
    ScreenSaverService *m_service;
};

// org.freedesktop.impl.portal.Request na ścieżce żądania – Close kończy wstrzymanie
class InhibitRequestAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Request")
public:
    InhibitRequestAdaptor(QObject *host, ScreenSaverService *service, const QString &path);

public slots:
    void Close();

private:
    ScreenSaverService *m_service;
    QString m_path;
};
