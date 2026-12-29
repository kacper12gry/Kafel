import QtQuick
import Kafel.Core
import Kafel.Ui

// Panel zasobnika nad paskiem zadań (ShellWindow.trayPanel): pulpity, powiadomienia, kalendarz, sieć, głośność,
// menu programu z zasobnika, jasność i światło nocne, układ klawiatury, bateria i tryb zasilania. Komponenty Kafel.Ui.
Flyout {
    id: fly
    property var shell
    readonly property string panel: shell ? shell.trayPanel : ""
    visible: panel !== "" && panel !== "menu"
    width: panel === "calendar" ? 290 : panel === "notifications" ? 380 : panel === "disks" ? 340 : 300
    title: panel === "workspaces" ? qsTr("Pulpity") : panel === "notifications" ? qsTr("Powiadomienia") : panel === "network" ? qsTr("Sieć")
         : panel === "volume" ? qsTr("Głośność") : panel === "brightness" ? (SysStatus.hasBrightness ? qsTr("Jasność ekranu") : qsTr("Ekran"))
         : panel === "disks" ? qsTr("Pendrive'y i dyski") : panel === "layout" ? qsTr("Układ klawiatury") : panel === "battery" ? (SysStatus.hasBattery ? qsTr("Bateria") : qsTr("Zasilanie")) : ""
    x: shell ? Math.max(0, Math.min(shell.width - width, shell.trayPanelX - width / 2)) : 0
    y: shell ? shell.height - KTheme.taskbarHeight - height - 2 : 0

    // wiersz-przycisk w panelu: ikona, tekst, opis, zaznaczenie
    component PanelRow: Rectangle {
        id: pr
        property string icon
        property string text
        property string detail
        property bool chosen: false
        signal clicked()
        width: parent ? parent.width : 200
        height: detail !== "" ? 48 : 38
        color: chosen ? Style.accent : pma.pressed ? Style.controlPressed : pma.containsMouse ? Style.controlHover : Style.control
        Icon { visible: pr.icon !== ""; x: Style.s3; anchors.verticalCenter: parent.verticalCenter; name: pr.icon; size: 18
               color: pr.chosen ? Style.accentText : Style.text }
        Column {
            x: pr.icon !== "" ? Style.s3 + 18 + Style.s3 : Style.s3
            width: parent.width - x - Style.s3
            anchors.verticalCenter: parent.verticalCenter
            Label { width: parent.width; text: pr.text; textFormat: Text.PlainText; wrapMode: Text.NoWrap; elide: Text.ElideRight; color: pr.chosen ? Style.accentText : Style.text }
            Label { width: parent.width; visible: pr.detail !== ""; text: pr.detail; textFormat: Text.PlainText; level: "caption"; wrapMode: Text.NoWrap; elide: Text.ElideRight
                    color: pr.chosen ? Qt.rgba(1, 1, 1, 0.8) : Style.subtext }
        }
        MouseArea { id: pma; anchors.fill: parent; hoverEnabled: true; onClicked: pr.clicked() }
    }

    // --- pulpity wirtualne ---
    Column {
        visible: fly.panel === "workspaces"
        width: parent.width; spacing: Style.s1
        Repeater {
            model: fly.panel === "workspaces" ? fly.shell.workspaceCount : 0
            PanelRow {
                required property int index
                icon: "monitors"
                text: qsTr("Pulpit %1").arg(index + 1)
                detail: { var n = fly.shell.windowsOn(index).length; return n === 0 ? qsTr("pusty") : qsTr("%n okno", "", n) }
                chosen: index === fly.shell.currentWorkspace
                onClicked: { fly.shell.hideTrayPanel(); fly.shell.switchWorkspace(index) }
            }
        }
        Label { width: parent.width; topPadding: Style.s1; level: "caption"; secondary: true
                text: qsTr("Ctrl+Alt+←/→ przełącza, Ctrl+Shift+←/→ przenosi okno.") }
    }

    // --- centrum powiadomień ---
    function notePoints() {
        if (panel !== "notifications") return []
        return Array.from({ length: noteList.count }, (_, i) => noteList.itemAtIndex(i) ? noteList.itemAtIndex(i).content.points() : [])
    }
    function jobPoints() { return Array.from({ length: jobList.count }, (_, i) => jobList.itemAt(i) ? jobList.itemAt(i).content.points() : []) }
    Column {
        visible: fly.panel === "notifications"
        width: parent.width; spacing: Style.s2
        Item {
            width: parent.width; height: dnd.height
            Label { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Nie przeszkadzaj") }
            Switch { id: dnd; anchors.right: parent.right; checked: fly.shell.dnd; onToggled: (v) => fly.shell.setDnd(v) }
        }
        Repeater {      // trwające operacje programów (kopiowanie…)
            id: jobList
            model: fly.panel === "notifications" ? JobViews.ids : []
            Rectangle {
                id: jobEntry
                required property int modelData
                readonly property alias content: jobBody
                width: parent.width
                height: jobBody.height
                color: Style.control
                Rectangle { width: 3; height: parent.height; color: Style.accent }
                JobCard { id: jobBody; width: parent.width; jobId: jobEntry.modelData }
            }
        }
        ListView {
            id: noteList
            width: parent.width
            height: Math.min(contentHeight, 380)
            clip: true
            spacing: Style.s1
            boundsBehavior: Flickable.StopAtBounds
            model: fly.shell.notificationHistory
            delegate: Rectangle {
                id: entry
                required property int index
                required property int nid
                required property bool live
                required property var model
                readonly property alias content: body
                width: ListView.view.width
                height: body.height
                color: Style.control
                Rectangle { width: 3; height: parent.height; color: Style.accent; opacity: entry.live ? 1 : 0.4 }
                NoteContent {
                    id: body
                    width: parent.width
                    host: fly.shell
                    live: entry.live
                    visible: fly.panel === "notifications"
                    note: ({ app: entry.model.app, icon: entry.model.icon, picture: entry.model.picture, summary: entry.model.summary, body: entry.model.body,
                             actions: entry.model.actions, replyHint: entry.model.replyHint, replyLabel: entry.model.replyLabel, progress: entry.model.progress, when: entry.model.when })
                    onInvoked: (key) => {
                        if (!entry.live || (key === "default" && !entry.model.hasDefault)) return
                        const sh = fly.shell
                        Notifications.invoke(entry.nid, key)
                        if (key === "default") sh.hideTrayPanel()
                    }
                    onReplied: (text) => Notifications.reply(entry.nid, text)
                    onLinkOpened: fly.shell.hideTrayPanel()
                    onCloseRequested: fly.shell.dropHistory(entry.index)
                }
            }
        }
        Label { visible: fly.shell.notificationHistory.count === 0 && jobList.count === 0; text: qsTr("Brak powiadomień"); secondary: true }
        Button { visible: fly.shell.notificationHistory.count > 0; width: parent.width; text: qsTr("Wyczyść wszystko"); onClicked: fly.shell.clearHistory() }
        Button { width: parent.width; text: qsTr("Ustawienia powiadomień"); onClicked: { fly.shell.hideTrayPanel(); fly.shell.openSettings("notifications") } }
    }

    // --- kalendarz ---
    Column {
        visible: fly.panel === "calendar"
        width: parent.width; spacing: Style.s2
        MinuteClock { id: calClock; active: fly.panel === "calendar" }
        Item {
            width: parent.width; height: Style.controlHeight
            Button { icon: "chevron-left"; tip: qsTr("Poprzedni miesiąc"); kind: "subtle"; onClicked: fly.shell.calShift(-1) }
            Label { anchors.centerIn: parent; level: "subtitle"; font.weight: Font.DemiBold
                    text: { var m = Qt.locale().standaloneMonthName(fly.shell.calMonth); return m.charAt(0).toUpperCase() + m.slice(1) + " " + fly.shell.calYear } }
            Button { anchors.right: parent.right; icon: "chevron-right"; tip: qsTr("Następny miesiąc"); kind: "subtle"; onClicked: fly.shell.calShift(1) }
        }
        Grid {
            anchors.horizontalCenter: parent.horizontalCenter
            columns: 7; spacing: 2
            Repeater { model: SystemConfig.clock.weekStart === 7 ? [qsTr("Nd"), qsTr("Pn"), qsTr("Wt"), qsTr("Śr"), qsTr("Cz"), qsTr("Pt"), qsTr("So")]
                                                                    : [qsTr("Pn"), qsTr("Wt"), qsTr("Śr"), qsTr("Cz"), qsTr("Pt"), qsTr("So"), qsTr("Nd")]
                Label { required property string modelData; width: 34; height: 24; horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter; text: modelData; level: "caption"; color: Style.faint } }
            Repeater {
                model: fly.panel === "calendar" ? fly.shell.calCells(calClock.now) : []
                Rectangle {
                    required property var modelData
                    width: 34; height: 32
                    color: modelData.today ? Style.accent : "transparent"
                    Label { anchors.centerIn: parent; text: modelData.day > 0 ? modelData.day : ""
                            color: modelData.today ? Style.accentText : Style.text }
                }
            }
        }
        Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; secondary: true
                text: Qt.locale().toString(calClock.now, qsTr("dddd, d MMMM yyyy")) }
        Button { width: parent.width; text: qsTr("Ustawienia daty i czasu"); onClicked: { fly.shell.hideTrayPanel(); fly.shell.openSettings("datetime") } }
    }

    // --- sieć ---
    Column {
        visible: fly.panel === "network"
        width: parent.width; spacing: Style.s3
        PanelRow {
            icon: "network"
            text: SysStatus.networkKind === "none" ? qsTr("Brak połączenia") : SysStatus.networkName || qsTr("Połączono")
            detail: SysStatus.networkKind === "wifi" ? "Wi-Fi" : SysStatus.networkKind === "none" ? "" : qsTr("Kabel")
            chosen: SysStatus.networkKind !== "none"
            onClicked: { fly.shell.hideTrayPanel(); fly.shell.openSettings("network") }
        }
        Repeater {
            model: Network.vpns
            PanelRow {
                required property var modelData
                icon: "lock"
                text: modelData.name
                detail: "VPN  ·  " + (modelData.active ? qsTr("Połączono") : modelData.connecting ? qsTr("Łączenie…") : qsTr("Rozłączono"))
                chosen: modelData.active
                onClicked: { if (Network.busy === modelData.id) Network.cancel(); else if (modelData.active || modelData.connecting) Network.deactivate(modelData.id); else Network.activate(modelData.id) }
            }
        }
        Button { width: parent.width; text: qsTr("Ustawienia sieci"); onClicked: { fly.shell.hideTrayPanel(); fly.shell.openSettings("network") } }
    }

    // --- głośność ---
    Column {
        visible: fly.panel === "volume"
        width: parent.width; spacing: Style.s3
        component Volume: Item {
            id: vol
            property int target: 0
            property string icon: "sound"
            readonly property var info: Audio.items[target] || ({})
            width: parent.width; height: Style.controlHeight
            Button { id: muteBtn; icon: vol.icon; tip: vol.info.muted === true ? qsTr("Włącz dźwięk") : qsTr("Wycisz"); kind: "subtle"; checked: vol.info.muted === true; onClicked: Audio.toggleMuted(vol.target) }
            LevelSlider { x: muteBtn.width + Style.s2; width: parent.width - x - pct.width - Style.s2; anchors.verticalCenter: parent.verticalCenter
                          to: Audio.maximum; level: vol.info.volume || 0; onMoved: (v) => Audio.setVolume(vol.target, v) }
            Label { id: pct; width: 44; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    horizontalAlignment: Text.AlignRight; text: vol.info.muted ? qsTr("wycisz.") : Math.round((vol.info.volume || 0) * 100) + "%" }
        }
        Volume { target: Audio.sink }
        Volume { visible: Audio.source !== 0; target: Audio.source; icon: "microphone" }
        Repeater {
            model: Audio.sinks.length > 1 ? Audio.sinks : []
            PanelRow {
                required property int modelData
                readonly property var info: Audio.items[modelData] || ({})
                icon: "sound"; text: info.name || ""; detail: info.detail || ""; chosen: info.isDefault === true
                onClicked: Audio.setDefault(modelData)
            }
        }
        Label { visible: Audio.streams.length > 0; text: qsTr("Programy"); level: "caption"; secondary: true }
        Repeater {
            model: Audio.streams.slice(0, 6)
            Column {
                id: app
                required property int modelData
                readonly property var info: Audio.items[modelData] || ({})
                width: parent.width
                Label { width: parent.width; text: (app.info.name || "") + (app.info.detail ? "  ·  " + app.info.detail : ""); textFormat: Text.PlainText; wrapMode: Text.NoWrap; elide: Text.ElideRight }
                Volume { target: app.modelData }
            }
        }
        Button { width: parent.width; text: qsTr("Ustawienia dźwięku"); onClicked: { fly.shell.hideTrayPanel(); fly.shell.openSettings("sound") } }
    }

    // --- jasność i światło nocne ---
    Column {
        visible: fly.panel === "brightness"
        width: parent.width; spacing: Style.s3
        Item {
            visible: SysStatus.hasBrightness
            width: parent.width; height: Style.controlHeight
            Icon { id: sun; anchors.verticalCenter: parent.verticalCenter; name: "display"; size: 18 }
            LevelSlider {
                x: sun.width + Style.s3; width: parent.width - x - bpct.width - Style.s2
                anchors.verticalCenter: parent.verticalCenter
                level: SysStatus.brightness
                onMoved: (v) => SysStatus.setBrightness(v)
            }
            Label { id: bpct; width: 44; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    horizontalAlignment: Text.AlignRight; text: Math.round(SysStatus.brightness * 100) + "%" }
        }
        PanelRow {
            visible: NightLight.available
            icon: "moon"
            text: qsTr("Światło nocne")
            detail: SystemConfig.nightMode === "schedule" ? qsTr("Harmonogram %1–%2").arg(SystemConfig.nightFrom).arg(SystemConfig.nightTo)
                  : SystemConfig.nightMode === "always" ? qsTr("Zawsze") : qsTr("Bez harmonogramu")
            chosen: NightLight.wanted
            onClicked: NightLight.toggle()
        }
        Button { width: parent.width; text: qsTr("Ustawienia wyświetlacza"); onClicked: { fly.shell.hideTrayPanel(); fly.shell.openSettings("display") } }
    }

    // testy: środki przycisków „Wysuń” według nazwy pierwszego woluminu
    function ejectButtons() {
        const out = {}
        for (let i = 0; i < driveList.count; ++i) {
            const it = driveList.itemAt(i)
            if (!it) continue
            const p = it.ejectButton.mapToItem(null, it.ejectButton.width / 2, it.ejectButton.height / 2)
            out[it.modelData.volumes[0].label] = [Math.round(p.x), Math.round(p.y)]
        }
        return out
    }
    // --- nośniki wymienne ---
    Column {
        visible: fly.panel === "disks"
        width: parent.width; spacing: Style.s3
        Repeater {
            id: driveList
            model: fly.panel === "disks" ? Disks.drives : []
            Column {
                id: drv
                property alias ejectButton: ej
                required property var modelData
                width: parent.width; spacing: Style.s1
                Item {
                    width: parent.width; height: Style.controlHeight
                    Label { width: parent.width - ej.width - Style.s2; anchors.verticalCenter: parent.verticalCenter; text: drv.modelData.name; textFormat: Text.PlainText
                            font.weight: Font.DemiBold; wrapMode: Text.NoWrap; elide: Text.ElideRight }
                    Button { id: ej; anchors.right: parent.right; icon: "eject"; tip: qsTr("Wysuń"); visible: drv.modelData.ejectable; enabled: !drv.modelData.busy
                             text: drv.modelData.kind === "phone" || drv.modelData.kind === "camera" ? qsTr("Odłącz") : drv.modelData.busy ? qsTr("Wysuwanie…") : qsTr("Wysuń")
                             onClicked: Disks.eject(drv.modelData.id) }
                }
                Repeater {
                    model: drv.modelData.volumes
                    PanelRow {
                        required property var modelData
                        icon: modelData.locked ? "lock" : drv.modelData.kind
                        text: modelData.label
                        detail: modelData.detail
                        opacity: drv.modelData.busy ? 0.6 : 1
                        onClicked: if (!drv.modelData.busy) Disks.open(modelData.id)
                    }
                }
            }
        }
        Label { visible: Disks.drives.length === 0; text: qsTr("Brak podłączonych nośników"); secondary: true }
        Item {
            width: parent.width; height: am.height
            Label { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Montuj nowe od razu") }
            Switch { id: am; anchors.right: parent.right; checked: SystemConfig.autoMount; onToggled: (v) => SystemConfig.setAutoMount(v) }
        }
    }

    // --- układ klawiatury ---
    Column {
        visible: fly.panel === "layout"
        width: parent.width; spacing: Style.s3
        PanelRow {
            icon: "keyboard"
            text: fly.shell.layoutCode
            detail: qsTr("Przełączanie: ") + ({ alt_shift: "Alt+Shift", ctrl_shift: "Ctrl+Shift", win_space: qsTr("Super+Spacja"), caps: "Caps Lock" }[SystemConfig.layoutToggle] || "–")
            chosen: true
        }
        Button { width: parent.width; text: qsTr("Ustawienia klawiatury"); onClicked: { fly.shell.hideTrayPanel(); fly.shell.openSettings("keyboard") } }
    }

    // --- bateria i tryb zasilania ---
    Column {
        visible: fly.panel === "battery"
        width: parent.width; spacing: Style.s2
        Item {
            visible: SysStatus.hasBattery
            width: parent.width; height: Math.max(40, batText.height)
            Icon { id: bat; anchors.verticalCenter: parent.verticalCenter; name: "battery"; size: 22 }
            Column {
                id: batText
                x: bat.width + Style.s3; anchors.verticalCenter: parent.verticalCenter
                Label { text: SysStatus.batteryPercent + "%"; level: "title" }
                Label { text: SysStatus.discharging ? qsTr("Na baterii") : qsTr("Ładowanie / zasilanie sieciowe"); level: "caption"; secondary: true }
                Label { visible: SysStatus.batteryTime !== ""; level: "caption"
                        text: (SysStatus.discharging ? qsTr("Zostało około %1") : qsTr("Do pełna około %1")).arg(SysStatus.batteryTime) }
            }
        }
        Label { visible: PowerProfiles.available; topPadding: SysStatus.hasBattery ? Style.s2 : 0; text: qsTr("Tryb zasilania"); font.weight: Font.DemiBold }
        Repeater {
            model: PowerProfiles.available ? PowerProfiles.profiles : []
            PanelRow {
                required property string modelData
                icon: "power"
                text: PowerProfiles.label(modelData)
                chosen: PowerProfiles.active === modelData
                opacity: PowerProfiles.busy && !chosen ? 0.6 : 1
                onClicked: if (!PowerProfiles.busy) PowerProfiles.setActive(modelData)
            }
        }
        Label { visible: PowerProfiles.available; width: parent.width; level: "caption"
                text: PowerProfiles.degraded ? PowerProfiles.degradedText(PowerProfiles.degraded) : PowerProfiles.description(PowerProfiles.active)
                color: PowerProfiles.degraded ? Style.danger : Style.subtext }
        // programy, które wstrzymują automatyczną blokadę ekranu (np. odtwarzane wideo)
        Label { visible: SystemConfig.lockMinutes > 0 && fly.shell.idleInhibitors.length > 0
                width: parent.width; topPadding: Style.s2; level: "caption"; secondary: true
                text: qsTr("Automatyczna blokada wstrzymana: ") + fly.shell.idleInhibitors.join(", ") }
    }
}
