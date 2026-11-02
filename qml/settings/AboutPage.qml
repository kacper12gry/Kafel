import QtQuick
import KafelSettings
import KafelSettings.Core

Page {
    title: "O systemie"
    component Line: Row {
        property string label
        property string value
        width: parent.width; spacing: 12
        Text { width: 170; text: parent.label; color: Theme.subtext; font.family: Theme.font; font.pixelSize: 14 }
        Text { width: parent.width - 182; text: parent.value; wrapMode: Text.WordWrap; color: Theme.text; font.family: Theme.font; font.pixelSize: 14 }
    }
    Rectangle {
        width: parent.width; height: infoCol.implicitHeight + 32
        color: Theme.panel; border.color: Theme.line
        Column {
            id: infoCol
            x: 20; y: 16; width: parent.width - 40; spacing: 12
            Line { label: "Środowisko"; value: "Kafel " + SysInfo.version }
            Line { label: "System"; value: SysInfo.osName }
            Line { label: "Jądro"; value: SysInfo.kernel }
            Line { label: "Nazwa komputera"; value: SysInfo.hostName }
            Line { label: "Użytkownik"; value: SysInfo.fullName ? SysInfo.fullName + " (" + SysInfo.userName + ")" : SysInfo.userName }
            Line { label: "Procesor"; value: Backend.cpuModel }
            Line { label: "Karta graficzna (sterownik)"; value: Backend.gpuName }
            Line { label: "Pamięć"; value: SysInfo.memoryText() }
            Line { label: "Czas pracy"; value: SysInfo.uptimeText() }
        }
    }
}
