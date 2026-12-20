#!/usr/bin/env python3
"""Schowek zaznaczenia, xdg-activation, akcje powiadomień i klawisze multimediów
(uruchamia scripts/test-desktop-protocols.sh w kontenerze, na prywatnym D-Bus).

Kafel na Xvfb (platforma xcb), program testowy tools/proto-test.c, xdotool; powiadomienia przez
org.freedesktop.Notifications, atrapa odtwarzacza MPRIS (org.mpris.MediaPlayer2.atrapa).
"""
import json, os, queue, subprocess, sys, tempfile, threading, time

from gi.repository import Gio, GLib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.environ.get("KAFEL_BUILD", os.path.join(ROOT, "build"))
OUT = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp(prefix="kafel-proto-")
DISPLAY = ":96"
SW, SH = 1366, 768          # jak okno Kafla na X11 (pasek zadań na dole widoczny)

run = tempfile.mkdtemp(prefix="kafel-proto-run-")
os.chmod(run, 0o700)
home = tempfile.mkdtemp(prefix="kafel-proto-home-")
state_file = os.path.join(run, "wm.json")
env = dict(os.environ, DISPLAY=DISPLAY, XDG_RUNTIME_DIR=run, HOME=home, LIBGL_ALWAYS_SOFTWARE="1",
           QT_QPA_PLATFORM="xcb", KAFEL_WM_STATE=state_file, LANG="C.UTF-8", LC_ALL="C.UTF-8",
           XKB_DEFAULT_LAYOUT="us", QT_FORCE_STDERR_LOGGING="1", KAFEL_XWAYLAND="0")
env.pop("WAYLAND_DISPLAY", None)
procs, failures, passed = [], [], 0
bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)


def pump(seconds):
    """Czekanie z obsługą sygnałów D-Bus."""
    end = time.time() + seconds
    ctx = GLib.MainContext.default()
    while time.time() < end:
        while ctx.pending():
            ctx.iteration(False)
        time.sleep(0.02)


def sh(*a):
    return subprocess.run(a, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout


def xdo(*a):
    sh("xdotool", *map(str, a))


def state():
    for _ in range(10):
        try:
            with open(state_file) as f:
                return json.load(f)
        except Exception:
            time.sleep(0.02)
    return None


def win(title, st=None):
    for w in ((st or state()) or {}).get("windows", []):
        if w["title"] == title:
            return w
    return None


def wait(pred, timeout=6.0, step=0.1):
    end = time.time() + timeout
    while time.time() < end:
        st = state()
        if st:
            try:
                r = pred(st)
                if r:
                    return r
            except (KeyError, TypeError):
                pass
        pump(step)
    return None


def check(name, cond, detail=""):
    global passed
    if cond:
        passed += 1
        print(f"OK    {name}")
    else:
        failures.append(name)
        print(f"BŁĄD  {name}  {detail}")


def shot(name):
    sh("import", "-display", DISPLAY, "-window", "root", os.path.join(OUT, name + ".png"))


class Client:
    def __init__(self, *args):
        sock = next(n for n in os.listdir(run) if n.startswith("kafel-") and not n.endswith(".lock") and "." not in n)
        e = dict(env, WAYLAND_DISPLAY=sock)
        e.pop("DISPLAY", None)
        self.p = subprocess.Popen([os.path.join(BUILD, "kafel-proto-test"), *args], env=e,
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        procs.append(self.p)
        self.q, self.log = queue.Queue(), []
        threading.Thread(target=lambda: [self.q.put(l.rstrip("\n")) for l in self.p.stdout], daemon=True).start()

    def expect(self, pred, timeout=4.0):
        end = time.time() + timeout
        while time.time() < end:
            try:
                line = self.q.get(timeout=0.1)
            except queue.Empty:
                continue
            self.log.append(line)
            if pred(line):
                return line
        return None


def click_center(title):
    f = win(title)["frame"]
    xdo("mousemove", f["gx"] + f["w"] // 2, f["gy"] + f["h"] // 2)
    xdo("click", 1)


def active(title):
    return wait(lambda s: (w := win(title, s)) and w["active"] and w)


# --- atrapa odtwarzacza MPRIS ---
MPRIS_XML = """<node>
 <interface name="org.mpris.MediaPlayer2"><method name="Raise"/>
  <property name="Identity" type="s" access="read"/><property name="DesktopEntry" type="s" access="read"/></interface>
 <interface name="org.mpris.MediaPlayer2.Player">
  <method name="PlayPause"/><method name="Next"/><method name="Previous"/><method name="Stop"/>
  <property name="PlaybackStatus" type="s" access="read"/><property name="Metadata" type="a{sv}" access="read"/>
  <property name="CanGoNext" type="b" access="read"/><property name="CanGoPrevious" type="b" access="read"/></interface>
</node>"""
mpris_calls = []
mpris_status = ["Paused"]


def mpris_method(conn, sender, path, iface, method, params, inv):
    mpris_calls.append(method)
    if method == "PlayPause":
        mpris_status[0] = "Playing" if mpris_status[0] != "Playing" else "Paused"
        conn.emit_signal(None, path, "org.freedesktop.DBus.Properties", "PropertiesChanged",
                         GLib.Variant("(sa{sv}as)", ("org.mpris.MediaPlayer2.Player",
                                                     {"PlaybackStatus": GLib.Variant("s", mpris_status[0])}, [])))
    inv.return_value(None)


def mpris_prop(conn, sender, path, iface, prop):
    return {"Identity": GLib.Variant("s", "Atrapa"), "DesktopEntry": GLib.Variant("s", "atrapa"),
            "PlaybackStatus": GLib.Variant("s", mpris_status[0]),
            "Metadata": GLib.Variant("a{sv}", {"xesam:title": GLib.Variant("s", "Utwór testowy"),
                                               "mpris:trackid": GLib.Variant("o", "/t/1")}),
            "CanGoNext": GLib.Variant("b", True), "CanGoPrevious": GLib.Variant("b", True)}.get(prop)


def mpris_start():
    node = Gio.DBusNodeInfo.new_for_xml(MPRIS_XML)
    for i in node.interfaces:
        bus.register_object("/org/mpris/MediaPlayer2", i, mpris_method, mpris_prop, None)
    Gio.bus_own_name_on_connection(bus, "org.mpris.MediaPlayer2.atrapa", Gio.BusNameOwnerFlags.NONE, None, None)


def main():
    x = subprocess.Popen(["Xvfb", DISPLAY, "-screen", "0", f"{SW}x{SH}x24", "-nolisten", "tcp"],
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    procs.append(x)
    time.sleep(1.5)
    kafel = subprocess.Popen([os.path.join(BUILD, "kafel")], env=env, stdout=open(os.path.join(OUT, "kafel.log"), "w"),
                             stderr=subprocess.STDOUT)
    procs.append(kafel)
    if not wait(lambda s: s.get("screens") and s, 15):
        check("Kafel wystartował", False)
        return
    xdo("mousemove", 600, 300)
    xdo("key", "Escape")
    pump(0.6)

    # ================= schowek zaznaczenia =================
    a = Client("primary-set", "Zaznacz", "zaznaczony tekst ąę")
    a.expect(lambda l: l == "set")
    a.expect(lambda l: l == "ready", 1.0)
    check("program widzi zwp_primary_selection_device_manager_v1", "ready" in a.log, a.log)
    check("program z fokusem ustawia zaznaczenie", "set" in a.log, a.log)
    b = Client("primary-get", "Wklej")
    got = b.expect(lambda l: l.startswith("got"))
    check("drugi program po dostaniu fokusu ma zaznaczenie pierwszego (wklejanie środkowym przyciskiem)",
          got == "got zaznaczony tekst ąę", (got, b.log))
    a.p.terminate()
    gone = b.expect(lambda l: l in ("none",) or l.startswith("got"))
    check("zamknięcie programu ze zaznaczeniem: zaznaczenie znika", gone == "none", (gone, b.log[-3:]))
    c = Client("primary-set", "Zaznacz2", "drugie")
    c.expect(lambda l: l == "set")
    b.expect(lambda l: l == "none", 0.3)
    check("nowe zaznaczenie nie trafia do programu bez fokusu", b.expect(lambda l: l.startswith("got"), 1.0) is None, b.log[-3:])
    for p in (b, c):
        p.p.terminate()
    wait(lambda s: not s["windows"])

    # ================= xdg-activation =================
    tok1, tok2 = os.path.join(run, "tok1"), os.path.join(run, "tok2")
    cel = Client("activate", "Cel", tok1)
    check("program widzi xdg_activation_v1", cel.expect(lambda l: l == "ready") is not None, cel.log)
    active("Cel")
    xdo("key", "super+Left")
    pump(0.5)
    zr = Client("token", "Link", tok1)
    zr.expect(lambda l: l == "ready")
    active("Link")
    xdo("key", "super+Right")
    pump(0.5)
    check("okno z linkiem aktywne, cel w tle", (w := win("Cel")) and not w["active"], win("Cel"))
    click_center("Link")
    check("kliknięcie w program: token aktywacji", zr.expect(lambda l: l == "token") is not None, zr.log)
    check("token od programu z fokusem: okno celu na wierzchu z fokusem", active("Cel") is not None, win("Cel"))
    shot("01-aktywacja")

    cel2 = Client("activate", "Natręt", tok2)
    cel2.expect(lambda l: l == "ready")
    active("Natręt")
    click_center("Cel")
    active("Cel")
    with open(tok2, "w") as f:
        f.write("zmyslony-token")
    cel2.expect(lambda l: l == "activate")
    pump(0.8)
    st = state()
    check("zmyślony token: okno nie zabiera fokusu", win("Cel", st)["active"] and not win("Natręt", st)["active"],
          [(w["title"], w["active"]) for w in st["windows"]])
    check("…tylko prosi o uwagę (pasek zadań)", win("Natręt", st)["attention"], win("Natręt", st))
    shot("02-uwaga")
    click_center("Natręt")
    check("aktywacja okna kasuje prośbę o uwagę", wait(lambda s: (w := win("Natręt", s)) and w["active"] and not w["attention"]),
          win("Natręt"))
    for p in (cel, zr, cel2):
        p.p.terminate()
    wait(lambda s: not s["windows"])

    # token dla programów uruchamianych przez użytkownika (Uruchom, Start)
    envfile = os.path.join(run, "env.txt")
    xdo("key", "super+r")
    pump(0.6)
    xdo("type", "--delay", "20", f"sh -c 'echo $XDG_ACTIVATION_TOKEN > {envfile}'")
    shot("05-uruchom")
    xdo("key", "Return")
    pump(0.5)
    shot("06-po-enter")
    for _ in range(30):
        if os.path.exists(envfile) and os.path.getsize(envfile):
            break
        pump(0.1)
    tok = open(envfile).read().strip() if os.path.exists(envfile) else ""
    check("program z okna Uruchom dostaje XDG_ACTIVATION_TOKEN od Kafla", tok.startswith("kafel-"),
          repr(open(envfile).read()) if os.path.exists(envfile) else "brak pliku")

    # ================= akcje powiadomień =================
    signals = []
    for name in ("ActionInvoked", "ActivationToken", "NotificationClosed"):
        bus.signal_subscribe(None, "org.freedesktop.Notifications", name, "/org/freedesktop/Notifications", None,
                             Gio.DBusSignalFlags.NONE, lambda c, s, p, i, n, args: signals.append((n, args.unpack())))
    caps = bus.call_sync("org.freedesktop.Notifications", "/org/freedesktop/Notifications", "org.freedesktop.Notifications",
                         "GetCapabilities", None, None, Gio.DBusCallFlags.NONE, 3000, None).unpack()[0]
    check("serwer powiadomień zgłasza akcje (capabilities: actions)", "actions" in caps, caps)

    def notify(actions):
        return bus.call_sync("org.freedesktop.Notifications", "/org/freedesktop/Notifications", "org.freedesktop.Notifications",
                             "Notify", GLib.Variant("(susssasa{sv}i)", ("Czat", 0, "", "Nowa wiadomość", "Cześć!", actions,
                                                                        {"desktop-entry": GLib.Variant("s", "czat")}, 20000)),
                             None, Gio.DBusCallFlags.NONE, 3000, None).unpack()[0]

    nid = notify(["default", "Otwórz", "reply", "Odpowiedz", "read", "Przeczytane"])
    pump(0.8)
    shot("03-powiadomienie")
    # dymek w prawym górnym rogu (szer. 340, margines 12); przyciski pod treścią – kliknięcie w drugi
    tx, ty = SW - 12 - 340, 12
    xdo("mousemove", tx + 340 - 12 - 60, ty + 70)
    xdo("click", 1)
    pump(1.0)
    names = [n for n, _ in signals]
    check("przycisk akcji: ActivationToken, potem ActionInvoked z kluczem akcji",
          ("ActivationToken", (nid, signals[0][1][1] if signals else "")) in signals
          and ("ActionInvoked", (nid, "read")) in signals
          and names.index("ActivationToken") < names.index("ActionInvoked"), signals)
    check("…i powiadomienie zamknięte", ("NotificationClosed", (nid, 2)) in signals, signals)
    signals.clear()
    nid = notify(["default", "Otwórz"])
    pump(0.8)
    xdo("mousemove", tx + 100, ty + 25)
    xdo("click", 1)
    pump(1.0)
    check("kliknięcie dymka: akcja domyślna", ("ActionInvoked", (nid, "default")) in signals, signals)
    signals.clear()
    nid = notify([])
    pump(0.8)
    xdo("click", 1)
    pump(1.0)
    check("dymek bez akcji: kliknięcie tylko go zamyka", not any(n == "ActionInvoked" for n, _ in signals)
          and ("NotificationClosed", (nid, 2)) in signals, signals)

    # ================= klawisze multimediów =================
    mpris_start()
    check("Kafel widzi odtwarzacz MPRIS", wait(lambda s: s.get("media")), state().get("media"))
    xdo("key", "XF86AudioPlay")
    pump(0.8)
    check("Play/Pause steruje odtwarzaczem MPRIS", "PlayPause" in mpris_calls, mpris_calls)
    shot("04-multimedia")
    xdo("key", "XF86AudioNext")
    xdo("key", "XF86AudioPrev")
    xdo("key", "XF86AudioStop")
    pump(0.8)
    check("następny, poprzedni, stop", all(m in mpris_calls for m in ("Next", "Previous", "Stop")), mpris_calls)

    check("Kafel działa", kafel.poll() is None)
    with open(os.path.join(OUT, "kafel.log")) as lf:
        errs = [l for l in lf if "TypeError" in l or "ReferenceError" in l or "Cannot assign" in l]
    check("bez błędów QML w logu", not errs, errs[:3])


try:
    main()
except Exception:
    import traceback
    traceback.print_exc()
    failures.append("wyjątek w scenariuszu")
finally:
    for p in reversed(procs):
        p.terminate()
    time.sleep(0.5)
    for p in procs:
        if p.poll() is None:
            p.kill()
    print(f"\nwynik: {passed} OK, {len(failures)} BŁĄD – zrzuty i logi: {OUT}")
    sys.exit(1 if failures else 0)
