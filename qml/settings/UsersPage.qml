import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: qsTr("Użytkownicy")
    description: qsTr("Twoje konto i inne konta na tym komputerze.")
    property string error: ""
    property var openUid: -1            // rozwinięte konto
    readonly property var me: Accounts.me
    readonly property var others: Accounts.users.filter(u => !u.me)
    function role(u) { return (u.admin ? qsTr("Administrator") : qsTr("Zwykłe konto")) + (u.locked ? " · " + qsTr("wyłączone") : u.loggedIn && !u.me ? " · " + qsTr("zalogowany") : "") }

    // wyniki, na które nie czeka żadne okno
    Connections {
        target: Accounts
        function onFinished(op, ok, message) { page.error = ok || passwords.opened || form.opened ? "" : message }
    }
    PasswordDialog { id: passwords }
    UserDialog { id: form }
    AvatarDialog { id: avatars; picker: files }
    FilePicker { id: files }
    FingerprintDialog { id: finger }
    Modal {
        id: removal
        property var user: null
        property string choice: "keep"
        title: user ? qsTr("Usunąć konto „%1”?").arg(user.title) : ""
        okText: choice === "keep" ? qsTr("Usuń konto") : qsTr("Usuń konto i pliki")
        function start(u) { user = u; choice = "keep"; open() }
        onAccepted: { Accounts.remove(user.uid, choice === "delete"); close() }
        Segmented { current: removal.choice; onSelected: (id) => removal.choice = id
                    model: [{ id: "keep", label: qsTr("Zostaw pliki") }, { id: "delete", label: qsTr("Usuń też pliki") }] }
        Label { width: parent.width; secondary: true
                text: removal.choice === "keep" ? qsTr("Folder domowy zostanie na dysku. Otworzy go administrator.")
                                               : qsTr("Folder domowy, a w nim dokumenty, zdjęcia i ustawienia tej osoby, zniknie bezpowrotnie.") }
    }
    component Avatar: Rectangle {
        id: av
        property var user
        color: Style.accent
        Label { anchors.centerIn: parent; visible: face.status !== Image.Ready; text: (av.user.title || "?").charAt(0).toUpperCase()
                color: Style.accentText; font.pixelSize: av.height * 0.45; font.weight: Font.Light }
        Image { id: face; anchors.fill: parent; source: av.user.icon; sourceSize: Qt.size(192, 192); fillMode: Image.PreserveAspectCrop; asynchronous: true }
    }

    InfoBar { visible: page.error !== ""; kind: "error"; title: qsTr("Nie udało się"); text: page.error }
    InfoBar {
        visible: Accounts.known && !Accounts.available
        kind: "info"; title: qsTr("Zarządzanie kontami niedostępne")
        text: qsTr("Zmienisz tylko własne hasło. Reszta wymaga usługi kont. Instalacja: ") + Backend.installCommand(["accountsservice"])
    }

    Section {
        title: qsTr("Twoje konto")
        Item {
            width: parent.width; height: 128
            Avatar { id: big; x: Style.s4; anchors.verticalCenter: parent.verticalCenter; width: 96; height: 96; user: page.me }
            Column {
                x: big.x + big.width + Style.s4; anchors.verticalCenter: parent.verticalCenter
                width: parent.width - x - Style.s4; spacing: 2
                Label { width: parent.width; text: page.me.title; level: "title"; textFormat: Text.PlainText; elide: Text.ElideRight; wrapMode: Text.NoWrap }
                Label { width: parent.width; secondary: true; textFormat: Text.PlainText
                        text: (page.me.realName ? page.me.name + " · " : "") + (Accounts.available ? page.role(page.me) : "") }
            }
        }
        SettingRow {
            visible: Accounts.available; icon: "photo"; title: qsTr("Obraz konta")
            description: qsTr("Widać go na ekranie Start, ekranie blokady i przy logowaniu.")
            Button { text: qsTr("Zmień…"); enabled: !Accounts.busy; onClicked: avatars.start(page.me) }
        }
        SettingRow {
            visible: Accounts.available; icon: "edit"; title: qsTr("Wyświetlana nazwa"); description: page.me.realName || qsTr("Nie ustawiono")
            Button { text: qsTr("Zmień…"); enabled: !Accounts.busy; onClicked: form.start(page.me) }
        }
        SettingRow {
            icon: "lock"; title: qsTr("Hasło")
            Button { text: qsTr("Zmień…"); enabled: !Accounts.busy; onClicked: passwords.start(page.me) }
        }
    }

    Section {
        visible: Fingerprint.available
        title: qsTr("Odcisk palca")
        SettingRow {
            icon: "fingerprint"; title: Fingerprint.enrolled.length ? qsTr("Dodane palce") : qsTr("Brak dodanych palców")
            description: Fingerprint.enrolled.map(f => Fingerprint.label(f)).join(", ") || Fingerprint.deviceName
            Button { text: qsTr("Dodaj…"); onClicked: finger.start() }
            Button { visible: Fingerprint.enrolled.length > 0; text: qsTr("Usuń wszystkie"); onClicked: Fingerprint.removeAll() }
        }
        SettingRow {
            icon: "lock"; title: qsTr("Odblokowuj ekran palcem")
            description: qsTr("Hasło działa zawsze. Po pięciu nieudanych próbach Kafel prosi już tylko o nie.")
            Switch { checked: SystemConfig.power.fingerprint; onToggled: (v) => SystemConfig.setPowerOption("fingerprint", v) }
        }
    }
    Connections { target: Fingerprint; function onRemoved(ok, message) { page.error = ok ? "" : message } }

    Section {
        visible: Accounts.available
        title: qsTr("Inni użytkownicy")
        Repeater {
            model: page.others
            SettingRow {
                id: row
                required property var modelData
                title: modelData.title
                description: (modelData.realName ? modelData.name + " · " : "") + page.role(modelData)
                image: modelData.icon
                icon: modelData.icon ? "" : "user"
                clickable: true; chevron: true
                onClicked: page.openUid = page.openUid === modelData.uid ? -1 : modelData.uid
                Button { visible: row.modelData.session !== ""; text: qsTr("Przełącz"); onClicked: Accounts.lockAndSwitch(row.modelData.session) }
                below: Flow {
                    visible: page.openUid === row.modelData.uid
                    width: parent.width; spacing: Style.s2
                    enabled: !Accounts.busy
                    Button { text: qsTr("Nazwa i typ…"); onClicked: form.start(row.modelData) }
                    Button { text: qsTr("Nowe hasło…"); onClicked: passwords.start(row.modelData) }
                    Button { text: qsTr("Obraz…"); onClicked: avatars.start(row.modelData) }
                    Button { text: row.modelData.loggedIn ? qsTr("Usuń (po wylogowaniu)") : qsTr("Usuń konto…"); enabled: !row.modelData.loggedIn; onClicked: removal.start(row.modelData) }
                }
            }
        }
        SettingRow {
            icon: "plus"; title: qsTr("Dodaj konto"); description: qsTr("Każda osoba ma własne pliki, programy i ustawienia.")
            clickable: !Accounts.busy; chevron: true
            onClicked: form.start(null)
        }
        SettingRow {
            visible: Accounts.canGreet
            icon: "external"; title: qsTr("Zaloguj inną osobę"); description: qsTr("Ten ekran się zablokuje, a Twoje programy będą działać dalej.")
            clickable: true; chevron: true
            onClicked: Accounts.lockAndSwitch("")
        }
    }

    Section {
        title: qsTr("Portfel haseł")
        readonly property var w: Wallet.status
        id: wallet
        Component.onCompleted: Wallet.refresh()
        SettingRow {
            icon: "lock"; title: "KWallet"
            description: !wallet.w.installed ? qsTr("Nie zainstalowany. Instalacja: ") + wallet.w.command
                       : !wallet.w.enabled ? qsTr("Wyłączony w ustawieniach KDE.")
                       : !wallet.w.login ? qsTr("Pyta o hasło po każdym zalogowaniu. Żeby otwierał się sam, zainstaluj: ") + wallet.w.command
                       : !wallet.w.created ? qsTr("Powstanie przy następnym logowaniu, z hasłem konta.")
                       : qsTr("Otwiera się przy logowaniu, jeśli ma to samo hasło co konto.")
            Label { visible: !!wallet.w.open && wallet.w.created; secondary: true; text: wallet.w.open === "open" ? qsTr("Otwarty") : qsTr("Zamknięty") }
        }
    }
}
