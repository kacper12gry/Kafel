#!/usr/bin/env python3
"""Pliki na pulpicie (uruchamia scripts/test-desktop.sh w kontenerze): Kafel na Xvfb, prawdziwy kafel-pliki --desktop,
xdotool jako użytkownik. Stan powłoki z KAFEL_WM_STATE, skutki – na dysku."""
import atexit, json, os, shutil, signal, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PLIKI = os.environ.get("KAFEL_PLIKI", os.path.join(ROOT, "..", "Kafel-Pliki", "build", "kafel-pliki"))
OUT, DISPLAY, W, H = sys.argv[1], ":94", 1366, 768
run, home = tempfile.mkdtemp(prefix="kafel-desk-run-"), tempfile.mkdtemp(prefix="kafel-desk-home-")
os.chmod(run, 0o700)
atexit.register(lambda: [shutil.rmtree(d, ignore_errors=True) for d in (run, home)])
desk, cfg, state_file = home + "/Pulpit", home + "/.config", run + "/wm.json"
env = dict(os.environ, DISPLAY=DISPLAY, XDG_RUNTIME_DIR=run, HOME=home, LIBGL_ALWAYS_SOFTWARE="1", QT_QPA_PLATFORM="xcb",
           KAFEL_WM_STATE=state_file, KAFEL_PLIKI=os.path.realpath(PLIKI), LANG="C.UTF-8", LC_ALL="C.UTF-8", XKB_DEFAULT_LAYOUT="us", QT_FORCE_STDERR_LOGGING="1")
for k in ("XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "DBUS_SESSION_BUS_ADDRESS"):
    env.pop(k, None)
procs, bad, good = [], 0, 0


def xdo(*a):
    subprocess.run(["xdotool", *map(str, a)], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def state():
    for _ in range(20):
        try:
            with open(state_file) as f:
                return json.load(f)
        except (OSError, ValueError):
            time.sleep(0.02)
    return {}


def wait(cond, timeout=5.0):
    end = time.time() + timeout
    while True:
        try:
            if got := cond():
                return got
        except (KeyError, IndexError, TypeError, StopIteration):
            pass
        if time.time() > end:
            return None
        time.sleep(0.05)


def check(name, cond, info=""):
    global bad, good
    print(("OK    " if cond else "BŁĄD  ") + name + ("" if cond else f"  ({info!r})"), flush=True)
    good, bad = good + bool(cond), bad + (not cond)


def click(x, y, button=1, times=1):
    xdo("mousemove", x, y)
    time.sleep(0.1)
    xdo("click", "--repeat", times, "--delay", 80, button)
    time.sleep(0.35)


def drag(x1, y1, x2, y2, shot=None):
    xdo("mousemove", x1, y1); time.sleep(0.1)
    xdo("mousedown", 1); time.sleep(0.15)
    for i in range(1, 5):
        xdo("mousemove", x1 + 5 * i, y1 + 3 * i); time.sleep(0.05)
    time.sleep(0.5)
    for i in range(1, 13):
        xdo("mousemove", round(x1 + (x2 - x1) * i / 12), round(y1 + (y2 - y1) * i / 12)); time.sleep(0.04)
    time.sleep(0.3)
    if shot:
        grab(shot)
    xdo("mouseup", 1); time.sleep(0.5)


def grab(name):
    subprocess.run(["import", "-display", DISPLAY, "-window", "root", f"{OUT}/{name}.png"], env=env)


def start(cmd, log, **extra):
    p = subprocess.Popen(cmd, env=dict(env, **extra), stdout=open(f"{OUT}/{log}", "w"), stderr=subprocess.STDOUT)
    procs.append(p)
    return p


def client(cmd, log):
    sock = next(n for n in os.listdir(run) if n.startswith("kafel-") and n[6:].isdigit())
    return start(cmd, log, WAYLAND_DISPLAY=sock, QT_QPA_PLATFORM="wayland")


def put(path, text="x"):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)


def desktop_pid():
    r = subprocess.run(["pgrep", "-P", str(kafel.pid), "-f", "--", "--desktop"], capture_output=True, text=True).stdout.split()
    return int(r[0]) if r else 0


def icons(on):                     # przełącznik „Ikony na pulpicie” (plik ustawień, jak zapisują go Ustawienia)
    path = cfg + "/kafel/system.json"
    d = json.load(open(path)) if os.path.exists(path) else {}
    d["desktop"] = {"icons": on}
    put(path + ".new", json.dumps(d)); os.replace(path + ".new", path)


def cell(n):                       # środek ikony nr n (kolumnami, 5 w kolumnie)
    return 8 + 60 + 120 * (n // 5), 50 + 122 * (n % 5)


put(cfg + "/user-dirs.dirs", 'XDG_DESKTOP_DIR="$HOME/Pulpit"\n')
put(desk + "/Praca/x.txt"); put(desk + "/a.txt"); put(desk + "/b.txt"); put(desk + "/c.txt"); put(home + "/inne/z.txt")
entry = f"[Desktop Entry]\nType=Application\nName=Zasoby\nIcon=x\nExec=touch {home}/ruszyl\n"
put(home + "/.local/share/applications/z.desktop", entry); put(desk + "/z.desktop", entry)

try:
    procs.append(subprocess.Popen(["Xvfb", DISPLAY, "-screen", "0", f"{W}x{H}x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    time.sleep(1)
    kafel = start([os.path.join(ROOT, "build", "kafel")], "kafel.log")
    wait(lambda: state()["area"]["w"] > 0, 15)
    xdo("key", "Escape")
    wait(lambda: not state()["start"])
    time.sleep(1.5)
    check("domyślnie pulpit jest bez plików", not state()["desktop"]["shown"] and not desktop_pid(), state()["desktop"])
    icons(True)
    s = wait(lambda: (s := state())["desktop"]["shown"] and s, 10)
    check("pliki pulpitu widać po włączeniu w Ustawieniach", s, state().get("desktop"))
    s = s or state()
    check("…na całym obszarze roboczym, bez okna i bez pozycji na pasku zadań",
          [s["desktop"]["rect"][k] for k in "xywh"] == [0, 0, s["area"]["w"], s["area"]["h"]] and not s["windows"] and s["taskItems"] == 0, s["desktop"])
    time.sleep(1)
    grab("1-pulpit")

    a = client(["qml6", ROOT + "/tests/wm-client.qml", "--", "title=A", "w=500", "h=300"], "klient.log")
    w = wait(lambda: next(w for w in state()["windows"] if w["title"] == "A" and w["active"] and w["cw"] == 500), 10)
    check("okno programu otwiera się nad plikami i jest aktywne", w and not state()["desktop"]["focused"], state().get("windows"))
    click(*cell(1))
    s = state()
    check("kliknięty plik zabiera klawiaturę oknu", s["desktop"]["focused"] and not s["windows"][0]["active"], s["desktop"])
    xdo("key", "q"); time.sleep(0.5)
    check("…więc litera nie trafia do okna (Q by je zamknęło)", a.poll() is None and state()["windows"])
    xdo("key", "F2")
    check("zmiana nazwy pyta nad oknami", wait(lambda: state()["desktop"]["front"] and state()["desktop"]["z"] == 1), state()["desktop"])
    time.sleep(0.4); grab("2-zmiana-nazwy")
    xdo("key", "ctrl+a"); xdo("type", "nowa.txt"); xdo("key", "Return")
    check("…i zmienia ją na dysku", wait(lambda: os.path.exists(desk + "/nowa.txt") and not os.path.exists(desk + "/a.txt")), os.listdir(desk))
    check("…po czym pulpit wraca pod okna", wait(lambda: not state()["desktop"]["front"] and state()["desktop"]["z"] == 0), state()["desktop"])
    f = state()["windows"][0]["frame"]
    click(f["x"] + 200, f["y"] + 150)
    check("kliknięte okno jest znowu aktywne", state()["windows"][0]["active"] and not state()["desktop"]["focused"])
    click(*cell(1)); xdo("key", "alt+Tab"); time.sleep(0.5)
    check("Alt+Tab wraca z pulpitu do okna", state()["windows"][0]["active"], state()["desktop"])
    xdo("key", "q")
    wait(lambda: not state()["windows"])

    # Praca, b, c, nowa, z.desktop
    drag(*cell(1), *cell(0), shot="3-przeciaganie")
    check("plik upuszczony na katalog jest w nim", wait(lambda: os.path.exists(desk + "/Praca/b.txt") and not os.path.exists(desk + "/b.txt")), os.listdir(desk))
    click(*cell(1)); xdo("key", "Delete")
    check("Delete przenosi do kosza", wait(lambda: not os.path.exists(desk + "/c.txt")), os.listdir(desk))
    time.sleep(0.4); xdo("key", "ctrl+z")
    check("Ctrl+Z przywraca z kosza", wait(lambda: os.path.exists(desk + "/c.txt")), os.listdir(desk))
    time.sleep(0.5)
    click(*cell(3), times=2)
    check("skrót zainstalowanego programu uruchamia program", wait(lambda: os.path.exists(home + "/ruszyl")), sorted(os.listdir(desk)))

    click(900, 200, 3)
    check("prawy przycisk otwiera menu pulpitu", wait(lambda: state()["desktop"]["menu"]))
    grab("4-menu")
    click(960, 108)                                                 # pierwsza pozycja: Nowy katalog (menu podsunięte, żeby się zmieściło)
    check("„Nowy katalog” pyta o nazwę", wait(lambda: state()["desktop"]["front"]), state()["desktop"])
    time.sleep(0.3); xdo("key", "ctrl+a"); xdo("type", "Nowy"); xdo("key", "Return")
    check("…i tworzy katalog", wait(lambda: os.path.isdir(desk + "/Nowy")), os.listdir(desk))
    click(900, 200, 3); xdo("key", "Escape")
    check("Escape zamyka menu", wait(lambda: not state()["desktop"]["menu"]))
    click(*cell(2), 3); time.sleep(0.2); grab("5-menu-pliku"); xdo("key", "Escape"); time.sleep(0.3)

    client([PLIKI, home + "/inne"], "pliki.log")
    w = wait(lambda: next(w for w in state()["windows"] if w["mapped"] and w["visible"] and w["cw"] > 300), 10)
    time.sleep(1.5)
    f = state()["windows"][0]["frame"]
    drag(f["x"] + 296, f["y"] + 131, f["x"] + f["w"] + 60, 600, shot="6-z-okna")
    check("plik przeciągnięty z okna Plików na pulpit", wait(lambda: os.path.exists(desk + "/z.txt")), (f, os.listdir(desk)))
    xdo("key", "super+ctrl+Right"); time.sleep(0.8)
    s = state()
    check("pliki są na każdym pulpicie", s["workspace"] == 1 and s["desktop"]["shown"], s["desktop"])
    xdo("key", "super+ctrl+Left"); time.sleep(0.5)

    old = desktop_pid()
    os.kill(old, signal.SIGKILL)
    check("po awarii wraca samo", wait(lambda: desktop_pid() not in (0, old) and state()["desktop"]["shown"], 10), state()["desktop"])
    for on in (False, True):
        icons(on)
        check("przełącznik w Ustawieniach: " + ("włączone" if on else "wyłączone"), wait(lambda: state()["desktop"]["shown"] == on and bool(desktop_pid()) == on, 8), (state()["desktop"], desktop_pid()))
    # blokada: ani okno otwarte za nią, ani pulpit nie dostają klawiatury
    click(*cell(1))
    check("klawiatura jest przy pulpicie", state()["keyboardPid"] == desktop_pid(), state()["keyboardPid"])
    xdo("key", "super+l")
    if wait(lambda: state()["locked"], 3):
        check("po zablokowaniu nikt nie ma klawiatury", wait(lambda: state()["keyboardPid"] == 0 and not state()["desktop"]["shown"]), state()["keyboardPid"])
        count = len(state()["windows"])
        client(["qml6", ROOT + "/tests/wm-client.qml", "--", "title=B"], "klient2.log")
        wait(lambda: len(state()["windows"]) > count, 8)
        seen = set()
        for _ in range(12):
            xdo("key", "a"); seen.add(state()["keyboardPid"])
        check("okno otwarte za blokadą też nie", seen == {0} and len(state()["windows"]) > count, seen)
    else:
        print("      (bez PAM nie ma blokady – pominięte)")
    old = desktop_pid()
    kafel.terminate(); kafel.wait(10)
    check("koniec Kafla kończy pulpit", wait(lambda: not os.path.exists(f"/proc/{old}") or open(f"/proc/{old}/stat").read().split()[2] == "Z"), old)
    errors = [l for n in ("kafel.log", "pliki.log") for l in open(f"{OUT}/{n}") if any(e in l for e in ("TypeError", "ReferenceError", "Cannot assign", "Unable to assign", "Binding loop"))]
    check("bez błędów QML", not errors, errors[:4])
except Exception:
    import traceback
    traceback.print_exc()
    bad += 1
finally:
    for p in reversed(procs):
        p.terminate()
    time.sleep(0.5)
    for p in procs:
        if p.poll() is None:
            p.kill()
print(f"\nwynik: {good} OK, {bad} BŁĄD – zrzuty i logi: {OUT}")
sys.exit(1 if bad else 0)
