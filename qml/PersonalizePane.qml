import QtQuick
import Kafel.Core
import Kafel.Ui

// Personalizacja: tło ekranu Start, kolor akcentu, tapeta pulpitu, awatar.
SidePane {
    id: pane
    property var shell
    title: qsTr("Personalizuj")
    width: 460

    // lista obrazów wczytywana przy otwarciu panelu; ta sama lista zostaje, żeby miniatury nie ładowały się od nowa
    property var images: []
    onShownChanged: {
        if (!shown) return
        const now = SysInfo.images()
        if (JSON.stringify(now) !== JSON.stringify(images)) images = now
    }

    component SectionTitle: Label {
        topPadding: Style.s2
        level: "title"
    }

    // Siatka miniatur obrazów z opcją „domyślne” na początku.
    component ImagePicker: Flow {
        id: picker
        property string settingKey
        property string defaultLabel: qsTr("Domyślna")
        property int thumbW: 124
        property int thumbH: 70
        readonly property string current: pane.shell.settings[settingKey] || ""
        width: parent ? parent.width : 0
        spacing: 6
        // awatar zmienia obraz konta w systemie (widać go też przy logowaniu); resztę pamięta sam Kafel
        function choose(path) {
            if (settingKey === "avatar" && Accounts.available) Accounts.setIcon(Accounts.me.uid, path)
            else pane.shell.setSetting(settingKey, path)
        }

        Rectangle {
            width: picker.thumbW; height: picker.thumbH
            color: KTheme.accent
            border.width: picker.current === "" ? 3 : 1
            border.color: picker.current === "" ? Style.text : Style.lineStrong
            Text {
                anchors.centerIn: parent
                text: picker.defaultLabel
                color: "white"; font.family: KTheme.font; font.pixelSize: 12
            }
            MouseArea { anchors.fill: parent; onClicked: picker.choose("") }
        }
        Repeater {
            model: pane.images
            Rectangle {
                required property var modelData
                width: picker.thumbW; height: picker.thumbH
                color: KTheme.surfaceAlt
                border.width: picker.current === modelData.path ? 3 : 0
                border.color: Style.accent
                Image {
                    anchors.fill: parent
                    anchors.margins: parent.border.width
                    source: KTheme.fileUrl(parent.modelData.path)
                    sourceSize: Qt.size(picker.thumbW * 2, picker.thumbH * 2)
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }
                MouseArea { anchors.fill: parent; onClicked: picker.choose(parent.modelData.path) }
            }
        }
    }

    Column {
        width: parent.width
        spacing: 12

        SectionTitle { text: qsTr("Tło ekranu Start") }
        Flow {
            width: parent.width
            spacing: 6
            Repeater {
                model: [qsTr("Brak"), qsTr("Pasy"), qsTr("Kropki"), qsTr("Pulpit"), qsTr("Obraz")]
                Rectangle {
                    required property string modelData
                    required property int index
                    width: 76; height: 46
                    color: KTheme.accent
                    border.width: pane.shell.settings.startBackground === index ? 3 : 1
                    border.color: pane.shell.settings.startBackground === index ? KTheme.text : KTheme.outline
                    Text { anchors.centerIn: parent; text: parent.modelData; color: "white"; font.family: KTheme.font; font.pixelSize: 12 }
                    MouseArea { anchors.fill: parent; onClicked: pane.shell.setSetting("startBackground", parent.index) }
                }
            }
        }
        Label {
            visible: pane.shell.settings.startBackground === 4
            text: qsTr("Obraz tła ekranu Start")
            secondary: true
        }
        ImagePicker {
            visible: pane.shell.settings.startBackground === 4
            settingKey: "startImage"
            defaultLabel: qsTr("Brak")
        }

        SectionTitle { text: qsTr("Kolor akcentu") }
        Grid {
            columns: 5
            spacing: 8
            Repeater {
                model: KTheme.accents
                Rectangle {
                    required property string modelData
                    width: 60; height: 38
                    color: modelData
                    border.width: Qt.colorEqual(KTheme.accent, modelData) ? 3 : 0
                    border.color: Style.text
                    Icon { anchors.centerIn: parent; visible: Qt.colorEqual(KTheme.accent, parent.modelData); name: "check"; color: "white"; size: 18; stroke: 2 }
                    MouseArea { anchors.fill: parent; onClicked: pane.shell.setAccent(parent.modelData) }
                }
            }
        }

        SectionTitle { text: qsTr("Tapeta pulpitu") }
        ImagePicker { settingKey: "wallpaper" }

        SectionTitle { text: qsTr("Awatar") }
        ImagePicker {
            settingKey: "avatar"
            defaultLabel: qsTr("Z konta")
            thumbW: 70
            thumbH: 70
        }
        Label {
            width: parent.width
            text: qsTr("Obrazy pochodzą z folderu Obrazy i z tapet systemowych.")
            level: "caption"; color: Style.faint
        }
    }
}
