import QtQuick
import Kafel.Ui
import KafelSettings.Core

// Uprawnienia jednego programu z Flatpaka: stałe (działają bez pytania) i zgody, o które program pyta.
Modal {
    id: dlg
    property string appId
    property int revision: 0            // po zmianie czytamy uprawnienia od nowa
    readonly property var access: revision >= 0 && appId !== "" ? FlatpakAccess.permissions(appId) : []
    readonly property var folders: revision >= 0 && appId !== "" ? FlatpakAccess.folders(appId) : []
    readonly property var consents: FlatpakAccess.revision >= 0 && appId !== "" ? FlatpakAccess.consents(appId) : []
    readonly property bool allFiles: access.some((a) => a.key === "files" && a.on)
    property bool touched: false
    okText: ""; cancelText: qsTr("Zamknij")
    dialogWidth: 620
    extraButtons: access.some((a) => a.changed) ? [{ id: "reset", label: qsTr("Przywróć domyślne") }] : []

    function show(app) { appId = app.id; title = app.name; touched = false; ++revision; open() }
    onExtra: { error = ""; touched = FlatpakAccess.reset(appId) || touched; ++revision }
    Connections { target: FlatpakAccess; enabled: dlg.opened; function onFailed(message) { dlg.error = message } }

    Label { text: qsTr("Ma zawsze"); level: "subtitle" }
    Column {
        width: parent.width
        Repeater {
            model: dlg.access
            SettingRow {
                id: row
                required property var modelData
                readonly property bool implied: modelData.key === "home" && dlg.allFiles
                title: modelData.label + (modelData.changed ? " (" + qsTr("zmienione") + ")" : "")
                description: implied ? qsTr("Zawiera się we „Wszystkie pliki”") : modelData.detail
                dimmed: implied
                Switch {
                    enabled: !row.implied
                    checked: row.modelData.on || row.implied
                    onToggled: (on) => { dlg.error = ""; dlg.touched = FlatpakAccess.set(dlg.appId, row.modelData.key, on) || dlg.touched; ++dlg.revision }
                }
            }
        }
    }
    Label { width: parent.width; visible: dlg.folders.length > 0; level: "caption"; secondary: true; textFormat: Text.PlainText; text: qsTr("Dostęp do katalogów: ") + dlg.folders.join(", ") }
    InfoBar { visible: dlg.touched; kind: "info"; text: qsTr("Zmiana zadziała po ponownym uruchomieniu programu.") }

    Label { visible: FlatpakAccess.storeReady; text: qsTr("O to pyta"); level: "subtitle"; topPadding: Style.s2 }
    Column {
        width: parent.width
        visible: FlatpakAccess.storeReady
        Repeater {
            model: dlg.consents
            SettingRow {
                id: consent
                required property var modelData
                title: modelData.label
                Segmented {
                    model: [{ id: "ask", label: qsTr("Pytaj") }, { id: "allow", label: qsTr("Zezwól") }, { id: "deny", label: qsTr("Odmów") }]
                    current: consent.modelData.state
                    onSelected: (id) => { dlg.error = ""; FlatpakAccess.setConsent(dlg.appId, consent.modelData.key, id) }
                }
            }
        }
    }
}
