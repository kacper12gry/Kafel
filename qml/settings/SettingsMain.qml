import QtQuick
import QtQuick.Window
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Window {
    id: win
    // mały ekran albo duża skala (1280×800 przy 200% to 640×400): okno razem z belką i paskiem zadań się mieści
    width: Math.min(1060, Screen.width - 20); height: Math.min(700, Screen.height - 90)
    minimumWidth: 600; minimumHeight: 300
    visible: true
    title: qsTr("Ustawienia")
    color: Style.bg

    // styl Kafel.Ui: tryb i akcent z ustawień systemu (zmiana od razu)
    Binding { target: Style; property: "dark"; value: SystemConfig.scheme === "dark" }
    Binding { target: Style; property: "highContrast"; value: SystemConfig.accessibility.contrast }
    Binding { target: Style; property: "reduceMotion"; value: SystemConfig.accessibility.reduceMotion }
    Binding { target: Style; property: "accent"; value: SystemConfig.accent }
    Binding { target: Style; property: "font"; value: SystemConfig.look.font || "Noto Sans" }

    // keys – słowa do wyszukiwania w nawigacji (oprócz nazwy strony)
    readonly property var pages: [
        { id: "keyboard",   label: qsTr("Klawiatura"),        icon: "keyboard",    comp: "KeyboardPage.qml",    keys: qsTr("układ pisanie polskie znaki") },
        { id: "shortcuts",  label: qsTr("Skróty klawiszowe"), icon: "keyboard",    comp: "ShortcutsPage.qml",   keys: qsTr("klawisze super win kombinacja program polecenie zrzut") },
        { id: "mouse",      label: qsTr("Mysz i gładzik"),    icon: "mouse",       comp: "MousePage.qml",       keys: qsTr("touchpad wskaźnik kursor szybkość przewijanie stuknięcie leworęczny") },
        { id: "appearance", label: qsTr("Wygląd"),            icon: "appearance",  comp: "AppearancePage.qml",  keys: qsTr("ciemny jasny akcent kolor pulpity wirtualne") },
        { id: "language",   label: qsTr("Język i region"),    icon: "language",    comp: "LanguagePage.qml",    keys: "locale" },
        { id: "accessibility", label: qsTr("Dostępność"),    icon: "accessibility", comp: "AccessibilityPage.qml", keys: qsTr("lupa powiększenie kontrast animacje klawisze trwałe mysz z klawiatury wzrok") },
        { id: "datetime",   label: qsTr("Data i czas"),       icon: "clock",       comp: "DateTimePage.qml",    keys: qsTr("zegar godzina strefa czasowa synchronizacja ntp format sekundy kalendarz tydzień") },
        { id: "themes",     label: qsTr("Motywy aplikacji"),  icon: "themes",      comp: "ThemesPage.qml",      keys: qsTr("gtk qt kde ikony styl kursor wskaźnik strzałka") },
        { id: "fonts",      label: qsTr("Czcionki"),          icon: "fonts",       comp: "FontsPage.qml",       keys: qsTr("font krój pisma rozmiar tekst litery") },
        { id: "display",    label: qsTr("Wyświetlacz"),       icon: "display",     comp: "DisplayPage.qml",     keys: qsTr("rozdzielczość skala monitor ekrany światło nocne") },
        { id: "gestures",   label: qsTr("Gesty i tablet"),    icon: "gestures",    comp: "GesturesPage.qml",    keys: qsTr("dotyk gładzik tryb tabletu") },
        { id: "screenshare", label: qsTr("Udostępnianie ekranu"), icon: "screenshare", comp: "ScreenSharePage.qml", keys: qsTr("nagrywanie obs transmisja") },
        { id: "sound",      label: qsTr("Dźwięk"),            icon: "sound",       comp: "SoundPage.qml",       keys: qsTr("głośność głośniki mikrofon słuchawki programy profil karta hdmi") },
        { id: "notifications", label: qsTr("Powiadomienia"),  icon: "bell",        comp: "NotificationsPage.qml", keys: qsTr("dymki dźwięk nie przeszkadzaj cisza programy") },
        { id: "power",      label: qsTr("Blokada i zasilanie"), icon: "power",     comp: "PowerPage.qml",       keys: qsTr("bateria wygaszanie uśpienie hasło") },
        { id: "users",      label: qsTr("Użytkownicy"),       icon: "user",        comp: "UsersPage.qml",       keys: qsTr("konto konta hasło obraz awatar odcisk palca administrator dodaj przełącz") },
        { id: "bluetooth",  label: "Bluetooth",         icon: "bluetooth",   comp: "BluetoothPage.qml",   keys: qsTr("słuchawki urządzenia parowanie") },
        { id: "network",    label: qsTr("Sieć"),              icon: "network",     comp: "NetworkPage.qml",     keys: qsTr("wifi wi-fi internet hasło vpn wireguard openvpn adres ip dns kabel eduroam") },
        { id: "printers",   label: qsTr("Drukarki"),          icon: "printer",     comp: "PrintersPage.qml",    keys: qsTr("drukowanie wydruk kolejka cups tusz toner") },
        { id: "privacy",    label: qsTr("Prywatność"),        icon: "privacy",     comp: "PrivacyPage.qml",     keys: qsTr("uprawnienia kamera mikrofon lokalizacja położenie gps flatpak dostęp zgody") },
        { id: "defaults",   label: qsTr("Domyślne aplikacje"), icon: "defaults",   comp: "DefaultAppsPage.qml", keys: qsTr("przeglądarka poczta terminal konsola otwieranie pendrive dysk nośnik montowanie") },
        { id: "autostart",  label: qsTr("Autostart"),         icon: "autostart",   comp: "AutostartPage.qml",   keys: qsTr("uruchamianie programy startowe") },
        { id: "storage",    label: qsTr("Miejsce na dysku"),  icon: "storage",     comp: "StoragePage.qml",     keys: qsTr("dysk wolne zajętość kosz pliki pamięć porządki") },
        { id: "updates",    label: qsTr("Aktualizacje"),      icon: "updates",     comp: "UpdatesPage.qml",     keys: qsTr("update pakiety flatpak system nowa wersja") },
        { id: "about",      label: qsTr("O systemie"),        icon: "about",       comp: "AboutPage.qml",       keys: qsTr("wersja komputer procesor pamięć dystrybucja linux karta graficzna") },
        // katalog komponentów Kafel.Ui (dla twórców; tylko z --page ui)
        { id: "ui",         label: qsTr("Komponenty"),        icon: "themes",      comp: "UiGalleryPage.qml",   keys: "", hidden: true }
    ]
    property int modals: 0              // otwarte okna dialogowe (Modal.qml) – reszta nie przyjmuje klawiatury
    property string current: "keyboard"
    property string query: ""
    readonly property var visiblePages: {
        var q = query.trim().toLowerCase()
        return pages.filter(p => (!p.hidden || p.id === current)
                                 && (q === "" || (p.label + " " + p.keys).toLowerCase().indexOf(q) >= 0))
    }
    Component.onCompleted: {
        width = width; height = height              // rozmiar tylko na start (potem ustala go Kafel)
        for (var i = 0; i < pages.length; ++i)
            if (pages[i].id === Backend.initialPage) current = pages[i].id
    }

    Rectangle {
        id: side
        enabled: win.modals === 0
        width: Style.navWidth; height: parent.height
        color: Style.nav
        Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Style.line }

        Label { x: Style.s5; y: Style.s5; text: qsTr("Ustawienia"); level: "title"; font.pixelSize: 24; font.weight: Font.Light }
        TextField {
            id: search
            x: Style.s4; y: 70; width: parent.width - 2 * Style.s4
            placeholder: qsTr("Szukaj ustawienia")
            onTextChanged: win.query = text
            onAccepted: if (win.visiblePages.length) win.current = win.visiblePages[0].id
        }
        // lista stron przewijana: w małym oknie wszystkie zakładki zostają osiągalne (kółko, suwak, klawisze)
        ListView {
            id: nav
            y: search.y + search.height + Style.s3; width: parent.width - 1
            height: parent.height - y - (SystemConfig.applying ? 44 : Style.s2)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: win.visiblePages
            currentIndex: win.visiblePages.findIndex(p => p.id === win.current)
            highlightFollowsCurrentItem: false
            // wybrana zakładka zawsze w widoku – też po zmianie rozmiaru okna
            onCurrentIndexChanged: if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)
            onHeightChanged: Qt.callLater(() => { if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain) })
            keyNavigationEnabled: true
            focus: true
            Keys.onUpPressed: if (currentIndex > 0) win.current = win.visiblePages[currentIndex - 1].id
            Keys.onDownPressed: if (currentIndex < count - 1) win.current = win.visiblePages[currentIndex + 1].id
            delegate: NavItem {
                required property var modelData
                width: nav.width
                text: modelData.label; icon: modelData.icon
                current: win.current === modelData.id
                onClicked: { win.current = modelData.id; nav.forceActiveFocus() }
            }
            ScrollBar { flickable: nav; parent: side }
        }
        Label {
            x: Style.s5; y: nav.y + Style.s2
            visible: win.visiblePages.length === 0
            text: qsTr("Nic nie znaleziono"); secondary: true
        }
        // wygląd stosowany w tle (gsettings, schemat KDE) – informacja, że jeszcze trwa
        Label {
            x: Style.s5; y: parent.height - 34
            visible: SystemConfig.applying
            text: qsTr("Stosowanie wyglądu…"); level: "caption"; secondary: true
        }
    }

    Loader {
        enabled: win.modals === 0
        x: side.width; width: parent.width - side.width; height: parent.height
        source: {
            for (var i = 0; i < win.pages.length; ++i)
                if (win.pages[i].id === win.current) return win.pages[i].comp
            return ""
        }
    }
}
