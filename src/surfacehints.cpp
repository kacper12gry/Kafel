#include "surfacehints.h"

#ifdef KAFEL_HAVE_KMS
#include "kms/kms.h"
#endif

#include <QPointer>
#include <QtWaylandCompositor/QWaylandCompositor>

#include "qwayland-server-content-type-v1.h"

namespace {
bool g_tearingAllowed = true;
constexpr char kAsync[] = "kafelAsync";        // właściwość powierzchni – czyta ją też wątek rysowania

class TearingControl : public QtWaylandServer::wp_tearing_control_v1
{
public:
    TearingControl(SurfaceHints *owner, wl_client *client, uint32_t id, QWaylandSurface *surface)
        : wp_tearing_control_v1(client, id, 1), m_owner(owner), m_surface(surface) {}
protected:
    void wp_tearing_control_v1_set_presentation_hint(Resource *, uint32_t hint) override
    {
        if (m_owner) m_owner->setTearing(m_surface, hint == presentation_hint_async);
    }
    void wp_tearing_control_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void wp_tearing_control_v1_destroy_resource(Resource *) override
    {
        if (m_owner) m_owner->unclaim(m_surface, true);
        delete this;
    }
private:
    QPointer<SurfaceHints> m_owner;
    QPointer<QWaylandSurface> m_surface;
};

class ContentType : public QtWaylandServer::wp_content_type_v1
{
public:
    ContentType(SurfaceHints *owner, wl_client *client, uint32_t id, QWaylandSurface *surface)
        : wp_content_type_v1(client, id, 1), m_owner(owner), m_surface(surface) {}
protected:
    void wp_content_type_v1_set_content_type(Resource *, uint32_t type) override
    {
        if (m_owner) m_owner->setContent(m_surface, type <= type_game ? int(type) : int(SurfaceHints::None));
    }
    void wp_content_type_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void wp_content_type_v1_destroy_resource(Resource *) override
    {
        if (m_owner) m_owner->unclaim(m_surface, false);
        delete this;
    }
private:
    QPointer<SurfaceHints> m_owner;
    QPointer<QWaylandSurface> m_surface;
};

class TearingManager : public QtWaylandServer::wp_tearing_control_manager_v1
{
public:
    TearingManager(SurfaceHints *owner, wl_display *display) : wp_tearing_control_manager_v1(display, 1), m_owner(owner) {}
protected:
    void wp_tearing_control_manager_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void wp_tearing_control_manager_v1_get_tearing_control(Resource *resource, uint32_t id, wl_resource *surface) override
    {
        QWaylandSurface *s = QWaylandSurface::fromResource(surface);
        if (!m_owner->claim(s, true)) wl_resource_post_error(resource->handle, error_tearing_control_exists, "powierzchnia ma już wp_tearing_control_v1");
        else new TearingControl(m_owner, resource->client(), id, s);
    }
private:
    SurfaceHints *m_owner;
};

class ContentManager : public QtWaylandServer::wp_content_type_manager_v1
{
public:
    ContentManager(SurfaceHints *owner, wl_display *display) : wp_content_type_manager_v1(display, 1), m_owner(owner) {}
protected:
    void wp_content_type_manager_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void wp_content_type_manager_v1_get_surface_content_type(Resource *resource, uint32_t id, wl_resource *surface) override
    {
        QWaylandSurface *s = QWaylandSurface::fromResource(surface);
        if (!m_owner->claim(s, false)) wl_resource_post_error(resource->handle, error_already_constructed, "powierzchnia ma już wp_content_type_v1");
        else new ContentType(m_owner, resource->client(), id, s);
    }
private:
    SurfaceHints *m_owner;
};
}

struct SurfaceHints::Globals {
    Globals(SurfaceHints *owner, wl_display *display) : tearing(owner, display), content(owner, display) {}
    TearingManager tearing;
    ContentManager content;
};

SurfaceHints::SurfaceHints(QWaylandObject *container) : QWaylandCompositorExtensionTemplate<SurfaceHints>(container) {}
SurfaceHints::~SurfaceHints() = default;

void SurfaceHints::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: SurfaceHints bez kompozytora"); return; }
    m_globals = std::make_unique<Globals>(this, compositor->display());
}

bool SurfaceHints::claim(QWaylandSurface *surface, bool tearing)
{
    if (!surface) return true;                     // właśnie znika: obiekt bez skutku
    if (!m_states.contains(surface)) {
        connect(surface, &QWaylandSurface::redraw, this, [this, surface] { commit(surface); });
        connect(surface, &QWaylandSurface::surfaceDestroyed, this, [this, surface] { if (m_states.remove(surface)) { ++m_revision; emit changed(); } });
    }
    State &s = m_states[surface];
    bool &has = tearing ? s.hasTearing : s.hasContent;
    if (has) return false;
    return has = true;
}

void SurfaceHints::unclaim(QWaylandSurface *surface, bool tearing)
{
    const auto it = m_states.find(surface);
    if (!surface || it == m_states.end()) return;
    if (tearing) it->hasTearing = it->wantAsync = false;
    else { it->hasContent = false; it->wantContent = None; }
}

void SurfaceHints::commit(QWaylandSurface *surface)
{
    const auto it = m_states.find(surface);
    if (it == m_states.end() || (it->async == it->wantAsync && it->content == it->wantContent)) return;
    it->async = it->wantAsync;
    it->content = it->wantContent;
    surface->setProperty(kAsync, it->async);
    ++m_revision;
    emit changed();
}

void SurfaceHints::setTearingAllowed(bool on) { g_tearingAllowed = on; }
bool SurfaceHints::tearing(const QWaylandSurface *surface) { return g_tearingAllowed && surface && surface->property(kAsync).toBool(); }

void SurfaceHints::showContent(const QString &screen, int content)
{
#ifdef KAFEL_HAVE_KMS
    if (Kms::requested() && !Kms::software()) Kms::setContentType(screen, content);
#else
    Q_UNUSED(screen);
    Q_UNUSED(content);
#endif
}
