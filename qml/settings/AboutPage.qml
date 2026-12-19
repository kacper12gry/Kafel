import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    title: "O systemie"
    component Line: SettingRow {
        id: ln
        property string value
        height: 48
        Label { text: ln.value; anchors.verticalCenter: parent.verticalCenter; wrapMode: Text.NoWrap
                horizontalAlignment: Text.AlignRight }
    }
    Section {
        SettingRow { icon: "about"; title: "Kafel " + SysInfo.version; description: "Środowisko graficzne – kafelki, gesty, Wayland" }
    }
    Section {
        title: "Komputer"
        Line { title: "System"; value: SysInfo.osName }
        Line { title: "Jądro"; value: SysInfo.kernel }
        Line { title: "Nazwa komputera"; value: SysInfo.hostName }
        Line { title: "Użytkownik"; value: SysInfo.fullName ? SysInfo.fullName + " (" + SysInfo.userName + ")" : SysInfo.userName }
    }
    Section {
        title: "Sprzęt"
        Line { title: "Procesor"; value: Backend.cpuModel }
        Line { title: "Karta graficzna (sterownik)"; value: Backend.gpuName }
        Line { title: "Pamięć"; value: SysInfo.memoryText() }
        Line { title: "Czas pracy"; value: SysInfo.uptimeText() }
    }
}
