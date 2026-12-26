#!/usr/bin/env python3
"""Protokoły pulpitu: schowek zaznaczenia, xdg-activation, akcje powiadomień, klawisze multimediów, przejmowanie
skrótów, kształty kursora i skala ułamkowa (uruchamia scripts/test-desktop-protocols.sh w kontenerze, na prywatnym D-Bus).

Kafel na Xvfb (platforma xcb), program testowy tools/proto-test.c, xdotool; powiadomienia przez
org.freedesktop.Notifications, atrapa odtwarzacza MPRIS (org.mpris.MediaPlayer2.atrapa).
"""
import atexit, json, os, queue, shutil, signal, subprocess, sys, tempfile, threading, time

from gi.repository import Gio, GLib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.environ.get("KAFEL_BUILD", os.path.join(ROOT, "build"))
OUT = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp(prefix="kafel-proto-")
DISPLAY = ":96"
SW, SH = 1366, 768          # jak okno Kafla na X11 (pasek zadań na dole widoczny)

run = tempfile.mkdtemp(prefix="kafel-proto-run-")
os.chmod(run, 0o700)
home = tempfile.mkdtemp(prefix="kafel-proto-home-")
atexit.register(lambda: [shutil.rmtree(d, ignore_errors=True) for d in (run, home)])      # /tmp bywa w pamięci RAM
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
        sock = next(n for n in os.listdir(run) if n.startswith("kafel-") and n[6:].isdigit())       # obok leży katalog kafel-bus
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
    b = next(b for b in state()["noteButtons"][0] if b["label"] == "Przeczytane")
    xdo("mousemove", b["x"], b["y"])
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

    # ================= zxdg_output_v1 =================
    sock = next(n for n in os.listdir(run) if n.startswith("kafel-") and n[6:].isdigit())       # obok leży katalog kafel-bus
    we = dict(env, WAYLAND_DISPLAY=sock); we.pop("DISPLAY", None)
    info = subprocess.run(["wayland-info", "-i", "zxdg_output_manager_v1"], env=we, capture_output=True, text=True).stdout
    check("zxdg_output_manager_v1: logiczna geometria ekranu (1366x768)",
          "logical_width: 1366" in info.replace(",", "") and "logical_height: 768" in info.replace(",", ""),
          [l.strip() for l in info.splitlines() if "logical" in l or "name" in l][:4])

    # ================= narzędzia schowka (ext-data-control) =================
    watch = Client("dc-watch", "-")
    check("narzędzie schowka widzi ext_data_control_manager_v1", watch.expect(lambda l: l == "ready") is not None, watch.log)
    cp = subprocess.Popen([os.path.join(BUILD, "kafel-clipboard-test"), "copy", "skopiowane w programie", "3"], env=we,
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    procs.append(cp)
    got = watch.expect(lambda l: l.startswith("dc ") and "programie" in l, 6)
    check("kopiowanie w programie: narzędzie (wl-paste --watch) dostaje tekst", got == "dc skopiowane w programie", watch.log[-3:])
    cp.wait(10)
    setter = Client("dc-set", "-", "z narzędzia ŁÓDŹ")
    check("narzędzie ustawia schowek (wl-copy)", setter.expect(lambda l: l == "set") is not None, setter.log)
    check("…Kafel przejmuje dane i zwalnia narzędzie (cancelled)", setter.expect(lambda l: l == "cancelled", 6) is not None, setter.log)
    got = watch.expect(lambda l: l.startswith("dc ") and "narzędzia" in l, 4)
    check("…inne narzędzia widzą nowy schowek", got == "dc z narzędzia ŁÓDŹ", watch.log[-3:])
    check("…trafia do historii schowka (Super+V)", wait(lambda s: "z narzędzia ŁÓDŹ" in s["clipboard"]["texts"]),
          state()["clipboard"]["texts"][:3])
    pastefile = os.path.join(run, "paste.txt")
    tgt = subprocess.Popen([os.path.join(BUILD, "kafel-clipboard-test"), "target", pastefile, "4"], env=we,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    procs.append(tgt)
    pasted = ""
    for _ in range(40):
        if os.path.exists(pastefile) and "start:" in open(pastefile).read():
            pasted = open(pastefile).read()
            break
        pump(0.1)
    check("…a programy mogą go wkleić (wl_data_device)", "z narzędzia ŁÓDŹ" in pasted, pasted)
    tgt.wait(10)
    watch.p.terminate()

    # ================= bezczynność (ext-idle-notify) =================
    idle = Client("idle", "Bezczynny", "1200")
    check("program widzi ext_idle_notifier_v1", idle.expect(lambda l: l == "ready") is not None, idle.log)
    check("po 1,2 s bez ruchu: idled", idle.expect(lambda l: l == "idled", 4) is not None, idle.log)
    xdo("mousemove_relative", "--", 5, 5)
    check("ruch myszy: resumed", idle.expect(lambda l: l == "resumed", 3) is not None, idle.log)
    inh = subprocess.Popen([os.path.join(BUILD, "kafel-idle-inhibit-test"), "Film", "6"], env=we,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    procs.append(inh)
    xdo("mousemove_relative", "--", -5, -5)
    check("film (zwp_idle_inhibitor_v1) na ekranie: bez idled", idle.expect(lambda l: l == "idled", 3) is None, idle.log[-3:])
    inh.terminate()
    check("…po zamknięciu filmu znów idled", idle.expect(lambda l: l == "idled", 5) is not None, idle.log[-3:])
    idle.p.terminate()
    wait(lambda s: not s["windows"])

    # ================= dzwonek (xdg-system-bell) =================
    bg = Client("bell", "Terminal", "3")
    check("program widzi xdg_system_bell_v1", bg.expect(lambda l: l == "ready") is not None, bg.log)
    active("Terminal")
    fg = Client("inhibit", "Edytor")         # zwykłe okno na wierzchu
    active("Edytor")
    check("dzwonek okna w tle: prośba o uwagę na pasku zadań",
          bg.expect(lambda l: l == "rang", 5) is not None and wait(lambda s: win("Terminal", s)["attention"]) is not None,
          win("Terminal"))
    fg.p.terminate(); bg.p.terminate()
    wait(lambda s: not s["windows"])
    act_bell = Client("bell", "Aktywny", "2")
    active("Aktywny")
    act_bell.expect(lambda l: l == "rang", 4)
    check("dzwonek aktywnego okna: błysk ramki (bez prośby o uwagę)",
          wait(lambda s: win("Aktywny", s)["bells"] == 1) is not None and not win("Aktywny")["attention"], win("Aktywny"))
    act_bell.p.terminate()
    wait(lambda s: not s["windows"])

    # ================= ikona okna (xdg-toplevel-icon) =================
    ico = Client("icon", "Gra bez .desktop")
    check("program widzi xdg_toplevel_icon_manager_v1", ico.expect(lambda l: l == "icon") is not None, ico.log)
    st = wait(lambda s: (w := win("Gra bez .desktop", s)) and w["icon"].startswith("toplevel-icon:") and w)
    check("okno ma ikonę od programu (obraz, nazwa spoza motywu)", st is not None, win("Gra bez .desktop"))
    pump(0.6)
    shot("09-ikona-okna")
    tb = sh("convert", os.path.join(OUT, "09-ikona-okna.png"), "-crop", f"{SW}x40+0+{SH - 40}", "+repage",
            "-fuzz", "8%", "-fill", "white", "-opaque", "#D02020", "-fill", "black", "+opaque", "white",
            "-format", "%[fx:mean*w*h]", "info:").strip()
    check("czerwona ikona programu na pasku zadań", float(tb or 0) > 200, tb)
    ico.p.terminate()
    wait(lambda s: not s["windows"])

    # ================= zrzuty ekranu: Shift+Print, portal, interfejs KWin =================
    def pngs():
        out = []
        for root, _, files in os.walk(home):
            out += [os.path.join(root, f) for f in files if f.endswith(".png")]
        return set(out)

    def png_size(path):
        with open(path, "rb") as f:
            d = f.read(24)
        return int.from_bytes(d[16:20], "big"), int.from_bytes(d[20:24], "big")

    before = pngs()
    xdo("key", "shift+Print")
    check("Shift+Print: wybór obszaru na zamrożonym ekranie", wait(lambda s: s.get("picker") == "area") is not None, state().get("picker"))
    shot("10-wybor-obszaru")
    xdo("key", "Escape")
    check("Esc anuluje wybór (bez pliku)", wait(lambda s: s.get("picker") == "") is not None and pngs() == before)
    xdo("key", "shift+Print")
    wait(lambda s: s.get("picker") == "area")
    xdo("mousemove", 100, 100); xdo("mousedown", 1)
    for i in range(1, 11):
        xdo("mousemove", 100 + 20 * i, 100 + 15 * i); pump(0.03)
    xdo("mouseup", 1)
    new = None
    for _ in range(40):
        new = next(iter(pngs() - before), None)
        if new: break
        pump(0.1)
    check("zaznaczony obszar zapisany w Obrazy/Zrzuty ekranu (200x150)", new and png_size(new) == (200, 150),
          (new, new and png_size(new)))
    check("…i w schowku (historia Super+V)", wait(lambda s: any(t.startswith("[obraz") for t in s["clipboard"]["texts"])) is not None,
          state()["clipboard"]["texts"][:3])

    PORTAL = ("org.freedesktop.impl.portal.desktop.kafel", "/org/freedesktop/portal/desktop")
    replies = []

    def portal_call(method, options):
        params = GLib.Variant("(ossa{sv})", ("/org/freedesktop/portal/desktop/request/1_1/t", "org.example.Test", "", options))
        bus.call(PORTAL[0], PORTAL[1], "org.freedesktop.impl.portal." + ("Screenshot"), method, params, None,
                 Gio.DBusCallFlags.NONE, 60000, None, lambda c, r: replies.append(c.call_finish(r).unpack()))

    def wait_reply(t=8):
        end = time.time() + t
        while not replies and time.time() < end:
            pump(0.05)
        return replies.pop() if replies else None

    portal_call("Screenshot", {"interactive": GLib.Variant("b", False)})
    check("portal Screenshot bez zgody w magazynie: wybór na ekranie (nie po cichu)",
          wait(lambda s: s.get("picker") == "area") is not None, state().get("picker"))
    xdo("key", "Return")
    r = wait_reply()
    uri = r and r[1].get("uri")
    check("…Enter = cały ekran: odpowiedź 0 i plik PNG ekranu", r and r[0] == 0 and uri and
          png_size(uri.replace("file://", "")) == (SW, SH), r)

    portal_call("Screenshot", {"interactive": GLib.Variant("b", True)})
    wait(lambda s: s.get("picker") == "area")
    xdo("key", "Escape")
    r = wait_reply()
    check("portal Screenshot: Esc = odpowiedź 1 (anulowano)", r and r[0] == 1, r)

    col = Client("inhibit", "Kolor")       # okno w kolorze #508030
    wait(lambda s: (w := win("Kolor", s)) and w["mapped"])
    pump(0.5)
    portal_call("PickColor", {})
    check("portal PickColor: lupa na zamrożonym ekranie", wait(lambda s: s.get("picker") == "color") is not None)
    f = win("Kolor")["frame"]
    xdo("mousemove", f["gx"] + 50, f["gy"] + 50); pump(0.3)
    shot("11-kolor")
    xdo("click", 1)
    r = wait_reply()
    c = r and r[1].get("color")
    check("…kliknięty piksel: kolor okna (0,31; 0,50; 0,19)", c and abs(c[0] - 0x50 / 255) < 0.01 and abs(c[1] - 0x80 / 255) < 0.01
          and abs(c[2] - 0x30 / 255) < 0.01, r)

    # interfejs KWin dla programu z X-KDE-DBUS-Restricted-Interfaces (jak Spectacle) – tu test w Pythonie
    apps = os.path.join(home, ".local", "share", "applications")
    os.makedirs(apps, exist_ok=True)
    with open(os.path.join(apps, "kafel-test-zrzuty.desktop"), "w") as d:
        d.write("[Desktop Entry]\nType=Application\nName=Test\nExec=" + os.path.realpath(sys.executable) +
                " test.py\nX-KDE-DBUS-Restricted-Interfaces=org.kde.KWin.ScreenShot2,org.kde.KWin.ScreenShot3\n")
    kw = []
    bus.call_with_unix_fd_list("org.kde.KWin.ScreenShot3", "/org/kde/KWin/ScreenShot3", "org.kde.KWin.ScreenShot3",
                               "CaptureInteractive", GLib.Variant("(ua{sv})", (0, {})), None, Gio.DBusCallFlags.NONE, 60000,
                               None, None, lambda c, res: kw.append(c.call_with_unix_fd_list_finish(res)))
    check("Spectacle „okno pod kursorem” (CaptureInteractive): wybór okna",
          wait(lambda s: s.get("picker") == "window") is not None, state().get("picker"))
    click_center("Kolor")
    end = time.time() + 8
    while not kw and time.time() < end:
        pump(0.05)
    meta = kw and kw[0][0].unpack()[1]
    check("…kliknięte okno: obraz 320x200 w deskryptorze (ScreenShot3, format raw)",
          meta and meta.get("type") == "raw" and meta.get("width") == 320 and meta.get("height") == 200
          and kw[0][1].get_length() == 1, meta)
    col.p.terminate()
    wait(lambda s: not s["windows"])

    # ================= piaskownica (wp_security_context_v1) =================
    def globals_via(display):
        e2 = dict(we, WAYLAND_DISPLAY=display)
        r = subprocess.run([os.path.join(BUILD, "kafel-proto-test"), "globals", "-"], env=e2, capture_output=True, text=True, timeout=10)
        return [l.split()[1] for l in r.stdout.splitlines() if l.startswith("global ")], r.returncode

    normal, _ = globals_via(sock)
    check("zwykły program widzi narzędzia schowka i menedżer piaskownic",
          "ext_data_control_manager_v1" in normal and "wp_security_context_manager_v1" in normal, normal)
    sandbox_sock = os.path.join(run, "flatpak-test.sock")
    sc = Client("secctx", "-", sandbox_sock)
    check("Flatpak (atrapa) zgłasza gniazdo piaskownicy", sc.expect(lambda l: l == "listening") is not None, sc.log)
    boxed, rc = globals_via(sandbox_sock)
    hidden = [g for g in ("ext_data_control_manager_v1", "zwlr_screencopy_manager_v1", "wp_security_context_manager_v1") if g in boxed]
    check("program z piaskownicy nie widzi schowka w tle, przechwytywania ekranu ani menedżera piaskownic",
          rc == 0 and boxed and not hidden, (rc, hidden))
    check("…ale zwykłe protokoły ma (okna, schowek, aktywacja)",
          all(g in boxed for g in ("wl_compositor", "xdg_wm_base", "wl_data_device_manager", "xdg_activation_v1")), boxed)
    sc.p.terminate(); sc.p.wait(5)
    pump(0.5)
    _, rc2 = globals_via(sandbox_sock)
    check("koniec piaskownicy (zamknięty close_fd): gniazdo nie przyjmuje połączeń", rc2 != 0, rc2)

    # ================= rodzic z innego programu (xdg_foreign v1 i v2) i okno modalne (xdg_dialog) =================
    hf = os.path.join(run, "uchwyt")
    wsn = lambda s: s["workspace"]

    def exporter(*opts):
        if os.path.exists(hf): os.unlink(hf)
        c = Client("foreign-export", "Program", hf, *opts)
        h = c.expect(lambda l: l.startswith("handle "))
        wait(lambda s: (w := win("Program", s)) and w["mapped"])
        return c, h

    for ev, iv in (("v2", "v2"), ("v1", "v1"), ("v1", "v2")):
        ex, h = exporter(ev)
        im = Client("foreign-import", "Portal", hf, iv + ",modal")
        w = wait(lambda s: (w := win("Portal", s)) and w["mapped"] and w["parent"] == "Program" and w)
        check(f"xdg_foreign: uchwyt {ev}, okno portalu {iv} ma rodzica z innego programu", h and w and w["modal"], (h, im.log, w))
        if (ev, iv) == ("v2", "v2") and w:
            a, b = win("Program")["frame"], w["frame"]
            check("…stoi na środku rodzica", abs(a["gx"] + a["w"] / 2 - b["gx"] - b["w"] / 2) < 3 and abs(a["gy"] + a["h"] / 2 - b["gy"] - b["h"] / 2) < 40, (a, b))
            check("…nie ma własnego przycisku na pasku zadań", state()["taskItems"] == 1, state()["taskItems"])
            xdo("mousemove", a["gx"] + 60, a["gy"] + 12); xdo("click", 1); pump(0.5)
            check("…kliknięcie programu aktywuje okno modalne", win("Portal")["active"], win("Portal"))
            im.p.send_signal(signal.SIGUSR1)
            check("xdg_dialog: koniec modalności", wait(lambda s: not win("Portal", s)["modal"]) is not None, im.log)
            click_center("Portal"); pump(0.2)
            xdo("mousemove", a["gx"] + 60, a["gy"] + 12); xdo("click", 1)
            check("…teraz kliknięcie aktywuje program", active("Program") is not None)
            xdo("key", "super+Down")
            check("…minimalizują się razem", wait(lambda s: win("Program", s)["minimized"] and win("Portal", s)["minimized"]) is not None)
            xdo("key", "alt+Tab")
            check("…i razem wracają", wait(lambda s: not win("Program", s)["minimized"] and not win("Portal", s)["minimized"]) is not None)
            ex.p.terminate()
            check("koniec programu: okno portalu dostaje „destroyed” i zostaje bez rodzica",
                  im.expect(lambda l: l == "destroyed") is not None and wait(lambda s: win("Program", s) is None and win("Portal", s)["parent"] == "") is not None, im.log)
        im.p.terminate(); ex.p.terminate()
        wait(lambda s: not s["windows"])
    with open(hf, "w") as f:
        f.write("nie-ma-takiego")
    im = Client("foreign-import", "Portal", hf)
    check("nieznany uchwyt: od razu „destroyed”, okno zwykłe", im.expect(lambda l: l == "destroyed") is not None
          and wait(lambda s: (w := win("Portal", s)) and w["mapped"] and w["parent"] == "") is not None, im.log)
    im.p.terminate(); wait(lambda s: not s["windows"])
    # rodzic na innym pulpicie, podany dopiero po pokazaniu okna
    ex, h = exporter()
    ws0 = wsn(state())
    xdo("key", "super+ctrl+Right")
    check("inny pulpit", wait(lambda s: wsn(s) != ws0) is not None)
    im = Client("foreign-import", "Portal", hf, "late")
    check("rodzic podany po pokazaniu: okno przechodzi na jego pulpit i środek",
          wait(lambda s: (w := win("Portal", s)) and w["parent"] == "Program" and w["workspace"] == ws0 and wsn(s) == ws0 and w["active"]
               and abs(win("Program", s)["frame"]["gx"] + win("Program", s)["frame"]["w"] / 2 - w["frame"]["gx"] - w["frame"]["w"] / 2) < 3) is not None,
          (win("Portal"), win("Program"), wsn(state()), ex.p.poll()))
    # QML nie może uznać okna rodzica za swoje i usunąć go przy sprzątaniu pamięci (kilka sekund pracy powłoki)
    for i in range(12):
        xdo("key", "super+ctrl+" + ("Right" if i % 2 == 0 else "Left")); pump(0.6)
    check("okno rodzica nie znika po chwili pracy", win("Program") is not None and ex.p.poll() is None and win("Portal")["parent"] == "Program", win("Portal"))
    im.p.terminate(); ex.p.terminate(); wait(lambda s: not s["windows"])

    # ================= wskazówki o treści: wp_tearing_control_v1 i wp_content_type_v1 =================
    h = Client("hints", "Gra")
    hint = lambda c, t: wait(lambda s: (w := win("Gra", s)) and w["mapped"] and w["content"] == c and w["tearing"] == t, 3) is not None
    check("gra: rodzaj treści i obraz bez synchronizacji", hint(3, True), (win("Gra"), h.log))
    h.p.send_signal(signal.SIGUSR1); h.expect(lambda l: l == "set"); pump(0.4)
    check("…zmiana dopiero od commit", hint(3, True), win("Gra"))
    h.p.send_signal(signal.SIGUSR1); h.expect(lambda l: l == "set")
    check("…po commit: film z synchronizacją", hint(2, False), win("Gra"))
    h.p.send_signal(signal.SIGUSR1); h.expect(lambda l: l == "set")
    check("…usunięte obiekty: bez wskazówek", hint(0, False), win("Gra"))
    h.p.terminate(); wait(lambda s: not s["windows"])
    for opt in ("twice", "twice2"):
        h = Client("hints", "Gra", opt)
        try: code = h.p.wait(5)
        except subprocess.TimeoutExpired: code = None
        check(f"drugi obiekt dla tej samej powierzchni: błąd protokołu ({opt})", code not in (0, 2, None), (code, h.log))
        h.p.kill()
    wait(lambda s: not s["windows"])

    # ================= wl_seat 5 (wl_pointer.frame), przeciąganie v3, foot =================
    fr = Client("frames", "Ramki")
    wait(lambda s: (w := win("Ramki", s)) and w["mapped"])
    pump(0.4)
    f = win("Ramki")["frame"]
    xdo("mousemove", 20, 20); pump(0.2)
    for i in range(8):
        xdo("mousemove", f["gx"] + 40 + 20 * i, f["gy"] + 40 + 10 * i); pump(0.05)
    xdo("click", 1)
    pump(0.6)
    ev = [l for l in fr.log + [fr.q.get_nowait() for _ in range(fr.q.qsize())] if l in ("enter", "leave", "motion", "button", "axis", "frame")]
    groups_closed = bool(ev) and ev[-1] == "frame"
    no_double = all(not (a == "frame" and b == "frame") for a, b in zip(ev, ev[1:]))
    check("wl_seat 5: po zdarzeniach wskaźnika zawsze wl_pointer.frame (bez podwójnych)",
          ev.count("motion") >= 4 and ev.count("button") == 2 and groups_closed and no_double, ev[-12:])
    fr.p.terminate()
    wait(lambda s: not s["windows"])

    dsrc = Client("dnd-src", "Źródło", "przeciągnięty tekst")
    active("Źródło"); xdo("key", "super+Left"); pump(0.5)
    ddst = Client("dnd-dst", "Upuść")
    active("Upuść"); xdo("key", "super+Right"); pump(0.5)
    a, b = win("Źródło")["frame"], win("Upuść")["frame"]
    ax, ay, bx, by = a["gx"] + a["w"] // 2, a["gy"] + a["h"] // 2, b["gx"] + b["w"] // 2, b["gy"] + b["h"] // 2
    xdo("mousemove", ax, ay); pump(0.2)
    xdo("mousedown", 1); pump(0.3)
    for i in range(1, 21):
        xdo("mousemove", ax + (bx - ax) * i // 20, ay + (by - ay) * i // 20); pump(0.04)
    pump(0.3)
    xdo("mouseup", 1)
    got = ddst.expect(lambda l: l.startswith("dropped"), 5)
    check("przeciąganie między programami (v3): upuszczony tekst dotarł", got == "dropped przeciągnięty tekst", ddst.log[-6:])
    check("…cel zna akcje źródła (kopiuj|przenieś) i dostał wybraną (przenieś – jego preferencja)",
          "source_actions 3" in ddst.log and "action 2" in ddst.log, ddst.log)
    dsrc.expect(lambda l: l == "dnd_finished", 3)
    check("…źródło: akcja, dnd_drop_performed, dnd_finished", all(x in dsrc.log for x in ("action 2", "dnd_drop_performed", "dnd_finished")),
          dsrc.log)
    dsrc.p.terminate(); ddst.p.terminate()
    wait(lambda s: not s["windows"])

    if shutil.which("foot"):
        marker = os.path.join(run, "foot-ok")
        fe = dict(we, SHELL="/bin/sh")
        foot = subprocess.Popen(["foot", "--override", "font=monospace:size=10"], env=fe,
                                stdout=open(os.path.join(OUT, "foot.log"), "w"), stderr=subprocess.STDOUT)
        procs.append(foot)
        fw = wait(lambda s: (w := next((x for x in s["windows"] if x["mapped"]), None)) and w, 8)
        check("foot (wymaga wl_seat 5 i wl_data_device_manager 3) otwiera okno", fw is not None and foot.poll() is None,
              open(os.path.join(OUT, "foot.log")).read()[-300:])
        if fw:
            pump(1.0)
            xdo("type", "--delay", "30", f"touch {marker}")
            xdo("key", "Return")
            for _ in range(30):
                if os.path.exists(marker): break
                pump(0.1)
            shot("12-foot")
            check("…pisanie w foot działa (polecenie utworzyło plik)", os.path.exists(marker))
        foot.terminate()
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


def run_main(scenario):
    try:
        scenario()
    except Exception:
        import traceback
        traceback.print_exc()
        failures.append("wyjątek w scenariuszu")
    finally:
        # Kafel przed serwerem X: bez X kończy go biblioteka X11 w przypadkowym miejscu
        for p in reversed(procs):
            p.terminate()
            if os.path.basename(str(p.args[0])) == "kafel":
                try: code = p.wait(10)
                except subprocess.TimeoutExpired: code = "nie skończył się"
                check("Kafel kończy się czysto", code == 0, code)
        time.sleep(0.5)
        for p in procs:
            if p.poll() is None:
                p.kill()
        print(f"\nwynik: {passed} OK, {len(failures)} BŁĄD – zrzuty i logi: {OUT}")
        sys.exit(1 if failures else 0)


if __name__ == "__main__":
    run_main(main)
