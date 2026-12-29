import QtQuick
import Kafel.Core
import Kafel.Ui

// Co powłoka mówi przez czytnik ekranu (ScreenReader.say): menu, Alt+Tab, ekran Start, blokada, pytania, dymki, wskaźniki.
// Kafel nie zabiera programom klawiatury, więc czytnik nie ma tu fokusu, za którym mógłby iść – każdy stan powłoki to jedno zdanie;
// gdy się zmieni, jest mówione. Programy (także Ustawienia i Pliki) Orca czyta sama. Bez czytnika powiązania są puste.
Item {
    id: narrator
    property var shell
    property var switcher
    property var startScreen
    property var powerMenu
    property var runDialog
    property var clipboardPanel
    property var lockScreen
    property var taskManager
    property var charms
    property var trayFlyout
    property var osd
    property var notes
    property var authDialog
    property var diskPrompt
    property var dialogs: []                // karty pytań: { visible } – po pokazaniu mówi całą treść
    readonly property bool on: ScreenReader.speaking

    function say(text) { if (on && text) ScreenReader.say(text) }
    function place(i, n) { return n > 1 ? ", " + qsTr("%1 z %2").arg(i + 1).arg(n) : "" }
    function plain(text) { return String(text).replace(/<br ?\/?>/g, ". ").replace(/<[^>]*>/g, "").replace(/&lt;/g, "<").replace(/&gt;/g, ">").replace(/&amp;/g, "&") }

    // Napisy i przyciski widoczne w karcie, od góry; pola tekstowe tylko z podpowiedzią – nigdy z tym, co wpisano (hasła)
    function describe(root) {
        const out = []
        function walk(it) {
            if (!it || !it.visible || out.length > 40) return
            if (it.echoMode !== undefined) return
            if (it.input !== undefined && it.placeholder !== undefined) { if (it.placeholder) out.push(it.placeholder); return }
            if (it.tip !== undefined && it.kind !== undefined) { if (it.enabled && (it.text || it.tip)) out.push(qsTr("przycisk %1").arg(it.text || it.tip)); return }
            if (it.textFormat !== undefined && it.text) { const t = it.textFormat === Text.PlainText ? it.text : plain(it.text); if (t !== out[out.length - 1]) out.push(t) }
            for (let i = 0; i < it.children.length; ++i) walk(it.children[i])
        }
        walk(root)
        return out.map(t => t.replace(/[.\s]+$/, "")).join(". ").slice(0, 900)
    }

    // --- menu powłoki i Alt+Tab ---
    readonly property string menuText: {
        const m = on ? shell.openMenu : null
        if (!m) return ""
        const usable = m.items.map((x, i) => i).filter(i => m.usable(i)), it = m.items[m.current]
        return it ? it.label + (it.checked ? ", " + qsTr("zaznaczone") : "") + place(usable.indexOf(m.current), usable.length) : qsTr("Menu")
    }
    onMenuTextChanged: Qt.callLater(sayMenu)
    function sayMenu() { say(menuText) }
    readonly property string switcherText: {
        const w = on && switcher.visible ? shell.switcherList[shell.switcherIndex] : null
        return w ? w.title + (w.minimized ? ", " + qsTr("zminimalizowane") : "") + place(shell.switcherIndex, shell.switcherList.length) : ""
    }
    onSwitcherTextChanged: Qt.callLater(saySwitcher)
    function saySwitcher() { say(switcherText) }

    // --- ekran Start: kafelek pod strzałkami albo wyszukiwanie ---
    readonly property string startText: {
        if (!on || !shell.startOpen || shell.locked) return ""
        if (startScreen.allApps) return startScreen.appsText
        const f = startScreen.kbFocus, t = f ? startScreen.tileItemFor(f.g, f.t) : null
        return t ? t.label + (t.appWindows.length ? ", " + t.windowsLabel(t.appWindows.length) : "") : qsTr("Ekran Start. Strzałki wybierają kafelek, litery szukają.")
    }
    onStartTextChanged: startDelay.restart()
    Timer { id: startDelay; interval: startScreen && startScreen.allApps && startScreen.searchText !== "" ? 450 : 30; onTriggered: narrator.say(narrator.startText) }

    // --- okna powłoki z własnym wyborem ---
    readonly property string powerText: on && powerMenu.opened ? qsTr("Zasilanie") + ": " + powerMenu.actions[powerMenu.current].label + place(powerMenu.current, powerMenu.actions.length) : ""
    onPowerTextChanged: say(powerText)
    readonly property string runText: !on || !runDialog.opened ? "" : runDialog.results[runDialog.current] ? runDialog.results[runDialog.current].name + place(runDialog.current, runDialog.results.length)
                                      : qsTr("Uruchom. Wpisz nazwę aplikacji lub polecenie.")
    onRunTextChanged: runDelay.restart()
    Timer { id: runDelay; interval: 250; onTriggered: narrator.say(narrator.runText) }
    readonly property string clipboardText: {
        if (!on || !clipboardPanel.opened) return ""
        const all = clipboardPanel.entries, e = all[clipboardPanel.current]
        return e ? (e.kind === "image" ? qsTr("Obraz ") + e.size : e.text.slice(0, 200)) + place(clipboardPanel.current, all.length) : qsTr("Schowek jest pusty")
    }
    onClipboardTextChanged: say(clipboardText)
    readonly property string taskText: on && taskManager.opened ? (taskManager.picked ? taskManager.picked.name : qsTr("Menedżer zadań")) : ""
    onTaskTextChanged: say(taskText)

    // --- ekran blokady: godzina i konto, potem wynik hasła; samego hasła nikt nie czyta ---
    readonly property bool locked: on && shell.locked
    onLockedChanged: if (on) say(shell.locked ? qsTr("Ekran zablokowany") + ". " + clock() : qsTr("Odblokowano"))
    readonly property string lockText: !locked ? "" : lockScreen.message ? lockScreen.message : lockScreen.raised ? qsTr("Wpisz hasło, konto %1").arg(Accounts.me.title || "") : ""
    onLockTextChanged: say(lockText)
    readonly property bool caps: on && ShellKeys.capsLock
    onCapsChanged: if (on) say(ShellKeys.capsLock ? qsTr("Caps Lock włączony") : qsTr("Caps Lock wyłączony"))
    readonly property string layout: on && SystemConfig.layoutCodes.length > 1 ? shell.layoutCode : ""
    onLayoutChanged: if (layout) say(qsTr("Układ klawiatury: ") + layout)

    // --- pytania (hasło administratora, nośnik, parowanie, zgody) ---
    Instantiator {
        model: narrator.dialogs
        delegate: QtObject {
            required property var modelData
            readonly property bool shown: narrator.on && modelData.visible
            onShownChanged: if (shown) narrator.asked(modelData)
        }
    }
    property var card: null
    function asked(item) { card = item; cardDelay.restart() }
    Timer { id: cardDelay; interval: 200; onTriggered: if (narrator.card && narrator.card.visible) narrator.say(narrator.describe(narrator.card)) }     // treść i przyciski już ułożone
    readonly property string errorText: !on ? "" : authDialog.opened ? PolkitAgent.error : diskPrompt.opened ? diskPrompt.error : ""
    onErrorTextChanged: say(errorText)

    // --- panele i wskaźniki ---
    readonly property string panel: on ? shell.trayPanel : ""
    onPanelChanged: if (panel) asked(trayFlyout)
    readonly property string side: !on ? "" : charms.pane !== "" ? charms.pane : charms.opened ? "bar" : ""
    onSideChanged: if (side === "bar") say(qsTr("Panel boczny")); else if (side) asked(charms)
    readonly property string osdText: on && shell.osdKind !== "" ? osd.spoken : ""
    onOsdTextChanged: osdDelay.restart()
    Timer { id: osdDelay; interval: 200; onTriggered: narrator.say(narrator.osdText) }

    // --- dymki: na zablokowanym ekranie tyle, ile pokazuje blokada (Ustawienia → Powiadomienia) ---
    Connections {
        target: narrator.on ? narrator.notes.toasts : null
        function onRowsInserted(parent, first) {
            const n = narrator.notes.toasts.get(first), kind = SystemConfig.notifications.lock
            if (!narrator.shell.locked || kind === "all") narrator.say((n.app && n.app !== "Kafel" ? n.app + ": " : "") + narrator.plain(n.summary) + (n.body ? ". " + narrator.plain(n.body) : ""))
            else narrator.say(kind === "apps" ? qsTr("Nowe powiadomienie: %1").arg(n.app) : qsTr("Nowe powiadomienie"))
        }
    }

    // --- pulpity i to, co ma klawiaturę w samej powłoce (przyciski okien dialogowych, panele) ---
    readonly property int workspace: shell.currentWorkspace
    onWorkspaceChanged: Qt.callLater(sayWorkspace)
    function sayWorkspace() { say(qsTr("Pulpit %1").arg(workspace + 1) + ", " + (shell.activeWindow && !shell.activeWindow.minimized ? shell.activeWindow.title : qsTr("bez okien"))) }

    readonly property var control: {
        const f = on ? shell.activeFocusItem : null
        if (!f) return null
        const named = f.Accessible.name !== ""
        return named && f.echoMode === undefined ? f : null
    }
    readonly property string stateText: !control ? "" : control.Accessible.checkable ? (control.Accessible.checked ? qsTr("włączone") : qsTr("wyłączone"))
                                       : control.ratio !== undefined ? Math.round(control.ratio * 100) + "%" : ""
    property var lastControl: null
    onControlChanged: Qt.callLater(sayControl)
    onStateTextChanged: Qt.callLater(sayControl)
    function sayControl() {
        const c = control
        if (!c) { lastControl = null; return }
        if (c === lastControl) { say(stateText); return }
        lastControl = c
        const role = ({ [Accessible.Button]: qsTr("przycisk"), [Accessible.CheckBox]: qsTr("przełącznik"), [Accessible.Slider]: qsTr("suwak"),
                        [Accessible.ComboBox]: qsTr("lista"), [Accessible.RadioButton]: qsTr("opcja") })[c.Accessible.role] || ""
        say([c.Accessible.name, role, stateText].filter(x => x).join(", "))
    }

    // --- na życzenie (skrót „readStatus”) i po uruchomieniu czytnika ---
    function clock() { const now = new Date(); return Qt.formatTime(now, SystemConfig.timeFormat) + ", " + Qt.locale().toString(now, qsTr("dddd, d MMMM")) }
    function status() {
        const net = SysStatus.networkKind
        return [clock(), SysStatus.hasBattery ? qsTr("Bateria %1%").arg(SysStatus.batteryPercent) + (SysStatus.charging ? ", " + qsTr("ładowanie") : "")
                         + (SysStatus.discharging && SysStatus.batteryTime ? ", " + qsTr("Zostało około %1").arg(SysStatus.batteryTime) : "") : "",
                net === "none" ? qsTr("Brak sieci") : net === "wifi" ? "Wi-Fi: " + SysStatus.networkName : qsTr("Sieć przewodowa"),
                shell.unread > 0 ? qsTr("%n nowe powiadomienie", "", shell.unread) : ""].filter(x => x).join(". ")
    }
    Connections {
        target: ScreenReader
        function onMissing() { narrator.shell.toast(qsTr("Czytnik ekranu nie jest zainstalowany"), qsTr("Zainstaluj program Orca (pakiet „orca”) i włącz go jeszcze raz."), true) }
        function onFailed() { narrator.shell.toast(qsTr("Czytnik ekranu nie działa"), qsTr("Orca kończy się zaraz po uruchomieniu."), true) }
    }
}
