import QtQuick
import QtWayland.Compositor
import QtWayland.Compositor.XdgShell
import Kafel.Core

// Kompozytor Wayland: protokoły + jedno wyjście, którego oknem jest powłoka. KafelCompositor = WaylandCompositor
// z zachowanym schowkiem (wklejanie po zamknięciu programu, historia Super+V – src/clipboard.*).
KafelCompositor {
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
            screencast: screencast
        }
    }

    // schowek przejęty przez kompozytor trafia też do okna, które dostaje fokus później (src/clipboard.*)
    Connections {
        target: compositor.defaultSeat
        function onKeyboardFocusChanged() { Clipboard.reoffer() }
    }

    // gniazdo istnieje po utworzeniu kompozytora – dopiero wtedy uruchamiamy programy sesji
    Component.onCompleted: Launcher.startSession()

    // wlr-screencopy dla narzędzi spoza portalu (grim…), tylko po włączeniu w Ustawieniach; portal: ScreenCastPortal
    ScreenCast {
        id: screencast
        blocked: shell.locked
        allowAny: SystemConfig.screencastAllowAny
    }

    // programy wstrzymujące automatyczną blokadę (wideo) – widoczność ocenia powłoka
    IdleInhibit {
        id: idleInhibit
    }

    XdgShell {
        id: xdg
        onToplevelCreated: (toplevel, xdgSurface) => shell.addWindow(toplevel, xdgSurface)
        onPopupCreated: (popup, xdgSurface) => shell.addPopup(popup, xdgSurface)
    }

    // pola tekstowe programów (klawiatura ekranowa: pokazanie przy polu, wpisywanie dowolnych znaków)
    TextInputManagerV3 {}
    TextInputManager {}

    // wp_viewporter: skalowanie/przycinanie buforów – wymagane przez xwayland-satellite (programy X11)
    Viewporter {}

    // Prosimy klientów o dekoracje rysowane po stronie serwera (pasek tytułu w stylu powłoki).
    XdgDecorationManagerV1 {
        preferredMode: XdgToplevel.ServerSideDecoration
    }
}
