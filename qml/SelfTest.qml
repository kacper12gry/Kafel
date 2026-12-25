import QtQuick
import Kafel.Core
import Kafel.Ui

// Kroki wykonywane w testach (KAFEL_SELFTEST) i udawany dotyk.
Item {
    id: selftest
    property var shell
    property var consentDialog
    property var runDialog
    // Do testów: KAFEL_SELFTEST="run:polecenie@ms;snap:tr@ms;max:@ms" – kroki wykonywane po zadanym czasie
    function selftestStep(step) {
        var i = step.indexOf(":"), kind = step.substring(0, i), arg = step.substring(i + 1)
        if (kind === "run") Launcher.run(arg)
        else if (kind === "snap" && shell.activeWindow) shell.activeWindow.snapTo(arg)
        else if (kind === "restore" && shell.activeWindow) shell.activeWindow.restore()
        else if (kind === "touch") simTouch(arg)
        else if (kind === "consent") { consentDialog.open = false; shell.screencast.consent(arg === "allow") }
        else if (kind === "job") JobViews.ids.forEach(id => arg === "cancel" ? JobViews.cancel(id) : JobViews.setPaused(id, arg === "pause"))
        else if (kind === "power") shell.powerAction(arg)
        else if (kind === "auth") Authenticator.authenticate(arg)      // test PAM: jedna próba hasła
        else if (kind === "do") {      // lock | unlock | screenshot | run | calendar
            if (arg === "lock") shell.lock()
            else if (arg === "unlock") shell.unlock()
            else if (arg === "screenshot") shell.screenshot(false)
            else if (arg === "run") runDialog.open()
        }
    }
    function startSelftest() {
        var s = Launcher.environment("KAFEL_SELFTEST")
        if (!s || Recovery.active) return          // po awarii kroki testu się nie powtarzają
        s.split(";").forEach(function (item) {
            var at = item.lastIndexOf("@")
            var t = Qt.createQmlObject('import QtQuick; Timer { property string step }', shell)
            t.step = item.substring(0, at); t.interval = parseInt(item.substring(at + 1))
            t.triggered.connect(function () { selftestStep(t.step) })
            t.start()
        })
    }

    // symulacja gestów dotykowych (testy): KAFEL_SELFTEST="touch:edge-right@2000"
    function simTouch(kind) {
        var w = shell.width, h = shell.height, g = Gestures
        function seq(ids, from, to, steps) {
            for (var i = 0; i < ids.length; ++i) g.feedTouch(ids[i], from[i][0], from[i][1], 0)
            for (var s = 1; s <= steps; ++s)
                for (var j = 0; j < ids.length; ++j)
                    g.feedTouch(ids[j], from[j][0] + (to[j][0] - from[j][0]) * s / steps, from[j][1] + (to[j][1] - from[j][1]) * s / steps, 1)
            for (var k = 0; k < ids.length; ++k) g.feedTouch(ids[k], to[k][0], to[k][1], 2)
        }
        var c = [[w / 2 - 60, h / 2], [w / 2, h / 2], [w / 2 + 60, h / 2]]
        function moved(dx, dy) { return c.map(p => [p[0] + dx, p[1] + dy]) }
        switch (kind) {
        case "edge-right": seq([1], [[w - 3, h / 2]], [[w - 160, h / 2]], 8); break
        case "edge-left": seq([1], [[3, h / 2]], [[160, h / 2]], 8); break
        case "edge-bottom": seq([1], [[w / 2, h - 3]], [[w / 2, h - 160]], 8); break
        case "edge-top": seq([1], [[w / 2, 3]], [[w / 2, 140]], 8); break
        case "edge-top-long": seq([1], [[w / 2, 3]], [[w / 2, h * 0.6]], 12); break
        case "hold-left": g.feedTouch(1, 3, h / 2, 0); for (var a = 1; a <= 4; ++a) g.feedTouch(1, 3 + a * 18, h / 2, 1); break       // bez puszczenia (podgląd)
        case "hold-top": g.feedTouch(1, w / 2, 3, 0); for (var b = 1; b <= 10; ++b) g.feedTouch(1, w / 2, 3 + b * 28, 1); break
        case "hold-top-far": g.feedTouch(1, w / 2, 3, 0); for (var c2 = 1; c2 <= 14; ++c2) g.feedTouch(1, w / 2, 3 + c2 * 30, 1); break
        case "release": g.feedTouch(1, w / 2, h / 2, 2); break
        case "press-top": g.feedTouch(1, w / 2, 3, 0); break                                      // palec na górnej krawędzi…
        case "drag-down": for (var e = 1; e <= 10; ++e) g.feedTouch(1, w / 2, 3 + e * 25, 1); break     // …i w dół
        case "swipe3-up": seq([1, 2, 3], c, moved(0, -260), 8); break
        case "swipe3-down": seq([1, 2, 3], c, moved(0, 260), 8); break
        case "swipe3-left": seq([1, 2, 3], c, moved(-260, 0), 8); break
        case "swipe3-right": seq([1, 2, 3], c, moved(260, 0), 8); break
        }
    }
}
