import QtQuick
import Kafel.Core
import Kafel.Ui

// Uśpienie, pokrywa i przycisk zasilania, automatyczna blokada i wygaszanie ekranu po bezczynności.
Item {
    id: idle
    property var shell
    property var powerMenu
    property var lockScreen

    // Hibernacja, której system nie umie (zmienione ustawienie, dysk wymiany wyjęty), staje się zwykłym uśpieniem.
    function sleepNow(kind, interactive) {
        powerMenu.close()
        if (kind === "hibernate" && PowerControl.canHibernate) Launcher.power("hibernate", interactive)
        else Launcher.power(SystemConfig.power.hibernateAfterSleep && PowerControl.canSuspendThenHibernate ? "suspend-then-hibernate" : "suspend", interactive)
    }
    Binding { target: ShellKeys; property: "powerKeys"; value: Launcher.session }
    Connections {
        target: ShellKeys
        function onPowerKey(name) {
            const what = name === "sleep" ? "suspend" : name === "hibernate" ? "hibernate" : SystemConfig.power.powerButton
            if (powerMenu.opened) { powerMenu.close(); return }
            // za blokadą programy nie zapytają o zapis – pyta ekran blokady, jak przy jego przycisku „Zamknij”
            if (what === "poweroff" && shell.locked) { lockScreen.raise(); lockScreen.power(what) }
            else if (what !== "nothing") shell.powerAction(what)
        }
    }
    // Pokrywa: działa tylko, gdy nie ma innego monitora – także gdy odłączono go już po zamknięciu. Po wybudzeniu
    // z wciąż zamkniętą pokrywą (komputer obudziło coś innego) usypia jeszcze raz.
    readonly property bool lidActs: PowerControl.lidClosed && !PowerControl.docked
    onLidActsChanged: {
        if (lidActs) { lidTimer.interval = 1000; lidTimer.restart(); return }
        lidTimer.stop()
        if (!PowerControl.lidClosed) { ShellKeys.resetIdle(); ScreenPower.unblank() }
    }
    Connections {       // otwarta pokrywa to znak, że ktoś siada do komputera – także z drugim monitorem
        target: PowerControl
        function onLidChanged() { if (!PowerControl.lidClosed) { ShellKeys.resetIdle(); ScreenPower.unblank() } }
    }
    Timer {
        id: lidTimer
        interval: 1000
        onTriggered: {
            // przełącznik, który nie zgłosił otwarcia: ktoś używa komputera
            if (!lidActs || !ScreenPower.seatActive() || (interval > 1000 && ShellKeys.idleMs() < interval - 3000)) return
            const what = SystemConfig.power.lidAction
            if (what === "lock") { shell.lock(); ScreenPower.blank() }
            else if (what !== "nothing") sleepNow(what, false)
        }
    }
    // Uśpienie po bezczynności: osobny czas na baterii. sleepFrom – od kiedy najwcześniej liczyć: koniec wstrzymania,
    // zmiana zasilania, poprzednia próba (nieudana nie powtarza się co chwilę).
    readonly property int sleepMinutes: SysStatus.discharging ? SystemConfig.power.sleepBattery : SystemConfig.power.sleepAc
    property double sleepFrom: 0
    onSleepMinutesChanged: sleepFrom = Date.now()
    Timer {
        interval: Math.min(5000, ShellKeys.minuteMs() / 4)
        running: sleepMinutes > 0 && Launcher.session
        repeat: true
        onTriggered: {
            if (shell.idleInhibitors.length || ScreenSaver.sleepApps.length || Media.playing || !ScreenPower.seatActive()) sleepFrom = Date.now()
            else if (Math.min(ShellKeys.idleMs(), Date.now() - sleepFrom) >= sleepMinutes * ShellKeys.minuteMs()) {
                sleepFrom = Date.now()
                PowerControl.askIdleSleep()
            }
        }
    }
    Connections { target: PowerControl; function onIdleSleepAllowed() { console.info("kafel: uśpienie po bezczynności"); sleepNow("suspend", false) } }
    // automatyczna blokada po bezczynności
    Timer {
        interval: 5000
        running: SystemConfig.lockMinutes > 0 && !shell.locked
        repeat: true
        onTriggered: {
            // wstrzymanie liczy się jak aktywność: po jego końcu pełny czas do blokady od nowa
            if (shell.idleInhibitors.length) ShellKeys.resetIdle()
            else if (ShellKeys.idleMs() >= SystemConfig.lockMinutes * ShellKeys.minuteMs()) shell.lock()
        }
    }
    Binding { target: ScreenSaver; property: "locked"; value: shell.locked }
    // Wygaszanie ekranu: po czasie z Ustawień (programy wstrzymujące blokadę wstrzymują też wygaszenie), a na
    // ekranie blokady po minucie bez ruchu – licząc od zablokowania, nie od ostatniej aktywności przed nim.
    readonly property int blankAfterMs: (shell.locked ? 1 : SystemConfig.blankMinutes) * ShellKeys.minuteMs()
    function blankIdleMs() { var i = ShellKeys.idleMs(); return shell.locked ? Math.min(i, Date.now() - shell.lockedAt) : i }
    Timer {
        interval: ScreenPower.blanked ? 250 : 2000
        running: true
        repeat: true
        onTriggered: {
            if (ScreenPower.blanked) {
                // tryb KMS budzi się sam (wejście); w oknie/testach – po każdej aktywności widzianej przez ShellKeys
                if (!ScreenPower.hardware && ShellKeys.idleMs() < 1000) ScreenPower.unblank()
                return
            }
            if (!shell.locked && (SystemConfig.blankMinutes === 0 || shell.idleInhibitors.length)) return
            if (blankIdleMs() >= blankAfterMs) ScreenPower.blank()
        }
    }
    Connections {
        target: SessionEvents
        function onLockRequested() { shell.lock() }
        // logind czeka z uśpieniem, aż ekran blokady będzie na ekranie (SessionEvents)
        function onAboutToSleep() {
            if (SystemConfig.lockOnSleep) shell.lock()
            SessionEvents.sleepReady(shell.locked)
        }
        // wybudzenie to aktywność: bez tego bezczynność sprzed snu uśpiłaby komputer od razu
        function onResumed() {
            ShellKeys.resetIdle()
            sleepFrom = Date.now()
            if (lidActs) { lidTimer.interval = 15000; lidTimer.restart() }
            else ScreenPower.unblank()
            PowerControl.refresh()
        }
    }
    Connections {
        target: Launcher
        function onPowerFailed(message) { shell.toast(qsTr("Nie udało się wykonać polecenia zasilania"), message) }
        function onLaunchFailed(name, reason) { shell.toast(qsTr("Nie udało się uruchomić: %1").arg(name), reason) }
    }
    Connections {
        target: ScreenSaver
        function onLockRequested() { shell.lock() }
    }
}
