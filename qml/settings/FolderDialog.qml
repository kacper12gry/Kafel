import QtQuick
import Kafel.Ui
import KafelSettings.Core

// Co zajmuje miejsce w katalogu: największe pozycje, wejście głębiej i powrót. Usuwanie zostaje menedżerowi plików.
Modal {
    id: dlg
    property string base
    readonly property bool deeper: StorageUsage.folder !== base && StorageUsage.folder !== ""
    okText: ""; cancelText: qsTr("Zamknij")
    dialogWidth: 640
    extraButtons: [{ id: "open", label: qsTr("Otwórz w menedżerze plików") }].concat(deeper ? [{ id: "up", label: qsTr("Wyżej") }] : [])
    function show(name, path) { title = name; base = path; StorageUsage.browse(path); open() }
    onExtra: (id) => id === "open" ? StorageUsage.open(StorageUsage.folder) : StorageUsage.browse(StorageUsage.folder.substring(0, StorageUsage.folder.lastIndexOf("/")))
    onClosed: StorageUsage.browse("")

    Label { width: parent.width; text: StorageUsage.folder; secondary: true; textFormat: Text.PlainText; elide: Text.ElideMiddle; wrapMode: Text.NoWrap }
    Label { visible: StorageUsage.browsing || StorageUsage.items.length === 0; text: StorageUsage.browsing ? qsTr("Liczę…") : qsTr("Katalog jest pusty."); secondary: true }
    Column {
        width: parent.width
        Repeater {
            model: StorageUsage.items
            SettingRow {
                id: row
                required property var modelData
                icon: modelData.folder ? "folder" : ""
                title: modelData.name
                clickable: modelData.folder; chevron: modelData.folder
                onClicked: StorageUsage.browse(modelData.path)
                Label { text: StorageUsage.sizeText(row.modelData.size) }
            }
        }
    }
}
