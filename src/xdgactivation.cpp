#include "xdgactivation.h"

#include <QRandomGenerator>
#include <QtWaylandCompositor/QWaylandClient>
#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandSeat>

namespace {
XdgActivation *g_instance = nullptr;
constexpr qint64 kTokenLifeMs = 60000;      // wolno startujący program (LibreOffice) zdąży
}

// ================= token =================

XdgActivationToken::XdgActivationToken(XdgActivation *owner, wl_client *client, uint32_t id, int version)
    : QtWaylandServer::xdg_activation_token_v1(client, id, version), m_owner(owner), m_client(client)
{
}

void XdgActivationToken::xdg_activation_token_v1_set_serial(Resource *, uint32_t, wl_resource *)
{
    m_serial = true;
}

void XdgActivationToken::xdg_activation_token_v1_set_app_id(Resource *, const QString &app_id) { m_appId = app_id; }

void XdgActivationToken::xdg_activation_token_v1_set_surface(Resource *, wl_resource *surface)
{
    m_surface = QWaylandSurface::fromResource(surface);
}

void XdgActivationToken::xdg_activation_token_v1_commit(Resource *resource)
{
    if (m_committed) {
        wl_resource_post_error(resource->handle, error_already_used, "token już zatwierdzony");
        return;
    }
    m_committed = true;
    send_done(m_owner ? m_owner->issueClientToken(m_client, m_surface, m_appId, m_serial) : QStringLiteral("0"));
}

void XdgActivationToken::xdg_activation_token_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void XdgActivationToken::xdg_activation_token_v1_destroy_resource(Resource *) { delete this; }

// ================= menedżer =================

XdgActivation::XdgActivation(QWaylandObject *container) : QWaylandCompositorExtensionTemplate<XdgActivation>(container)
{
    m_clock.start();
}

XdgActivation::~XdgActivation()
{
    if (g_instance == this) g_instance = nullptr;
}

XdgActivation *XdgActivation::instance() { return g_instance; }

void XdgActivation::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: XdgActivation bez kompozytora"); return; }
    init(compositor->display(), 1);
    g_instance = this;
}

QString XdgActivation::newToken()
{
    expire();
    QString t;
    do {
        t = QStringLiteral("kafel-%1-%2").arg(m_clock.elapsed()).arg(QRandomGenerator::system()->generate64(), 16, 16, QLatin1Char('0'));
    } while (m_tokens.contains(t));
    return t;
}

void XdgActivation::expire()
{
    const qint64 now = m_clock.elapsed();
    for (auto it = m_tokens.begin(); it != m_tokens.end();) {
        if (now - it->issued > kTokenLifeMs) it = m_tokens.erase(it);
        else ++it;
    }
}

QString XdgActivation::issueToken(const QString &appId)
{
    const QString t = newToken();
    m_tokens.insert(t, { m_clock.elapsed(), true, appId });
    return t;
}

QString XdgActivation::issueClientToken(wl_client *client, QWaylandSurface *surface, const QString &appId, bool serial)
{
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    QWaylandSurface *focus = compositor && compositor->defaultSeat() ? compositor->defaultSeat()->keyboardFocus() : nullptr;
    // program, który właśnie ma fokus (użytkownik w nim kliknął link), może oddać go innemu
    const bool trusted = focus && focus->client() && focus->client()->client() == client
                         && (!surface || surface->client() == focus->client());
    const QString t = newToken();
    m_tokens.insert(t, { m_clock.elapsed(), trusted, appId });
    if (!trusted)
        qInfo("kafel: token aktywacji bez fokusu (%s, numer zdarzenia: %s) – okno tylko poprosi o uwagę",
              qUtf8Printable(appId), serial ? "tak" : "nie");
    return t;
}

void XdgActivation::xdg_activation_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void XdgActivation::xdg_activation_v1_get_activation_token(Resource *resource, uint32_t id)
{
    new XdgActivationToken(this, resource->client(), id, resource->version());
}

void XdgActivation::xdg_activation_v1_activate(Resource *, const QString &token, wl_resource *surface)
{
    auto *s = QWaylandSurface::fromResource(surface);
    if (!s) return;
    expire();
    const auto it = m_tokens.constFind(token);
    const bool ok = it != m_tokens.constEnd() && it->trusted;
    if (it != m_tokens.constEnd()) m_tokens.erase(it);       // jednorazowy
    if (ok) emit activationRequested(s);
    else emit attentionRequested(s);
}
