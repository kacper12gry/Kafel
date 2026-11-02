import QtQuick
import Kafel.Core

// Ekran blokady: zegar, konto i pole hasła (uwierzytelnianie przez PAM).
Rectangle {
    id: lock
    property var shell
    property string message: ""

    color: Qt.darker(KTheme.accent, 3.2)
    visible: shell.locked

    // blokuje mysz dla wszystkiego pod spodem
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        onClicked: pass.forceActiveFocus()
        onWheel: (w) => w.accepted = true
    }

    onVisibleChanged: if (visible) { pass.text = ""; message = ""; pass.forceActiveFocus() }

    MinuteClock { id: clock; active: lock.visible }

    Column {
        anchors.left: parent.left
        anchors.leftMargin: 90
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 110
        spacing: 2
        Text {
            text: Qt.formatTime(clock.now, "HH:mm")
            color: "white"; font.family: KTheme.font; font.pixelSize: 110; font.weight: Font.Light
        }
        Text {
            text: Qt.locale().toString(clock.now, "dddd, d MMMM")
            color: Qt.rgba(1, 1, 1, 0.85); font.family: KTheme.font; font.pixelSize: 30; font.weight: Font.Light
        }
    }

    // konto + hasło (po prawej / środku)
    Column {
        id: box
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: -40
        spacing: 16
        width: 320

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
                source: lock.shell.avatarPath ? "file://" + lock.shell.avatarPath : ""
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: SysInfo.fullName || SysInfo.userName
            color: "white"; font.family: KTheme.font; font.pixelSize: 26
        }
        Rectangle {
            id: field
            width: parent.width; height: 44
            color: Qt.rgba(1, 1, 1, 0.92)
            border.width: 2
            border.color: lock.message !== "" ? "#e0605a" : "transparent"
            opacity: Authenticator.busy ? 0.6 : 1
            TextInput {
                id: pass
                anchors.fill: parent
                anchors.leftMargin: 12; anchors.rightMargin: 52
                verticalAlignment: TextInput.AlignVCenter
                echoMode: TextInput.Password
                passwordCharacter: "●"
                color: "#111"
                font.family: KTheme.font; font.pixelSize: 18
                enabled: !Authenticator.busy
                clip: true
                onAccepted: lock.submit()
                onTextEdited: lock.message = ""
                Keys.onEscapePressed: { text = ""; lock.message = "" }
                Text {
                    visible: pass.text === "" && !pass.preeditText
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Hasło"; color: "#777"; font: pass.font
                }
            }
            Rectangle {
                anchors.right: parent.right; width: 44; height: parent.height
                color: goArea.containsMouse ? Qt.lighter(KTheme.accent, 1.2) : KTheme.accent
                Text { anchors.centerIn: parent; text: "→"; color: "white"; font.pixelSize: 22 }
                MouseArea { id: goArea; anchors.fill: parent; hoverEnabled: true; onClicked: lock.submit() }
            }
            SequentialAnimation on x {
                id: shake
                running: false
                NumberAnimation { to: -12; duration: 50 }
                NumberAnimation { to: 12; duration: 70 }
                NumberAnimation { to: -8; duration: 60 }
                NumberAnimation { to: 0; duration: 50 }
            }
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: !Authenticator.available ? "Uwierzytelnianie niedostępne (brak PAM)"
                  : Authenticator.busy ? "Sprawdzanie…" : lock.message
            color: Authenticator.busy ? Qt.rgba(1, 1, 1, 0.8) : "#ffb3ad"
            font.family: KTheme.font; font.pixelSize: 15
            height: Math.max(20, implicitHeight)
        }
    }

    function submit() {
        if (Authenticator.busy || pass.text === "") return
        Authenticator.authenticate(pass.text)
    }
    Connections {
        target: Authenticator
        function onFinished(ok) {
            if (ok) { pass.text = ""; lock.shell.unlock() }
            else { lock.message = "Nieprawidłowe hasło"; pass.text = ""; shake.restart(); pass.forceActiveFocus() }
        }
    }
}
