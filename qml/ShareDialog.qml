import QtQuick
import Kafel.Core
import Kafel.Ui

// Portal udostępniania ekranu: wybór, co zobaczy odbiorca – cały monitor albo jedno okno.
Dialog {
    id: shareDialog
    property var shell
    property bool open: false
    property string app: ""
    property bool allowScreen: true
    property bool allowWindows: true
    property bool control: false              // program chce też sterować myszą i klawiaturą
    property bool capture: false              // program chce dostawać mysz i klawiaturę (wspólne dla kilku komputerów)
    property bool canRemember: false
    property bool remembering: false
    readonly property alias rememberSwitch: remember
    readonly property bool controlOnly: control && !allowScreen && !allowWindows
    property var selected: undefined          // okno powłoki = cały monitor, WindowChrome = okno, undefined = nic
    readonly property bool wholeScreen: shell.hosts.indexOf(selected) >= 0
    readonly property var candidates: shell.windows.filter(w => w.client && !w.minimized)
    z: 276001
    visible: open && !shell.locked
    width: Math.min(620, parent.width - 40)
    x: (parent.width - width) / 2
    y: Math.max(20, (parent.height - height) / 2 - 40)
    function finish(ok) {
        open = false
        if (ok && controlOnly) ScreenCastPortal.allowControl(canRemember && remembering)
        else if (ok) ScreenCastPortal.choose(selected)
        else ScreenCastPortal.cancel()
    }
    title: capture ? qsTr("Wspólna mysz i klawiatura") : control ? qsTr("Zdalne sterowanie") : qsTr("Udostępnianie ekranu")
    text: capture ? (app ? qsTr("„%1” chce przenosić mysz i klawiaturę na inny komputer, gdy wskaźnik wyjdzie za krawędź ekranu.").arg(Apps.nameForAppId(app)) : qsTr("Program chce przenosić mysz i klawiaturę na inny komputer, gdy wskaźnik wyjdzie za krawędź ekranu."))
              : controlOnly ? (app ? qsTr("„%1” chce sterować myszą i klawiaturą tego komputera.").arg(Apps.nameForAppId(app)) : qsTr("Program chce sterować myszą i klawiaturą tego komputera."))
              : control ? (app ? qsTr("„%1” chce pokazywać ekran komuś innemu i oddać mu mysz i klawiaturę.").arg(Apps.nameForAppId(app)) : qsTr("Program chce pokazywać ekran komuś innemu i oddać mu mysz i klawiaturę."))
              : app ? qsTr("„%1” chce nagrywać lub transmitować obraz. Wybierz, co zobaczy odbiorca.").arg(Apps.nameForAppId(app))
              : qsTr("Program chce nagrywać lub transmitować obraz. Wybierz, co zobaczy odbiorca.")
    buttons: [{ id: "share", label: control ? qsTr("Zezwól") : qsTr("Udostępnij"), kind: "accent", enabled: controlOnly || selected !== undefined }, { id: "cancel", label: control ? qsTr("Odmów") : qsTr("Anuluj") }]
    onClicked: (id) => finish(id === "share")
    onRejected: finish(false)

    component Choice: Rectangle {
        id: choice
        property var target                // okno powłoki (monitor) albo WindowChrome
        property string label
        property string iconName
        property string vector             // ikona Kafel.Ui zamiast ikony programu
        readonly property bool chosen: shareDialog.selected === target
        width: parent ? parent.width : 300; height: 44
        color: chosen ? Style.accent : cm.pressed ? Style.controlPressed : cm.containsMouse ? Style.controlHover : Style.control
        Image { visible: choice.vector === ""; x: Style.s3; anchors.verticalCenter: parent.verticalCenter; width: 24; height: 24
                sourceSize: Qt.size(24, 24); source: choice.vector === "" ? KTheme.icon(choice.iconName) : "" }
        Icon { visible: choice.vector !== ""; x: Style.s3; anchors.verticalCenter: parent.verticalCenter; name: choice.vector; size: 24
               color: choice.chosen ? Style.accentText : Style.text }
        Label { x: Style.s3 + 24 + Style.s3; width: parent.width - x - Style.s3; anchors.verticalCenter: parent.verticalCenter
                text: choice.label; wrapMode: Text.NoWrap; elide: Text.ElideRight; color: choice.chosen ? Style.accentText : Style.text }
        MouseArea { id: cm; anchors.fill: parent; hoverEnabled: true
                    onClicked: shareDialog.selected = choice.target
                    onDoubleClicked: { shareDialog.selected = choice.target; shareDialog.finish(true) } }
    }
    Column {
        visible: shareDialog.allowScreen
        width: parent.width; spacing: Style.s1
        Repeater {
            model: shareDialog.open ? shell.hosts : []
            delegate: Choice {
                required property var modelData
                target: modelData; vector: "display"
                label: shell.hosts.length < 2 ? qsTr("Cały ekran")
                       : (modelData.isPrimary ? qsTr("Ekran główny") : qsTr("Ekran")) + " " + modelData.screenName + "  ·  "
                         + Math.round(modelData.width * modelData.pixelRatio) + " × " + Math.round(modelData.height * modelData.pixelRatio)
            }
        }
    }
    Label { visible: shareDialog.allowWindows && shareDialog.candidates.length > 0; text: qsTr("Jedno okno"); secondary: true; topPadding: Style.s1 }
    Item {
        visible: shareDialog.allowWindows
        width: parent.width; height: list.height
        Flickable {
            id: list
            width: parent.width; height: Math.min(contentHeight, Math.max(144, shareDialog.parent.height * 0.4))
            contentHeight: windowColumn.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: windowColumn
                width: list.width - (bar.visible ? bar.width : 0); spacing: Style.s1
                Repeater {
                    model: shareDialog.open ? shareDialog.candidates : []
                    delegate: Choice { required property var modelData
                                       target: modelData; label: modelData.title
                                       iconName: modelData.icon || "application-x-executable" }
                }
            }
        }
        ScrollBar { id: bar; flickable: list }
    }
    InfoBar {
        visible: shareDialog.control
        kind: "warning"
        text: shareDialog.capture ? qsTr("Wszystko, co wtedy wpiszesz, także hasła, dostanie ten program i drugi komputer. Super+Esc zawsze przywraca mysz i klawiaturę.")
              : qsTr("Zezwól tylko wtedy, gdy to Ty zaczynasz połączenie. Sterujący może zrobić na tym komputerze to samo co Ty, poza ekranem blokady.")
    }
    Row {
        visible: shareDialog.canRemember
        spacing: Style.s2
        Switch { id: remember; checked: shareDialog.remembering; onToggled: (on) => shareDialog.remembering = on }
        Label { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Następnym razem nie pytaj") }
    }
    InfoBar {
        visible: shareDialog.selected !== undefined
        kind: shareDialog.wholeScreen ? "warning" : "info"
        text: shareDialog.wholeScreen
              ? (shell.hosts.length < 2 ? qsTr("Odbiorca zobaczy wszystko, co jest na ekranie – także powiadomienia i inne okna.")
                                         : qsTr("Odbiorca zobaczy wszystko, co jest na ekranie %1, ale nie na pozostałych.").arg(shareDialog.selected.screenName))
              : qsTr("Odbiorca zobaczy tylko wybrane okno, nawet gdy zasłonią je inne.")
    }

    Connections {
        target: Displays
        function onCountChanged() {              // koniec każdej zmiany układu, także zamiany głównego
            ScreenCastPortal.refreshScreens(shell.hosts)
            Qt.callLater(shell.recheckPointer)
            if (shareDialog.open && shareDialog.selected && shareDialog.selected.windowLayer && shell.hosts.indexOf(shareDialog.selected) < 0)
                shareDialog.selected = undefined
        }
    }
    Connections {
        target: InputCapture
        property bool told: false             // raz na sesję: jak wrócić
        function onChanged() {
            shell.scheduleCursor()
            if (!InputCapture.active || told) return
            told = true
            shell.toast(qsTr("Mysz i klawiatura są na drugim komputerze"), qsTr("Wrócą, gdy przesuniesz wskaźnik z powrotem albo naciśniesz Super+Esc."))
        }
    }
    Binding { target: ScreenCastPortal; property: "blocked"; value: shell.locked }
    Connections {
        target: ScreenCastPortal
        function onChooseRequested(app, screen, windows, control, canRemember, capture) {
            const auto = ScreenCastPortal.takeAutoChoice()     // tylko testy
            const autoHost = auto === "screen" ? shell : auto === "screen:extra" ? shell.hosts.find(h => !h.isPrimary) : auto.startsWith("screen:") ? shell.hostNamed(auto.slice(7)) : null
            if (autoHost && screen) { ScreenCastPortal.choose(autoHost); return }
            if (auto && windows) {
                const w = shell.windows.find(c => c.appId === auto)
                if (w) { ScreenCastPortal.choose(w); return }
            }
            if (auto === "control" && control && !screen) { ScreenCastPortal.allowControl(canRemember); return }
            shareDialog.control = control; shareDialog.capture = capture; shareDialog.canRemember = canRemember; shareDialog.remembering = false
            shareDialog.app = app; shareDialog.allowScreen = screen; shareDialog.allowWindows = windows
            shareDialog.selected = screen ? shell : undefined
            shareDialog.open = true
        }
        function onChooseCancelled() { shareDialog.open = false }
        function onCapturingChanged() { shell.pushPointer() }
        function onScreenLost(name) { shell.toast(qsTr("Udostępnianie zakończone"), qsTr("Monitor %1 został odłączony.").arg(name)) }
    }

}
