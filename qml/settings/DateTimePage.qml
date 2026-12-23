import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Data i czas")
    description: qsTr("Czas i strefa dotyczą całego komputera – ich zmiana może wymagać hasła administratora. Wygląd zegara dotyczy tylko Kafla.")

    property date now: new Date()
    property string error: ""
    property string zone: ""            // wybrana na liście; zmiana dopiero przyciskiem
    readonly property var zones: TimeDate.timezones()
    readonly property var pl: Qt.locale()
    function zoneInfo(id) { for (var i = 0; i < zones.length; ++i) if (zones[i].id === id) return zones[i]; return { id: id, label: id, detail: "" } }
    readonly property string syncText: !TimeDate.canNtp ? qsTr("W systemie nie ma usługi synchronizacji (np. chrony albo systemd-timesyncd).")
        : !TimeDate.ntp ? qsTr("Wyłączone – zegar komputera z czasem zacznie się spieszyć albo późnić.")
        : TimeDate.synchronized ? qsTr("Zegar jest zsynchronizowany.") : qsTr("Czekam na odpowiedź serwera czasu…")

    Component.onCompleted: TimeDate.refresh()
    Timer { interval: 1000; running: true; repeat: true; onTriggered: page.now = new Date() }
    // stan synchronizacji nie ma sygnału – pytamy, tylko gdy na nią czekamy
    Timer { interval: 3000; repeat: true; running: TimeDate.ntp && !TimeDate.synchronized && !TimeDate.busy; onTriggered: TimeDate.refresh() }
    Connections {
        target: TimeDate
        function onClockChanged() { Date.timeZoneUpdated(); page.now = new Date() }
        function onFailed(message) { page.error = message }
        function onChanged() { if (page.zone === TimeDate.timezone) page.zone = "" }
    }

    InfoBar { visible: page.error !== ""; kind: "error"; title: qsTr("Nie udało się zmienić ustawienia"); text: page.error }
    InfoBar {
        visible: TimeDate.known && !TimeDate.available
        kind: "info"
        title: qsTr("Zmiana czasu i strefy niedostępna")
        text: qsTr("Wymaga usługi systemd-timedated.")
    }

    Section {
        title: qsTr("Wygląd zegara")
        SettingRow {
            icon: "clock"
            title: qsTr("Zegar")
            description: qsTr("Na pasku zadań: ") + page.pl.toString(page.now, SystemConfig.barTimeFormat) + ", " + page.pl.toString(page.now, SystemConfig.dateFormat)
            Segmented {
                model: [{ id: true, label: qsTr("24 godziny") }, { id: false, label: qsTr("12 godzin (AM/PM)") }]
                current: SystemConfig.clock.hours24
                onSelected: (id) => SystemConfig.setClock("hours24", id)
            }
        }
        SettingRow {
            title: qsTr("Sekundy na pasku zadań")
            Switch { checked: SystemConfig.clock.seconds; onToggled: (v) => SystemConfig.setClock("seconds", v) }
        }
        SettingRow {
            title: qsTr("Data na pasku zadań")
            Dropdown {
                model: ["numeric", "text", "iso"].map(s => ({ id: s, label: page.pl.toString(page.now, SystemConfig.dateFormatFor(s)) }))
                current: SystemConfig.clock.date
                onSelected: (id) => SystemConfig.setClock("date", id)
            }
        }
        SettingRow {
            title: qsTr("Pierwszy dzień tygodnia w kalendarzu")
            Segmented {
                model: [{ id: 1, label: qsTr("Poniedziałek") }, { id: 7, label: qsTr("Niedziela") }]
                current: SystemConfig.clock.weekStart
                onSelected: (id) => SystemConfig.setClock("weekStart", id)
            }
        }
    }

    Section {
        title: qsTr("Czas komputera")
        visible: TimeDate.available
        SettingRow {
            icon: "network"
            title: qsTr("Ustawiaj czas z internetu")
            description: page.syncText
            Switch { enabled: TimeDate.canNtp && !TimeDate.busy; checked: TimeDate.ntp; onToggled: (v) => { page.error = ""; TimeDate.setNtp(v) } }
        }
        SettingRow {
            id: manual
            visible: !TimeDate.ntp
            title: qsTr("Data i godzina")
            description: !valid ? qsTr("Wpisz datę jako dzień.miesiąc.rok i godzinę jako 00:00–23:59.") : ""
            readonly property bool valid: TimeDate.validTime(dateField.text, timeField.text)
            function fill() { dateField.text = Qt.formatDate(new Date(), "dd.MM.yyyy"); timeField.text = Qt.formatTime(new Date(), "HH:mm") }
            onVisibleChanged: if (visible) fill()
            Component.onCompleted: fill()
            Connections { target: TimeDate; function onClockChanged() { manual.fill() } }
            TextField { id: dateField; width: 120; onAccepted: apply.go() }
            TextField { id: timeField; width: 72; onAccepted: apply.go() }
            Button {
                id: apply
                text: qsTr("Ustaw"); kind: "accent"; enabled: manual.valid && !TimeDate.busy
                function go() { if (!enabled) return; page.error = ""; TimeDate.setTime(dateField.text, timeField.text) }
                onClicked: go()
            }
        }
    }

    Section {
        title: qsTr("Strefa czasowa")
        visible: TimeDate.available
        SettingRow {
            icon: "language"
            title: page.zoneInfo(TimeDate.timezone).label
            description: page.zoneInfo(TimeDate.timezone).detail
            Button { visible: page.zone !== ""; text: qsTr("Anuluj"); enabled: !TimeDate.busy; onClicked: page.zone = "" }
            Button {
                visible: page.zone !== ""
                text: TimeDate.busy ? qsTr("Zmienianie…") : qsTr("Zmień na: ") + page.zoneInfo(page.zone).label
                kind: "accent"; enabled: !TimeDate.busy
                onClicked: { page.error = ""; TimeDate.setTimezone(page.zone) }
            }
        }
        CardBlock {
            TextField { id: search; width: parent.width; placeholder: qsTr("Szukaj miasta albo strefy") }
            SelectList {
                width: parent.width; height: 300
                current: page.zone || TimeDate.timezone
                emptyText: qsTr("Nic nie pasuje")
                model: {
                    const words = TimeDate.fold(search.text).split(" ").filter(w => w !== "")
                    return page.zones.filter(z => words.every(w => z.key.indexOf(w) >= 0))
                }
                onSelected: (id) => { if (!TimeDate.busy) page.zone = id === TimeDate.timezone ? "" : id }
            }
        }
    }
}
