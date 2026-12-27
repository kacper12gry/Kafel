import QtQuick
import QtWayland.Compositor
import QtWayland.Compositor.XdgShell
import Kafel.Core

// Kompozytor Wayland: protokoły + jedno wyjście, którego oknem jest powłoka. KafelCompositor = WaylandCompositor
// z zachowanym schowkiem (wklejanie po zamknięciu programu, historia Super+V – src/clipboard.*).
KafelCompositor {
    id: compositor
    socketName: Launcher.socketName
    readonly property var mainShell: shell
    readonly property var kafelCompositor: compositor      // dla delegatów, w których „compositor” to ich właściwość
    // Nie podpowiadamy klientom Qt własnej integracji (nie mają wtyczki „kafel-dmabuf”) –
    // używają standardowego wayland-egl z Mesy, który sam korzysta z linux-dmabuf.
    useHardwareIntegrationExtension: false

    defaultSeat.keymap.layout: SystemConfig.keyboardLayout
    defaultSeat.keymap.variant: SystemConfig.keyboardVariant
    defaultSeat.keymap.options: SystemConfig.keyboardOptions
    // powtarzanie klawiszy w programach (we własnych polach Kafla powtarza KmsInput)
    readonly property Connections repeatWatch: Connections {
        target: SystemConfig
        function onKeyRepeatChanged() { compositor.setKeyRepeat(SystemConfig.repeatRate, SystemConfig.repeatDelay) }
    }

    // Logiczna geometria ekranów (zxdg_output_v1: grim, slurp, wybór ekranu w Electronie, xwayland-satellite) –
    // KafelXdgOutput (src/xdgoutputs.h) z jawnym menedżerem; bez niego programy Qt dostają błąd protokołu
    XdgOutputManagerV1 { id: xdgOutputManager }

    // nowa częstotliwość: QtWayland sam zmienia w wl_output tylko rozmiar
    Connections {
        target: Displays
        function onRefreshRateChanged() { Qt.callLater(Displays.syncRate, output) }
    }
    WaylandOutput {
        id: output
        // logiczna geometria (zxdg_output_v1): w jednostkach programów = jednostkach powłoki (skala ułamkowa)
        KafelXdgOutput {
            output: output
            manager: xdgOutputManager
            name: Displays.primaryName || "Kafel-1"
            description: qsTr("Kafel – ekran główny")
            logicalPosition: output.position
            logicalSize: Qt.size(shell.width, shell.height)
        }
        sizeFollowsWindow: true
        // położenie w układzie wszystkich ekranów (programy widzą wl_output obok siebie)
        position: Qt.point(Displays.primaryGeometry.x, Displays.primaryGeometry.y)
        manufacturer: "Kafel"
        model: Displays.primaryName || "Kafel"
        // klienci rysują w skali całkowitej (kompozytor zmniejsza do skali ułamkowej)
        scaleFactor: Math.max(1, Math.ceil(shell.pixelRatio - 0.001))
        // obszar dla zmaksymalizowanych okien (bez paska zadań)
        availableGeometry: Qt.rect(0, 0, shell.workArea.width, shell.workArea.height)
        window: ShellWindow {
            id: shell
            compositor: compositor
            output: output
            xdgShell: xdg
            screencast: screencast
            cursorShape: cursorShape
            foreign: xdgForeign
            hints: surfaceHints
            tablet: tabletManager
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
            readonly property Connections rateWatch: Connections {
                target: Displays
                function onRefreshRateChanged() { Qt.callLater(Displays.syncRate, extraOutput) }
            }
            position: Qt.point(geometry.x, geometry.y)
            scaleFactor: Math.max(1, Math.ceil((Displays.scales[name] || 1) - 0.001))      // każdy ekran ma swoją skalę
            manufacturer: "Kafel"
            model: name
            KafelXdgOutput {
                output: extraOutput
                manager: xdgOutputManager
                name: extraOutput.name
                description: qsTr("Kafel – ") + extraOutput.name
                logicalPosition: extraOutput.position
                logicalSize: extraOutput.window ? Qt.size(extraOutput.window.width, extraOutput.window.height) : Qt.size(geometry.width, geometry.height)
            }
            window: ExtraScreen {
                shell: extraOutput.mainShell
                screenName: extraOutput.name
                output: extraOutput
            }
        }
        onObjectAdded: (index, object) => shell.addScreen(object.window)
        onObjectRemoved: (index, object) => shell.removeScreen(object.window)
    }

    // ekrany powtarzające obraz głównego
    Instantiator {
        model: Displays.mirrors
        delegate: MirrorScreen {
            required property string name
            shell: compositor.mainShell
            screenName: name
        }
    }

    // schowek przejęty przez kompozytor trafia też do okna, które dostaje fokus później (src/clipboard.*)
    Connections {
        target: compositor.defaultSeat
        function onKeyboardFocusChanged() { Clipboard.reoffer() }
    }

    // gniazdo istnieje po utworzeniu kompozytora – dopiero wtedy uruchamiamy programy sesji
    Component.onCompleted: {
        setKeyRepeat(SystemConfig.repeatRate, SystemConfig.repeatDelay)
        Launcher.startSession()
        DesktopFiles.setWanted(SystemConfig.desktopIcons)
        ScreenReader.setWanted(SystemConfig.accessibility.screenReader)
        Qt.callLater(() => shell.restorer.begin())      // po starcie powłoki (ta otwiera ekran Start)
    }

    Connections {
        target: SystemConfig
        function onDesktopChanged() { DesktopFiles.setWanted(SystemConfig.desktopIcons) }
        function onAccessibilityChanged() { ScreenReader.setWanted(SystemConfig.accessibility.screenReader) }
    }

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

    // maszyny wirtualne, zdalny pulpit: okno z fokusem dostaje skróty Kafla (Super, Alt+Tab…); Super+Esc je przywraca
    ShortcutsInhibit {
        id: shortcutsInhibit
        allowed: !shell.locked && !shell.startOpen && !ShellKeys.escapeCloses
        onAnnounce: (surface) => {
            var w = shell.windowForSurface(surface)
            if (w && w.appId === "kafel-settings") return        // nagrywanie skrótu w Ustawieniach
            shell.toast(qsTr("Skróty klawiszowe przejęte"), w ? qsTr("„%1” dostaje wszystkie skróty, także Super i Alt+Tab. Super+Esc przywraca skróty Kafla.").arg(w.title)
                          : qsTr("Program dostaje wszystkie skróty, także Super i Alt+Tab. Super+Esc przywraca skróty Kafla."))
        }
    }
    Binding { target: ShellKeys; property: "shortcutsInhibited"; value: shortcutsInhibit.active }
    Binding { target: ShellKeys; property: "recording"; value: shortcutsInhibit.active && shell.activeWindow !== null && shell.activeWindow.appId === "kafel-settings" }
    Connections {
        target: ShellKeys
        function onShortcut(name) { if (name === "RestoreShortcuts") shortcutsInhibit.suspend() }
    }

    // bezczynność dla programów (status „zaraz wracam”, swayidle); film i ScreenSaver.Inhibit ją odkładają
    IdleNotify {
        id: idleNotify
        inhibited: shell.idleInhibitors.length > 0 || ScreenSaver.apps.length > 0
    }
    Connections {
        target: ShellKeys
        function onActivity() { idleNotify.activity() }
    }
    Connections {
        target: ScreenSaver
        function onActivity() { idleNotify.activity() }
    }

    // gry: obraz bez czekania na odświeżenie; rodzaj treści (film, gra) dla telewizora
    SurfaceHints { id: surfaceHints }

    // okna portali (wybór pliku, zgody, druk) przypięte do programu, który o nie prosił
    XdgForeign { id: xdgForeign }

    // dzwonek terminala / GTK 4: widoczny (bez dźwięku)
    SystemBell { onRang: (surface) => shell.bell(surface) }
    ToplevelTagManager {}

    // ikona okna podana przez program (AppImage, gry, Electron bez pliku .desktop)
    ToplevelIconManager {
        id: toplevelIcons
        onIconChanged: (toplevel, icon) => {
            var w = shell.chromeFor(toplevel)
            if (w) w.customIcon = icon
            else shell.pendingIcons.push({ toplevel: toplevel, icon: icon })   // okno jeszcze nie powstało
        }
    }

    // narzędzia schowka bez okna: wl-copy/wl-paste, cliphist, KDE Connect
    DataControl {}

    // programy z Flatpaka (własne gniazdo piaskownicy) nie widzą schowka w tle ani przechwytywania ekranu
    SecurityContextManager {}

    // skala 125 %, 150 %: programy rysują dokładnie w pikselach ekranu (z wp_viewporter)
    FractionalScale {}

    // kształt kursora po nazwie (tekst, rączka…) – z motywu kursorów Kafla
    CursorShape { id: cursorShape }

    // czas wyświetlenia klatek (wp_presentation): wideo i gry dopasowują tempo do ekranu
    Presentation {}
    // równe tempo klatek: wp_fifo_v1 (po jednej na odświeżenie) i wp_commit_timing_v1 (o podanym czasie)
    FrameQueue {}

    // rysik z naciskiem i nachyleniem dla programów (Xournal++, Rnote, GIMP, Inkscape…); poza nimi – jak mysz
    TabletManager {
        id: tabletManager
        onFocusedChanged: cursorShape.refresh()
    }

    // zaznaczony tekst wklejany środkowym przyciskiem myszy
    PrimarySelection {}

    // gry i programy 3D: przechwycenie myszy (kursor zablokowany albo zamknięty w oknie) i ruch względny;
    // Start, nakładki powłoki, Alt+Tab i blokada ekranu zawsze uwalniają kursor
    PointerConstraints {
        id: pointerConstraints
        allowed: !shell.locked && !shell.startOpen && !ShellKeys.escapeCloses && shell.switcherList.length === 0
    }

    // gesty gładzika dla programów: przybliżanie i obracanie (Blender, przeglądarka, zdjęcia)
    PointerGestures {
        allowed: pointerConstraints.allowed
        shellSwipes: SystemConfig.gesturesTouchpad
    }

    XdgShell {
        id: xdg
        onToplevelCreated: (toplevel, xdgSurface) => { if (!shell.desktopLayer.take(toplevel, xdgSurface)) shell.addWindow(toplevel, xdgSurface) }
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
