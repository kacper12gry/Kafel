#!/usr/bin/env python3
"""Kafel na dwóch monitorach (uruchamia scripts/test-multimonitor.sh w kontenerze).

Xorg z atrapą karty (tests/xorg-dummy.conf) – dwa wyjścia RandR obok siebie: DUMMY0 1280x720 (główny, z lewej)
i DUMMY1 1024x768. Kafel na platformie xcb dostaje dwa ekrany Qt; programy testowe tests/wm-client.qml jako
klienci Wayland, xdotool jako użytkownik. Stan okien (z ekranem każdego okna) z pliku KAFEL_WM_STATE.
"""
import atexit, json, os, shutil, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
KAFEL = os.environ.get("KAFEL_BIN", os.path.join(ROOT, "build", "kafel"))
CLIENT = os.path.join(ROOT, "tests", "wm-client.qml")
OUT = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp(prefix="kafel-mm-")
DISPLAY = os.environ.get("KAFEL_TEST_DISPLAY", ":94")      # inny numer = dwa przebiegi naraz
P_W, P_H = 1280, 720          # główny (DUMMY0)
S_W, S_H = 1024, 768          # dodatkowy (DUMMY1), na prawo od głównego

run = tempfile.mkdtemp(prefix="kafel-mm-run-")
os.chmod(run, 0o700)
home = tempfile.mkdtemp(prefix="kafel-mm-home-")
atexit.register(lambda: [shutil.rmtree(d, ignore_errors=True) for d in (run, home)])      # /tmp bywa w pamięci RAM
state_file = os.path.join(run, "wm.json")
env = dict(os.environ, DISPLAY=DISPLAY, XDG_RUNTIME_DIR=run, HOME=home, LIBGL_ALWAYS_SOFTWARE="1",
           QT_QPA_PLATFORM="xcb", KAFEL_WM_STATE=state_file, LANG="C.UTF-8", LC_ALL="C.UTF-8",
           XKB_DEFAULT_LAYOUT="us", QT_FORCE_STDERR_LOGGING="1")
procs, failures, passed = [], [], 0


def sh(*a):
    return subprocess.run(a, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout


def sh_env(e, *a):
    return subprocess.run(a, env=e, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout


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
    st = st or state()
    for w in (st or {}).get("windows", []):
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
        time.sleep(step)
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


def client(*args):
    sock = next((n for n in os.listdir(run) if n.startswith("kafel-") and n[6:].isdigit()), None)
    e = dict(env, WAYLAND_DISPLAY=sock, QT_QPA_PLATFORM="wayland")
    e.pop("DISPLAY", None)
    p = subprocess.Popen(["qml6", CLIENT, "--"] + list(args), env=e, stdout=open(os.path.join(OUT, "clients.log"), "a"),
                         stderr=subprocess.STDOUT)
    procs.append(p)
    return p


def drag(x1, y1, x2, y2, steps=16):
    xdo("mousemove", x1, y1)
    time.sleep(0.1)
    xdo("mousedown", 1)
    time.sleep(0.15)
    for i in range(1, steps + 1):
        xdo("mousemove", round(x1 + (x2 - x1) * i / steps), round(y1 + (y2 - y1) * i / steps))
        time.sleep(0.05)
    time.sleep(0.2)
    xdo("mouseup", 1)
    time.sleep(0.5)


def near(a, b, tol=2):
    return abs(a - b) <= tol


def focus(title):
    """Kliknięcie paska tytułu (okna mogą na siebie zachodzić) – aktywacja i fokus klawiatury programu."""
    w = win(title)
    f = w["frame"]
    y = f["gy"] + 12 if w["decorated"] else f["gy"] + f["h"] // 2
    xdo("mousemove", f["gx"] + 40, y)
    xdo("click", 1)
    time.sleep(0.3)


def on(title, screen, st=None):
    w = win(title, st)
    return w if w and w["screen"] == screen else None


def xorg():
    x = subprocess.Popen(["/usr/lib/xorg/Xorg", DISPLAY, "-config", os.path.join(ROOT, "tests", "xorg-dummy.conf"),
                          "-configdir", "/nonexistent", "-noreset", "-nolisten", "tcp", "-logfile", os.path.join(OUT, "xorg.log")],
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    procs.append(x)
    time.sleep(2)
    # Xorg bez urządzeń wejścia ma klawiaturę z regułami „base” (kody xfree86) – jak w Xvfb: evdev
    sh("setxkbmap", "-rules", "evdev", "-model", "pc105", "-layout", "us")
    for i, (w, h) in enumerate([(P_W, P_H), (S_W, S_H)]):
        line = sh("cvt", str(w), str(h)).splitlines()[-1]
        sh("xrandr", "--newmode", f"k{i}", *line.split()[2:])
        sh("xrandr", "--addmode", f"DUMMY{i}", f"k{i}")
    sh("xrandr", "--fb", f"{P_W + S_W}x{max(P_H, S_H)}", "--output", "DUMMY0", "--mode", "k0", "--pos", "0x0", "--primary",
       "--output", "DUMMY1", "--mode", "k1", "--pos", f"{P_W}x0")


# ---------------------------------------------------------------------------------------------------------
FFMPEG = """#!/usr/bin/env python3
import json, sys
a = sys.argv[1:]
data = b"" if "lavfi" in a else sys.stdin.buffer.read()
if a[-1].startswith("file:/") and "lavfi" not in a:
    w, h = map(int, a[a.index("-s") + 1].split("x")); f = data[-(w * h * 3 // 2):]
    at = lambda x, y: b"".join(f[(y + i) * w + x:(y + i) * w + x + 16] for i in range(16))
    json.dump({"size": f"{w}x{h}", "cursor": max(at(300, 300)) - min(at(300, 300)) > 80}, open(a[-1][5:], "w"))
"""


def main():
    xorg()
    os.makedirs(os.path.join(run, "bin")); fake = os.path.join(run, "bin/ffmpeg"); open(fake, "w").write(FFMPEG); os.chmod(fake, 0o755)
    env.update(PATH=os.path.join(run, "bin") + ":" + env["PATH"], KAFEL_RECORD_ENCODER="libx264")
    print("     ", sh("xrandr", "--listmonitors").replace("\n", " | "))
    kafel = subprocess.Popen([KAFEL], env=env, stdout=open(os.path.join(OUT, "kafel.log"), "w"), stderr=subprocess.STDOUT)
    procs.append(kafel)
    st = wait(lambda s: len(s.get("screens", [])) == 2 and s, 15)
    check("dwa ekrany: główny i dodatkowy", st is not None, state() and state().get("screens"))
    if not st:
        return
    prim = next(h for h in st["screens"] if h["primary"])
    extra = next(h for h in st["screens"] if not h["primary"])
    check("główny ekran ma rozmiar pierwszego monitora", prim["w"] == P_W and prim["h"] == P_H, prim)
    check("dodatkowy ekran ma rozmiar drugiego monitora", extra["w"] == S_W and extra["h"] == S_H, extra)
    P, S = prim["name"], extra["name"]
    # zxdg_output_v1 dla obu ekranów (grim, slurp, Electron): logiczny rozmiar i położenie
    sock = next((n for n in os.listdir(run) if n.startswith("kafel-") and n[6:].isdigit()), None)
    we = dict(env, WAYLAND_DISPLAY=sock); we.pop("DISPLAY", None)
    info = sh_env(we, "wayland-info", "-i", "zxdg_output_manager_v1").replace(",", "")
    check("xdg_output dla obu ekranów (logiczne rozmiary)",
          f"logical_width: {P_W}" in info and f"logical_width: {S_W}" in info and f"logical_x: {P_W}" in info,
          [l.strip() for l in info.splitlines() if "logical" in l])
    xdo("mousemove", 600, 300)
    xdo("key", "Escape")
    time.sleep(0.5)
    shot("01-start")

    # nagranie drugiego ekranu (atrapa ffmpeg: rozmiar i ostatnia klatka w pliku)
    xdo("mousemove", P_W + 300, 300)
    xdo("key", "super+shift+r")
    r = wait(lambda s: s["record"]["open"] and s["record"])
    if r:
        time.sleep(0.4); shot("01b-nagrywanie")
        xdo("mousemove", r["rect"]["x"] + 24 + 130, r["rect"]["y"] + 116); xdo("click", 1); time.sleep(0.2)
        xdo("mousemove", P_W + 300, 300); xdo("key", "Return")
        wait(lambda s: s["record"]["state"] == "recording", 8); time.sleep(0.6); xdo("key", "super+shift+r")
        wait(lambda s: s["record"]["state"] == "", 10)
    folder = os.path.join(home, "Videos/Nagrania ekranu")
    film = [json.load(open(os.path.join(folder, f))) for f in os.listdir(folder)] if os.path.isdir(folder) else []
    check("nagranie drugiego ekranu", len(film) == 1 and film[0]["size"] == f"{S_W}x{S_H}" and film[0]["cursor"] is True, film)

    # --- nowe okna: na ekranie z kursorem ---
    xdo("mousemove", P_W + 500, 300)
    time.sleep(0.2)
    client("title=A", "w=500", "h=300")
    a = wait(lambda s: (w := on("A", S, s)) and w["cw"] == 500 and w)
    check("okno otwarte z kursorem na drugim ekranie stoi na drugim ekranie", a is not None, win("A"))
    if a:
        f = a["frame"]
        check("…na środku drugiego ekranu", near(f["x"] + f["w"] / 2, S_W / 2, 40) and near(f["gx"], P_W + f["x"], 1), f)
    xdo("mousemove", 400, 300)
    time.sleep(0.2)
    client("title=B", "w=400", "h=250")
    b = wait(lambda s: (w := on("B", P, s)) and w["cw"] == 400 and w)
    check("okno otwarte z kursorem na głównym stoi na głównym", b is not None, win("B"))
    shot("02-dwa-okna")

    # --- podgląd okna z drugiego ekranu (Alt+Tab na głównym): obraz okna, nie puste miejsce ---
    def colors(name, crop):
        return int(sh("convert", os.path.join(OUT, name + ".png"), "-crop", crop, "+repage", "-format", "%k", "info:").split()[-1])
    focus("B")
    xdo("keydown", "alt"); xdo("key", "Tab"); time.sleep(1.2)
    shot("02b-alt-tab")
    xdo("key", "Escape"); xdo("keyup", "alt"); time.sleep(0.4)
    # dwie miniatury 220x140 co 12 px na środku ekranu, nad nimi margines 20, pod nimi 70
    x0, y0 = (P_W - 452) // 2, (P_H - 230) // 2 + 20
    seen = [colors("02b-alt-tab", f"180x60+{x0 + i * 232 + 20}+{y0 + 40}") for i in range(2)]
    check("Alt+Tab pokazuje podgląd okien z obu ekranów", min(seen) > 1, seen)
    # to samo nad przyciskiem programu na pasku zadań: miniatury 190x118 co 10 px, od lewego brzegu ekranu
    xdo("mousemove", 70, P_H - 25); xdo("mousemove", 78, P_H - 20); time.sleep(1.6)
    shot("02c-pasek")
    seen = [colors("02c-pasek", f"150x80+{10 + i * 200 + 20}+{P_H - 206 + 20}") for i in range(2)]
    check("podgląd na pasku zadań pokazuje okna z obu ekranów", min(seen) > 1, seen)
    xdo("mousemove", 600, 100); time.sleep(0.3)
    said = open(os.path.join(OUT, "kafel.log")).read()
    check("…bez ostrzeżeń ShaderEffectSource", "must both be children of the same window" not in said)

    # --- klawiatura w oknie na drugim ekranie: M w programie = prośba o maksymalizację ---
    focus("A")
    check("kliknięte okno na drugim ekranie jest aktywne", wait(lambda s: (w := win("A", s)) and w["active"]) is not None, win("A"))
    xdo("key", "m")
    m = wait(lambda s: (w := on("A", S, s)) and w["mode"] == "maximized" and near(w["frame"]["w"], S_W) and w)
    check("klawisz trafia do programu na drugim ekranie (M → maksymalizacja)", m is not None, win("A"))
    if m:
        f = m["frame"]
        check("zmaksymalizowane okno wypełnia cały drugi ekran (bez paska zadań)", f["x"] == 0 and f["y"] == 0 and near(f["w"], S_W) and near(f["h"], S_H), f)
    xdo("key", "m")
    wait(lambda s: (w := win("A", s)) and w["mode"] == "normal")

    # --- Super+Shift+←/→ ---
    focus("B")
    xdo("key", "super+shift+Right")
    b2 = wait(lambda s: on("B", S, s))
    check("Super+Shift+→: aktywne okno na ekran po prawej", b2 is not None, win("B"))
    xdo("key", "super+shift+Right")
    time.sleep(0.4)
    check("Super+Shift+→ na ostatnim ekranie: okno zostaje", on("B", S) is not None, win("B"))
    xdo("key", "super+shift+Left")
    b3 = wait(lambda s: on("B", P, s))
    check("Super+Shift+←: okno wraca na główny", b3 is not None, win("B"))

    # maksymalizacja przechodzi z oknem i dostaje rozmiar nowego ekranu
    xdo("key", "super+Up")
    wait(lambda s: (w := win("B", s)) and w["mode"] == "maximized")
    xdo("key", "super+shift+Right")
    bm = wait(lambda s: (w := on("B", S, s)) and w["mode"] == "maximized" and near(w["frame"]["w"], S_W) and near(w["frame"]["h"], S_H) and w)
    check("zmaksymalizowane okno na innym ekranie ma jego rozmiar", bm is not None, win("B"))
    xdo("key", "super+shift+Left")
    bp = wait(lambda s: (w := on("B", P, s)) and w["mode"] == "maximized" and near(w["frame"]["w"], P_W) and w["frame"]["h"] < P_H and w)
    check("…i z powrotem: obszar roboczy głównego (nad paskiem zadań)", bp is not None, win("B"))
    xdo("key", "super+Down")
    wait(lambda s: (w := win("B", s)) and w["mode"] == "normal")
    shot("03-klawisze")

    # --- przeciąganie paskiem tytułu Kafla przez granicę ekranów ---
    b = win("B")
    f = b["frame"]
    gx, gy = f["gx"] + 100, f["gy"] + 12
    drag(gx, gy, P_W + 300, 200)
    st = wait(lambda s: (w := on("B", S, s)) and not w["dragging"] and not s["pointerOp"] and s)
    check("okno przeciągnięte paskiem tytułu na drugi ekran stoi na drugim ekranie", st is not None, win("B"))
    if st:
        f2 = win("B", st)["frame"]
        check("…pod kursorem, w miejscu upuszczenia", near(f2["gx"] + 100, P_W + 300, 6) and near(f2["gy"] + 12, 200, 6), f2)
    shot("04-przeciagniete")
    # i z powrotem
    f2 = win("B")["frame"]
    drag(f2["gx"] + 100, f2["gy"] + 12, 500, 300)
    back = wait(lambda s: (w := on("B", P, s)) and not w["dragging"] and not s["pointerOp"] and w)
    check("…i z powrotem na główny", back is not None, win("B"))

    # --- okno z własną dekoracją (xdg_toplevel.move) ---
    xdo("mousemove", 300, 300)
    client("title=C", "w=420", "h=260", "frameless")
    c = wait(lambda s: (w := on("C", P, s)) and w["cw"] == 420 and w["frame"]["x"] > 0 and w)   # już rozmieszczone
    if c:
        time.sleep(0.5)
        f = win("C")["frame"]
        drag(f["gx"] + 200, f["gy"] + 10, P_W + 400, 300)
        cc = wait(lambda s: (w := on("C", S, s)) and not s["pointerOp"] and w)
        check("okno z własną dekoracją przeciągnięte na drugi ekran", cc is not None, win("C"))
        shot("05-csd")
    else:
        check("okno z własną dekoracją otwarte", False, win("C"))

    # --- przyciąganie do połowy drugiego ekranu ---
    focus("A")
    xdo("key", "super+Left")
    t = wait(lambda s: (w := on("A", S, s)) and w["mode"] == "tiled" and w)
    check("Super+←: przyciągnięcie do lewej połowy drugiego ekranu", t is not None and near(t["frame"]["w"], S_W // 2, 2) and near(t["frame"]["h"], S_H, 2), win("A"))
    xdo("key", "super+Right")
    wait(lambda s: (w := win("A", s)) and w["mode"] == "normal")

    # --- pełny ekran na drugim ekranie: pasek zadań głównego zostaje ---
    focus("A")
    xdo("key", "f")
    fs = wait(lambda s: (w := on("A", S, s)) and w["mode"] == "fullscreen" and w)
    check("pełny ekran na drugim ekranie ma jego rozmiar", fs is not None and near(fs["frame"]["w"], S_W) and near(fs["frame"]["h"], S_H), win("A"))
    st = state()
    check("pasek zadań na głównym widoczny przy pełnym ekranie na drugim", st["taskbarVisible"] and not st["fullscreenActive"], (st["taskbarVisible"], st["fullscreenActive"]))
    shot("06-pelny-ekran")
    xdo("key", "f")
    wait(lambda s: (w := win("A", s)) and w["mode"] == "normal")

    # --- okno z teksturą GL z ekranu, którego już nie ma (sam błąd z ~QOpenGLTexture odtwarza tests/tst_gltextures.cpp) ---
    def pixel(title):
        log = os.path.join(OUT, title + ".log")
        p = subprocess.Popen([os.path.join(os.path.dirname(KAFEL), "kafel-pixel-test"), title, "60"], env=we,
                             stdout=open(log, "w"), stderr=subprocess.STDOUT)
        procs.append(p)
        ok = wait(lambda s: "changed" in open(log).read() and win(title, s), 8)      # drugi bufor: pierwszy już zwolniony
        time.sleep(0.4)
        return p, ok
    xdo("mousemove", P_W + 500, 300)
    time.sleep(0.2)
    p1, ok1 = pixel("Piksel1")
    check("okno z buforem GL na drugim ekranie", ok1 is not None and on("Piksel1", S) is not None, win("Piksel1"))
    sh("xrandr", "--output", "DUMMY1", "--off", "--fb", f"{P_W}x{P_H}")
    wait(lambda s: len(s["screens"]) == 1, 8)
    check("…po odłączeniu ekranu przechodzi na główny", wait(lambda s: on("Piksel1", P, s)) is not None, win("Piksel1"))
    p1.terminate()
    wait(lambda s: not win("Piksel1", s))
    xdo("mousemove", 500, 300)
    p2, ok2 = pixel("Piksel2")
    check("…a po jego zamknięciu następne okno nie wywraca Kafla", ok2 is not None and kafel.poll() is None, kafel.poll())
    p2.terminate()
    if kafel.poll() is not None:
        return
    sh("xrandr", "--fb", f"{P_W + S_W}x{max(P_H, S_H)}", "--output", "DUMMY1", "--mode", "k1", "--pos", f"{P_W}x0")
    wait(lambda s: len(s["screens"]) == 2, 8)
    time.sleep(0.5)

    # --- blokada: okna drugiego ekranu zasłonięte ---
    xdo("key", "super+l")
    wait(lambda s: s["locked"])
    time.sleep(0.8)
    shot("07-blokada")

    # --- odłączenie monitora: okna wracają na główny ---
    late_log = os.path.join(OUT, "late-output.log")
    late = subprocess.Popen([os.path.join(os.path.dirname(KAFEL), "kafel-proto-test"), "late-output", "-"], env=we,
                            stdout=open(late_log, "w"), stderr=subprocess.STDOUT)
    procs.append(late)
    time.sleep(0.5)
    sh("xrandr", "--output", "DUMMY1", "--off", "--fb", f"{P_W}x{P_H}")
    gone = wait(lambda s: len(s["screens"]) == 1 and s, 8)
    check("po odłączeniu monitora powłoka ma jeden ekran", gone is not None, state()["screens"])
    if gone:
        names = [w["title"] for w in gone["windows"] if w["screen"] != P]
        check("wszystkie okna wróciły na główny ekran", not names, names)
        check("okna na głównym są w obszarze roboczym", all(0 <= w["frame"]["x"] < P_W and 0 <= w["frame"]["y"] < P_H for w in gone["windows"]),
              [(w["title"], w["frame"]) for w in gone["windows"]])
    try:
        late.wait(8)
    except subprocess.TimeoutExpired:
        pass
    said = open(late_log).read().split()
    check("program, który spóźnił się z prośbą o odłączony ekran, działa dalej", said == ["ready", "removed", "late-ok"], said)
    # i ponowne podłączenie
    sh("xrandr", "--fb", f"{P_W + S_W}x{max(P_H, S_H)}", "--output", "DUMMY1", "--mode", "k1", "--pos", f"{P_W}x0")
    again = wait(lambda s: len(s["screens"]) == 2 and s, 8)
    check("ponownie podłączony monitor wraca jako drugi ekran", again is not None, state()["screens"])
    alive = kafel.poll() is None
    check("Kafel działa po odłączeniu i podłączeniu monitora", alive)
    shot("08-ponownie")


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
