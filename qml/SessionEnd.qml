import QtQuick
import Kafel.Core
import Kafel.Ui

// Bezpieczny koniec sesji (Wyloguj, Uruchom ponownie, Zamknij): najpierw prośba o zamknięcie do każdego okna,
// żeby program mógł zapytać o niezapisane zmiany. Dopóki jakieś okno zostaje, w rogu widać listę – karta nie
// zasłania okien ani nie zabiera klawiatury (użytkownik odpowiada w oknie programu). Gdy zamknie się ostatnie,
// akcja wykonuje się sama. Awaryjne wyjścia (Ctrl+Alt+Backspace, kafel --quit) nie przechodzą tędy.
Dialog {
    id: end
    property var shell
    property string action: ""          // "" = nic nie trwa; logout | reboot | poweroff
    property bool forced: false         // ekran blokady, po potwierdzeniu: bez pytań, najwyżej forceMs
    property bool asked: false          // karta widoczna
    property double startedAt: 0
    property double emptyAt: 0          // od kiedy nie ma okien (0 = są)
    property var pids: []
    readonly property int askMs: 800    // programy bez niezapisanych zmian zwykle znikają szybciej
    readonly property int forceMs: 5000
    readonly property int settleMs: 1500   // na zapis ustawień po zamknięciu okna (programy w zasobniku zostają)
    readonly property bool active: action !== ""
    // okna główne; ich dialogi (pytanie o zapis) znikają razem z nimi
    readonly property var remaining: active ? shell.windows.filter(w => w.mapped && !w.parentChrome) : []

    function begin(name, force) {
        if (active) {                   // drugi wybór w trakcie: zmiana zdania (np. Zamknij zamiast Wyloguj)
            action = name; forced = forced || !!force; asked = !forced
            return
        }
        shell.restorer.hold()           // układ okien do przywrócenia – zanim zaczną znikać
        action = name
        forced = !!force
        asked = false
        startedAt = Date.now()
        emptyAt = 0
        var list = remaining.slice()
        pids = list.map(w => w.pid).filter((p, i, a) => p > 0 && a.indexOf(p) === i)
        ScreenSaver.sessionState = 2      // programy śledzące stan sesji (portal) mają sekundę na odpowiedź
        list.forEach(w => w.close())
        if (list.length === 0 && !answersPending()) finish()
    }
    function cancel() { action = ""; asked = false; ScreenSaver.sessionState = 1; shell.restorer.release() }
    function answersPending() { return ScreenSaver.endAnswersPending && Date.now() - startedAt < 1000 }
    function finish() {
        ScreenSaver.sessionState = 3
        var a = action
        action = ""
        asked = false
        Launcher.power(a)
    }
    function tick() {
        var now = Date.now()
        if (remaining.length > 0) {
            emptyAt = 0
            if (forced) { if (now - startedAt > forceMs) finish() }
            else if (now - startedAt > askMs) asked = true
            return
        }
        if (answersPending()) return
        if (emptyAt === 0) emptyAt = now
        if (now - emptyAt > settleMs || !pids.some(p => Launcher.processMemory(p) > 0)) finish()
    }
    Timer { interval: 100; repeat: true; running: end.active; onTriggered: end.tick() }
    Connections {
        target: Launcher
        function onPowerFailed(message) { if (!end.active) ScreenSaver.sessionState = 1 }
    }
    Connections {       // koniec zlecony poza Kaflem (systemctl poweroff)
        target: SessionStore
        function onShutdownStarting(active) { ScreenSaver.sessionState = active ? 3 : 1 }
    }
    onAskedChanged: if (asked) { shell.startOpen = false; shell.closeOverlays() }

    visible: asked && remaining.length > 0 && !shell.locked
    width: Math.min(440, parent.width - 24)
    x: parent.width - width - 12
    y: Math.min(shell.oskTop, parent.height - KTheme.taskbarHeight) - height - 12
    title: action === "logout" ? qsTr("Wylogowanie") : action === "reboot" ? qsTr("Ponowne uruchomienie") : qsTr("Zamykanie komputera")
    text: action === "logout" ? qsTr("Te programy są jeszcze otwarte – mogą mieć niezapisane zmiany. Gdy się zamkną, wylogowanie nastąpi samo.")
          : action === "reboot" ? qsTr("Te programy są jeszcze otwarte – mogą mieć niezapisane zmiany. Gdy się zamkną, komputer uruchomi się ponownie sam.")
          : qsTr("Te programy są jeszcze otwarte – mogą mieć niezapisane zmiany. Gdy się zamkną, komputer wyłączy się sam.")
    buttons: [{ id: "force", label: action === "logout" ? qsTr("Wyloguj mimo to") : action === "reboot" ? qsTr("Uruchom mimo to") : qsTr("Wyłącz mimo to"),
                kind: "danger" },
              { id: "cancel", label: qsTr("Anuluj") }]
    onClicked: (id) => { if (id === "force") finish(); else cancel() }

    Repeater {
        model: end.remaining.slice(0, 5)
        Item {
            id: row
            required property var modelData
            width: parent.width; height: Style.controlHeight + 4
            Image {
                anchors.verticalCenter: parent.verticalCenter; width: 24; height: 24; sourceSize: Qt.size(24, 24)
                source: KTheme.icon((row.modelData ? row.modelData.icon : "") || "application-x-executable")
            }
            Label {
                x: 34; width: parent.width - x - show.width - 8
                anchors.verticalCenter: parent.verticalCenter
                elide: Text.ElideRight; wrapMode: Text.NoWrap
                text: !row.modelData ? "" : row.modelData.title + (row.modelData.unresponsive ? " – " + qsTr("nie odpowiada") : "")
            }
            Button {
                id: show
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Pokaż")
                onClicked: end.shell.activate(row.modelData)
            }
        }
    }
    Label {
        visible: end.remaining.length > 5
        secondary: true
        text: qsTr("…i jeszcze %1").arg(end.remaining.length - 5)
    }
}
