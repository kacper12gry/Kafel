import QtQuick
import QtQuick.Window
import KafelSettings
import KafelSettings.Core

Page {
    title: "Wyświetlacz"
    property double chosen: SystemConfig.displayScale

    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Skalowanie interfejsu powiększa Kafla i aplikacje na ekranach o dużej rozdzielczości. Zmiana wchodzi w życie po ponownym zalogowaniu."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14
    }

    Text { text: "Skala interfejsu"; color: Theme.text; font.family: Theme.font; font.pixelSize: 18 }
    Flow {
        width: parent.width; spacing: 8
        Repeater {
            model: [1.0, 1.25, 1.5, 1.75, 2.0]
            SButton {
                required property real modelData
                text: Math.round(modelData * 100) + "%"
                checked: Math.abs(SystemConfig.displayScale - modelData) < 0.01
                onClicked: SystemConfig.setDisplayScale(modelData)
            }
        }
    }

    Rectangle {
        width: parent.width; height: info.implicitHeight + 28
        color: Theme.panel; border.color: Theme.line
        Column {
            id: info
            x: 16; y: 14; width: parent.width - 32; spacing: 8
            Text { text: "Ekran: " + Screen.width + " × " + Screen.height + " (rozmiar logiczny w tej sesji)"
                   color: Theme.text; font.family: Theme.font; font.pixelSize: 14 }
            Text { text: "Skala bieżącej sesji: " + Math.round(Screen.devicePixelRatio * 100) + "%"
                   color: Theme.text; font.family: Theme.font; font.pixelSize: 14 }
        }
    }
    Text {
        width: parent.width; wrapMode: Text.WordWrap
        text: "Zmiana rozdzielczości i układu wielu monitorów nie jest jeszcze dostępna – Kafel działa wewnątrz kompozytora cage, który ich nie udostępnia."
        color: Theme.subtext; font.family: Theme.font; font.pixelSize: 13
    }
}
