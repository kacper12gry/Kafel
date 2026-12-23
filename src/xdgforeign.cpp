#include "xdgforeign.h"

#include <QJSEngine>
#include <QUuid>
#include <QtWaylandCompositor/QWaylandCompositor>

#include "qwayland-server-xdg-foreign-unstable-v1.h"

// Obie wersje różnią się tylko nazwami żądań
namespace {
class Exported1 : public QtWaylandServer::zxdg_exported_v1
{
public:
    Exported1(XdgForeign *owner, wl_client *client, uint32_t id, QWaylandSurface *surface)
        : zxdg_exported_v1(client, id, 1), m_owner(owner), m_handle(owner->exportSurface(surface))
    {
        send_handle(m_handle);
    }
protected:
    void zxdg_exported_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void zxdg_exported_v1_destroy_resource(Resource *) override
    {
        if (m_owner) m_owner->revoke(m_handle);
        delete this;
    }
private:
    QPointer<XdgForeign> m_owner;
    QString m_handle;
};

class Exporter1 : public QtWaylandServer::zxdg_exporter_v1
{
public:
    Exporter1(XdgForeign *owner, wl_display *display) : zxdg_exporter_v1(display, 1), m_owner(owner) {}
protected:
    void zxdg_exporter_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void zxdg_exporter_v1_export_toplevel(Resource *resource, uint32_t id, wl_resource *surface) override
    {
        new Exported1(m_owner, resource->client(), id, QWaylandSurface::fromResource(surface));
    }
private:
    XdgForeign *m_owner;
};

class Imported1 : public QtWaylandServer::zxdg_imported_v1, public ForeignImport
{
public:
    Imported1(XdgForeign *owner, wl_client *client, uint32_t id, const QString &name) : zxdg_imported_v1(client, id, 1), m_owner(owner)
    {
        handle = name;
        owner->addImport(this);
    }
    void sendGone() override { send_destroyed(); }
protected:
    void zxdg_imported_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void zxdg_imported_v1_destroy_resource(Resource *) override
    {
        if (m_owner) m_owner->removeImport(this);
        delete this;
    }
    void zxdg_imported_v1_set_parent_of(Resource *, wl_resource *surface) override
    {
        if (m_owner) m_owner->setParent(this, QWaylandSurface::fromResource(surface));
    }
private:
    QPointer<XdgForeign> m_owner;
};

class Importer1 : public QtWaylandServer::zxdg_importer_v1
{
public:
    Importer1(XdgForeign *owner, wl_display *display) : zxdg_importer_v1(display, 1), m_owner(owner) {}
protected:
    void zxdg_importer_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void zxdg_importer_v1_import_toplevel(Resource *resource, uint32_t id, const QString &handle) override
    {
        new Imported1(m_owner, resource->client(), id, handle);
    }
private:
    XdgForeign *m_owner;
};

// ---------- wersja 2 ----------
class Exported2 : public QtWaylandServer::zxdg_exported_v2
{
public:
    Exported2(XdgForeign *owner, wl_client *client, uint32_t id, QWaylandSurface *surface)
        : zxdg_exported_v2(client, id, 1), m_owner(owner), m_handle(owner->exportSurface(surface))
    {
        send_handle(m_handle);
    }
protected:
    void zxdg_exported_v2_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void zxdg_exported_v2_destroy_resource(Resource *) override
    {
        if (m_owner) m_owner->revoke(m_handle);
        delete this;
    }
private:
    QPointer<XdgForeign> m_owner;
    QString m_handle;
};

class Exporter2 : public QtWaylandServer::zxdg_exporter_v2
{
public:
    Exporter2(XdgForeign *owner, wl_display *display) : zxdg_exporter_v2(display, 1), m_owner(owner) {}
protected:
    void zxdg_exporter_v2_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void zxdg_exporter_v2_export_toplevel(Resource *resource, uint32_t id, wl_resource *surface) override
    {
        new Exported2(m_owner, resource->client(), id, QWaylandSurface::fromResource(surface));
    }
private:
    XdgForeign *m_owner;
};

class Imported2 : public QtWaylandServer::zxdg_imported_v2, public ForeignImport
{
public:
    Imported2(XdgForeign *owner, wl_client *client, uint32_t id, const QString &name) : zxdg_imported_v2(client, id, 1), m_owner(owner)
    {
        handle = name;
        owner->addImport(this);
    }
    void sendGone() override { send_destroyed(); }
protected:
    void zxdg_imported_v2_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void zxdg_imported_v2_destroy_resource(Resource *) override
    {
        if (m_owner) m_owner->removeImport(this);
        delete this;
    }
    void zxdg_imported_v2_set_parent_of(Resource *, wl_resource *surface) override
    {
        if (m_owner) m_owner->setParent(this, QWaylandSurface::fromResource(surface));
    }
private:
    QPointer<XdgForeign> m_owner;
};

class Importer2 : public QtWaylandServer::zxdg_importer_v2
{
public:
    Importer2(XdgForeign *owner, wl_display *display) : zxdg_importer_v2(display, 1), m_owner(owner) {}
protected:
    void zxdg_importer_v2_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
    void zxdg_importer_v2_import_toplevel(Resource *resource, uint32_t id, const QString &handle) override
    {
        new Imported2(m_owner, resource->client(), id, handle);
    }
private:
    XdgForeign *m_owner;
};
}

struct XdgForeign::Globals {
    Globals(XdgForeign *owner, wl_display *display) : exporter1(owner, display), exporter2(owner, display), importer1(owner, display), importer2(owner, display) {}
    Exporter1 exporter1;
    Exporter2 exporter2;
    Importer1 importer1;
    Importer2 importer2;
};

XdgForeign::XdgForeign(QWaylandObject *container) : QWaylandCompositorExtensionTemplate<XdgForeign>(container) {}
XdgForeign::~XdgForeign() = default;

void XdgForeign::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: XdgForeign bez kompozytora"); return; }
    m_globals = std::make_unique<Globals>(this, compositor->display());
}

QWaylandSurface *XdgForeign::parentOf(QWaylandSurface *surface) const
{
    QWaylandSurface *parent = m_links.value(surface).parent;
    // obiekt bez rodzica QObject zwrócony z metody QML uważa za swój i usuwa przy sprzątaniu pamięci – z oknem programu
    if (parent) QJSEngine::setObjectOwnership(parent, QJSEngine::CppOwnership);
    return parent;
}

QString XdgForeign::exportSurface(QWaylandSurface *surface)
{
    const QString handle = QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!surface) return handle;                   // powierzchnia właśnie znika: uchwyt od razu nieważny
    m_exports.insert(handle, surface);
    connect(surface, &QWaylandSurface::surfaceDestroyed, this, [this, handle] { revoke(handle); });
    return handle;
}

void XdgForeign::revoke(const QString &handle)
{
    if (!m_exports.remove(handle)) return;
    for (ForeignImport *i : std::as_const(m_imports))
        if (i->handle == handle) {
            unlink(i);
            i->sendGone();
        }
}

void XdgForeign::addImport(ForeignImport *import)
{
    m_imports << import;
    if (!m_exports.value(import->handle)) import->sendGone();
}

void XdgForeign::removeImport(ForeignImport *import)
{
    m_imports.removeAll(import);
    unlink(import);
}

void XdgForeign::unlink(ForeignImport *import)
{
    if (m_links.removeIf([import](const std::pair<QWaylandSurface *const &, Link &> &l) { return l.second.by == import; })) touch();
}

void XdgForeign::setParent(ForeignImport *import, QWaylandSurface *child)
{
    QWaylandSurface *parent = m_exports.value(import->handle);
    if (!parent || !child) return;
    // dwa programy nie mogą być nawzajem swoimi rodzicami
    for (QWaylandSurface *s = parent; s; s = m_links.value(s).parent)
        if (s == child) { qInfo("kafel: xdg_foreign: okno nie może być własnym rodzicem – pominięte"); return; }
    if (!m_links.contains(child))
        connect(child, &QWaylandSurface::surfaceDestroyed, this, [this, child] { if (m_links.remove(child)) touch(); });
    m_links.insert(child, { parent, import });
    touch();
}
