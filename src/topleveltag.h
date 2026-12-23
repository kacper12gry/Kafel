#pragma once

#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>

#include "qwayland-server-xdg-toplevel-tag-v1.h"

// Serwer xdg_toplevel_tag_manager_v1: program nazywa rodzaj okna („region-editor”). Kafel tych nazw nie używa, ale
// protokół musi być: KWindowSystem (KDE Frameworks 6) nie sprawdza, czy kompozytor go ma, i program, który nadaje nazwę
// (Spectacle przy wyborze obszaru), kończy się wtedy awarią.
class ToplevelTagManager : public QWaylandCompositorExtensionTemplate<ToplevelTagManager>,
                           public QtWaylandServer::xdg_toplevel_tag_manager_v1
{
    Q_OBJECT
public:
    explicit ToplevelTagManager(QWaylandObject *container = nullptr) : QWaylandCompositorExtensionTemplate<ToplevelTagManager>(container) {}
    void initialize() override
    {
        QWaylandCompositorExtensionTemplate::initialize();
        if (auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer())) init(compositor->display(), 1);
        else qWarning("kafel: ToplevelTagManager bez kompozytora");
    }
    static const struct wl_interface *interface() { return QtWaylandServer::xdg_toplevel_tag_manager_v1::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::xdg_toplevel_tag_manager_v1::interfaceName(); }

protected:
    void xdg_toplevel_tag_manager_v1_destroy(Resource *resource) override { wl_resource_destroy(resource->handle); }
};
