#!/usr/bin/env python3
"""Protokoły pulpitu: schowek zaznaczenia, xdg-activation, akcje powiadomień, klawisze multimediów, przejmowanie
skrótów, kształty kursora i skala ułamkowa (uruchamia scripts/test-desktop-protocols.sh w kontenerze, na prywatnym D-Bus).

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

    # ================= przejmowanie skrótów (maszyna wirtualna) =================
    vm = Client("inhibit", "Maszyna")
    check("program widzi zwp_keyboard_shortcuts_inhibit_manager_v1", vm.expect(lambda l: l == "ready") is not None, vm.log)
    check("okno z fokusem przejmuje skróty (active)", vm.expect(lambda l: l == "active") is not None, vm.log)
    check("powłoka wie o przejętych skrótach", wait(lambda s: s.get("shortcutsInhibited")), state().get("shortcutsInhibited"))
    shot("06-skroty")
    vm.expect(lambda l: False, 0.3)
    xdo("key", "super")
    check("Super trafia do programu (kod 125)", vm.expect(lambda l: l == "key 125 0") is not None, vm.log[-4:])
    pump(0.4)
    check("…i nie otwiera ekranu Start", not state()["start"])
    xdo("key", "alt+Tab")
    check("Alt+Tab trafia do programu", vm.expect(lambda l: l == "key 15 1") is not None, vm.log[-4:])
    check("…bez przełączania okien Kafla", not wait(lambda s: s["windowMenu"] or False, 0.5))
    xdo("key", "super+Escape")
    check("Super+Esc przywraca skróty Kafla (inactive)", vm.expect(lambda l: l == "inactive") is not None, vm.log[-4:])
    check("…Escape nie trafia do programu", not any(l == "key 1 1" for l in vm.log))
    xdo("key", "super")
    check("po Super+Esc Super znów otwiera Start", wait(lambda s: s["start"]) is not None)
    xdo("key", "Escape")
    check("powrót do okna: skróty znów przejęte", vm.expect(lambda l: l == "active") is not None, vm.log[-4:])
    vm.p.terminate()
    check("zamknięcie programu oddaje skróty Kafla", wait(lambda s: not s.get("shortcutsInhibited")) is not None)
    wait(lambda s: not s["windows"])

    # ================= kształty kursora =================
    cur = Client("shape", "Kursor", "9")          # 9 = text
    check("program widzi wp_cursor_shape_manager_v1", cur.expect(lambda l: l == "ready") is not None, cur.log)
    wait(lambda s: win("Kursor", s))
    pump(0.3)
    f = win("Kursor")["frame"]
    cx, cy = f["gx"] + f["w"] // 2, f["gy"] + f["h"] // 2
    xdo("mousemove", 30, 30)
    pump(0.2)
    xdo("mousemove", cx, cy)
    check("wejście kursora: program podaje kształt", cur.expect(lambda l: l == "shape") is not None, cur.log)
    st = wait(lambda s: s["clientShape"] == 4 and s)          # Qt::IBeamCursor
    check("Kafel rysuje kształt „text” z motywu (kursor tekstowy)", st is not None and not st["clientCursor"],
          (state()["clientShape"], state()["clientCursor"]))
    xdo("mousemove", 30, 30)
    check("poza oknem programu: kursor Kafla", wait(lambda s: s["clientShape"] == -1) is not None, state()["clientShape"])
    xdo("mousemove", cx, cy)
    check("powrót nad okno: znowu kształt programu", wait(lambda s: s["clientShape"] == 4) is not None, state()["clientShape"])
    xdo("click", 1)
    check("program ustawia własną powierzchnię kursora", cur.expect(lambda l: l == "surface") is not None, cur.log)
    # (czy Kafel rysuje powierzchnię kursora, Xvfb nie pokaże: śledzenie wskaźnika powłoki nie dostaje tu wejścia okna)
    check("…i Kafel przestaje rysować kształt", wait(lambda s: s["clientShape"] == -1 and s["pointerFocus"]) is not None,
          {k: state()[k] for k in ("clientShape", "clientCursor", "pointerFocus", "mouseInside")})
    cur.p.terminate()
    wait(lambda s: not s["windows"])

    check("Kafel działa", kafel.poll() is None)
    with open(os.path.join(OUT, "kafel.log")) as lf:
        errs = [l for l in lf if "TypeError" in l or "ReferenceError" in l or "Cannot assign" in l]
    check("bez błędów QML w logu", not errs, errs[:3])

    # ================= skala ułamkowa (Kafel w skali 125 %) =================
    kafel.terminate()
    kafel.wait(10)
    for n in os.listdir(run):
        if n.startswith("kafel-"):
            try: os.unlink(os.path.join(run, n))
            except OSError: pass
    os.unlink(state_file)
    kafel = subprocess.Popen([os.path.join(BUILD, "kafel")], env=dict(env, KAFEL_SCALE="1.25"),     # jak z Ustawień
                             stdout=open(os.path.join(OUT, "kafel-125.log"), "w"), stderr=subprocess.STDOUT)
    procs.append(kafel)
    if not wait(lambda s: s.get("screens") and s, 15):
        check("Kafel w skali 125 % wystartował", False)
        return
    xdo("key", "Escape")
    pump(0.6)
    fs = Client("fscale", "Ostro")
    got = fs.expect(lambda l: l.startswith("scale"))
    check("program dostaje skalę ułamkową 1,25 (preferred_scale 150)", got == "scale 150", (got, fs.log))
    w = wait(lambda s: (x := win("Ostro", s)) and x["mapped"] and x)
    check("okno ma rozmiar logiczny 320x200 (wp_viewporter)", w and w["cw"] == 320 and w["ch"] == 200, w)
    pump(0.8)
    shot("07-skala-125")
    if w:
        f = w["frame"]
        # piksele ekranu = logiczne × 1,25; środek okna bez brzegów
        x0, y0 = round(f["gx"] * 1.25) + 8, round(f["gy"] * 1.25) + 8
        cw, ch = round(320 * 1.25) - 16, round(200 * 1.25) - 16
        hist = sh("convert", os.path.join(OUT, "07-skala-125.png"), "-crop", f"{cw}x{ch}+{x0}+{y0}", "+repage",
                  "-format", "%c", "histogram:info:-")
        counts = {}
        for line in hist.splitlines():
            parts = line.split()
            if len(parts) >= 3 and parts[0].endswith(":"):
                counts[parts[2]] = counts.get(parts[2], 0) + int(parts[0][:-1])
        total = sum(counts.values()) or 1
        pure = counts.get("#000000", 0) + counts.get("#FFFFFF", 0)
        check("szachownica 1 px na ekranie bez rozmycia (bufor 1:1 z pikselami)", pure / total > 0.99,
              f"{pure}/{total} czystych, kolory: {sorted(counts.items(), key=lambda kv: -kv[1])[:4]}")
    fs.p.terminate()
    wait(lambda s: not s["windows"])

    # zwykły program (bez skali ułamkowej, bufor w skali wl_output): okno w rozmiarze powłoki, nie 1,6 raza większe
    plain = Client("inhibit", "Zwykły")
    w = wait(lambda s: (x := win("Zwykły", s)) and x["mapped"] and x)
    pump(0.8)
    shot("08-skala-125-zwykly")
    if w:
        f = w["frame"]
        box = sh("convert", os.path.join(OUT, "08-skala-125-zwykly.png"), "-fuzz", "3%", "-fill", "black", "+opaque", "#508030",
                 "-fill", "white", "-opaque", "#508030", "-format", "%@", "info:").strip()
        # ramka 320x200 jednostek powłoki = 400x250 pikseli; program bez ramki – treść = ramka
        check("program bez skali ułamkowej ma rozmiar ramki (400x250 px przy 125 %, wcześniej 640x400)",
              box.startswith("400x250+"), (box, f))
    check("Kafel w skali 125 % działa", kafel.poll() is None)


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
