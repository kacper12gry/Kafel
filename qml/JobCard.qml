import QtQuick
import Kafel.Core
import Kafel.Ui

// Długa operacja programu (JobViews): co, dokąd, postęp, wstrzymanie i anulowanie. Karta w rogu ekranu (Notes.qml) i na liście
// powiadomień (TrayFlyout.qml).
Item {
    id: card
    property int jobId
    property bool closable: false                   // schowanie karty; zadanie trwa dalej
    readonly property var job: JobViews.items[jobId] || last
    property var last: ({})                         // zadanie właśnie się skończyło – karta znika ze swoją treścią
    onJobChanged: last = job
    signal closeRequested()

    implicitHeight: col.implicitHeight + 20
    height: implicitHeight

    readonly property string appName: Apps.nameForAppId(job.app || "") || job.app || ""
    readonly property string appIcon: Apps.iconForAppId(job.app || "")
    readonly property real progress: job.progress === undefined ? -1 : job.progress

    function size(bytes) { return Qt.locale().formattedDataSize(bytes, 1, Locale.DataSizeTraditionalFormat) }
    function timeLeft(j) {
        if (!(j.speed > 0) || !(j.total > j.done)) return ""
        const s = (j.total - j.done) / j.speed, m = Math.round(s / 60)
        return s < 60 ? qsTr("mniej niż minuta") : m < 90 ? qsTr("około %1 min").arg(m) : qsTr("około %1 godz.").arg(Math.round(m / 60))
    }
    readonly property string detail: {
        const j = job, out = []
        if (j.cancelling) return qsTr("Anulowanie…")
        if (j.paused) out.push(qsTr("Wstrzymane"))
        if (j.total > 0) out.push(qsTr("%1 z %2").arg(size(j.done)).arg(size(j.total)))
        if (j.totalFiles > 1) out.push(qsTr("pliki: %1 z %2").arg(j.files).arg(j.totalFiles))
        if (!j.paused && j.speed > 0) out.push(size(j.speed) + "/s")
        if (!j.paused && timeLeft(j)) out.push(timeLeft(j))
        return out.join("  ·  ") || (progress >= 0 ? Math.round(progress * 100) + "%" : qsTr("Przygotowywanie…"))
    }
    // środki przycisków we współrzędnych okna (stan dla testów)
    function points() {
        const at = (item, label) => { const p = item.mapToItem(null, item.width / 2, item.height / 2); return { label: label, x: Math.round(p.x), y: Math.round(p.y) } }
        const out = []
        if (pause.visible) out.push(at(pause, "wstrzymaj"))         // bez tłumaczenia: klucze dla testów
        if (stop.visible) out.push(at(stop, "anuluj"))
        if (close.visible) out.push(at(close, "zamknij"))
        return out
    }

    Image {
        id: icon
        x: 12; y: 12; width: 32; height: 32
        sourceSize: Qt.size(32, 32)
        visible: source.toString() !== ""
        source: card.appIcon ? KTheme.icon(card.appIcon) : ""
    }
    Column {
        id: col
        x: icon.visible ? 56 : 14; y: 10
        width: parent.width - x - 12
        spacing: 3
        Label { width: parent.width - 24; text: card.appName; textFormat: Text.PlainText; wrapMode: Text.NoWrap; elide: Text.ElideRight; level: "caption"; color: Style.faint }
        Label { width: parent.width; text: card.job.title || qsTr("Zadanie"); textFormat: Text.PlainText; font.weight: Font.DemiBold; wrapMode: Text.NoWrap; elide: Text.ElideRight }
        Label { width: parent.width; visible: text !== ""; text: card.job.subject || card.job.info || ""; textFormat: Text.PlainText; secondary: true
                font.pixelSize: 13; wrapMode: Text.NoWrap; elide: Text.ElideMiddle }
        Item {
            width: parent.width; height: 12
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width; height: 4
                color: Style.controlPressed
                Rectangle { height: parent.height; width: parent.width * Math.max(0, card.progress); color: card.job.paused ? Style.faint : Style.accentInk }
            }
        }
        Label { width: parent.width; text: card.detail; textFormat: Text.PlainText; level: "caption"; secondary: true; elide: Text.ElideRight; maximumLineCount: 2 }
        Item { width: 1; height: 2; visible: buttons.visible }
        Row {
            id: buttons
            visible: card.job.canCancel === true || card.job.canPause === true
            spacing: 6
            Button {
                id: pause
                visible: card.job.canPause === true
                enabled: !card.job.cancelling
                height: 30; icon: card.job.paused ? "play" : "pause"; text: card.job.paused ? qsTr("Wznów") : qsTr("Wstrzymaj")
                onClicked: JobViews.setPaused(card.jobId, !card.job.paused)
            }
            Button {
                id: stop
                visible: card.job.canCancel === true
                enabled: !card.job.cancelling
                height: 30; text: qsTr("Anuluj")
                onClicked: JobViews.cancel(card.jobId)
            }
        }
    }
    Item {
        id: close
        visible: card.closable
        anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 4
        width: 26; height: 26
        Rectangle { anchors.fill: parent; color: closeArea.containsMouse ? Style.controlHover : "transparent" }
        Icon { anchors.centerIn: parent; name: "close"; size: 12; color: Style.subtext }
        MouseArea { id: closeArea; anchors.fill: parent; hoverEnabled: true; onClicked: card.closeRequested() }
    }
}
