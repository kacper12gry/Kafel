import QtQuick
import Kafel.Ui
import KafelSettings
import KafelSettings.Core

Page {
    id: page
    title: "Użytkownicy"
    description: "Twoje konto i inne konta na tym komputerze."
    property string error: ""
    property var openUid: -1            // rozwinięte konto
    readonly property var me: Accounts.me
    readonly property var others: Accounts.users.filter(u => !u.me)
    function role(u) { return (u.admin ? "Administrator" : "Zwykłe konto") + (u.locked ? " · wyłączone" : u.loggedIn && !u.me ? " · zalogowany" : "") }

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
        title: user ? "Usunąć konto „" + user.title + "”?" : ""
        okText: choice === "keep" ? "Usuń konto" : "Usuń konto i pliki"
        function start(u) { user = u; choice = "keep"; open() }
        onAccepted: { Accounts.remove(user.uid, choice === "delete"); close() }
        Segmented { current: removal.choice; onSelected: (id) => removal.choice = id
                    model: [{ id: "keep", label: "Zostaw pliki" }, { id: "delete", label: "Usuń też pliki" }] }
        Label { width: parent.width; secondary: true
                text: removal.choice === "keep" ? "Folder domowy zostanie na dysku. Otworzy go administrator."
                                               : "Folder domowy, a w nim dokumenty, zdjęcia i ustawienia tej osoby, zniknie bezpowrotnie." }
    }
    component Avatar: Rectangle {
        id: av
        property var user
        color: Style.accent
        Label { anchors.centerIn: parent; visible: face.status !== Image.Ready; text: (av.user.title || "?").charAt(0).toUpperCase()
                color: Style.accentText; font.pixelSize: av.height * 0.45; font.weight: Font.Light }
        Image { id: face; anchors.fill: parent; source: av.user.icon; sourceSize: Qt.size(192, 192); fillMode: Image.PreserveAspectCrop; asynchronous: true }
    }

    InfoBar { visible: page.error !== ""; kind: "error"; title: "Nie udało się"; text: page.error }
    InfoBar {
        visible: Accounts.known && !Accounts.available
        kind: "info"; title: "Zarządzanie kontami niedostępne"
        text: "Zmienisz tylko własne hasło. Reszta wymaga usługi kont. Instalacja: " + Backend.installCommand(["accountsservice"])
    }

    Section {
        title: "Twoje konto"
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
            visible: Accounts.available; icon: "photo"; title: "Obraz konta"
            description: "Widać go na ekranie Start, ekranie blokady i przy logowaniu."
            Button { text: "Zmień…"; enabled: !Accounts.busy; onClicked: avatars.start(page.me) }
        }
        SettingRow {
            visible: Accounts.available; icon: "edit"; title: "Wyświetlana nazwa"; description: page.me.realName || "Nie ustawiono"
            Button { text: "Zmień…"; enabled: !Accounts.busy; onClicked: form.start(page.me) }
        }
        SettingRow {
            icon: "lock"; title: "Hasło"
            Button { text: "Zmień…"; enabled: !Accounts.busy; onClicked: passwords.start(page.me) }
        }
    }

    Section {
        visible: Fingerprint.available
        title: "Odcisk palca"
        SettingRow {
            icon: "fingerprint"; title: Fingerprint.enrolled.length ? "Dodane palce" : "Brak dodanych palców"
            description: Fingerprint.enrolled.map(f => Fingerprint.label(f)).join(", ") || Fingerprint.deviceName
            Button { text: "Dodaj…"; onClicked: finger.start() }
            Button { visible: Fingerprint.enrolled.length > 0; text: "Usuń wszystkie"; onClicked: Fingerprint.removeAll() }
        }
        SettingRow {
            icon: "lock"; title: "Odblokowuj ekran palcem"
            description: "Hasło działa zawsze. Po pięciu nieudanych próbach Kafel prosi już tylko o nie."
            Switch { checked: SystemConfig.power.fingerprint; onToggled: (v) => SystemConfig.setPowerOption("fingerprint", v) }
        }
    }
    Connections { target: Fingerprint; function onRemoved(ok, message) { page.error = ok ? "" : message } }

    Section {
        visible: Accounts.available
        title: "Inni użytkownicy"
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
                Button { visible: row.modelData.session !== ""; text: "Przełącz"; onClicked: Accounts.lockAndSwitch(row.modelData.session) }
                below: Flow {
                    visible: page.openUid === row.modelData.uid
                    width: parent.width; spacing: Style.s2
                    enabled: !Accounts.busy
                    Button { text: "Nazwa i typ…"; onClicked: form.start(row.modelData) }
                    Button { text: "Nowe hasło…"; onClicked: passwords.start(row.modelData) }
                    Button { text: "Obraz…"; onClicked: avatars.start(row.modelData) }
                    Button { text: row.modelData.loggedIn ? "Usuń (po wylogowaniu)" : "Usuń konto…"; enabled: !row.modelData.loggedIn; onClicked: removal.start(row.modelData) }
                }
            }
        }
        SettingRow {
            icon: "plus"; title: "Dodaj konto"; description: "Każda osoba ma własne pliki, programy i ustawienia."
            clickable: !Accounts.busy; chevron: true
            onClicked: form.start(null)
        }
        SettingRow {
            visible: Accounts.canGreet
            icon: "external"; title: "Zaloguj inną osobę"; description: "Ten ekran się zablokuje, a Twoje programy będą działać dalej."
            clickable: true; chevron: true
            onClicked: Accounts.lockAndSwitch("")
        }
    }

    Section {
        title: "Portfel haseł"
        readonly property var w: Wallet.status
        id: wallet
        Component.onCompleted: Wallet.refresh()
        SettingRow {
            icon: "lock"; title: "KWallet"
            description: !wallet.w.installed ? "Nie zainstalowany. Instalacja: " + wallet.w.command
                       : !wallet.w.enabled ? "Wyłączony w ustawieniach KDE."
                       : !wallet.w.login ? "Pyta o hasło po każdym zalogowaniu. Żeby otwierał się sam, zainstaluj: " + wallet.w.command
                       : !wallet.w.created ? "Powstanie przy następnym logowaniu, z hasłem konta."
                       : "Otwiera się przy logowaniu, jeśli ma to samo hasło co konto."
            Label { visible: !!wallet.w.open && wallet.w.created; secondary: true; text: wallet.w.open === "open" ? "Otwarty" : "Zamknięty" }
        }
    }
}
