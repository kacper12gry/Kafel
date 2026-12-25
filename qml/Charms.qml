import QtQuick
import Kafel.Core
import Kafel.Ui

// Pasek „charms” przy prawej krawędzi: Wyszukaj, Udostępnij, Start, Urządzenia, Ustawienia.
// Najechanie na prawy górny/dolny róg pokazuje ikony, ruch wzdłuż krawędzi rozwija czarny pasek.
Item {
    id: charms
    property var shell
    property bool hint: false
    property bool opened: false
    property string pane: ""

    function open() { hint = true; opened = true; hideTimer.stop() }
    function close() { hint = false; opened = false }
    function openPane(p) { close(); pane = p }

    Timer { id: hideTimer; interval: 350; onTriggered: charms.close() }

    // gorące narożniki
    property real cornerY: 0
    component Corner: MouseArea {
        width: 6; height: 6
        hoverEnabled: true
        onEntered: { charms.cornerY = y; charms.hint = true; hideTimer.stop() }
    }
    Corner { anchors.right: parent.right; anchors.top: parent.top }
    Corner { anchors.right: parent.right; anchors.bottom: parent.bottom }

    property string hovered: ""
    function activate(name) {
        switch (name) {
        case "search": close(); shell.openSearch(); break
        case "start": close(); shell.toggleStart(); break
        case "share": openPane("share"); break
        case "devices": openPane("devices"); break
        case "settings": openPane("settings"); break
        }
    }

    // tło paska
    Rectangle {
        anchors.right: parent.right
        width: 86
        height: parent.height
        color: KTheme.surface
        opacity: charms.opened ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Style.ms(150) } }
    }

    Column {
        id: buttons
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: 86
        spacing: 18
        opacity: charms.hint || charms.opened ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Style.ms(150) } }

        transform: Translate { x: charms.hint || charms.opened ? 0 : 40; Behavior on x { NumberAnimation { duration: Style.ms(180) } } }

        Repeater {
            model: [
                { icon: "search",   label: qsTr("Wyszukaj") },
                { icon: "share",    label: qsTr("Udostępnij") },
                { icon: "start",    label: qsTr("Start") },
                { icon: "devices",  label: qsTr("Urządzenia") },
                { icon: "settings", label: qsTr("Ustawienia") }
            ]
            delegate: Item {
                id: charm
                required property var modelData
                width: 86
                height: modelData.icon === "start" ? 86 : 68
                Rectangle {
                    anchors.fill: parent
                    color: charms.hovered === charm.modelData.icon && charms.opened ? KTheme.hover : "transparent"
                }
                Rectangle {
                    // Start ma tło w kolorze akcentu
                    visible: charm.modelData.icon === "start" && charms.opened
                    anchors.centerIn: parent
                    width: 60; height: 60
                    color: KTheme.accent
                }
                CharmIcon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: charm.modelData.icon === "start" ? 22 : 10
                    width: charm.modelData.icon === "start" ? 30 : 28
                    height: width
                    name: charm.modelData.icon
                    color: !charms.opened || charm.modelData.icon === "start" ? "white" : KTheme.text   // podpowiedź na tapecie, Start na akcencie
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: charm.modelData.icon === "start" ? 10 : 4
                    visible: charms.opened
                    text: charm.modelData.label
                    color: charm.modelData.icon === "start" ? "white" : KTheme.text      // podpis Start leży na akcencie
                    font.family: KTheme.font; font.pixelSize: 12
                }
            }
        }
    }

    // Strefa paska – na wierzchu, aktywna tylko gdy pasek jest widoczny (inaczej nie blokuje okien).
    MouseArea {
        id: barArea
        anchors.right: parent.right
        width: 90
        height: parent.height
        enabled: charms.hint || charms.opened
        hoverEnabled: true
        onEntered: hideTimer.stop()
        onExited: { charms.hovered = ""; hideTimer.restart() }
        onPositionChanged: {
            // ruch wzdłuż krawędzi od narożnika albo najechanie na ikonę rozwija pasek
            var p = mapToItem(buttons, mouseX, mouseY)
            var c = buttons.childAt(p.x, p.y)
            charms.hovered = c && c.modelData ? c.modelData.icon : ""
            if (charms.hint && (charms.hovered !== "" || Math.abs(mouseY - charms.cornerY) > 40))
                charms.opened = true
        }
        onClicked: if (charms.hovered !== "") charms.activate(charms.hovered)
    }

    // zegar w lewym dolnym rogu, gdy pasek jest rozwinięty
    Rectangle {
        id: clockBox
        x: 50
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 50
        width: clockRow.width + 50
        height: 140
        color: KTheme.overlay
        opacity: charms.opened ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Style.ms(150) } }
        readonly property date now: charmsClock.now
        MinuteClock { id: charmsClock; active: clockBox.visible }
        Row {
            id: clockRow
            x: 25
            anchors.verticalCenter: parent.verticalCenter
            spacing: 20
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: Qt.formatTime(clockBox.now, SystemConfig.timeFormat)
                color: KTheme.text; font.family: KTheme.font; font.weight: Font.Light; font.pixelSize: 84
            }
            Column {
                anchors.verticalCenter: parent.verticalCenter
                Text {
                    text: Qt.locale().toString(clockBox.now, "dddd")
                    color: KTheme.text; font.family: KTheme.font; font.pixelSize: 26; font.weight: Font.Light
                }
                Text {
                    text: Qt.locale().toString(clockBox.now, qsTr("d MMMM"))
                    color: KTheme.text; font.family: KTheme.font; font.pixelSize: 26; font.weight: Font.Light
                }
            }
        }
    }

    // zamykanie panelu kliknięciem obok
    MouseArea {
        anchors.fill: parent
        enabled: charms.pane !== ""
        onClicked: charms.pane = ""
    }

    // --- panele ---
    SidePane {
        title: qsTr("Ustawienia")
        shown: charms.pane === "settings"
        onCloseRequested: charms.pane = ""

        Column {
            width: parent.width
            spacing: 14

            Rectangle {
                width: parent.width; height: 40
                color: allSet.containsMouse ? Qt.lighter(KTheme.accent, 1.2) : KTheme.accent
                Text { anchors.centerIn: parent; text: qsTr("Wszystkie ustawienia"); color: KTheme.accentText; font.family: KTheme.font; font.pixelSize: 15 }
                MouseArea {
                    id: allSet; anchors.fill: parent; hoverEnabled: true
                    onClicked: { charms.pane = ""; charms.shell.openSettings("") }
                }
            }

            SectionTitle { text: qsTr("Personalizacja") }
            Text { text: qsTr("Kolor akcentu"); color: KTheme.subtext; font.family: KTheme.font; font.pixelSize: 13 }
            Grid {
                columns: 5
                spacing: 8
                Repeater {
                    model: KTheme.accents
                    Rectangle {
                        required property string modelData
                        width: 50; height: 36
                        color: modelData
                        border.width: Qt.colorEqual(KTheme.accent, modelData) ? 3 : 0
                        border.color: KTheme.text
                        MouseArea { anchors.fill: parent; onClicked: charms.shell.setSetting("accent", parent.modelData) }
                    }
                }
            }
            Text { text: qsTr("Tło ekranu Start"); color: KTheme.subtext; font.family: KTheme.font; font.pixelSize: 13 }
            Row {
                spacing: 8
                Repeater {
                    model: [qsTr("Brak"), qsTr("Pasy"), qsTr("Kropki"), qsTr("Pulpit"), qsTr("Obraz")]
                    Rectangle {
                        required property string modelData
                        required property int index
                        width: 56; height: 44
                        color: KTheme.accent
                        border.width: charms.shell.settings.startBackground === index ? 3 : 1
                        border.color: charms.shell.settings.startBackground === index ? KTheme.text : KTheme.outline
                        Text { anchors.centerIn: parent; text: parent.modelData; color: "white"; font.family: KTheme.font; font.pixelSize: 12 }
                        MouseArea { anchors.fill: parent; onClicked: charms.shell.setSetting("startBackground", parent.index) }
                    }
                }
            }
            Toggle {
                text: qsTr("Po zalogowaniu pokaż pulpit zamiast ekranu Start")
                checked: charms.shell.settings.bootToDesktop
                onToggled: (v) => charms.shell.setSetting("bootToDesktop", v)
            }

            SectionTitle { text: qsTr("Zasilanie") }
            Flow {
                width: parent.width
                spacing: 8
                Repeater {
                    model: [["lock", qsTr("Zablokuj")], ["logout", qsTr("Wyloguj")], ["suspend", qsTr("Uśpij")]].concat(PowerControl.canHibernate ? [["hibernate", qsTr("Hibernuj")]] : [], [["reboot", qsTr("Uruchom ponownie")], ["poweroff", qsTr("Zamknij", "zasilanie")]])
                    Rectangle {
                        required property var modelData
                        width: 140; height: 36
                        color: pa.containsMouse ? KTheme.hover : KTheme.surfaceAlt
                        Text { anchors.centerIn: parent; text: parent.modelData[1]; color: KTheme.text; font.family: KTheme.font; font.pixelSize: 13 }
                        MouseArea { id: pa; anchors.fill: parent; hoverEnabled: true; onClicked: charms.shell.powerAction(parent.modelData[0]) }
                    }
                }
            }

            SectionTitle { text: qsTr("Informacje") }
            InfoLine { label: "Kafel"; value: SysInfo.version }
            InfoLine { label: "System"; value: SysInfo.osName }
            InfoLine { label: qsTr("Jądro"); value: SysInfo.kernel }
            InfoLine { label: qsTr("Komputer"); value: SysInfo.hostName }
            InfoLine { label: qsTr("Gniazdo Wayland"); value: Launcher.socketName }
        }
    }

    SidePane {
        title: qsTr("Urządzenia")
        shown: charms.pane === "devices"
        onCloseRequested: charms.pane = ""
        Column {
            width: parent.width
            spacing: 14
            SectionTitle { text: qsTr("Ekran") }
            InfoLine { label: qsTr("Rozdzielczość"); value: charms.shell.width + " × " + charms.shell.height }
            InfoLine { label: qsTr("Tryb"); value: Launcher.nested ? qsTr("zagnieżdżony (okno)") : qsTr("pełny ekran (KMS)") }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: qsTr("Brak innych urządzeń do wyświetlenia.")
                color: KTheme.subtext; font.family: KTheme.font; font.pixelSize: 13
            }
        }
    }

    SidePane {
        title: qsTr("Udostępnij")
        shown: charms.pane === "share"
        onCloseRequested: charms.pane = ""
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("Z tej aplikacji nie można niczego udostępnić.")
            color: KTheme.subtext; font.family: KTheme.font; font.pixelSize: 15
        }
    }

    component SectionTitle: Text {
        topPadding: 6
        color: KTheme.text
        font.family: KTheme.font
        font.pixelSize: 18
    }
    component InfoLine: Column {
        property string label
        property string value
        width: parent ? parent.width : 0
        Text { text: parent.label; color: KTheme.faint; font.family: KTheme.font; font.pixelSize: 11 }
        Text { textFormat: Text.PlainText; text: parent.value; width: parent.width; wrapMode: Text.WrapAnywhere; color: KTheme.text; font.family: KTheme.font; font.pixelSize: 13 }
    }
    component Toggle: Item {
        id: tg
        property string text
        property bool checked
        signal toggled(bool value)
        width: parent ? parent.width : 0
        height: Math.max(tgText.implicitHeight, 24)
        Text {
            id: tgText
            width: parent.width - 60
            wrapMode: Text.WordWrap
            text: tg.text
            color: KTheme.subtext; font.family: KTheme.font; font.pixelSize: 13
        }
        Rectangle {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: 46; height: 20
            color: tg.checked ? KTheme.accent : "transparent"
            border.color: KTheme.text; border.width: 2
            Rectangle {
                width: 10; height: 20
                x: tg.checked ? parent.width - width : 0
                color: tg.checked ? "white" : KTheme.text
                Behavior on x { NumberAnimation { duration: Style.ms(120) } }
            }
            MouseArea { anchors.fill: parent; onClicked: tg.toggled(!tg.checked) }
        }
    }
}
