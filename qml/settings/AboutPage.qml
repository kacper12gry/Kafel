import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    title: qsTr("O systemie")
    component Line: SettingRow {
        id: ln
        property string value
        height: 48
        Label { text: ln.value; anchors.verticalCenter: parent.verticalCenter; wrapMode: Text.NoWrap
                horizontalAlignment: Text.AlignRight }
    }
    Section {
        SettingRow { icon: "about"; title: qsTr("Kafel ") + SysInfo.version; description: qsTr("Środowisko graficzne – kafelki, gesty, Wayland") }
    }
    Section {
        title: qsTr("Komputer")
        Line { title: qsTr("System"); value: SysInfo.osName }
        Line { title: qsTr("Jądro"); value: SysInfo.kernel }
        Line { title: qsTr("Nazwa komputera"); value: SysInfo.hostName }
        Line { title: qsTr("Użytkownik"); value: SysInfo.fullName ? SysInfo.fullName + " (" + SysInfo.userName + ")" : SysInfo.userName }
    }
    Section {
        title: qsTr("Sprzęt")
        Line { title: qsTr("Procesor"); value: Backend.cpuModel }
        Line { title: qsTr("Karta graficzna (sterownik)"); value: Backend.gpuName }
        Line { title: qsTr("Pamięć"); value: SysInfo.memoryText() }
        Line { title: qsTr("Czas pracy"); value: SysInfo.uptimeText() }
    }
}
