// Program testowy zarządzania oknami (scripts/test-windows.sh). Argumenty po „--”:
//   title=NAZWA  w=600 h=400  frameless (własna dekoracja: startSystemMove/Resize)  fixed (stały rozmiar)
//   unsaved (zamknięcie okna pyta o zapis: dialog, Y – zapisz i zamknij, N – anuluj)
//   anim (ciągły ruch, każda klatka w dzienniku: „klatka NAZWA”)
//   max (start od razu zmaksymalizowany – jak przeglądarki i edytory)
//   latemove (frameless: prośba o przesuwanie dopiero po puszczeniu przycisku – spóźniony klient)
// Skróty okna głównego tylko bez otwartego dialogu (w Qt działają też w jego dialogach).
// Klawisze: M maksymalizacja, F pełny ekran (prośby programu), D dialog, S dialog modalny,
//           P menu (xdg_popup) w prawym dolnym rogu okna (pierwsza pozycja dopisuje „wybrane” do tytułu), Q zamknięcie
import QtQuick
import QtQuick.Controls

Window {
    id: main
    readonly property var args: {
        var a = {}
        Qt.application.arguments.forEach(s => { var i = s.indexOf("="); if (i > 0) a[s.slice(0, i)] = s.slice(i + 1); else a[s] = true })
        return a
    }
    title: args.title || "test"
    width: parseInt(args.w || "600")
    height: parseInt(args.h || "400")
    minimumWidth: args.fixed ? width : 200
    maximumWidth: args.fixed ? width : 16000
    minimumHeight: args.fixed ? height : 150
    maximumHeight: args.fixed ? height : 16000
    flags: args.frameless ? (Qt.Window | Qt.FramelessWindowHint) : Qt.Window
    visible: true
    Component.onCompleted: if (args.max) showMaximized()
    color: "#2d6cdf"
    onFrameSwapped: if (args.anim) console.info("klatka", title)
    Rectangle { visible: !!main.args.anim; width: 40; height: 40; NumberAnimation on rotation { running: !!main.args.anim; loops: Animation.Infinite; from: 0; to: 360; duration: 1000 } }
    onClosing: (e) => { if (args.unsaved) { e.accepted = false; if (dialogs === 0) question.createObject(main) } }

    Text { anchors.centerIn: parent; text: main.title; color: "white"; font.pixelSize: 24 }

    // własna dekoracja: pasek do przesuwania i róg do zmiany rozmiaru
    Rectangle {
        visible: !!main.args.frameless
        width: parent.width; height: 32; color: "#1b3f86"
        MouseArea { anchors.fill: parent
            onPressed: if (!main.args.latemove) main.startSystemMove()
            onReleased: if (main.args.latemove) main.startSystemMove() }
    }
    Rectangle {
        visible: !!main.args.frameless
        anchors.right: parent.right; anchors.bottom: parent.bottom
        width: 24; height: 24; color: "#ffcc00"
        MouseArea { anchors.fill: parent; onPressed: main.startSystemResize(Qt.RightEdge | Qt.BottomEdge) }
    }
    Rectangle {
        visible: !!main.args.frameless
        anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
        width: 12; height: 60; color: "#ffcc00"
        MouseArea { anchors.fill: parent; onPressed: main.startSystemResize(Qt.LeftEdge) }
    }

    Shortcut { sequence: "M"; enabled: main.dialogs === 0; onActivated: main.visibility = main.visibility === Window.Maximized ? Window.Windowed : Window.Maximized }
    // pełny ekran jak w odtwarzaczach: powrót do poprzedniego stanu (np. zmaksymalizowanego)
    property int beforeFullscreen: Window.Windowed
    property int dialogs: 0
    Shortcut { sequence: "F"; enabled: main.dialogs === 0; onActivated: {
        if (main.visibility === Window.FullScreen) main.visibility = main.beforeFullscreen
        else { main.beforeFullscreen = main.visibility; main.visibility = Window.FullScreen } } }
    Shortcut { sequence: "D"; enabled: main.dialogs === 0; onActivated: dialog.createObject(main, { modal: false }) }
    Shortcut { sequence: "S"; enabled: main.dialogs === 0; onActivated: dialog.createObject(main, { modal: true }) }
    Shortcut { sequence: "P"; enabled: main.dialogs === 0; onActivated: menu.popup(main.width - 10, main.height - 10) }
    Shortcut { sequence: "Q"; enabled: main.dialogs === 0; onActivated: Qt.quit() }

    Component {
        id: dialog
        Window {
            id: dlg
            property bool modal
            transientParent: main
            modality: modal ? Qt.WindowModal : Qt.NonModal
            title: main.title + (modal ? " modalny" : " dialog")
            width: 300; height: 160; visible: true
            Component.onCompleted: main.dialogs++
            onVisibleChanged: if (!visible) main.dialogs--
            color: "#eeeeee"
            Text { anchors.centerIn: parent; text: dlg.title }
            // klawisz musi dojść do dialogu (fokus klawiatury w kompozytorze), nie do okna głównego
            Item { anchors.fill: parent; focus: true; Keys.onPressed: (e) => { if (e.key === Qt.Key_Q) dlg.close() } }
        }
    }

    Component {
        id: question
        Window {
            id: ask
            transientParent: main
            modality: Qt.WindowModal
            title: main.title + " zapis"
            width: 300; height: 160; visible: true
            Component.onCompleted: main.dialogs++
            onVisibleChanged: if (!visible) main.dialogs--
            color: "#eeeeee"
            Text { anchors.centerIn: parent; text: "Zapisać zmiany? (Y / N)" }
            Item { anchors.fill: parent; focus: true
                Keys.onPressed: (e) => { if (e.key === Qt.Key_Y) { console.log("ZAPISANO " + main.title); Qt.exit(0) } else if (e.key === Qt.Key_N) ask.close() } }
        }
    }

    Menu {
        id: menu
        popupType: Popup.Window
        MenuItem { text: "Pierwsza pozycja menu"; onTriggered: main.title += " wybrane" }
        MenuItem { text: "Druga pozycja" }
        MenuItem { text: "Trzecia pozycja" }
        MenuItem { text: "Czwarta pozycja" }
        MenuItem { text: "Piąta pozycja" }
    }
}
