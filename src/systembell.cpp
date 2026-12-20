#include "systembell.h"

#include <QElapsedTimer>
#include <QtWaylandCompositor/QWaylandCompositor>

SystemBell::SystemBell(QWaylandObject *container) : QWaylandCompositorExtensionTemplate<SystemBell>(container) {}

void SystemBell::initialize()
{
    QWaylandCompositorExtensionTemplate::initialize();
    auto *compositor = qobject_cast<QWaylandCompositor *>(extensionContainer());
    if (!compositor) { qWarning("kafel: SystemBell bez kompozytora"); return; }
    init(compositor->display(), 1);
}

void SystemBell::xdg_system_bell_v1_destroy(Resource *resource) { wl_resource_destroy(resource->handle); }

void SystemBell::xdg_system_bell_v1_ring(Resource *, wl_resource *surface)
{
    // terminal potrafi zadzwonić setki razy na sekundę (cat pliku binarnego) – najwyżej 5 razy na sekundę
    static QElapsedTimer last;
    if (last.isValid() && last.elapsed() < 200) return;
    last.start();
    emit rang(surface ? QWaylandSurface::fromResource(surface) : nullptr);
}
