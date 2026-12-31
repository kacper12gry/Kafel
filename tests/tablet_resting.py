#!/usr/bin/env python3
"""Okna, których nie widać (tryb tabletu, minimalizacja, inny pulpit), nie rysują w tle (scripts/test-tablet.sh).

Trzy programy z ciągłą animacją zapisują każdą klatkę do dziennika. Liczymy klatki okna z przodu i ukrytych: ukryte mają
dostać najwyżej kilka na sekundę, po przełączeniu wrócić od razu, a program z odtwarzaczem MPRIS rysować dalej.
"""
import os, re, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
base = open(os.path.join(ROOT, "tests", "tablet.py")).read()
exec(compile(base.split("# ----------")[0].replace('":92"', '":94"'), "tablet.py", "exec"))       # wspólne narzędzia

PLAYER = r'''
import sys
from gi.repository import Gio, GLib
xml = """<node><interface name="org.mpris.MediaPlayer2"><property name="Identity" type="s" access="read"/><property name="DesktopEntry" type="s" access="read"/></interface>
<interface name="org.mpris.MediaPlayer2.Player"><property name="PlaybackStatus" type="s" access="read"/></interface></node>"""
values = {"Identity": "Test", "DesktopEntry": sys.argv[1], "PlaybackStatus": "Playing"}
def ready(bus, name):
    for i in Gio.DBusNodeInfo.new_for_xml(xml).interfaces:
        bus.register_object("/org/mpris/MediaPlayer2", i, None, lambda c, s, p, i, n: GLib.Variant("s", values[n]), None)
Gio.bus_own_name(Gio.BusType.SESSION, "org.mpris.MediaPlayer2.test", 0, ready, None, None)
GLib.MainLoop().run()
'''


def frames(seconds=2.0):
    """Klatki na sekundę każdego okna"""
    log = os.path.join(OUT, "clients.log")
    start = os.path.getsize(log); t = time.time(); time.sleep(seconds)
    with open(log) as f:
        f.seek(start); text = f.read()
    t = time.time() - t
    return {n: round(len(re.findall(rf"klatka {n}\b", text)) / t, 1) for n in "ABC"}


def main():
    if os.path.exists(os.path.join(OUT, "clients.log")): os.remove(os.path.join(OUT, "clients.log"))
    procs.append(subprocess.Popen(["Xvfb", DISPLAY, "-screen", "0", f"{W}x{H}x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    bus = subprocess.Popen(["dbus-daemon", "--session", "--nofork", "--print-address"], stdout=subprocess.PIPE, text=True); procs.append(bus)
    env["DBUS_SESSION_BUS_ADDRESS"] = bus.stdout.readline().strip()
    time.sleep(1)
    kafel = subprocess.Popen([KAFEL], env=env, stdout=open(os.path.join(OUT, "kafel.log"), "w"), stderr=subprocess.STDOUT); procs.append(kafel)
    if not wait(lambda s: s["area"]["w"] > 0, 15): check("Kafel wystartował", False); return
    xdo("key", "Escape"); time.sleep(0.4)
    for n in "ABC":
        client("title=" + n, "w=400", "h=300", "anim"); wait(lambda s: win(n, s) and win(n, s)["mapped"])
    time.sleep(0.8); f = frames(); print("      pulpit:", f)
    check("pulpit: wszystkie okna rysują", all(v > 8 for v in f.values()), f)

    set_tablet("on"); wait(lambda s: s["tablet"]["on"] and visible(s) == ["C"]); time.sleep(1)
    f = frames(); print("      tryb tabletu, z przodu C:", f)
    check("tryb tabletu: okno z przodu rysuje dalej", f["C"] > 8, f)
    check("tryb tabletu: ukryte okna prawie nie rysują", f["A"] <= 3 and f["B"] <= 3, f)

    xdo("key", "super+Tab"); st = wait(lambda s: len(visible(s)) == 1 and visible(s) != ["C"] and s); front = visible(st)[0] if st else "?"
    f = frames(1.5); print(f"      po przełączeniu, z przodu {front}:", f)
    check("po przełączeniu nowe okno rysuje od razu, poprzednie przestaje", st is not None and f[front] > 8 and f["C"] <= 3, f)

    app = subprocess.Popen(["python3", "-c", PLAYER, "org.qt-project.qml"], env=env); procs.append(app)
    ok = wait(lambda s: not any(w["resting"] for w in s["windows"])); f = frames(); print("      z odtwarzaczem MPRIS:", f)
    check("program z odtwarzaczem MPRIS rysuje w tle", ok is not None and all(v > 8 for v in f.values()), f)
    app.terminate(); app.wait()
    ok = wait(lambda s: sum(w["resting"] for w in s["windows"]) == 2); time.sleep(0.5); f = frames()
    check("po zamknięciu odtwarzacza znowu odpoczywa", ok is not None and sorted(f.values())[1] <= 3, f)

    set_tablet("off"); wait(lambda s: not s["tablet"]["on"] and len(visible(s)) == 3); time.sleep(0.5); f = frames()
    check("po wyłączeniu trybu tabletu rysują wszystkie", all(v > 8 for v in f.values()), f)
    front = next(w["title"] for w in state()["windows"] if w["active"]); rest = [n for n in "ABC" if n != front]
    xdo("key", "ctrl+alt+shift+Right"); wait(lambda s: s["workspace"] == 1 and visible(s) == [front]); time.sleep(0.5); f = frames(); print(f"      {front} na drugim pulpicie:", f)
    check("Ctrl+Alt+Shift+strzałka przenosi okno", state()["workspace"] == 1 and win(front)["workspace"] == 1 and win(front)["visible"], state()["workspace"])
    check("okna na innym pulpicie prawie nie rysują", f[front] > 8 and all(f[n] <= 3 for n in rest), f)
    xdo("key", "ctrl+alt+shift+Left"); wait(lambda s: s["workspace"] == 0 and len(visible(s)) == 3); time.sleep(0.5); f = frames(1.5)
    check("po powrocie rysują wszystkie", win(front)["workspace"] == 0 and all(v > 8 for v in f.values()), f)
    xdo("key", "super+Down"); wait(lambda s: win(front, s)["minimized"], 2)
    if not win(front)["minimized"]: xdo("key", "super+Down"); wait(lambda s: win(front, s)["minimized"], 2)
    time.sleep(0.5); f = frames(); print(f"      {front} zminimalizowane:", f)
    check("okno zminimalizowane prawie nie rysuje", win(front)["minimized"] and f[front] <= 3 and all(f[n] > 8 for n in rest), f)
    check("Kafel działa", kafel.poll() is None)


try: main()
except Exception:
    import traceback
    traceback.print_exc(); failures.append("wyjątek")
finally:
    for p in reversed(procs): p.terminate()
    time.sleep(0.5)
    for p in procs:
        if p.poll() is None: p.kill()
    print(f"\nokna w tle: {passed} OK, {len(failures)} BŁĄD")
    sys.exit(1 if failures else 0)
