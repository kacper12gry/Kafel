#!/usr/bin/env python3
"""Metoda wprowadzania (uruchamia scripts/test-input-method.sh w kontenerze): Kafel na Xvfb, prawdziwy fcitx5 z pinyinem,
xdotool jako klawiatura. Argument: katalog wyników."""
import atexit
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = sys.argv[1]
DISPLAY = ":91"
run, home = tempfile.mkdtemp(prefix="kafel-im-run-"), tempfile.mkdtemp(prefix="kafel-im-home-")
os.chmod(run, 0o700)
for d in ("kafel", "fcitx5"):
    os.makedirs(f"{home}/.config/{d}")
with open(home + "/.config/kafel/system.json", "w") as f:
    json.dump({"keyboard": {"inputMethod": "fcitx5"}}, f)
with open(home + "/.config/fcitx5/profile", "w") as f:
    f.write("[Groups/0]\nName=Default\nDefault Layout=us\nDefaultIM=pinyin\n\n[Groups/0/Items/0]\nName=keyboard-us\nLayout=\n\n"
            "[Groups/0/Items/1]\nName=pinyin\nLayout=\n\n[GroupOrder]\n0=Default\n")
with open(home + "/.config/fcitx5/config", "w") as f:
    f.write("[Behavior]\nActiveByDefault=True\n")
env = dict(os.environ, DISPLAY=DISPLAY, XDG_RUNTIME_DIR=run, HOME=home, XDG_CONFIG_HOME=home + "/.config", XDG_DATA_HOME=home + "/.local/share",
           LIBGL_ALWAYS_SOFTWARE="1", QT_QPA_PLATFORM="xcb", KAFEL_WM_STATE=run + "/wm.json", KAFEL_SESSION="1", KAFEL_SAFE_POWER="1",
           KAFEL_SKIP_AGENT="1", KAFEL_XWAYLAND="0", LANG="C.UTF-8", LC_ALL="C.UTF-8", XKB_DEFAULT_LAYOUT="us", QT_FORCE_STDERR_LOGGING="1")
env.pop("DBUS_SESSION_BUS_ADDRESS", None)
procs, bad = [], 0


def xdo(*a):
    subprocess.run(["xdotool", *map(str, a)], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def keys(*names):
    for n in names:
        xdo("key", "--delay", 20, n)
        time.sleep(0.04)


def state():
    for _ in range(20):
        try:
            with open(run + "/wm.json") as f:
                return json.load(f)
        except (OSError, ValueError):
            time.sleep(0.02)
    return {}


def im():
    return state().get("inputMethod", {})


def title():
    return next((w["title"] for w in state().get("windows", []) if "|" in w["title"]), None)


def wait(cond, timeout=5.0):
    end = time.time() + timeout
    while not (got := cond()) and time.time() < end:
        time.sleep(0.05)
    return got


def check(name, cond, info=""):
    global bad
    print(("OK    " if cond else "BŁĄD  ") + name + ("" if cond else f"  ({info!r})"), flush=True)
    bad += not cond


def text(want, name):
    check(name, wait(lambda: title() == want), title())


def shot(name):
    subprocess.run(["import", "-display", DISPLAY, "-window", "root", f"{OUT}/{name}.png"], env=env)


def start(cmd, log, **extra):
    p = subprocess.Popen(cmd, env=dict(env, **extra), stdout=open(f"{OUT}/{log}.log", "w"), stderr=subprocess.STDOUT)
    procs.append(p)
    return p


def fcitx():
    r = subprocess.run(["pgrep", "-x", "fcitx5"], stdout=subprocess.PIPE, text=True)
    out = []
    for p in map(int, r.stdout.split()):
        try:
            with open(f"/proc/{p}/environ") as f:
                if run in f.read():
                    out.append(p)
        except OSError:
            pass
    return out


@atexit.register
def clean():
    for p in reversed(procs):
        p.terminate()
    time.sleep(0.5)
    for p in fcitx():
        os.kill(p, signal.SIGKILL)
    for p in procs:
        p.kill()
    for d in (run, home):
        shutil.rmtree(d, ignore_errors=True)


start(["Xvfb", DISPLAY, "-screen", "0", "1280x800x24"], "xvfb")
wait(lambda: os.path.exists("/tmp/.X11-unix/X91"))
bus = subprocess.Popen(["dbus-daemon", "--session", "--nofork", "--print-address=1"], env=env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
procs.append(bus)
env["DBUS_SESSION_BUS_ADDRESS"] = bus.stdout.readline().strip()
start([ROOT + "/build/kafel"], "kafel")
check("Kafel uruchomił fcitx5 i połączył się z nim", wait(lambda: im().get("running"), 20), im())
sock = wait(lambda: next((f for f in os.listdir(run) if re.fullmatch(r"kafel-\d+", f)), None))
qml = next(p for p in ("/usr/lib/qt6/bin/qml", "/usr/bin/qml6") if os.path.exists(p))
app = start([qml, ROOT + "/tests/input-field.qml"], "program", WAYLAND_DISPLAY=sock, QT_QPA_PLATFORM="wayland", WAYLAND_DEBUG="1")
check("program ma okno z pustym polem", wait(lambda: title() == "|", 15), title())
check("metoda aktywna w polu", wait(lambda: im().get("active")), im())
with open(OUT + "/program.log", errors="replace") as f:
    seen = f.read()
check("zwykły program nie widzi protokołów metody", "zwp_text_input_manager_v3" in seen and "zwp_input_method_manager_v2" not in seen and "zwp_virtual_keyboard" not in seen)

# ---- pisanie ----
time.sleep(1.5)                             # fcitx5 wczytuje słownik przy pierwszym polu
keys(*"nihao")
check("lista znaków pokazana", wait(lambda: im().get("popups")), im())
time.sleep(0.4)
shot("lista")
rects = im().get("popups") or [{}]
win = next(w for w in state()["windows"] if "|" in w["title"])["frame"]
check("…tuż pod polem, przy kursorze", win["y"] + 40 < rects[0].get("y", 0) < win["y"] + 140 and win["x"] <= rects[0].get("x", 0) < win["x"] + 200, (rects, win))
keys("space")
text("你好|", "nihao + spacja → 你好")
check("lista schowana", wait(lambda: not im().get("popups")), im())
keys(*"zhongguo", "BackSpace", "BackSpace", "BackSpace", "space")
text("你好中|" if title() == "你好中|" else title() if (title() or "").startswith("你好中") else "你好中…", "Backspace skraca pisane głoski, nie gotowy tekst")
base = title()[:-1]
keys(*"abc", "Return")
text(base + "abc|", "Enter zostawia litery")
keys("BackSpace", "BackSpace", "BackSpace")
text(base + "|", "Backspace bez pisanych głosek kasuje tekst")
keys("ctrl+a", "Delete")
text("|", "Ctrl+A i Delete docierają do programu")
keys("1", "2", "Left", "3", "End")
text("132|", "cyfry i strzałki")
xdo("keydown", "7"); time.sleep(1.2); xdo("keyup", "7"); time.sleep(0.2)
got = title()
check("przytrzymany klawisz się powtarza", 5 < got.count("7") < 60, got)
time.sleep(0.5)
check("…i kończy po puszczeniu", title() == got, title())
keys("ctrl+a", "Delete")

# ---- hasło ----
keys("Tab")
check("w polu hasła metoda jest odłączona", wait(lambda: not im().get("active")), im())
keys(*"nihao", "space")
text("|nihao ", "hasło wpisuje się wprost")
keys("Tab")
check("z powrotem w zwykłym polu – aktywna", wait(lambda: im().get("active")), im())

# ---- powłoka ----
keys(*"ni")
wait(lambda: im().get("popups"))
keys("super+r")
check("skrót Kafla działa w trakcie pisania", wait(lambda: state().get("runDialog")), state().get("runDialog"))
check("…a lista znaków programu znika", wait(lambda: not im().get("popups")), im())
keys(*"nihao")
check("w polu powłoki też jest lista", wait(lambda: im().get("popups")), im())
time.sleep(0.3)
shot("powloka")
keys("space")
time.sleep(0.4)
shot("powloka-tekst")
keys("Escape")
wait(lambda: not state().get("runDialog"))
wait(lambda: im().get("active"))
keys("ctrl+a", "Delete")

# ---- znak wybrany myszą ----
keys(*"nihao")
r = (wait(lambda: im().get("popups")) or [{}])[0]
time.sleep(0.3)
xdo("mousemove", r.get("x", 0) + 25, r.get("y", 0) + 15); time.sleep(0.2)
xdo("click", 1)
text("你好|nihao ", "kliknięcie znaku na liście wpisuje go, a pole zostaje z fokusem")
keys("ctrl+a", "Delete")

# ---- awaria metody ----
keys(*"ni")
wait(lambda: im().get("popups"))
old = fcitx()
for p in old:
    os.kill(p, signal.SIGKILL)
wait(lambda: not im().get("running"), 3)
keys("x")
check("po awarii metody klawiatura działa od razu", wait(lambda: (title() or "").endswith("x|nihao ")), title())
check("metoda wraca sama", wait(lambda: im().get("running") and im().get("active") and fcitx() != old, 10), im())
keys("ctrl+a", "Delete", *"nihao", "space")
text("你好|nihao ", "…i dalej pisze")

# ---- wyłączenie w Ustawieniach ----
with open(home + "/.config/kafel/system.json") as f:
    conf = json.load(f)
conf["keyboard"]["inputMethod"] = ""
with open(home + "/.config/kafel/system.json", "w") as f:
    json.dump(conf, f)
check("wyłączenie kończy fcitx5", wait(lambda: not im().get("running") and not fcitx(), 6), fcitx())
keys("a")
text("你好a|nihao ", "bez metody litery idą wprost")
with open(OUT + "/kafel.log", errors="replace") as f:
    errors = [l.strip() for l in f if any(e in l for e in ("TypeError", "ReferenceError", "Cannot assign", "Unable to assign", "Binding loop"))]
check("brak błędów QML", not errors, errors[:3])
check("Kafel działa do końca", procs[2].poll() is None)
sys.exit(bool(bad))
