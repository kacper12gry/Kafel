import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Czcionki")
    description: qsTr("Krój pisma w Kaflu i w programach. Kafel zmienia się od razu, programy najpóźniej po ponownym uruchomieniu. Po wylogowaniu inne pulpity (np. Plasma) wracają do własnych czcionek.")

    readonly property var look: SystemConfig.look
    function change(key, value) { SystemConfig.setLook(key, value); SystemConfig.applyAppearance() }

    component Picker: Section {
        id: pick
        property string familyKey
        property string sizeKey
        property bool fixed: false
        property string sample
        readonly property string family: page.look[familyKey]
        SettingRow {
            title: qsTr("Rozmiar")
            description: pick.fixed ? "" : qsTr("W programach. Kafel ma stały rozmiar liter – powiększa go skala na stronie Wyświetlacz.")
            Dropdown {
                enabled: pick.family !== ""
                model: [8, 9, 10, 11, 12, 13, 14, 16, 18].map((n) => ({ id: n, label: n + " pt" }))
                current: page.look[pick.sizeKey]
                onSelected: (id) => page.change(pick.sizeKey, id)
            }
        }
        Item {
            width: parent.width; height: col.height + 2 * Style.s4
            Column {
                id: col
                x: Style.s4; y: Style.s4; width: parent.width - 2 * Style.s4; spacing: Style.s2
                TextField { id: filter; width: parent.width; placeholder: qsTr("Szukaj kroju") }
                SelectList {
                    width: parent.width; height: 190
                    current: pick.family
                    emptyText: qsTr("Nie ma takiej czcionki")
                    readonly property var all: [{ id: "", label: qsTr("Jak w systemie") }].concat(Backend.fontFamilies(pick.fixed))
                    model: all.filter((f) => f.label.toLowerCase().indexOf(filter.text.trim().toLowerCase()) >= 0)
                    onSelected: (id) => page.change(pick.familyKey, id)
                }
                Text {
                    width: parent.width; topPadding: Style.s2; wrapMode: Text.Wrap; color: Style.text; text: pick.sample
                    font.family: pick.family || (pick.fixed ? "monospace" : "Noto Sans"); font.pointSize: page.look[pick.sizeKey] * 1.2
                }
            }
        }
    }
    Picker { title: qsTr("Zwykła", "czcionka"); familyKey: "font"; sizeKey: "fontSize"; sample: "Zażółć gęślą jaźń. Pchnąć w tę łódź jeża lub ośm skrzyń fig. 0123456789" }     // bez tłumaczenia: tekst próbny
    Picker { title: qsTr("O stałej szerokości"); description: qsTr("Terminale i edytory kodu, które korzystają z ustawień pulpitu."); fixed: true; familyKey: "mono"; sizeKey: "monoSize"
             sample: "if (a[0] != 'l') { return 1O0 + I1; }  // zażółć gęślą jaźń" }     // bez tłumaczenia: tekst próbny
}
