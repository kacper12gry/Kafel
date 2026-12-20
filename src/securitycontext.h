#pragma once

#include <QString>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>

#include "qwayland-server-security-context-v1.h"

class SecurityContextManager;

// Jedna prośba piaskownicy (Flatpak): gniazdo nasłuchujące + opis (silnik, program, instancja), po commit Kafel
// przyjmuje na nim połączenia programów z piaskownicy
class SecurityContext : public QtWaylandServer::wp_security_context_v1
{
public:
    SecurityContext(SecurityContextManager *owner, wl_client *client, uint32_t id, int version, int listenFd, int closeFd);
    ~SecurityContext() override;

protected:
    void wp_security_context_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void wp_security_context_v1_destroy_resource(Resource *) override { delete this; }
    void wp_security_context_v1_set_sandbox_engine(Resource *resource, const QString &name) override;
    void wp_security_context_v1_set_app_id(Resource *resource, const QString &app_id) override;
    void wp_security_context_v1_set_instance_id(Resource *resource, const QString &instance_id) override;
    void wp_security_context_v1_commit(Resource *resource) override;

private:
    SecurityContextManager *m_owner;
    int m_listenFd, m_closeFd;
    QString m_engine, m_appId, m_instanceId;
    bool m_committed = false;
};

// Serwer wp_security_context_manager_v1 i filtr globali: programy z piaskownicy (Flatpak 1.15+ łączy je przez
// własne gniazdo) nie widzą protokołów uprzywilejowanych – odczytu schowka w tle (ext-data-control), przechwytywania
// ekranu poza portalem (wlr-screencopy), listy okien, samego menedżera kontekstów. Zrzuty i udostępnianie ekranu
// mają dla nich portale z wyborem na ekranie.
class SecurityContextManager : public QWaylandCompositorExtensionTemplate<SecurityContextManager>,
                               public QtWaylandServer::wp_security_context_manager_v1
{
    Q_OBJECT
public:
    explicit SecurityContextManager(QWaylandObject *container = nullptr);
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::wp_security_context_manager_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::wp_security_context_manager_v1::interfaceName(); }

    struct Sandbox { QString engine, appId, instanceId; };
    // program z piaskownicy? (sandbox: opis); dla zwykłych false
    static bool sandboxed(wl_client *client, Sandbox *sandbox = nullptr);
    // przyjęcie połączenia z gniazda piaskownicy
    void addClient(int fd, const Sandbox &sandbox);

protected:
    void wp_security_context_manager_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void wp_security_context_manager_v1_create_listener(Resource *resource, uint32_t id, int32_t listen_fd, int32_t close_fd) override;
};
