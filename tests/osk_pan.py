#!/usr/bin/env python3
"""Klawiatura ekranowa przesuwa ekran zamiast zmniejszać okna (uruchamia scripts/test-osk-pan.sh w kontenerze).

Kafel na Xvfb w trybie tabletu (KAFEL_TEST_TABLET=1), program tests/osk-field.qml z polem tekstowym na dole okna,
xdotool. Sprawdza: pole nad klawiaturą, okno bez zmiany rozmiaru, uchwyt nad klawiaturą przesuwa obszar w obie
strony, po schowaniu klawiatury wszystko wraca na miejsce.
"""
import atexit, json, os, shutil, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
KAFEL = os.environ.get("KAFEL_BIN", os.path.join(ROOT, "build", "kafel"))
CLIENT = os.path.join(ROOT, "tests", "wm-client.qml")
OUT = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp(prefix="kafel-tablet-")
W, H = 1366, 768
DISPLAY = ":97"

run = tempfile.mkdtemp(prefix="kafel-tablet-run-")
os.chmod(run, 0o700)
home = tempfile.mkdtemp(prefix="kafel-tablet-home-")
atexit.register(lambda: [shutil.rmtree(d, ignore_errors=True) for d in (run, home)])      # /tmp bywa w pamięci RAM
state_file = os.path.join(run, "wm.json")
cfg = os.path.join(home, ".config", "kafel", "system.json")
env = dict(os.environ, DISPLAY=DISPLAY, XDG_RUNTIME_DIR=run, HOME=home, LIBGL_ALWAYS_SOFTWARE="1",
           QT_QPA_PLATFORM="xcb", KAFEL_WM_STATE=state_file, LANG="C.UTF-8", LC_ALL="C.UTF-8",
           XKB_DEFAULT_LAYOUT="us", QT_FORCE_STDERR_LOGGING="1", KAFEL_TEST_TABLET="1")
procs, failures, passed = [], [], 0


def sh(*a):
    subprocess.run(a, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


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
    sock = next((n for n in os.listdir(run) if n.startswith("kafel-") and not n.endswith(".lock") and "." not in n), None)
    e = dict(env, WAYLAND_DISPLAY=sock, QT_QPA_PLATFORM="wayland")
    e.pop("DISPLAY", None)
    p = subprocess.Popen(["qml6", os.path.join(ROOT, "tests", "osk-field.qml"), "--"] + list(args), env=e, stdout=open(os.path.join(OUT, "clients.log"), "a"),
                         stderr=subprocess.STDOUT)
    procs.append(p)
    return p


def set_tablet(mode):
    try:
        with open(cfg) as f:
            doc = json.load(f)
    except Exception:
        doc = {}
    doc["tablet"] = {"mode": mode}
    with open(cfg + ".new", "w") as f:
        json.dump(doc, f)
    os.replace(cfg + ".new", cfg)


def near(a, b, tol=2):
    return abs(a - b) <= tol


def click(x, y):
    xdo("mousemove", x, y)
    time.sleep(0.1)
    xdo("click", 1)
    time.sleep(0.4)


def visible(st):
    return sorted(w["title"] for w in st["windows"] if w["visible"])


# ---------------------------------------------------------------------------------------------------------
def drag(x1, y1, x2, y2, steps=12):
    xdo("mousemove", x1, y1); time.sleep(0.1); xdo("mousedown", 1); time.sleep(0.15)
    for i in range(1, steps + 1):
        xdo("mousemove", round(x1 + (x2 - x1) * i / steps), round(y1 + (y2 - y1) * i / steps)); time.sleep(0.04)
    time.sleep(0.15); xdo("mouseup", 1); time.sleep(0.6)


def main():
    xvfb = subprocess.Popen(["Xvfb", DISPLAY, "-screen", "0", f"{W}x{H}x24", "-nolisten", "tcp"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    procs.append(xvfb)
    time.sleep(1)
    kafel = subprocess.Popen([KAFEL], env=env, stdout=open(os.path.join(OUT, "kafel.log"), "w"), stderr=subprocess.STDOUT)
    procs.append(kafel)
    if not wait(lambda s: s["area"]["w"] > 0, 15):
        print("BŁĄD  Kafel nie wystartował"); return
    xdo("key", "Escape"); time.sleep(0.5)
    client("title=Pole")
    st = wait(lambda s: (w := win("Pole", s)) and w["mode"] == "maximized" and s["osk"]["shown"] and s["osk"]["pan"] > 0 and s, 10)
    check("pole tekstowe w trybie tabletu: klawiatura i przesunięcie ekranu", st is not None, state() and state()["osk"])
    if not st:
        return
    time.sleep(1)
    st = state(); o = st["osk"]; w = win("Pole", st)
    top = H - o["height"] - 30                          # klawiatura z uchwytem
    check("okno nie zmienia rozmiaru (obszar roboczy bez klawiatury)", w["frame"]["h"] == st["area"]["h"], (w["frame"], st["area"]))
    check("okno przesunięte w górę o przesunięcie", w["frame"]["gy"] == -o["pan"], (w["frame"], o))
    field_bottom = w["frame"]["gy"] + w["frame"]["h"] - 24      # pole 24 px nad dołem okna
    check("pole tekstowe nad klawiaturą", field_bottom <= top, (field_bottom, top))
    shot("01-przesuniete")

    # uchwyt nad klawiaturą: w dół – widać górę okna, w górę – dół
    drag(W // 2, top + 15, W // 2, top + 15 + 400)
    st = state(); o = st["osk"]
    check("uchwyt w dół: przesunięcie 0, widać górę okna", o["pan"] == 0 and o["manual"] and win("Pole", st)["frame"]["gy"] == 0, o)
    shot("02-gora")
    drag(W // 2, top + 15, W // 2, top + 15 - 150)
    st = state(); o = st["osk"]
    check("uchwyt w górę: ekran przesuwa się o tyle, ile palec", 140 <= o["pan"] <= 160, o)
    drag(W // 2, top + 15, W // 2, 0)
    st = state(); o = st["osk"]
    check("przesunięcie nie większe niż potrzeba (dół okna nad klawiaturą)", o["pan"] == o["maxPan"], o)

    # schowanie klawiatury (klawisz w prawym dolnym rogu): okno wraca na miejsce
    xdo("mousemove", W - 80, H - 30); time.sleep(0.1); xdo("click", 1); time.sleep(1)
    st = wait(lambda s: not s["osk"]["shown"] and s, 4)
    check("po schowaniu klawiatury przesunięcie 0", st is not None and st["osk"]["pan"] == 0, state()["osk"])
    if st:
        check("…okno na swoim miejscu i w swoim rozmiarze", win("Pole", st)["frame"]["gy"] == 0 and win("Pole", st)["frame"]["h"] == st["area"]["h"], win("Pole", st)["frame"])
    check("Kafel działa", kafel.poll() is None)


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
