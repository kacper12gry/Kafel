import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("O systemie")
    readonly property var distro: Backend.distro

    // nagłówek karty: logo, duża nazwa, opis i strona projektu
    component Head: Item {
        id: hd
        property string name
        property string description
        property string website
        default property alias logo: box.data
        width: parent ? parent.width : 400
        height: Math.max(box.height, texts.height) + 2 * Style.s4
        Item { id: box; x: Style.s4; anchors.verticalCenter: parent.verticalCenter; width: 64; height: 64 }
        Column {
            id: texts
            x: box.x + box.width + Style.s4
            width: parent.width - x - Style.s4
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            Label { width: parent.width; text: hd.name; level: "title"; Accessible.role: Accessible.Heading; Accessible.name: text }
            Label { width: parent.width; visible: text !== ""; text: hd.description; secondary: true }
            Label { width: parent.width; visible: hd.website !== ""; textFormat: Text.StyledText
                    text: "<a href=\"" + hd.website.replace(/[<>"&]/g, "") + "\">" + hd.website.replace(/^https?:\/\//, "").replace(/\/$/, "").replace(/[<>"&]/g, "") + "</a>" }
        }
    }
    // nazwa po lewej, wartość po prawej; długa wartość się zawija, pusta chowa wiersz
    component Line: Item {
        id: ln
        property string title
        property string value
        visible: value !== ""
        width: parent ? parent.width : 400
        height: Math.max(44, val.height + 2 * Style.s3)
        Accessible.role: Accessible.StaticText
        Accessible.name: title + ": " + value
        Rectangle { visible: !ln.Positioner.isFirstItem; x: Style.s4; width: parent.width - 2 * Style.s4; height: 1; color: Style.line }
        Label { id: nm; x: Style.s4; width: Math.min(implicitWidth, ln.width * 0.45); text: ln.title; anchors.verticalCenter: parent.verticalCenter; Accessible.ignored: true }
        Label { id: val; anchors.right: parent.right; anchors.rightMargin: Style.s4; anchors.verticalCenter: parent.verticalCenter
                width: ln.width - nm.width - 2 * Style.s4 - Style.s5; text: ln.value; secondary: true; horizontalAlignment: Text.AlignRight; Accessible.ignored: true }
    }

    Section {
        title: qsTr("System operacyjny")
        Head {
            name: page.distro.name
            description: page.distro.variant ? qsTr("Wydanie: %1").arg(page.distro.variant) : ""
            website: page.distro.website
            Image { id: logo; anchors.fill: parent; sourceSize: Qt.size(128, 128); fillMode: Image.PreserveAspectFit; source: page.distro.logo || ""; visible: status === Image.Ready }
            Icon { visible: !logo.visible; anchors.centerIn: parent; name: "display"; size: 48; color: Style.accentInk }
        }
        Line { title: qsTr("Na bazie"); value: page.distro.base }
        Line { title: qsTr("Planowane wsparcie do"); value: page.distro.support || "" }
        Line { title: qsTr("Jądro"); value: "Linux " + SysInfo.kernel }
    }
    Section {
        title: qsTr("Środowisko graficzne")
        Head {
            name: qsTr("Kafel ") + SysInfo.version
            description: qsTr("Środowisko graficzne – kafelki, gesty, Wayland")
            website: "https://github.com/kacper12gry/Kafel"
            Rectangle { anchors.fill: parent; color: "#4a2a8c"; KafelLogo { anchors.centerIn: parent; width: 36; height: 36 } }
        }
        Line { title: "Qt"; value: Look.qtVersion }
    }
    Section {
        title: qsTr("Komputer")
        Line { title: qsTr("Model"); value: Backend.computerModel }
        Line { title: qsTr("Nazwa komputera"); value: SysInfo.hostName }
        Line { title: qsTr("Użytkownik"); value: SysInfo.fullName !== SysInfo.userName ? SysInfo.fullName + " (" + SysInfo.userName + ")" : SysInfo.userName }
        Line { title: qsTr("Procesor"); value: Backend.cpuModel }
        Line { title: qsTr("Karta graficzna"); value: Backend.gpuName }
        Line { title: qsTr("Pamięć"); value: SysInfo.memoryText() }
        Line { title: qsTr("Czas pracy"); value: SysInfo.uptimeText() }
    }
}
