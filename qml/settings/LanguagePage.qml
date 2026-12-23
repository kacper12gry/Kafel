import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Język i region")
    description: qsTr("Zmiana języka wymaga uprawnień administratora (pojawi się okno z hasłem) i wejdzie w życie po ponownym zalogowaniu.")
    property string current: Backend.currentLocale()
    property string languageAtStart: "auto"
    Component.onCompleted: languageAtStart = SystemConfig.language
    property string status: ""
    property bool statusOk: true
    property string chosen: ""          // zaznaczony na liście; zmiana dopiero przyciskiem „Zastosuj”
    property bool busy: false
    // obecny język na górze, potem najczęstsze, reszta alfabetycznie
    readonly property var popular: ["pl_PL.UTF-8", "en_US.UTF-8", "en_GB.UTF-8", "de_DE.UTF-8", "uk_UA.UTF-8", "cs_CZ.UTF-8",
                                    "sk_SK.UTF-8", "fr_FR.UTF-8", "es_ES.UTF-8", "it_IT.UTF-8"]
    readonly property var all: {
        var l = Backend.locales().slice()
        function rank(c) { return c === page.current ? -1 : (page.popular.indexOf(c) >= 0 ? page.popular.indexOf(c) : 1000) }
        l.sort((a, b) => rank(a.code) - rank(b.code) || a.name.localeCompare(b.name))
        return l
    }
    function nameOf(code) { for (var i = 0; i < all.length; ++i) if (all[i].code === code) return all[i].name; return code }

    Connections {
        target: Backend
        function onOperationFinished(what, ok, message) {
            if (what !== "locale") return
            page.busy = false
            if (ok) page.chosen = ""
            page.statusOk = ok
            page.status = ok ? qsTr("Zapisano. Zmiana wejdzie w życie po ponownym zalogowaniu.")
                             : qsTr("Nie udało się zmienić języka") + (message ? ": " + message : "")
            page.current = Backend.currentLocale()
        }
    }

    InfoBar { visible: page.status !== ""; kind: page.statusOk ? "success" : "error"; text: page.status }

    Section {
        title: qsTr("Język Kafla")
        SettingRow {
            icon: "language"
            title: qsTr("Kafel i jego programy")
            description: SystemConfig.language !== page.languageAtStart ? qsTr("Zmiana będzie widoczna po ponownym zalogowaniu, a w Ustawieniach po ponownym otwarciu.")
                                                                       : qsTr("Inne programy używają języka systemu.")
            Dropdown {      // nazwy we własnym języku – znajdzie je też ktoś, kto nie rozumie obecnego
                model: [{ id: "auto", label: qsTr("Jak w systemie") }, { id: "pl", label: "Polski" }, { id: "en", label: "English" }]
                current: SystemConfig.language
                onSelected: (id) => SystemConfig.setLanguage(id)
            }
        }
    }
    Section {
        title: qsTr("Język systemu")
        SettingRow {
            icon: "language"
            title: page.nameOf(page.current)
            description: page.current
            Button { visible: page.chosen !== "" && page.chosen !== page.current; text: qsTr("Anuluj"); enabled: !page.busy; onClicked: page.chosen = "" }
            Button {
                visible: page.chosen !== "" && page.chosen !== page.current
                text: page.busy ? qsTr("Zmienianie…") : qsTr("Zmień na: ") + page.nameOf(page.chosen)
                kind: "accent"; enabled: !page.busy
                onClicked: { page.busy = true; page.status = ""; Backend.setLocale(page.chosen) }
            }
        }
        CardBlock {
            TextField { id: search; width: parent.width; placeholder: qsTr("Szukaj języka") }
            SelectList {
                width: parent.width; height: 360
                current: page.chosen || page.current
                emptyText: qsTr("Nic nie pasuje")
                model: {
                    var q = search.text.toLowerCase(), out = []
                    for (var i = 0; i < page.all.length; ++i) {
                        var l = page.all[i]
                        if (!q || l.name.toLowerCase().indexOf(q) >= 0 || l.code.toLowerCase().indexOf(q) >= 0)
                            out.push({ id: l.code, label: l.name, detail: (l.code === page.current ? qsTr("obecny  ·  ") : "") + l.code })
                    }
                    return out
                }
                onSelected: (id) => { if (!page.busy) page.chosen = id === page.current ? "" : id }
            }
        }
    }
}
