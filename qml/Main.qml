import QtQuick
import QtWayland.Compositor
import QtWayland.Compositor.XdgShell
import Kafel.Core

// Kompozytor Wayland: protokoły + jedno wyjście, którego oknem jest powłoka.
WaylandCompositor {
    id: compositor
    socketName: Launcher.socketName
    // Nie podpowiadamy klientom Qt własnej integracji (nie mają wtyczki „kafel-dmabuf”) –
    // używają standardowego wayland-egl z Mesy, który sam korzysta z linux-dmabuf.
    useHardwareIntegrationExtension: false

    defaultSeat.keymap.layout: SystemConfig.keyboardLayout
    defaultSeat.keymap.variant: SystemConfig.keyboardVariant
    defaultSeat.keymap.options: SystemConfig.keyboardOptions

    WaylandOutput {
        id: output
        sizeFollowsWindow: true
        // klienci rysują w skali całkowitej (kompozytor zmniejsza do skali ułamkowej)
        scaleFactor: Math.max(1, Math.ceil(SystemConfig.displayScale))
        // obszar dla zmaksymalizowanych okien (bez paska zadań)
        availableGeometry: Qt.rect(0, 0, shell.workArea.width, shell.workArea.height)
        window: ShellWindow {
            id: shell
            compositor: compositor
            output: output
            xdgShell: xdg
        }
    }

    // gniazdo istnieje po utworzeniu kompozytora – dopiero wtedy uruchamiamy programy sesji
    Component.onCompleted: Launcher.startSession()

    XdgShell {
        id: xdg
        onToplevelCreated: (toplevel, xdgSurface) => shell.addWindow(toplevel, xdgSurface)
    }

    // Prosimy klientów o dekoracje rysowane po stronie serwera (pasek tytułu w stylu powłoki).
    XdgDecorationManagerV1 {
        preferredMode: XdgToplevel.ServerSideDecoration
    }
}
