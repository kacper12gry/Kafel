import QtQuick
import QtWayland.Compositor
import QtWayland.Compositor.XdgShell
import Kafel.Core

// Kompozytor Wayland: protokoły + jedno wyjście, którego oknem jest powłoka. KafelCompositor = WaylandCompositor
// z zachowanym schowkiem (wklejanie po zamknięciu programu, historia Super+V – src/clipboard.*).
KafelCompositor {
    id: compositor
    socketName: Launcher.socketName
    readonly property var kafelCompositor: compositor      // dla delegatów, w których „compositor” to ich właściwość
    // Nie podpowiadamy klientom Qt własnej integracji (nie mają wtyczki „kafel-dmabuf”) –
    // używają standardowego wayland-egl z Mesy, który sam korzysta z linux-dmabuf.
    useHardwareIntegrationExtension: false

    defaultSeat.keymap.layout: SystemConfig.keyboardLayout
    defaultSeat.keymap.variant: SystemConfig.keyboardVariant
    defaultSeat.keymap.options: SystemConfig.keyboardOptions

    WaylandOutput {
        id: output
        sizeFollowsWindow: true
        // położenie w układzie wszystkich ekranów (programy widzą wl_output obok siebie)
        position: Qt.point(Displays.primaryGeometry.x, Displays.primaryGeometry.y)
        manufacturer: "Kafel"
        model: Displays.primaryName || "Kafel"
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

    // Dodatkowe ekrany: wyjście Wayland i okno z tapetą i oknami programów dla każdego monitora poza głównym.
    // Przed zniknięciem ekranu (odłączenie monitora) jego okna wracają na ekran główny.
    Instantiator {
        model: Displays
        delegate: WaylandOutput {
            id: extraOutput
            required property string name
            required property rect geometry
            // wewnątrz WaylandOutput „compositor”, a wewnątrz ExtraScreen „shell” to ich własne właściwości
            readonly property var mainShell: shell
            compositor: kafelCompositor
            sizeFollowsWindow: true
            position: Qt.point(geometry.x, geometry.y)
            scaleFactor: output.scaleFactor
            manufacturer: "Kafel"
            model: name
            window: ExtraScreen {
                shell: extraOutput.mainShell
                screenName: extraOutput.name
                output: extraOutput
            }
        }
        onObjectAdded: (index, object) => shell.addScreen(object.window)
        onObjectRemoved: (index, object) => shell.removeScreen(object.window)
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

    // okno na wierzch na prośbę programu (link otwarty w przeglądarce, akcja powiadomienia, drugie uruchomienie)
    XdgActivation {
        onActivationRequested: (surface) => shell.activationRequested(surface)
        onAttentionRequested: (surface) => shell.attentionRequested(surface)
    }

    // zaznaczony tekst wklejany środkowym przyciskiem myszy
    PrimarySelection {}

    // gry i programy 3D: przechwycenie myszy (kursor zablokowany albo zamknięty w oknie) i ruch względny;
    // Start, nakładki powłoki, Alt+Tab i blokada ekranu zawsze uwalniają kursor
    PointerConstraints {
        id: pointerConstraints
        allowed: !shell.locked && !shell.startOpen && !ShellKeys.escapeCloses && shell.switcherList.length === 0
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
