import QtQuick
import Kafel.Core
import Kafel.Ui

// Tryb tabletu: lista otwartych okien z boku ekranu (jak „ostatnie aplikacje” w telefonie). Najnowsze na górze;
// stuknięcie przełącza na okno, × albo przesunięcie karty w bok zamyka program. Otwiera ją przeciągnięcie od
// lewej krawędzi albo przycisk na pasku zadań (ShellWindow.openWindowList).
Item {
    id: list
    property var shell
    readonly property bool opened: !!shell && shell.windowListOpen
    visible: opened || panel.x > -panel.width

    // okna główne bieżącego pulpitu, od ostatnio używanego
    readonly property var entries: {
        if (!shell || !opened) return []
        var hist = shell.focusHistory
        var roots = shell.windows.filter(w => w.mapped && !w.parentChrome && w.workspace === shell.currentWorkspace)
        return roots.slice().sort((a, b) => hist.indexOf(b) - hist.indexOf(a))
    }

    // przyciemnienie: stuknięcie obok zamyka listę
    Rectangle {
        anchors.fill: parent
        color: KTheme.scrim
        opacity: list.opened ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Style.ms(180) } }
        MouseArea { anchors.fill: parent; enabled: list.opened; onClicked: list.shell.windowListOpen = false }
    }

    Rectangle {
        id: panel
        width: Math.min(380, Math.max(260, list.width * 0.34))
        height: parent.height
        x: list.opened ? 0 : -width - 8
        Behavior on x { NumberAnimation { duration: Style.ms(200); easing.type: Easing.OutCubic } }
        color: KTheme.surface
        MouseArea { anchors.fill: parent }        // stuknięcia w tło panelu go nie zamykają

        Text {
            id: header
            x: 20; y: 18
            text: list.entries.length ? qsTr("Okna (%1)").arg(list.entries.length) : qsTr("Brak otwartych okien")
            color: KTheme.text; font.family: KTheme.font; font.pixelSize: 22; font.weight: Font.Light
        }

        ListView {
            id: view
            x: 12; y: header.y + header.height + 14
            width: panel.width - 24
            height: panel.height - y - footer.height - 20
            clip: true
            spacing: 12
            model: list.entries
            boundsBehavior: Flickable.StopAtBounds
            delegate: Item {
                id: card
                required property var modelData
                readonly property var w: modelData
                readonly property bool front: list.shell.tabletFront === w
                width: view.width
                height: Math.round(width * 0.62) + 40
                opacity: 1 - Math.min(0.8, Math.abs(body.x) / width)

                Rectangle {
                    id: body
                    width: parent.width; height: parent.height
                    color: KTheme.surfaceAlt
                    border.color: card.front ? KTheme.accent : KTheme.line
                    border.width: card.front ? 3 : 1
                    Behavior on x { enabled: !swipe.drag.active; NumberAnimation { duration: Style.ms(150) } }

                    Row {
                        id: titleRow
                        x: 10; y: 8; spacing: 8
                        width: parent.width - 20 - closeBtn.width
                        Image { width: 20; height: 20; sourceSize: Qt.size(20, 20)
                                source: KTheme.icon(card.w.icon || "application-x-executable") }
                        Text { width: parent.width - 28; elide: Text.ElideRight; anchors.verticalCenter: parent.verticalCenter
                               textFormat: Text.PlainText
                               text: card.w.title; color: KTheme.text; font.family: KTheme.font; font.pixelSize: 14 }
                    }
                    // podgląd: ostatnia miniatura okna; bez niej – duża ikona programu
                    Rectangle {
                        x: 8; y: 36; width: parent.width - 16; height: parent.height - 44
                        color: KTheme.surface
                        clip: true
                        Image {
                            id: preview
                            anchors.fill: parent
                            fillMode: Image.PreserveAspectFit
                            source: card.w.thumbnail
                            visible: status === Image.Ready
                            asynchronous: true
                        }
                        Image {
                            anchors.centerIn: parent
                            width: 64; height: 64; sourceSize: Qt.size(64, 64)
                            visible: preview.status === Image.Null || preview.status === Image.Error
                            source: KTheme.icon(card.w.icon || "application-x-executable")
                        }
                        Text {
                            anchors.bottom: parent.bottom; anchors.right: parent.right; anchors.margins: 6
                            visible: card.w.minimized
                            text: qsTr("zminimalizowane"); color: KTheme.subtext; font.family: KTheme.font; font.pixelSize: 11
                        }
                    }
                    // stuknięcie – przełącz; przesunięcie w bok – zamknij
                    MouseArea {
                        id: swipe
                        anchors.fill: parent
                        drag.target: body
                        drag.axis: Drag.XAxis
                        drag.threshold: 12
                        onClicked: list.shell.activate(card.w)
                        onReleased: {
                            if (Math.abs(body.x) > body.width * 0.4) card.w.close()
                            body.x = 0
                        }
                        onCanceled: body.x = 0
                    }
                    Rectangle {
                        id: closeBtn
                        anchors.right: parent.right; anchors.top: parent.top
                        width: 36; height: 36
                        color: closeMa.pressed || closeMa.containsMouse ? KTheme.dangerFill : "transparent"
                        Text { anchors.centerIn: parent; text: "✕"; font.pixelSize: 15
                               color: closeMa.containsMouse ? "white" : KTheme.subtext }
                        MouseArea { id: closeMa; anchors.fill: parent; hoverEnabled: true; onClicked: card.w.close() }
                    }
                }
            }
        }

        Row {
            id: footer
            x: 12; anchors.bottom: parent.bottom; anchors.bottomMargin: 12
            spacing: 8
            height: 40
            component Btn: Rectangle {
                id: btn
                property string label
                signal activated()
                width: (panel.width - 32) / 2; height: 40
                color: bma.pressed || bma.containsMouse ? KTheme.hover : KTheme.surfaceAlt
                border.color: KTheme.line
                Text { anchors.centerIn: parent; text: btn.label; color: KTheme.text; font.family: KTheme.font; font.pixelSize: 14 }
                MouseArea { id: bma; anchors.fill: parent; hoverEnabled: true; onClicked: btn.activated() }
            }
            Btn { label: qsTr("Ekran Start"); onActivated: { list.shell.windowListOpen = false; list.shell.startOpen = true } }
            Btn { label: qsTr("Zamknij wszystkie"); visible: list.entries.length > 0
                  onActivated: { list.entries.forEach(w => w.close()); list.shell.windowListOpen = false } }
        }
    }
}
