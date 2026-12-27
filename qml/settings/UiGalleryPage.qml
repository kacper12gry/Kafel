// bez tłumaczenia: początek – wewnętrzny przegląd komponentów
import QtQuick
import Kafel.Ui

// Katalog komponentów Kafel.Ui – podgląd wszystkich elementów w jednym miejscu (kafel-settings --page ui).
Page {
    id: page
    title: "Komponenty Kafel.Ui"
    description: "Wszystkie elementy zestawu w bieżącym trybie i akcencie. Nowe strony składa się tylko z nich."

    property bool sw1: true
    property bool sw2: false
    property string seg: "auto"
    property var dd: 10
    property real sl: 0.4

    Section {
        title: "Wiersze ustawień"
        description: "Opis po lewej, kontrolka po prawej; wiersze w karcie oddzielone liniami."
        SettingRow { icon: "lock"; title: "Blokuj przy uśpieniu"; description: "Ekran blokuje się, zanim komputer zaśnie."
                     Switch { checked: page.sw1; onToggled: (v) => page.sw1 = v } }
        SettingRow { icon: "moon"; title: "Światło nocne"; description: "Cieplejsze barwy wieczorem."
                     Segmented { model: [{ id: "off", label: "Wyłączone" }, { id: "auto", label: "Harmonogram" }, { id: "on", label: "Zawsze" }]
                                 current: page.seg; onSelected: (id) => page.seg = id } }
        SettingRow { icon: "display"; title: "Wyłącz ekran po"; description: "Czas bezczynności."
                     Dropdown { model: [{ id: 0, label: "Nigdy" }, { id: 5, label: "5 minut" }, { id: 10, label: "10 minut" }, { id: 60, label: "1 godzina" }]
                                current: page.dd; onSelected: (id) => page.dd = id } }
        SettingRow { icon: "sound"; title: "Głośność"; description: Math.round(page.sl * 100) + "%"
                     Slider { width: 220; value: page.sl; onMoved: (v) => page.sl = v } }
        SettingRow { icon: "monitors"; title: "Ekrany"; description: "Wiersz jako przycisk – przejście dalej."; clickable: true; chevron: true }
        SettingRow { icon: "bluetooth"; title: "Słuchawki"; description: "Połączone"; selected: true
                     Button { text: "Rozłącz" } }
    }

    Section {
        title: "Przyciski"
        CardBlock {
            Flow {
                width: parent.width; spacing: Style.s2
                Button { text: "Zastosuj"; kind: "accent" }
                Button { text: "Zwykły" }
                Button { text: "Z ikoną"; icon: "plus" }
                Button { text: "Zaznaczony"; checked: true }
                Button { text: "Subtelny"; kind: "subtle" }
                Button { text: "Usuń"; kind: "danger"; icon: "delete" }
                Button { icon: "refresh"; tip: "Odśwież" }
                Button { text: "Wyłączony"; enabled: false }
            }
        }
    }

    Section {
        title: "Pola i wybór"
        CardBlock {
            TextField { width: 320; placeholder: "Pole tekstowe" }
            TextField { width: 320; placeholder: "Hasło"; password: true }
            Row { spacing: Style.s3
                Switch { checked: page.sw2; onToggled: (v) => page.sw2 = v }
                Switch { checked: true; enabled: false } }
            Row { spacing: Style.s2; Badge { text: "PL" } Badge { text: "główny"; soft: true } }
        }
    }

    Section {
        title: "Komunikaty"
        bare: true
        InfoBar { kind: "info"; text: "Zmiana zacznie obowiązywać po ponownym zalogowaniu." }
        InfoBar { kind: "success"; title: "Zapisano"; text: "Układ ekranów zapisany." }
        InfoBar { kind: "warning"; text: "Brak usługi power-profiles-daemon."; Button { text: "Więcej" } }
        InfoBar { kind: "error"; text: "Nie udało się połączyć z siecią." }
    }

    Section {
        title: "Ikony"
        CardBlock {
            Flow {
                width: parent.width; spacing: Style.s4
                Repeater {
                    model: ["keyboard", "appearance", "language", "themes", "display", "gestures", "screenshare", "sound", "power",
                            "bluetooth", "network", "printer", "privacy", "fonts", "storage", "updates", "trash", "folder", "camera", "location", "defaults", "autostart", "about", "lock", "tablet", "moon", "battery", "monitors", "microphone",
                            "chevron-right", "chevron-down", "check", "close", "plus", "minus", "arrow-up", "arrow-down", "search",
                            "refresh", "delete", "edit", "info", "success", "warning", "error", "external", "drag",
                            "usb", "disk", "card", "optical", "eject"]
                    Column {
                        required property string modelData
                        width: 76; spacing: Style.s1
                        Icon { anchors.horizontalCenter: parent.horizontalCenter; name: parent.modelData; size: 24 }
                        Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: parent.modelData; level: "caption"; secondary: true; elide: Text.ElideRight; wrapMode: Text.NoWrap }
                    }
                }
            }
        }
    }
}
