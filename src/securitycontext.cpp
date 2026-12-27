#include "securitycontext.h"
#include "inputmethod.h"

#include <QHash>
#include <QtWaylandCompositor/QWaylandCompositor>

#include <cstring>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <wayland-server-core.h>

namespace {

QHash<wl_client *, SecurityContextManager::Sandbox> g_sandboxed;
wl_display *g_display = nullptr;

// globale niewidoczne dla programów z piaskownicy
bool privileged(const char *interface)
{
    for (const char *name : { "ext_data_control_manager_v1", "zwlr_data_control_manager_v1", "zwlr_screencopy_manager_v1",
                              "wp_security_context_manager_v1", "ext_foreign_toplevel_list_v1" })
        if (std::strcmp(interface, name) == 0) return true;
    return false;
}

bool globalFilter(const wl_client *client, const wl_global *global, void *)
{
    if (InputMethod::restricted(wl_global_get_interface(global)->name)) return InputMethod::allowed(client);
    if (!g_sandboxed.contains(const_cast<wl_client *>(client))) return true;
    return !privileged(wl_global_get_interface(global)->name);
}

struct ClientGone { wl_listener listener; };

// Gniazdo piaskownicy po commit: żyje niezależnie od obiektu kontekstu, do zamknięcia close_fd przez piaskownicę
struct Listener {
    SecurityContextManager *owner;
    int listenFd, closeFd;
    SecurityContextManager::Sandbox sandbox;
    wl_event_source *listenSource = nullptr, *closeSource = nullptr;

    void finish()
    {
        if (listenSource) wl_event_source_remove(listenSource);
        if (closeSource) wl_event_source_remove(closeSource);
        ::close(listenFd);
        ::close(closeFd);
        delete this;
    }
};

int onListen(int fd, uint32_t mask, void *data)
{
    auto *l = static_cast<Listener *>(data);
    if (mask & (WL_EVENT_HANGUP | WL_EVENT_ERROR)) { l->finish(); return 0; }
    for (;;) {
        const int client = ::accept4(fd, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK);
        if (client < 0) break;
        l->owner->addClient(client, l->sandbox);
    }
    return 0;
}

int onClose(int, uint32_t, void *data)
{
    static_cast<Listener *>(data)->finish();      // piaskownica zamknęła drugi koniec – koniec przyjmowania
    return 0;
}

} // namespace

// ================= kontekst =================

SecurityContext::SecurityContext(SecurityContextManager *owner, wl_client *client, uint32_t id, int version, int listenFd, int closeFd)
    : QtWaylandServer::wp_security_context_v1(client, id, version), m_owner(owner), m_listenFd(listenFd), m_closeFd(closeFd)
{
}

SecurityContext::~SecurityContext()
{
    if (!m_committed) {          // bez commit gniazda nie przyjmujemy – oddajemy deskryptory
        ::close(m_listenFd);
        ::close(m_closeFd);
    }
}

void SecurityContext::wp_security_context_v1_set_sandbox_engine(Resource *resource, const QString &name)
{
    if (m_committed) { wl_resource_post_error(resource->handle, error_already_used, "kontekst już zatwierdzony"); return; }
    if (!m_engine.isEmpty()) { wl_resource_post_error(resource->handle, error_already_set, "silnik już podany"); return; }
    m_engine = name;
}

void SecurityContext::wp_security_context_v1_set_app_id(Resource *resource, const QString &app_id)
{
    if (m_committed) { wl_resource_post_error(resource->handle, error_already_used, "kontekst już zatwierdzony"); return; }
    if (!m_appId.isEmpty()) { wl_resource_post_error(resource->handle, error_already_set, "program już podany"); return; }
    m_appId = app_id;
}

void SecurityContext::wp_security_context_v1_set_instance_id(Resource *resource, const QString &instance_id)
{
    if (m_committed) { wl_resource_post_error(resource->handle, error_already_used, "kontekst już zatwierdzony"); return; }
    if (!m_instanceId.isEmpty()) { wl_resource_post_error(resource->handle, error_already_set, "instancja już podana"); return; }
    m_instanceId = instance_id;
}

void SecurityContext::wp_security_context_v1_commit(Resource *resource)
{
    if (m_committed) { wl_resource_post_error(resource->handle, error_already_used, "kontekst już zatwierdzony"); return; }
    m_committed = true;
    // gniazdo od piaskownicy bywa blokujące – accept w pętli zablokowałby cały Kafel
    ::fcntl(m_listenFd, F_SETFL, ::fcntl(m_listenFd, F_GETFL) | O_NONBLOCK);
    auto *l = new Listener { m_owner, m_listenFd, m_closeFd, { m_engine, m_appId, m_instanceId } };
    wl_event_loop *loop = wl_display_get_event_loop(g_display);
    l->listenSource = wl_event_loop_add_fd(loop, m_listenFd, WL_EVENT_READABLE, onListen, l);
    l->closeSource = wl_event_loop_add_fd(loop, m_closeFd, 0, onClose, l);       // 0: tylko zamknięcie / błąd
    qInfo("kafel: piaskownica %s: %s – bez dostępu do schowka w tle i przechwytywania ekranu",
          qUtf8Printable(m_engine.isEmpty() ? QStringLiteral("?") : m_engine), qUtf8Printable(m_appId));
}

// ================= menedżer =================

SecurityContextManager::SecurityContextManager(QWaylandObject *container)
    : QWaylandCompositorExtensionTemplate<SecurityContextManager>(container)
{
}

void SecurityContextManager::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: SecurityContextManager bez kompozytora"); return; }
    g_display = compositor->display();
    init(g_display, 1);
    wl_display_set_global_filter(g_display, globalFilter, nullptr);
}

bool SecurityContextManager::sandboxed(wl_client *client, Sandbox *sandbox)
{
    const auto it = g_sandboxed.constFind(client);
    if (it == g_sandboxed.constEnd()) return false;
    if (sandbox) *sandbox = *it;
    return true;
}

void SecurityContextManager::addClient(int fd, const Sandbox &sandbox)
{
    wl_client *client = wl_client_create(g_display, fd);
    if (!client) { ::close(fd); return; }
    g_sandboxed.insert(client, sandbox);
    auto *gone = new ClientGone;
    gone->listener.notify = [](wl_listener *l, void *data) {
        g_sandboxed.remove(static_cast<wl_client *>(data));
        wl_list_remove(&l->link);
        delete reinterpret_cast<ClientGone *>(l);
    };
    wl_client_add_destroy_listener(client, &gone->listener);
}

void SecurityContextManager::wp_security_context_manager_v1_create_listener(Resource *resource, uint32_t id, int32_t listen_fd, int32_t close_fd)
{
    if (g_sandboxed.contains(resource->client())) {
        wl_resource_post_error(resource->handle, error_nested, "piaskownica w piaskownicy");
        ::close(listen_fd); ::close(close_fd);
        return;
    }
    int accepting = 0;
    socklen_t len = sizeof accepting;
    if (::getsockopt(listen_fd, SOL_SOCKET, SO_ACCEPTCONN, &accepting, &len) < 0 || !accepting) {
        wl_resource_post_error(resource->handle, error_invalid_listen_fd, "to nie jest gniazdo nasłuchujące");
        ::close(listen_fd); ::close(close_fd);
        return;
    }
    new SecurityContext(this, resource->client(), id, resource->version(), listen_fd, close_fd);
}
