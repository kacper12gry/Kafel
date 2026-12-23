import QtQuick
import Kafel.Core
import Kafel.Ui

// Słaba bateria (tylko na baterii, nie przy ładowarce):
//  - 15%: dymek, raz na rozładowanie – także przy „Nie przeszkadzaj”,
//  - 5%: okno z odliczaniem i uśpienie albo hibernacja (Ustawienia → Blokada i zasilanie; bez niego samo ostrzeżenie).
// UPower robi to samo dopiero przy ok. 2% i bez ostrzeżenia – zostaje jako ostatnia deska ratunku.
Dialog {
    id: bat
    property var shell
    readonly property int lowAt: 15           // od tego poziomu ikona w zasobniku jest czerwona
    readonly property int criticalAt: 5
    readonly property int graceSeconds: 60
    readonly property string level: !SysStatus.hasBattery || !SysStatus.discharging ? "ok"
                                  : SysStatus.batteryPercent <= criticalAt ? "critical"
                                  : SysStatus.batteryPercent <= lowAt ? "low" : "ok"
    property bool warned: false               // dymek już był w tym rozładowaniu
    property bool dismissed: false            // okno zamknięte przez użytkownika (do ładowarki albo wybudzenia)
    property int secondsLeft: graceSeconds
    // usypia tylko sesja, która naprawdę zarządza komputerem (nie Kafel w oknie na innym pulpicie)
    readonly property bool willSleep: SystemConfig.power.criticalAction !== "nothing" && Launcher.session
    readonly property bool hibernates: SystemConfig.power.criticalAction === "hibernate" && PowerControl.canHibernate

    onLevelChanged: evaluate()
    Component.onCompleted: evaluate()
    function evaluate() {
        if (!SysStatus.discharging) { warned = false; dismissed = false }
        if (level !== "critical") secondsLeft = graceSeconds
        if (level === "low" && !warned) {
            warned = true
            shell.toast(qsTr("Słaba bateria: %1%").arg(SysStatus.batteryPercent), qsTr("Podłącz ładowarkę."), true)
            if (SystemConfig.notifications.sounds) Sounds.play("dialog-warning")
        } else if (level === "critical") {
            warned = true
        }
    }
    Connections {
        target: SysStatus
        function onBatteryChanged() { bat.evaluate() }
    }
    // po wybudzeniu dalej prawie pusta: nowe pełne odliczanie (czas na zapisanie pracy i ładowarkę)
    Connections {
        target: SessionEvents
        function onResumed() { bat.dismissed = false; bat.secondsLeft = bat.graceSeconds; SysStatus.refresh() }
    }
    Timer {
        interval: ShellKeys.minuteMs() / 60
        repeat: true
        running: bat.level === "critical" && !bat.dismissed && bat.willSleep
        onTriggered: {
            if (!ScreenPower.seatActive()) return     // widoczna jest inna konsola: tam nie widać ostrzeżenia
            if (--bat.secondsLeft > 0) return
            bat.dismissed = true
            shell.sleepNow(SystemConfig.power.criticalAction, false)
        }
    }

    visible: level === "critical" && !dismissed && !shell.locked
    width: 440
    x: (parent.width - width) / 2
    y: parent.height * 0.3
    danger: true
    title: qsTr("Bateria prawie pusta: %1%").arg(SysStatus.batteryPercent)
    text: willSleep ? (hibernates ? qsTr("Podłącz ładowarkę. Komputer zahibernuje się za %1 s, żeby otwarte programy przetrwały.")
                                  : qsTr("Podłącz ładowarkę. Komputer uśpi się za %1 s, żeby otwarte programy przetrwały.")).arg(secondsLeft)
                    : qsTr("Podłącz ładowarkę i zapisz pracę – komputer może się zaraz wyłączyć.")
    buttons: willSleep ? [{ id: "sleep", label: hibernates ? qsTr("Hibernuj teraz") : qsTr("Uśpij teraz"), kind: "accent" }, { id: "ignore", label: hibernates ? qsTr("Nie hibernuj") : qsTr("Nie usypiaj") }]
                       : [{ id: "ignore", label: qsTr("Rozumiem"), kind: "accent" }]
    onClicked: (id) => { dismissed = true; if (id === "sleep") shell.sleepNow(SystemConfig.power.criticalAction, true) }
}
