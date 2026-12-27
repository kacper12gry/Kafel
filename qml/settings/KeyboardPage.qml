import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Klawiatura")
    description: qsTr("Układy zmieniają się od razu we wszystkich aplikacjach. Pierwszy na liście jest domyślny.")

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
        title: qsTr("Aktywne układy")
        Repeater {
            model: page.layouts
            SettingRow {
                id: row
                required property var modelData
                required property int index
                icon: "keyboard"
                title: Backend.layoutName(modelData.layout, modelData.variant || "")
                description: index === 0 ? qsTr("Domyślny") : ""
                Badge { text: row.modelData.layout.toUpperCase(); anchors.verticalCenter: parent.verticalCenter }
                Button { icon: "arrow-up"; tip: qsTr("Wyżej"); kind: "subtle"; enabled: row.index > 0; onClicked: page.move(row.index, -1) }
                Button { icon: "arrow-down"; tip: qsTr("Niżej"); kind: "subtle"; enabled: row.index < page.layouts.length - 1; onClicked: page.move(row.index, 1) }
                Button { icon: "delete"; tip: qsTr("Usuń"); kind: "subtle"; enabled: page.layouts.length > 1; onClicked: page.remove(row.index) }
            }
        }
        SettingRow {
            icon: page.adding ? "close" : "plus"
            title: page.adding ? qsTr("Anuluj dodawanie") : qsTr("Dodaj układ")
            clickable: true
            onClicked: { page.adding = !page.adding; page.pickLayout = ""; page.pickVariant = "" }
        }
        CardBlock {
            visible: page.adding
            TextField {
                id: search
                width: parent.width
                placeholder: qsTr("Szukaj układu (np. polski, niemiecki, us)")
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
                    emptyText: qsTr("Nic nie pasuje")
                    onSelected: (id) => { page.pickLayout = id; page.pickVariant = "" }
                }
                SelectList {
                    width: (parent.width - Style.s3) / 2; height: 280
                    current: page.pickVariant
                    model: page.pickLayout ? [{ id: "", label: qsTr("Podstawowa") }].concat(Backend.variantsFor(page.pickLayout).map(v => ({ id: v.code, label: v.name }))) : []
                    emptyText: qsTr("Najpierw wybierz układ")
                    onSelected: (id) => page.pickVariant = id
                    onActivated: page.addPicked()
                }
            }
            Button { text: qsTr("Dodaj układ"); kind: "accent"; enabled: page.pickLayout !== ""; onClicked: page.addPicked() }
        }
    }

    Section {
        title: qsTr("Przełączanie między układami")
        visible: page.layouts.length > 1
        SettingRow {
            icon: "keyboard"
            title: qsTr("Skrót klawiszowy")
            description: qsTr("Zmienia układ na następny z listy.")
            Dropdown {
                model: [{ id: "alt_shift", label: qsTr("Alt + Shift") }, { id: "ctrl_shift", label: qsTr("Ctrl + Shift") },
                        { id: "win_space", label: qsTr("Super + Spacja") }, { id: "caps", label: "Caps Lock" }, { id: "none", label: qsTr("Brak") }]
                current: page.toggle
                onSelected: (id) => page.apply(page.layouts, id)
            }
        }
    }

    Section {
        title: qsTr("Przytrzymany klawisz")
        SettingRow {
            icon: "keyboard"
            title: qsTr("Powtarzaj znak")
            description: qsTr("Przytrzymany klawisz wpisuje kolejne znaki.")
            Switch { checked: SystemConfig.repeatRate > 0; onToggled: (v) => SystemConfig.setKeyRepeat(SystemConfig.repeatDelay, v ? 40 : 0) }
        }
        SliderRow {
            visible: SystemConfig.repeatRate > 0
            title: qsTr("Opóźnienie")
            description: qsTr("%1 ms do pierwszego powtórzenia").arg(value)
            from: 150; to: 1000; stepSize: 50
            saved: SystemConfig.repeatDelay
            onCommitted: (v) => SystemConfig.setKeyRepeat(v, SystemConfig.repeatRate)
        }
        SliderRow {
            visible: SystemConfig.repeatRate > 0
            title: qsTr("Tempo")
            description: qsTr("%1 znaków na sekundę").arg(value)
            from: 5; to: 60; stepSize: 1
            saved: Math.max(5, SystemConfig.repeatRate)
            onCommitted: (v) => SystemConfig.setKeyRepeat(SystemConfig.repeatDelay, v)
        }
    }

    Section {
        title: qsTr("Klawisze specjalne")
        SettingRow {
            readonly property bool taken: page.layouts.length > 1 && page.toggle === "caps"
            icon: "keyboard"
            title: qsTr("Caps Lock działa jako")
            description: taken ? qsTr("Caps Lock przełącza teraz układy – wybierz wyżej inny skrót, żeby zmienić jego rolę.") : ""
            Dropdown {
                enabled: !(page.layouts.length > 1 && page.toggle === "caps")
                model: [{ id: "default", label: "Caps Lock" }, { id: "ctrl", label: qsTr("Dodatkowy Ctrl") }, { id: "escape", label: qsTr("Escape") },
                        { id: "backspace", label: "Backspace" }, { id: "off", label: qsTr("Nic (wyłączony)") }]
                current: SystemConfig.capsLock
                onSelected: (id) => SystemConfig.setCapsLock(id)
            }
        }
        SettingRow {
            icon: "keyboard"
            title: qsTr("Num Lock po zalogowaniu")
            description: qsTr("Klawiatura numeryczna od razu pisze cyfry.")
            Switch { checked: SystemConfig.numLock; onToggled: (v) => SystemConfig.setNumLock(v) }
        }
        SettingRow {
            icon: "keyboard"
            title: qsTr("Klawisz Compose")
            description: SystemConfig.compose === "off" ? qsTr("Składa znaki z kilku klawiszy, np. Compose, potem „o” i „c” → ©.")
                       : SystemConfig.compose === "ralt" ? qsTr("Prawy Alt przestaje pisać polskie znaki. Ą złożysz tak: Compose, potem przecinek i „A”.")
                       : qsTr("Naciśnij go, a potem kolejno klawisze znaku, np. „o” i „c” → ©, „=” i „e” → €.")
            Dropdown {
                model: [{ id: "off", label: qsTr("Brak") }, { id: "menu", label: "Menu" }, { id: "rctrl", label: qsTr("Prawy Ctrl") },
                        { id: "rwin", label: qsTr("Prawy Super") }, { id: "ralt", label: qsTr("Prawy Alt") }]
                current: SystemConfig.compose
                onSelected: (id) => SystemConfig.setCompose(id)
            }
        }
    }

    Section {
        id: methods
        title: qsTr("Metoda wprowadzania")
        readonly property var installed: Backend.inputMethods()
        readonly property var chosen: installed.find(m => m.id === SystemConfig.inputMethod)
        SettingRow {
            icon: "keyboard"
            title: qsTr("Pismo chińskie, japońskie i koreańskie")
            description: !methods.installed.length ? qsTr("Zainstaluj program Fcitx 5 albo IBus razem z wybranym językiem, np. pakiety „fcitx5” i „fcitx5-chinese-addons”.")
                       : methods.chosen ? qsTr("Program widzi, co piszesz, poza polami haseł. Język wybierzesz w jego ustawieniach.")
                       : qsTr("Program zamienia wpisane głoski na znaki i pokazuje listę do wyboru.")
            Button {
                visible: !!methods.chosen && methods.chosen.setup !== ""
                text: qsTr("Ustawienia programu")
                onClicked: Backend.launch(methods.chosen.setup)
            }
            Dropdown {
                visible: methods.installed.length > 0
                model: [{ id: "", label: qsTr("Wyłączona") }].concat(methods.installed)
                current: methods.chosen ? SystemConfig.inputMethod : ""
                onSelected: (id) => SystemConfig.setInputMethod(id)
            }
        }
    }

    Section {
        title: qsTr("Test pisania")
        CardBlock {
            TextField { width: parent.width; placeholder: qsTr("Wpisz tutaj, np. zażółć gęślą jaźń (AltGr + litera)") }
        }
    }
}
