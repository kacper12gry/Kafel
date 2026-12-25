import QtQuick
import Kafel.Core

// Programy z Flatpaka działające bez okna (portal Background, src/portal/backgroundportal.*): lista okien dla portalu i pytanie
// w powiadomieniu. Zamknięte albo pominięte – program działa dalej do następnego uruchomienia.
Item {
    id: apps
    property var shell
    readonly property var clients: shell.windows.map(w => w.client)
    readonly property int active: shell.windows.indexOf(shell.activeWindow)
    property var toasts: ({})           // ścieżka pytania → numer powiadomienia

    function report() { BackgroundPortal.setWindows(clients, active) }
    onClientsChanged: Qt.callLater(report)
    onActiveChanged: Qt.callLater(report)

    Connections {
        target: BackgroundPortal
        function onAsked(handle, app, name) {
            const known = Apps.nameForAppId(app)
            const nid = apps.shell.toast(qsTr("Program działa w tle"),
                qsTr("„%1” działa bez okna. „Nie pozwalaj” zakończy go teraz i za każdym razem, gdy zamkniesz jego okna. Zmienisz to w Ustawieniach.").arg(known || name || app), false,
                [{ key: "allow", label: qsTr("Zawsze pozwalaj") }, { key: "forbid", label: qsTr("Nie pozwalaj") }],
                key => BackgroundPortal.answer(handle, key === "forbid" ? BackgroundPortal.Forbid : BackgroundPortal.Allow))
            if (nid) apps.toasts[handle] = nid
            else BackgroundPortal.answer(handle, BackgroundPortal.Once)      // „Nie przeszkadzaj”
        }
        function onWithdrawn(handle) {
            if (apps.toasts[handle]) apps.shell.closeToast(apps.toasts[handle])
            delete apps.toasts[handle]
        }
    }
}
