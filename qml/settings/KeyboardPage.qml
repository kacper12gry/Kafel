import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Klawiatura"
    description: "Układy zmieniają się od razu we wszystkich aplikacjach. Pierwszy na liście jest domyślny."

    property var layouts: SystemConfig.layouts()
    property string toggle: SystemConfig.layoutToggle
    property bool adding: false
    property string pickLayout: ""
    property string pickVariant: ""
    readonly property var allLayouts: Backend.allLayouts()

    Connections { target: SystemConfig; function onKeyboardChanged() { page.layouts = SystemConfig.layouts(); page.toggle = SystemConfig.layoutToggle } }

    function apply(list, tog) { SystemConfig.setKeyboard(list, tog) }
    function move(i, d) {
        var l = layouts.slice(); var j = i + d
        if (j < 0 || j >= l.length) return
        var t = l[i]; l[i] = l[j]; l[j] = t
        apply(l, toggle)
    }
    function remove(i) {
        if (layouts.length < 2) return
        var l = layouts.slice(); l.splice(i, 1); apply(l, toggle)
    }
    function addPicked() {
        if (!pickLayout) return
        var l = layouts.slice(); l.push({ layout: pickLayout, variant: pickVariant })
        apply(l, toggle)
        adding = false; pickLayout = ""; pickVariant = ""; search.text = ""
    }

    Section {
        title: "Aktywne układy"
        Repeater {
            model: page.layouts
            SettingRow {
                id: row
                required property var modelData
                required property int index
                icon: "keyboard"
                title: Backend.layoutName(modelData.layout, modelData.variant || "")
                description: index === 0 ? "Domyślny" : ""
                Badge { text: row.modelData.layout.toUpperCase(); anchors.verticalCenter: parent.verticalCenter }
                Button { icon: "arrow-up"; kind: "subtle"; enabled: row.index > 0; onClicked: page.move(row.index, -1) }
                Button { icon: "arrow-down"; kind: "subtle"; enabled: row.index < page.layouts.length - 1; onClicked: page.move(row.index, 1) }
                Button { icon: "delete"; kind: "subtle"; enabled: page.layouts.length > 1; onClicked: page.remove(row.index) }
            }
        }
        SettingRow {
            icon: page.adding ? "close" : "plus"
            title: page.adding ? "Anuluj dodawanie" : "Dodaj układ"
            clickable: true
            onClicked: { page.adding = !page.adding; page.pickLayout = ""; page.pickVariant = "" }
        }
        CardBlock {
            visible: page.adding
            TextField {
                id: search
                width: parent.width
                placeholder: "Szukaj układu (np. polski, niemiecki, us)"
            }
            Row {
                width: parent.width; spacing: Style.s3
                SelectList {
                    width: (parent.width - Style.s3) / 2; height: 280
                    current: page.pickLayout
                    model: {
                        var q = search.text.toLowerCase(), out = []
                        for (var i = 0; i < page.allLayouts.length; ++i) {
                            var e = page.allLayouts[i]
                            if (!q || e.name.toLowerCase().indexOf(q) >= 0 || e.code.indexOf(q) >= 0) out.push({ id: e.code, label: e.name })
                        }
                        return out
                    }
                    emptyText: "Nic nie pasuje"
                    onSelected: (id) => { page.pickLayout = id; page.pickVariant = "" }
                }
                SelectList {
                    width: (parent.width - Style.s3) / 2; height: 280
                    current: page.pickVariant
                    model: page.pickLayout ? [{ id: "", label: "Podstawowa" }].concat(Backend.variantsFor(page.pickLayout).map(v => ({ id: v.code, label: v.name }))) : []
                    emptyText: "Najpierw wybierz układ"
                    onSelected: (id) => page.pickVariant = id
                    onActivated: page.addPicked()
                }
            }
            Button { text: "Dodaj układ"; kind: "accent"; enabled: page.pickLayout !== ""; onClicked: page.addPicked() }
        }
    }

    Section {
        title: "Przełączanie między układami"
        visible: page.layouts.length > 1
        SettingRow {
            icon: "keyboard"
            title: "Skrót klawiszowy"
            description: "Zmienia układ na następny z listy."
            Dropdown {
                model: [{ id: "alt_shift", label: "Alt + Shift" }, { id: "ctrl_shift", label: "Ctrl + Shift" },
                        { id: "win_space", label: "Super + Spacja" }, { id: "caps", label: "Caps Lock" }, { id: "none", label: "Brak" }]
                current: page.toggle
                onSelected: (id) => page.apply(page.layouts, id)
            }
        }
    }

    Section {
        title: "Przytrzymany klawisz"
        SettingRow {
            icon: "keyboard"
            title: "Powtarzaj znak"
            description: "Przytrzymany klawisz wpisuje kolejne znaki."
            Switch { checked: SystemConfig.repeatRate > 0; onToggled: (v) => SystemConfig.setKeyRepeat(SystemConfig.repeatDelay, v ? 40 : 0) }
        }
        SliderRow {
            visible: SystemConfig.repeatRate > 0
            title: "Opóźnienie"
            description: value + " ms do pierwszego powtórzenia"
            from: 150; to: 1000; stepSize: 50
            saved: SystemConfig.repeatDelay
            onCommitted: (v) => SystemConfig.setKeyRepeat(v, SystemConfig.repeatRate)
        }
        SliderRow {
            visible: SystemConfig.repeatRate > 0
            title: "Tempo"
            description: value + " znaków na sekundę"
            from: 5; to: 60; stepSize: 1
            saved: Math.max(5, SystemConfig.repeatRate)
            onCommitted: (v) => SystemConfig.setKeyRepeat(SystemConfig.repeatDelay, v)
        }
    }

    Section {
        title: "Klawisze specjalne"
        SettingRow {
            readonly property bool taken: page.layouts.length > 1 && page.toggle === "caps"
            icon: "keyboard"
            title: "Caps Lock działa jako"
            description: taken ? "Caps Lock przełącza teraz układy – wybierz wyżej inny skrót, żeby zmienić jego rolę." : ""
            Dropdown {
                enabled: !(page.layouts.length > 1 && page.toggle === "caps")
                model: [{ id: "default", label: "Caps Lock" }, { id: "ctrl", label: "Dodatkowy Ctrl" }, { id: "escape", label: "Escape" },
                        { id: "backspace", label: "Backspace" }, { id: "off", label: "Nic (wyłączony)" }]
                current: SystemConfig.capsLock
                onSelected: (id) => SystemConfig.setCapsLock(id)
            }
        }
        SettingRow {
            icon: "keyboard"
            title: "Num Lock po zalogowaniu"
            description: "Klawiatura numeryczna od razu pisze cyfry."
            Switch { checked: SystemConfig.numLock; onToggled: (v) => SystemConfig.setNumLock(v) }
        }
        SettingRow {
            icon: "keyboard"
            title: "Klawisz Compose"
            description: SystemConfig.compose === "off" ? "Składa znaki z kilku klawiszy, np. Compose, potem „o” i „c” → ©."
                       : SystemConfig.compose === "ralt" ? "Prawy Alt przestaje pisać polskie znaki. Ą złożysz tak: Compose, potem przecinek i „A”."
                       : "Naciśnij go, a potem kolejno klawisze znaku, np. „o” i „c” → ©, „=” i „e” → €."
            Dropdown {
                model: [{ id: "off", label: "Brak" }, { id: "menu", label: "Menu" }, { id: "rctrl", label: "Prawy Ctrl" },
                        { id: "rwin", label: "Prawy Super" }, { id: "ralt", label: "Prawy Alt" }]
                current: SystemConfig.compose
                onSelected: (id) => SystemConfig.setCompose(id)
            }
        }
    }

    Section {
        title: "Test pisania"
        CardBlock {
            TextField { width: parent.width; placeholder: "Wpisz tutaj, np. zażółć gęślą jaźń (AltGr + litera)" }
        }
    }
}
