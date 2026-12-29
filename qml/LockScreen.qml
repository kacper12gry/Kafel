import QtQuick
import Kafel.Core
import Kafel.Ui

// Ekran blokady w dwóch warstwach (jak w Windows 8.1):
//  - kurtyna: tapeta, duży zegar, data, stan (bateria, sieć, liczba powiadomień – bez treści);
//    dowolny klawisz, kliknięcie albo przesunięcie w górę ją podnosi (pierwsza litera trafia do hasła),
//  - logowanie: konto, hasło (PAM), ostrzeżenie o Caps Lock, układ klawiatury, przyciski zasilania.
// Po 30 s bez ruchu kurtyna wraca, a wpisane hasło znika.
Rectangle {
    id: lock
    readonly property int typedLength: pass.text.length      // dla testów: ile znaków jest w polu hasła
    property var shell
    property string message: ""
    property int failures: 0
    property bool raised: false            // kurtyna podniesiona (widać logowanie)
    property string confirmPower: ""       // reboot | poweroff przy otwartych programach: czeka na potwierdzenie

    color: "black"
    visible: shell.locked

    onVisibleChanged: {
        pass.text = ""; message = ""; failures = 0
        raised = false; confirmPower = ""
        fingerTries = 0
        refreshNotes()
        if (visible) { catcher.forceActiveFocus(); if (Launcher.session) Fingerprint.refresh() }
        else { idle.stop(); Fingerprint.stop() }      // licznik działający dalej zabrałby potem klawiaturę oknu
    }

    // Odblokowanie palcem: czytnik zajmujemy tylko, gdy tę blokadę widać – na innej konsoli potrzebuje go ekran logowania
    property int fingerTries: 0
    property bool asleep: false
    readonly property bool fingerWanted: visible && !asleep && Launcher.session && SystemConfig.power.fingerprint && fingerTries < 5
    Timer {
        interval: 700; repeat: true; triggeredOnStart: true
        running: lock.visible && Fingerprint.available
        onTriggered: lock.fingerWanted && ScreenPower.seatActive() ? Fingerprint.verify() : Fingerprint.stop()
    }
    Connections {
        target: Fingerprint
        function onMatched() { if (lock.fingerWanted) { ScreenPower.unblank(); ShellKeys.resetIdle(); lock.shell.unlock() } }
        function onRejected() {
            lock.fingerTries++
            lock.raise()
            lock.message = lock.fingerTries < 5 ? qsTr("Nie rozpoznano palca") : qsTr("Nie rozpoznano palca. Wpisz hasło.")
            if (lock.fingerTries >= 5) Fingerprint.stop()
        }
    }
    Connections {
        target: SessionEvents
        function onAboutToSleep() { lock.asleep = true; Fingerprint.stop() }
        function onResumed() { lock.asleep = false }
    }

    // Klawiatura należy do ekranu blokady, dopóki go widać: gdy zabierze ją cokolwiek (okno otwarte za blokadą, drugi
    // monitor), wraca tutaj – hasło nie może trafić do programu.
    function holdKeyboard() {
        if (!visible || Authenticator.busy) return
        if (!shell.active && shell.hosts.some(h => h.active)) shell.requestActivate()
        for (let i = shell.activeFocusItem; i; i = i.parent) if (i === lock) return
        if (raised) pass.forceActiveFocus()
        else catcher.forceActiveFocus()
    }
    Connections {
        target: lock.shell
        enabled: lock.visible
        function onActiveFocusItemChanged() { Qt.callLater(lock.holdKeyboard) }
        function onActiveChanged() { Qt.callLater(lock.holdKeyboard) }
    }

    // Powiadomienia od zablokowania (Ustawienia → Powiadomienia): domyślnie sama liczba w wierszu stanu
    readonly property string noteKind: SystemConfig.notifications.lock
    property var noteCards: []
    function refreshNotes() { noteCards = visible && noteKind !== "count" ? shell.noteCenter.lockNotes(shell.lockedAt, noteKind) : [] }
    onNoteKindChanged: refreshNotes()
    Connections {
        target: lock.shell.noteCenter.notificationHistory
        enabled: lock.visible
        function onRowsInserted() { Qt.callLater(lock.refreshNotes) }
        function onRowsRemoved() { Qt.callLater(lock.refreshNotes) }
    }

    function raise() {
        if (raised) return
        raised = true
        idle.restart()
        pass.forceActiveFocus()
    }
    function lower() {
        if (!visible) return
        raised = false; confirmPower = ""
        pass.text = ""; message = ""
        catcher.forceActiveFocus()
    }
    // Programów nie widać (i nie ma ich nazw – prywatność), więc nie mogą zapytać o zapis: pytamy tutaj.
    function power(action) {
        if (action !== "suspend" && action !== "hibernate" && action !== "switch" && confirmPower !== action && shell.windows.some(w => w.mapped)) confirmPower = action
        else { confirmPower = ""; shell.powerAction(action) }
    }
    function activity() { if (raised) idle.restart() }
    Timer { id: idle; interval: 30000; onTriggered: if (!Authenticator.busy) lock.lower() }

    Wallpaper {
        anchors.fill: parent
        image: lock.shell.settings.wallpaper || ""
    }
    // przyciemnienie: mocniejsze przy logowaniu, żeby pole hasła było czytelne na każdej tapecie
    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: lock.raised ? 0.55 : 0.25
        Behavior on opacity { NumberAnimation { duration: Style.ms(250) } }
    }

    // klawisze, zanim kurtyna się podniesie
    Item {
        id: catcher
        focus: true
        Keys.onPressed: (e) => {
            if (e.key === Qt.Key_Escape || e.key === Qt.Key_CapsLock || e.key === Qt.Key_Shift || e.key === Qt.Key_Control
                || e.key === Qt.Key_Alt || e.key === Qt.Key_Meta || e.key === Qt.Key_Super_L) { e.accepted = true; return }
            lock.raise()
            if (e.text.length === 1 && e.text >= " ") { pass.text = e.text; pass.cursorPosition = 1 }
            e.accepted = true
        }
    }

    // mysz i dotyk: kliknięcie albo przeciągnięcie w górę podnosi kurtynę; nic nie przechodzi pod spód
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        property real startY: 0
        onPressed: (m) => startY = m.y
        onPositionChanged: (m) => {
            lock.activity()
            if (!lock.raised && pressed) curtain.drag = Math.min(0, m.y - startY)
        }
        onReleased: (m) => {
            const moved = startY - m.y
            curtain.drag = 0
            if (!lock.raised && (moved > 80 || Math.abs(moved) < 10)) lock.raise()
            else if (lock.raised) pass.forceActiveFocus()
        }
        onWheel: (w) => w.accepted = true
    }

    MinuteClock { id: clock; active: lock.visible }

    // ---------- kurtyna ----------
    Item {
        id: curtain
        width: parent.width; height: parent.height
        property real drag: 0
        y: lock.raised ? -height : drag
        opacity: lock.raised ? 0 : 1
        Behavior on y { enabled: curtain.drag === 0; NumberAnimation { duration: Style.ms(320); easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation { duration: Style.ms(320) } }

        Column {
            anchors.left: parent.left
            anchors.leftMargin: Math.min(90, parent.width * 0.06)
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 90
            spacing: 2
            Text {
                text: Qt.formatTime(clock.now, SystemConfig.timeFormat)
                color: "white"; font.family: KTheme.font; font.pixelSize: Math.min(120, lock.height * 0.16); font.weight: Font.Light
            }
            Text {
                text: Qt.locale().toString(clock.now, qsTr("dddd, d MMMM"))
                color: Qt.rgba(1, 1, 1, 0.9); font.family: KTheme.font; font.pixelSize: 30; font.weight: Font.Light
            }
            // stan – bez treści powiadomień (ekran może widzieć ktoś obcy)
            Row {
                topPadding: 14
                spacing: 22
                Text {
                    visible: SysStatus.hasBattery
                    text: qsTr("Bateria %1%").arg(SysStatus.batteryPercent) + (SysStatus.charging ? " · " + qsTr("ładowanie") : "")
                          + (SysStatus.discharging && SysStatus.batteryTime ? " · " + SysStatus.batteryTime : "")
                    color: SysStatus.batteryPercent <= 15 && !SysStatus.charging ? "#ffb3ad" : Qt.rgba(1, 1, 1, 0.85)
                    font.family: KTheme.font; font.pixelSize: 15
                }
                Text {
                    visible: SysStatus.networkKind !== "none"
                    textFormat: Text.PlainText
                    text: SysStatus.networkKind === "wifi" ? "Wi-Fi: " + SysStatus.networkName : qsTr("Sieć przewodowa")
                    color: Qt.rgba(1, 1, 1, 0.85); font.family: KTheme.font; font.pixelSize: 15
                }
                Text {
                    visible: lock.shell.unread > 0
                    text: qsTr("%n nowe powiadomienie", "", lock.shell.unread)
                    color: Qt.rgba(1, 1, 1, 0.85); font.family: KTheme.font; font.pixelSize: 15
                }
            }
        }
        // bez przycisków i kliknięć: powiadomienie otworzy się z dymka po odblokowaniu
        Column {
            id: notesColumn
            readonly property int room: Math.max(1, Math.floor((parent.height - 120) / 100))
            anchors.right: parent.right
            anchors.rightMargin: Math.min(90, parent.width * 0.06)
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8
            Repeater {
                model: lock.noteCards.slice(0, Math.min(5, notesColumn.room))
                Rectangle {
                    id: card
                    required property var modelData
                    width: Math.min(340, curtain.width * 0.4)
                    height: Math.max(56, cardText.implicitHeight + 20)
                    color: Qt.rgba(0, 0, 0, 0.55)
                    border.color: Qt.rgba(1, 1, 1, 0.25)
                    Image {
                        id: cardIcon
                        x: 12; y: 12; width: 32; height: 32
                        visible: status === Image.Ready
                        sourceSize: card.modelData.picture ? undefined : Qt.size(32, 32)
                        fillMode: Image.PreserveAspectFit
                        source: card.modelData.picture || (card.modelData.icon ? KTheme.icon(card.modelData.icon) : "")
                        smooth: true; mipmap: true
                    }
                    Column {
                        id: cardText
                        x: cardIcon.visible ? 56 : 14; y: 10
                        width: parent.width - x - 12
                        spacing: 2
                        readonly property bool full: card.modelData.summary !== "" || card.modelData.body !== ""
                        Text {
                            width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText
                            text: card.modelData.app + " · " + Qt.formatTime(new Date(card.modelData.when), SystemConfig.timeFormat)
                            color: Qt.rgba(1, 1, 1, cardText.full ? 0.7 : 1); font.family: KTheme.font; font.pixelSize: cardText.full ? 12 : 14
                        }
                        Text {
                            width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText; maximumLineCount: 1
                            visible: text !== ""
                            text: cardText.full ? card.modelData.summary : qsTr("%n nowe powiadomienie", "", card.modelData.count)
                            color: Qt.rgba(1, 1, 1, cardText.full ? 1 : 0.8); font.family: KTheme.font; font.pixelSize: cardText.full ? 14 : 13
                            font.weight: cardText.full ? Font.DemiBold : Font.Normal
                        }
                        Text {
                            width: parent.width; elide: Text.ElideRight; textFormat: Text.StyledText; maximumLineCount: 2; wrapMode: Text.Wrap
                            visible: text !== ""
                            text: card.modelData.body; linkColor: color
                            color: Qt.rgba(1, 1, 1, 0.85); font.family: KTheme.font; font.pixelSize: 13
                        }
                    }
                }
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 28
            text: qsTr("Kliknij, przesuń w górę albo zacznij pisać, aby odblokować")
            color: Qt.rgba(1, 1, 1, 0.6); font.family: KTheme.font; font.pixelSize: 13
        }
    }

    // ---------- logowanie ----------
    Item {
        id: login
        anchors.fill: parent
        opacity: lock.raised ? 1 : 0
        visible: opacity > 0
        enabled: lock.raised
        Behavior on opacity { NumberAnimation { duration: Style.ms(250) } }

        Column {
            id: box
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            // klawiatura ekranowa (tryb tabletu): pole hasła nad nią
            anchors.verticalCenterOffset: lock.shell.oskShown
                                          ? Math.min(-30, (lock.height - lock.shell.oskHeight) / 2 - lock.height / 2)
                                          : -30
            Behavior on anchors.verticalCenterOffset { NumberAnimation { duration: Style.ms(180); easing.type: Easing.OutCubic } }
            spacing: 14
            width: 340

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 128; height: 128; radius: 64
                color: Qt.rgba(1, 1, 1, 0.16)
                clip: true
                CharmIcon { anchors.centerIn: parent; width: 64; height: 64; name: "user"; visible: !avatar.visible }
                Image {
                    id: avatar
                    anchors.fill: parent
                    visible: status === Image.Ready
                    fillMode: Image.PreserveAspectCrop
                    source: lock.shell.avatarSource
                }
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                textFormat: Text.PlainText
                text: Accounts.me.title
                color: "white"; font.family: KTheme.font; font.pixelSize: 26
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Zablokowano")
                color: Qt.rgba(1, 1, 1, 0.7); font.family: KTheme.font; font.pixelSize: 14
            }
            Item { width: 1; height: 4 }
            Rectangle {
                id: field
                width: parent.width; height: 44
                color: Qt.rgba(1, 1, 1, 0.94)
                border.width: 2
                border.color: lock.message !== "" ? "#e0605a" : pass.activeFocus ? KTheme.accentLight : "transparent"
                opacity: Authenticator.busy ? 0.6 : 1
                TextInput {
                    id: pass
                    anchors.fill: parent
                    anchors.leftMargin: 12; anchors.rightMargin: 96
                    verticalAlignment: TextInput.AlignVCenter
                    echoMode: TextInput.Password
                    passwordCharacter: "●"
                    color: "#111"
                    selectionColor: KTheme.accent
                    font.family: KTheme.font; font.pixelSize: 18
                    enabled: !Authenticator.busy
                    clip: true
                    onAccepted: lock.submit()
                    onTextEdited: lock.message = ""
                    onTextChanged: lock.activity()          // także z klawiatury ekranowej
                    // Esc: najpierw czyści hasło, potem opuszcza kurtynę
                    Keys.onEscapePressed: { if (text !== "" || lock.message !== "") { text = ""; lock.message = "" } else lock.lower() }
                    Text {
                        visible: pass.text === "" && !pass.preeditText
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Hasło"); color: "#777"; font: pass.font
                    }
                }
                // układ klawiatury (hasło wpisane w złym układzie to częsta pułapka)
                Text {
                    anchors.right: go.left; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
                    visible: SystemConfig.layoutCodes.length > 1
                    text: lock.shell.layoutCode
                    color: "#555"; font.family: KTheme.font; font.pixelSize: 12; font.bold: true
                }
                Rectangle {
                    id: go
                    anchors.right: parent.right; width: 44; height: parent.height
                    color: goArea.containsMouse ? Qt.lighter(KTheme.accent, 1.2) : KTheme.accent
                    Text { anchors.centerIn: parent; text: "→"; color: "white"; font.pixelSize: 22 }
                    MouseArea { id: goArea; anchors.fill: parent; hoverEnabled: true; onClicked: lock.submit() }
                }
                SequentialAnimation on x {
                    id: shake
                    running: false
                    NumberAnimation { to: -12; duration: Style.ms(50) }
                    NumberAnimation { to: 12; duration: Style.ms(70) }
                    NumberAnimation { to: -8; duration: Style.ms(60) }
                    NumberAnimation { to: 0; duration: Style.ms(50) }
                }
            }
            Text {
                width: parent.width
                visible: ShellKeys.capsLock
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Caps Lock jest włączony")
                color: "#ffd27a"; font.family: KTheme.font; font.pixelSize: 14
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                text: !Authenticator.available ? qsTr("Uwierzytelnianie niedostępne (brak PAM)")
                      : Authenticator.busy ? qsTr("Sprawdzanie…") : lock.message || (Fingerprint.verifying ? qsTr("albo przyłóż palec do czytnika") : "")
                color: Authenticator.busy || (lock.message === "" && Authenticator.available) ? Qt.rgba(1, 1, 1, 0.8) : "#ffb3ad"
                font.family: KTheme.font; font.pixelSize: 15
                height: Math.max(20, implicitHeight)
            }
        }

        // zasilanie (jak w Windows: także na zablokowanym ekranie)
        Row {
            id: powerRow
            anchors.right: parent.right; anchors.bottom: parent.bottom
            anchors.margins: 28
            spacing: 8
            Repeater {
                model: lock.confirmPower === "" ? (Accounts.canGreet && Launcher.session ? [["switch", qsTr("Zmień użytkownika")]] : []).concat([["suspend", qsTr("Uśpij")]], PowerControl.canHibernate ? [["hibernate", qsTr("Hibernuj")]] : [], [["reboot", qsTr("Uruchom ponownie")], ["poweroff", qsTr("Zamknij", "zasilanie")]])
                     : [[lock.confirmPower, lock.confirmPower === "reboot" ? qsTr("Uruchom ponownie mimo to") : qsTr("Zamknij mimo to")], ["", qsTr("Anuluj")]]
                Rectangle {
                    required property var modelData
                    width: pt.implicitWidth + 28; height: 34
                    color: pa.containsMouse ? Qt.rgba(1, 1, 1, 0.22) : Qt.rgba(1, 1, 1, 0.1)
                    border.color: Qt.rgba(1, 1, 1, 0.35)
                    Text { id: pt; anchors.centerIn: parent; text: parent.modelData[1]; color: "white"; font.family: KTheme.font; font.pixelSize: 13 }
                    MouseArea { id: pa; anchors.fill: parent; hoverEnabled: true; onClicked: { if (parent.modelData[0]) lock.power(parent.modelData[0]); else lock.confirmPower = "" } }
                }
            }
        }
    }

    Text {
        visible: lock.raised && lock.confirmPower !== ""
        anchors.right: parent.right; anchors.rightMargin: 28
        anchors.bottom: parent.bottom; anchors.bottomMargin: 74
        text: qsTr("Są otwarte programy – niezapisane zmiany przepadną.")
        color: "white"; font.family: KTheme.font; font.pixelSize: 15
    }

    function submit() {
        if (Authenticator.busy || pass.text === "") return
        idle.stop()
        Authenticator.authenticate(pass.text)
    }
    Connections {
        target: Authenticator
        function onFinished(ok) {
            if (!lock.visible) return
            if (ok) { pass.text = ""; lock.failures = 0; lock.shell.unlock(); return }
            lock.failures++
            lock.message = lock.failures < 2 ? qsTr("Nieprawidłowe hasło")
                : SystemConfig.layoutCodes.length > 1 ? qsTr("Nieprawidłowe hasło. Sprawdź Caps Lock i układ klawiatury (%1).").arg(lock.shell.layoutCode)
                : qsTr("Nieprawidłowe hasło. Sprawdź Caps Lock.")
            pass.text = ""
            shake.restart()
            pass.forceActiveFocus()
            idle.restart()
        }
    }
}
