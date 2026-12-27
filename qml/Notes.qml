import QtQuick
import Kafel.Core
import Kafel.Ui

// Powiadomienia: historia (lista w zasobniku), dymki w prawym górnym rogu, „nie przeszkadzać”.
Item {
    id: notes
    property var shell
    readonly property alias toasts: toastModel
    readonly property alias toastItems: toastList
    anchors.fill: parent
    ListModel { id: toastModel }
    ListModel { id: historyModel }
    readonly property alias notificationHistory: historyModel      // historia powiadomień (TrayFlyout)
    property int unread: 0
    readonly property bool dnd: SystemConfig.notifications.dnd === true
    function setDnd(on) { SystemConfig.setNotification("dnd", on) }
    // wpis dymka i listy: wszystkie pola (ListModel nie dodaje ról później), akcje jako JSON – nie trzyma list obiektów
    function note(fields) {
        var n = { nid: 0, app: "Kafel", icon: "", picture: "", summary: "", body: "", timeout: 6000, actions: "[]", hasDefault: false,
                  reply: false, replyHint: "", replyLabel: "", progress: -1, when: Date.now(), live: false, banner: false }
        for (var k in fields) if (n[k] !== undefined) n[k] = k === "actions" ? JSON.stringify(fields[k] || []) : fields[k]
        return n
    }
    function findNote(model, nid) {
        for (var i = 0; i < model.count; ++i) if (model.get(i).nid === nid) return i
        return -1
    }
    function pushHistory(n) {
        var at = n.nid ? findNote(historyModel, n.nid) : -1
        if (at >= 0) historyModel.remove(at)            // nowa treść tego samego powiadomienia (np. postęp) – jeden wpis
        historyModel.insert(0, n)
        while (historyModel.count > 50) dropHistory(historyModel.count - 1)
        if (shell.trayPanel !== "notifications" && at < 0) unread++
    }
    function dropHistory(i) { var n = historyModel.get(i), nid = n.nid, live = n.live; historyModel.remove(i); if (live) Notifications.dismiss(nid, 2) }
    function clearHistory() { while (historyModel.count) dropHistory(historyModel.count - 1); unread = 0 }
    function addToast(n) {
        var at = findNote(toastModel, n.nid)
        if (at >= 0) { toastModel.set(at, n); return }
        toastModel.append(n)
        while (toastModel.count > 5) toastModel.remove(0)      // starsze zostają na liście
    }

    // Ekran blokady: to, co przyszło od zablokowania i pokazałoby się w dymku (bez „Nie przeszkadzaj” i „Tylko lista”).
    // „apps” – jeden wpis na program, bez treści
    function lockNotes(since, kind) {
        const out = []
        for (let i = 0; i < historyModel.count; ++i) {
            const n = historyModel.get(i)
            if (n.when < since) break
            if (!n.banner) continue
            const same = kind === "apps" ? out.find(o => o.app === n.app) : null
            if (same) { same.count++; continue }
            out.push({ app: n.app, icon: n.icon, when: n.when, count: 1, picture: kind === "all" ? n.picture : "", summary: kind === "all" ? n.summary : "", body: kind === "all" ? n.body : "" })
        }
        return out
    }

    // krótkie powiadomienie wewnętrzne (zrzut ekranu, błędy)
    // urgent: także przy „Nie przeszkadzaj” i dłużej (np. słaba bateria)
    // actions: [{ key, label }] – przyciski, handler(key) po kliknięciu (kliknięcie dymka = pierwszy); zwraca numer dymka
    // body to zwykły tekst (bywa w nim tytuł okna albo nazwa pliku), a dymek pokazuje StyledText
    function toast(summary, body, urgent, actions, handler) {
        body = String(body || "").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/\n/g, "<br>")
        pushHistory(note({ summary: summary, body: body, banner: !dnd || !!urgent }))
        if (dnd && !urgent) return 0
        var nid = 900000 + (++toastSeq)
        if (handler) toastHandlers[nid] = handler
        addToast(note({ nid: nid, summary: summary, body: body, timeout: urgent ? 20000 : handler ? 12000 : 5000, actions: actions, hasDefault: !!handler, live: true }))
        return nid
    }
    property var toastHandlers: ({})
    function closeToast(nid) {
        var at = findNote(toastModel, nid)
        if (at >= 0) toastModel.remove(at)
        delete toastHandlers[nid]
    }
    // kliknięty dymek ("default") albo jego przycisk: dymki Kafla mają własną obsługę, pozostałe należą do programów.
    // Dymek programu znika po sygnale closed – powiadomienie „resident” zostaje.
    function invokeToast(nid, key, actions) {
        if (nid <= 900000) { Notifications.invoke(nid, key); return }
        var h = toastHandlers[nid]
        closeToast(nid)
        if (h) h(key === "default" && actions.length ? actions[0].key : key)
    }
    property int toastSeq: 0

    // karty trwających operacji programów: same chowają się po chwili, dalej są na liście i na ikonie programu
    ListModel { id: jobModel }
    readonly property alias jobItems: jobList
    function hideJob(id) { for (let i = 0; i < jobModel.count; ++i) if (jobModel.get(i).job === id) { jobModel.remove(i); return } }
    Connections {
        target: JobViews
        function onAdded(id) { if (!notes.dnd) { jobModel.append({ job: id }); while (jobModel.count > 3) jobModel.remove(0) } }
        function onRemoved(id) { notes.hideJob(id) }
    }
    Connections {
        target: Notifications
        function onNotified(n) {
            var entry = note(n)
            entry.live = true
            pushHistory(entry)
            if (n.banner) addToast(entry)
        }
        function onClosed(id) {
            var at = findNote(toastModel, id), old = findNote(historyModel, id)
            if (at >= 0) toastModel.remove(at)
            if (old >= 0) historyModel.setProperty(old, "live", false)
        }
    }

    // dymki (prawy górny róg)
    Column {
        visible: shell.trayPanel !== "notifications"       // lista pokazuje to samo
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 12
        spacing: 8
        Repeater {
            id: jobList
            model: jobModel
            Rectangle {
                id: jobCard
                required property int job
                readonly property alias content: jobBody
                width: 340
                height: jobBody.height
                color: Style.surface
                border.color: Style.accent
                border.width: 2
                JobCard { id: jobBody; width: parent.width; jobId: jobCard.job; closable: true; onCloseRequested: notes.hideJob(jobCard.job) }
                HoverHandler { id: jobHover; acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad }
                Timer { interval: 8000; running: !jobHover.hovered && !shell.locked; onTriggered: notes.hideJob(jobCard.job) }
            }
        }
        Repeater {
            id: toastList
            model: toastModel
            delegate: Rectangle {
                id: toast
                required property int nid
                required property int timeout
                required property double when
                required property var model
                readonly property alias content: body
                width: 340
                height: body.height
                color: Style.surface
                border.color: Style.accent
                border.width: 2
                NoteContent {
                    id: body
                    width: parent.width
                    host: shell
                    note: ({ app: toast.model.app, icon: toast.model.icon, picture: toast.model.picture, summary: toast.model.summary, body: toast.model.body,
                             actions: toast.model.actions, replyHint: toast.model.replyHint, replyLabel: toast.model.replyLabel, progress: toast.model.progress })
                    // bez akcji domyślnej kliknięcie tylko zamyka dymek
                    onInvoked: (key) => invokeToast(toast.nid, key, body.buttons)
                    onReplied: (text) => Notifications.reply(toast.nid, text)
                    onCloseRequested: { const nid = toast.nid; if (nid > 900000) closeToast(nid); else Notifications.dismiss(nid, 2) }
                }
                HoverHandler { id: hover; acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad }
                onWhenChanged: if (life.running) life.restart()
                Timer {     // 0: zostaje do kliknięcia (pilne); pod kursorem, w trakcie pisania i za blokadą czeka
                    id: life
                    interval: Math.max(1, toast.timeout)
                    running: toast.timeout > 0 && !hover.hovered && !body.replying && !shell.locked
                    onTriggered: { const nid = toast.nid; closeToast(nid); if (nid <= 900000) Notifications.expired(nid) }
                }
            }
        }
    }
}
