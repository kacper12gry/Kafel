import QtQuick
import QtQuick.Window
import QtQuick.Controls.Basic
import KafelSettings
import KafelSettings.Core

Window {
    id: win
    width: 1000; height: 660
    minimumWidth: 720; minimumHeight: 480
    visible: true
    title: "Ustawienia"
    color: Theme.bg

    readonly property var pages: [
        { id: "keyboard",   label: "Klawiatura",       glyph: "⌨", comp: "KeyboardPage.qml" },
        { id: "appearance", label: "Wygląd",           glyph: "◐", comp: "AppearancePage.qml" },
        { id: "language",   label: "Język i region",   glyph: "A", comp: "LanguagePage.qml" },
        { id: "themes",     label: "Motywy aplikacji", glyph: "◧", comp: "ThemesPage.qml" },
        { id: "display",    label: "Wyświetlacz",      glyph: "▭", comp: "DisplayPage.qml" },
        { id: "gestures",   label: "Gesty",            glyph: "☞", comp: "GesturesPage.qml" },
        { id: "screenshare", label: "Udostępnianie ekranu", glyph: "●", comp: "ScreenSharePage.qml" },
        { id: "sound",      label: "Dźwięk",           glyph: "♪", comp: "SoundPage.qml" },
        { id: "power",      label: "Blokada i zasilanie", glyph: "⏻", comp: "PowerPage.qml" },
        { id: "bluetooth",  label: "Bluetooth",        glyph: "B", comp: "BluetoothPage.qml" },
        { id: "network",    label: "Sieć",             glyph: "⇄", comp: "NetworkPage.qml" },
        { id: "defaults",   label: "Domyślne aplikacje", glyph: "★", comp: "DefaultAppsPage.qml" },
        { id: "autostart",  label: "Autostart",        glyph: "▶", comp: "AutostartPage.qml" },
        { id: "about",      label: "O systemie",       glyph: "i", comp: "AboutPage.qml" }
    ]
    property string current: "keyboard"
    Component.onCompleted: {
        for (var i = 0; i < pages.length; ++i)
            if (pages[i].id === Backend.initialPage) current = pages[i].id
    }

    Rectangle {
        id: side
        width: 230; height: parent.height
        color: Theme.panel
        Text {
            x: 24; y: 22
            text: "Ustawienia"; color: Theme.text; font.family: Theme.font; font.pixelSize: 22; font.weight: Font.Light
        }
        // wygląd stosowany w tle (gsettings, schemat KDE) – informacja, że jeszcze trwa
        Text {
            x: 24; y: parent.height - 36
            visible: SystemConfig.applying
            text: "Stosowanie wyglądu…"
            color: Theme.subtext; font.family: Theme.font; font.pixelSize: 12
        }
        // lista stron przewijana: w małym oknie wszystkie zakładki zostają osiągalne (kółko, suwak, klawisze)
        ListView {
            id: nav
            y: 78; width: parent.width
            height: parent.height - y - (SystemConfig.applying ? 44 : 8)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: win.pages
            currentIndex: win.pages.findIndex(p => p.id === win.current)
            highlightFollowsCurrentItem: false
            // wybrana zakładka zawsze w widoku – też po zmianie rozmiaru okna
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
            onHeightChanged: Qt.callLater(() => positionViewAtIndex(currentIndex, ListView.Contain))
            ScrollBar.vertical: SScrollBar {}
            keyNavigationEnabled: true
            focus: true
            Keys.onUpPressed: if (currentIndex > 0) win.current = win.pages[currentIndex - 1].id
            Keys.onDownPressed: if (currentIndex < count - 1) win.current = win.pages[currentIndex + 1].id
            delegate: NavItem {
                required property var modelData
                width: nav.width
                text: modelData.label; glyph: modelData.glyph
                current: win.current === modelData.id
                onClicked: { win.current = modelData.id; nav.forceActiveFocus() }
            }
        }
    }

    Loader {
        x: side.width; width: parent.width - side.width; height: parent.height
        source: {
            for (var i = 0; i < win.pages.length; ++i)
                if (win.pages[i].id === win.current) return win.pages[i].comp
            return ""
        }
    }
}
