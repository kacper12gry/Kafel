import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Miejsce na dysku")
    property string status: ""
    property bool statusOk: true
    property bool confirming: false
    readonly property double largest: StorageUsage.categories.length ? StorageUsage.categories[0].size : 1
    readonly property double measured: StorageUsage.categories.reduce((sum, c) => sum + c.size, 0)
    readonly property var homeVolume: StorageUsage.volumes.find((v) => v.home) || null
    readonly property double others: homeVolume ? homeVolume.total - homeVolume.free - measured : 0

    Component.onCompleted: StorageUsage.refresh()
    Component.onDestruction: StorageUsage.stop()
    Connections {
        target: StorageUsage
        function onTrashEmptied(ok) { page.statusOk = ok; page.status = ok ? qsTr("Kosz jest pusty.") : qsTr("Części plików w koszu nie udało się usunąć.") }
    }
    FolderDialog { id: details; onClosed: StorageUsage.refresh() }

    component Bar: Rectangle {
        property double part
        property color fill: Style.accent
        height: 8; color: Style.line
        Rectangle { height: parent.height; width: Math.max(0, Math.min(1, parent.part)) * parent.width; color: parent.fill }
    }

    InfoBar { visible: page.status !== ""; kind: page.statusOk ? "success" : "error"; text: page.status }

    Section {
        Repeater {
            model: StorageUsage.volumes
            SettingRow {
                id: vol
                required property var modelData
                readonly property double used: 1 - modelData.free / modelData.total
                icon: "storage"; title: modelData.name
                description: qsTr("Wolne %1 z %2").arg(StorageUsage.sizeText(modelData.free)).arg(StorageUsage.sizeText(modelData.total)) + " · " + modelData.detail
                iconColor: used > 0.9 ? Style.warning : Style.accentInk
                Bar { width: 220; anchors.verticalCenter: parent.verticalCenter; part: vol.used; fill: vol.used > 0.9 ? Style.dangerFill : Style.accent }
            }
        }
    }

    Section {
        title: qsTr("Katalog domowy")
        description: StorageUsage.scanning ? qsTr("Liczę…") : page.others > 1e9 ? qsTr("Razem %1. System, programy i pozostałe osoby na tym dysku: około %2.").arg(StorageUsage.sizeText(page.measured)).arg(StorageUsage.sizeText(page.others))
                         : qsTr("Razem %1.").arg(StorageUsage.sizeText(page.measured))
        Repeater {
            model: StorageUsage.categories
            SettingRow {
                id: row
                required property var modelData
                readonly property bool trash: modelData.id === "trash"
                readonly property bool browsable: !trash && modelData.id !== "files"
                icon: trash ? "trash" : modelData.id === "folder" || modelData.id === "files" ? "folder" : "themes"
                title: modelData.name
                clickable: browsable; chevron: browsable
                onClicked: { page.status = ""; details.show(modelData.name, modelData.path) }
                Row {
                    spacing: Style.s3
                    Button {
                        visible: row.trash; anchors.verticalCenter: parent.verticalCenter
                        text: StorageUsage.emptying ? qsTr("Usuwanie…") : page.confirming ? qsTr("Usuń na zawsze") : qsTr("Opróżnij")
                        kind: page.confirming ? "danger" : "standard"
                        enabled: !StorageUsage.emptying && !StorageUsage.scanning
                        onClicked: { page.status = ""; if (page.confirming) StorageUsage.emptyTrash(); page.confirming = !page.confirming }
                    }
                    Bar { width: 160; anchors.verticalCenter: parent.verticalCenter; part: row.modelData.size / page.largest }
                    Label { width: 70; anchors.verticalCenter: parent.verticalCenter; horizontalAlignment: Text.AlignRight; text: StorageUsage.sizeText(row.modelData.size) }
                }
            }
        }
    }
}
