import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Mysz i gładzik")
    description: qsTr("Zmiany działają od razu w sesji Kafla. Kafel uruchomiony w oknie na innym pulpicie używa ustawień tamtego pulpitu.")
    readonly property var mouse: SystemConfig.mouse
    readonly property var pad: SystemConfig.touchpad
    function speedText(v) { return Math.abs(v) < 0.01 ? qsTr("Zwykła") : v < 0 ? qsTr("Wolniej (%1%)").arg(Math.round(v * 100)) : qsTr("Szybciej (+%1%)").arg(Math.round(v * 100)) }
    function times(v) { return "× " + v.toLocaleString(Qt.locale(), "f", 2) }

    Section {
        title: qsTr("Mysz")
        SliderRow {
            icon: "mouse"
            title: qsTr("Szybkość wskaźnika")
            description: page.speedText(value)
            from: -1; to: 1; stepSize: 0.1
            saved: page.mouse.speed
            onCommitted: (v) => SystemConfig.setMouse("speed", v)
        }
        SettingRow {
            title: qsTr("Przyspieszenie")
            description: qsTr("Szybki ruch przesuwa wskaźnik dalej. Wyłącz, jeśli w grach albo rysowaniu wolisz stałe przełożenie.")
            Switch { checked: page.mouse.acceleration; onToggled: (v) => SystemConfig.setMouse("acceleration", v) }
        }
        SliderRow {
            title: qsTr("Szybkość przewijania")
            description: page.times(value)
            from: 0.25; to: 3; stepSize: 0.25
            saved: page.mouse.scrollSpeed
            onCommitted: (v) => SystemConfig.setMouse("scrollSpeed", v)
        }
        SettingRow {
            title: qsTr("Przewijanie naturalne")
            description: qsTr("Treść podąża za kółkiem, jak za palcem na telefonie.")
            Switch { checked: page.mouse.natural; onToggled: (v) => SystemConfig.setMouse("natural", v) }
        }
        SettingRow {
            title: qsTr("Zamień lewy i prawy przycisk")
            description: qsTr("Dla osób leworęcznych.")
            Switch { checked: page.mouse.leftHanded; onToggled: (v) => SystemConfig.setMouse("leftHanded", v) }
        }
    }

    Section {
        title: qsTr("Gładzik")
        visible: Backend.hasTouchpad
        SliderRow {
            icon: "touchpad"
            title: qsTr("Szybkość wskaźnika")
            description: page.speedText(value)
            from: -1; to: 1; stepSize: 0.1
            saved: page.pad.speed
            onCommitted: (v) => SystemConfig.setTouchpad("speed", v)
        }
        SettingRow {
            title: qsTr("Stuknięcie jako kliknięcie")
            description: qsTr("Jeden palec – lewy przycisk, dwa – prawy, trzy – środkowy.")
            Switch { checked: page.pad.tap; onToggled: (v) => SystemConfig.setTouchpad("tap", v) }
        }
        SettingRow {
            title: qsTr("Prawy przycisk przy naciśnięciu")
            Segmented {
                model: [{ id: false, label: qsTr("Prawy dolny róg") }, { id: true, label: qsTr("Dwa palce") }]
                current: page.pad.clickFinger
                onSelected: (id) => SystemConfig.setTouchpad("clickFinger", id)
            }
        }
        SliderRow {
            title: qsTr("Szybkość przewijania")
            description: page.times(value)
            from: 0.25; to: 3; stepSize: 0.25
            saved: page.pad.scrollSpeed
            onCommitted: (v) => SystemConfig.setTouchpad("scrollSpeed", v)
        }
        SettingRow {
            title: qsTr("Przewijanie naturalne")
            description: qsTr("Treść podąża za palcami, jak na telefonie.")
            Switch { checked: page.pad.natural; onToggled: (v) => SystemConfig.setTouchpad("natural", v) }
        }
        SettingRow {
            title: qsTr("Wyłącz podczas pisania")
            description: qsTr("Dotknięcie dłonią nie przesunie wtedy wskaźnika.")
            Switch { checked: page.pad.dwt; onToggled: (v) => SystemConfig.setTouchpad("dwt", v) }
        }
        SettingRow {
            title: qsTr("Wyłącz, gdy podłączona jest mysz")
            Switch { checked: page.pad.offWithMouse; onToggled: (v) => SystemConfig.setTouchpad("offWithMouse", v) }
        }
        SettingRow {
            title: qsTr("Zamień lewy i prawy przycisk")
            Switch { checked: page.pad.leftHanded; onToggled: (v) => SystemConfig.setTouchpad("leftHanded", v) }
        }
    }
    InfoBar {
        visible: !Backend.hasTouchpad
        kind: "info"
        title: qsTr("Nie wykryto gładzika")
        text: qsTr("Jego ustawienia pojawią się tu na komputerze z gładzikiem.")
    }
}
