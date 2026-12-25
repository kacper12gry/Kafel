import QtQuick
import Kafel.Core
import Kafel.Ui

// Klawiatura ekranowa: kiedy się pokazuje i o ile podjeżdża ekran (wygląd: OnScreenKeyboard, uchwyt: OskHandle).
Item {
    id: ctl
    property var shell
    property Item osk
    property Item oskHandle

    // Sama, gdy aktywne jest pole tekstowe programu albo powłoki: w trybie tabletu zawsze, poza nim – po dotknięciu palcem
    // (na ekranie blokady to jedyna droga do hasła bez klawiatury). Ręcznie: przycisk klawiatury w zasobniku.
    property bool oskShown: false
    property bool oskAuto: false          // pokazana sama – sama też zniknie
    readonly property real oskHeight: osk.height
    readonly property bool shellFieldFocused: !!shell.activeFocusItem && shell.activeFocusItem.cursorPosition !== undefined
                                              && shell.activeFocusItem.insert !== undefined && shell.activeFocusItem.visible
    function oskShow(auto) { if (!oskShown) oskAuto = auto; oskShown = true }
    function oskHide() { oskShown = false; oskAuto = false }

    // --- przesunięcie ekranu nad klawiaturę (jak w telefonie) ---
    // Okna jadą w górę tyle, by kursor pola tekstowego był nad klawiaturą (bez znanego kursora – o całą
    // klawiaturę). Uchwyt nad klawiaturą przesuwa obszar ręcznie: w dół – widać zakrytą górę, w górę – dół.
    // górna krawędź klawiatury razem z uchwytem przesuwania (30 px nad nią)
    readonly property real oskTop: oskShown ? shell.height - osk.height - 30 : shell.height
    readonly property real oskMaxPan: oskShown ? Math.max(0, shell.workArea.y + shell.workArea.height - oskTop) : 0
    property real oskPan: 0
    property bool oskPanManual: false      // przesunięte uchwytem – nie poprawiamy samo, dopóki klawiatura jest
    Behavior on oskPan { enabled: !oskHandle.dragging; NumberAnimation { duration: Style.ms(220); easing.type: Easing.OutCubic } }
    function setOskPan(v) { oskPan = Math.max(0, Math.min(oskMaxPan, v)) }
    function oskFitPan() {
        if (!oskShown) { oskPan = 0; oskPanManual = false; return }
        if (oskPanManual || shellFieldFocused) return          // pola powłoki (Start, Uruchom) są wysoko
        var r = shell.contentRoot.mapFromItem(null, Qt.inputMethod.cursorRectangle)      // bez lupy
        // prostokąt wysłany przy innym rozmiarze okna jest nieaktualny (Qt w programie nie ponawia go po zmianie
        // rozmiaru, np. maksymalizacji w trybie tabletu) – wtedy ekran jedzie o całą klawiaturę
        var w = shell.activeWindow
        var fresh = !!w && Math.abs(w.contentWidth - oskRectWin.width) < 1 && Math.abs(w.contentHeight - oskRectWin.height) < 1
        if (Osk.textFieldFocused && r.height > 0 && fresh) {
            // kursor w układzie okna powłoki – z bieżącym przesunięciem; wracamy do położenia bez przesunięcia
            var bottom = r.y + r.height + oskPan
            setOskPan(bottom + 24 - oskTop)
        } else {
            setOskPan(oskMaxPan)
        }
    }
    onOskShownChanged: { oskPanManual = false; oskFitLater.restart() }
    onOskMaxPanChanged: if (oskPan > oskMaxPan) oskPan = oskMaxPan
    Timer { id: oskFitLater; interval: 400; onTriggered: oskFitPan() }     // po ułożeniu okna i wysokości klawiatury
    // Prostokąt kursora zmienia się też od naszego przesunięcia i od ruchu okna (maksymalizacja) – „od programu”
    // jest tylko zmiana położenia względem treści okna; wtedy zapamiętujemy rozmiar okna, przy którym przyszedł
    property real oskRectLocalY: -1
    property size oskRectWin: Qt.size(-1, -1)
    Connections {
        target: Qt.inputMethod
        function onCursorRectangleChanged() {
            var w = shell.activeWindow
            var origin = w && w.clientItem ? w.clientItem.mapToItem(shell.contentRoot, 0, 0) : Qt.point(0, -oskPan)
            var local = shell.contentRoot.mapFromItem(null, Qt.inputMethod.cursorRectangle).y - origin.y
            if (Math.abs(local - oskRectLocalY) > 0.5) {
                oskRectLocalY = local
                // razem z nowym rozmiarem okna program wysyła jeszcze położenie pola sprzed nowego układu (Qt ze
                // skalą ułamkową) – takiego nie bierzemy: ekran jedzie wtedy o całą klawiaturę
                var settled = Date.now() - oskWinResizedAt > 150
                oskRectWin = w && settled ? Qt.size(w.contentWidth, w.contentHeight) : Qt.size(-1, -1)
                if (oskShown && !oskPanManual) oskFitLater.restart()
            }
        }
    }
    property double oskWinResizedAt: 0
    Connections {
        target: shell.activeWindow
        function onContentHeightChanged() { oskWinResizedAt = Date.now() }
        function onContentWidthChanged() { oskWinResizedAt = Date.now() }
    }
    Connections {
        target: shell.activeWindow
        enabled: oskShown && !oskPanManual
        function onContentHeightChanged() { oskFitLater.restart() }
        function onContentWidthChanged() { oskFitLater.restart() }
    }
    function oskEvaluate() {
        const field = Osk.textFieldFocused || shellFieldFocused
        if (field && !oskShown && (Osk.tabletMode || Osk.lastInputTouch))
            oskShow(true)
        else if (!field && oskShown && oskAuto)
            oskHideLater.restart()
        if (field) oskHideLater.stop()
    }
    Timer { id: oskHideLater; interval: 300; onTriggered: if (!(Osk.textFieldFocused || shellFieldFocused) && oskAuto) oskHide() }
    onShellFieldFocusedChanged: oskEvaluate()
    Connections {
        target: Osk
        function onTextFieldFocusedChanged() { oskEvaluate() }
        // palec w polu powłoki, które już ma fokus (Uruchom otwarte skrótem, klawiatura schowana przyciskiem)
        function onTouched(window, pos) {
            const field = window === shell && shellFieldFocused && !oskShown ? shell.activeFocusItem : null
            if (field && field.contains(field.mapFromItem(null, pos.x, pos.y))) oskShow(true)
        }
        function onTabletModeChanged() { if (!Osk.tabletMode && oskAuto) oskHide(); else oskEvaluate() }
    }
}
