#!/usr/bin/env python3
"""Ekran Start na ekranach o różnych proporcjach (uruchamia scripts/test-start-shape.sh w kontenerze): Kafel na Xvfb,
xdotool jako użytkownik. Argumenty: katalog wyników, SZERxWYS."""
import atexit, json, os, shutil, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT, (W, H) = sys.argv[1], map(int, sys.argv[2].split("x"))
DISPLAY = f":{30 + (W * 7 + H) % 29}"
run, home = tempfile.mkdtemp(prefix="kafel-start-run-"), tempfile.mkdtemp(prefix="kafel-start-home-")
os.chmod(run, 0o700)
atexit.register(lambda: [shutil.rmtree(d, ignore_errors=True) for d in (run, home)])
env = dict(os.environ, DISPLAY=DISPLAY, XDG_RUNTIME_DIR=run, HOME=home, XDG_CONFIG_HOME=home + "/.config", XDG_DATA_HOME=home + "/.local/share",
           LIBGL_ALWAYS_SOFTWARE="1", QT_QPA_PLATFORM="xcb", KAFEL_WM_STATE=run + "/wm.json", KAFEL_PLIKI="-", KAFEL_SESSION="1", KAFEL_SAFE_POWER="1", KAFEL_SKIP_AGENT="1", KAFEL_XWAYLAND="0", LANG="C.UTF-8", LC_ALL="C.UTF-8",
           XKB_DEFAULT_LAYOUT="us", QT_FORCE_STDERR_LOGGING="1")
env.pop("DBUS_SESSION_BUS_ADDRESS", None)
procs, bad, good = [], 0, 0
GAP, HEADER = 8, 34


def xdo(*a):
    subprocess.run(["xdotool", *map(str, a)], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def full():
    for _ in range(20):
        try:
            with open(run + "/wm.json") as f:
                return json.load(f)
        except (OSError, ValueError):
            time.sleep(0.02)
    return {}


def grid():
    return full().get("startGrid", {})


def wait(cond, timeout=4.0):
    end = time.time() + timeout
    while True:
        try:
            if got := cond():
                return got
        except (KeyError, IndexError, TypeError):
            pass
        if time.time() > end:
            return None
        time.sleep(0.05)


def check(name, cond, info=""):
    global bad, good
    print(("OK    " if cond else "BŁĄD  ") + f"{W}x{H}: {name}" + ("" if cond else f"  ({info!r})"), flush=True)
    good, bad = good + bool(cond), bad + (not cond)


def shot(name):
    subprocess.run(["import", "-display", DISPLAY, "-window", "root", f"{OUT}/{W}x{H}-{name}.png"], env=env)


def tile(g, n):                    # środek n-tego kafelka grupy (na ekranie; wszystkie są średnie)
    s = grid()
    return cell(g, *s["tiles"][g][n])


def cell(g, col, row):             # środek średniego kafelka leżącego w kratce (col, row)
    s = grid(); u = s["unit"]
    return s["origin"]["x"] + s["groups"][g][0] + col * (u + GAP) + u + 4, s["origin"]["y"] + HEADER + row * (u + GAP) + u + 4


def fits(s):                       # kafelki (średnie) w granicach grup i bez nakładania
    return all(x >= 0 and y >= 0 and x + 2 <= g[2] and y + 2 <= s["rows"] for g, t in zip(s["groups"], s["tiles"]) for x, y in t) \
        and all(abs(a[0] - b[0]) >= 2 or abs(a[1] - b[1]) >= 2 for t in s["tiles"] for i, a in enumerate(t) for b in t[:i])


def saved():
    with open(home + "/.config/kafel/start.json") as f:
        return json.load(f)["groups"]


def drag(a, b, name=None):
    grab(*a); glide(a[0] + 20, a[1], *b)
    if name:
        shot(name)
    xdo("mouseup", 1); time.sleep(0.5)


def start():
    kafel = subprocess.Popen([ROOT + "/build/kafel"], env=env, stdout=log, stderr=subprocess.STDOUT)
    procs.append(kafel)
    wait(lambda: full()["start"], 15)
    time.sleep(1.5)
    return kafel


def grab(x, y):
    xdo("mousemove", x, y); time.sleep(0.1)
    xdo("mousedown", 1); time.sleep(0.1)
    for i in range(1, 6):
        xdo("mousemove", x + 4 * i, y); time.sleep(0.03)


def glide(x1, y1, x2, y2):
    for i in range(1, 16):
        xdo("mousemove", round(x1 + (x2 - x1) * i / 15), round(y1 + (y2 - y1) * i / 15)); time.sleep(0.03)
    time.sleep(0.5)


def counts():
    return [n for _, n in grid()["names"]]


def under(x, y):                   # odległość środka przeciąganego kafelka od kursora
    d = grid()["drag"]
    return d and (abs(d["x"] + d["w"] / 2 - x), abs(d["y"] + d["h"] / 2 - y))


apps = home + "/.local/share/applications"
os.makedirs(apps); os.makedirs(home + "/.config/kafel")
sizes = [8, 3, 30, 1]
groups = []
for g, n in enumerate(sizes):
    ids = [f"g{g}t{i}" for i in range(n)]
    for i in ids:
        with open(f"{apps}/{i}.desktop", "w") as f:
            f.write(f"[Desktop Entry]\nType=Application\nName=Program {i}\nExec=true\nIcon=x\n")
    groups.append({"name": f"Grupa {g}", "tiles": [{"id": i, "size": "medium"} for i in ids]})
with open(home + "/.config/kafel/start.json", "w") as f:
    json.dump({"version": 1, "settings": {"desktopTile": True}, "groups": groups}, f)

try:
    procs.append(subprocess.Popen(["Xvfb", DISPLAY, "-screen", "0", f"{W}x{H}x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    time.sleep(1)
    log = open(f"{OUT}/{W}x{H}.log", "w")
    kafel = start()
    s = grid()
    usual = max(4, (H - 200 - HEADER + GAP) // 78)       # tyle było rzędów, zanim doszły dwa
    check("dwa rzędy więcej, mieszczą się na ekranie", s["rows"] == usual + 2 and 58 <= s["unit"] <= 70
          and s["origin"]["y"] + HEADER + s["rows"] * (s["unit"] + GAP) - GAP <= H - 50, (s["rows"], usual, s["unit"], s["origin"]))
    shot("1-start")
    check("kafelki w granicach grup, bez nakładania", fits(s), s["tiles"])
    check("świeża grupa od góry, na zwykłej szerokości", s["groups"][0][2] == 4 and s["tiles"][0][:3] == [[0, 0], [2, 0], [0, 2]], (s["groups"], s["tiles"][0]))
    check("początek równo z tytułem, grupy obok siebie", s["scroll"] == -s["margin"] and all(b[0] == a[0] + a[1] + 56 for a, b in zip(s["groups"], s["groups"][1:])), s["groups"])

    xdo("mousemove", W // 2, H // 2)
    for _ in range(3):
        xdo("click", 5)
    check("kółko przewija w bok", wait(lambda: grid()["scroll"] >= min(200, s["width"] + s["margin"] - W)), grid()["scroll"])
    for _ in range(60):
        xdo("click", 5)
    time.sleep(0.3)
    check("…najdalej do końca ostatniej grupy", grid()["scroll"] == max(-s["margin"], s["width"] + s["margin"] - W), (grid()["scroll"], s["width"]))
    shot("2-koniec")
    for _ in range(80):
        xdo("click", 4)
    check("…i z powrotem", wait(lambda: grid()["scroll"] == -s["margin"]), grid()["scroll"])
    for _ in range(25):
        xdo("key", "Right")
    time.sleep(0.3); f = grid()["focus"]
    check("strzałki przewijają do kafelka", f and f["x"] >= 0 and f["x"] + f["w"] <= W and grid()["scroll"] > -s["margin"], (f, grid()["scroll"]))
    for _ in range(80):
        xdo("click", 4)
    time.sleep(0.5)

    # przeciąganie: przy prawej krawędzi ekran jedzie, kafelek zostaje pod kursorem
    x, y = tile(0, 0); ex = W - 40
    grab(x, y); glide(x + 20, y, ex, y)
    moved = wait(lambda: grid()["scroll"] > -s["margin"] + 100)
    check("przeciąganie przy krawędzi przewija", moved, grid()["scroll"])
    glide(ex, y, W // 2, y + 5)
    check("…a kafelek zostaje pod kursorem", max(under(W // 2, y + 5) or (99, 99)) <= 16, under(W // 2, y + 5))
    shot("3-przeciaganie")
    xdo("mouseup", 1)
    check("…i trafia do innej grupy", wait(lambda: sum(counts()) == sum(sizes) and counts()[0] == sizes[0] - 1), counts())
    for _ in range(80):
        xdo("click", 4)
    time.sleep(0.5)
    n = grid()
    check("po zabraniu kafelka reszta grupy i szerokości stoją", n["tiles"][0] == s["tiles"][0][1:] and n["groups"][0] == s["groups"][0] and fits(n), (s["tiles"][0], n["tiles"][0], n["groups"]))

    # dowolne miejsce: pusta kratka na dole grupy 1, z dziurą nad kafelkiem
    s = grid(); low = s["rows"] - 2
    drag(tile(1, 0), cell(1, 2, low), "7-swobodnie"); n = grid()
    check("kafelek zostaje w pustej kratce, w której go upuszczono", n["tiles"][1][-1] == [2, low], n["tiles"][1])
    check("…a żaden inny się nie rusza", n["tiles"][1][:-1] == s["tiles"][1][1:] and n["tiles"][0] == s["tiles"][0] and n["tiles"][2] == s["tiles"][2] and n["groups"] == s["groups"], (s["tiles"], n["tiles"]))
    # na zajętą kratkę: ustępuje tylko ten, który tam leżał
    s = grid(); k = len(s["tiles"][1]); spot = s["tiles"][1][0]
    drag(tile(1, k - 1), cell(1, *spot)); n = grid()
    check("na zajętej kratce ustępuje tylko zasłonięty kafelek", n["tiles"][1][-1] == spot and n["tiles"][1][1:-1] == s["tiles"][1][1:-1] and n["tiles"][1][0] != spot and fits(n) and n["groups"] == s["groups"], (s["tiles"][1], n["tiles"][1]))

    xdo("mousemove", W // 2, H // 2); xdo("keydown", "ctrl"); xdo("click", 5); xdo("keyup", "ctrl")
    check("widok grup", wait(lambda: grid()["overview"])); time.sleep(0.6); shot("4-grupy")
    xdo("keydown", "ctrl"); xdo("click", 4); xdo("keyup", "ctrl")
    for _ in range(60):
        xdo("click", 4)
    time.sleep(0.8)

    # szerokość grupy: „Dostosuj” (prawy przycisk w puste miejsce), przyciski przy nazwie
    def step(g, sign):
        s = grid(); right = s["origin"]["x"] + s["groups"][g][0] + max(s["groups"][g][1], 200)
        xdo("mousemove", right - (17 if sign > 0 else 81), s["origin"]["y"] + 12); time.sleep(0.1); xdo("click", 1); time.sleep(0.4)

    xdo("mousemove", W // 2, 50); xdo("click", 3); time.sleep(0.6)
    xdo("mousemove", 72, H - 58); xdo("click", 1)
    check("„Dostosuj” włączone", wait(lambda: grid()["customizing"])); time.sleep(0.4); shot("8-dostosuj")
    s = grid(); step(0, 1); step(0, 1); n = grid()
    check("„+” poszerza grupę o kratkę, zapisuje i nie rusza kafelków", n["groups"][0][2] == s["groups"][0][2] + 2 and saved()[0]["width"] == n["groups"][0][2] and n["tiles"] == s["tiles"], (s["groups"], n["groups"], n["tiles"][0]))
    check("…pozostałe grupy zachowują szerokość", [g[1:] for g in n["groups"][1:]] == [g[1:] for g in s["groups"][1:]], n["groups"]); shot("9-szersza")
    step(0, -1); step(0, -1)
    check("„−” zwęża z powrotem", grid()["groups"] == s["groups"] and grid()["tiles"] == s["tiles"], grid()["groups"])
    for _ in range(4):
        step(0, -1)
    n = grid(); need = 2 if len(n["tiles"][0]) <= n["rows"] // 2 else 4
    check("…tylko dopóki kafelki się mieszczą", n["groups"][0][2] == need and fits(n), (n["groups"], n["tiles"][0]))
    xdo("key", "Escape"); time.sleep(0.5)

    # po ponownym uruchomieniu wszystko stoi tam, gdzie stało
    s = grid(); kafel.terminate(); kafel.wait(10)
    os.remove(run + "/wm.json"); kafel = start(); n = grid()
    check("układ ten sam po ponownym uruchomieniu", n["tiles"] == s["tiles"] and n["groups"] == s["groups"], (s["groups"], n["groups"]))
    xdo("type", "Program"); time.sleep(1)
    check("pisanie otwiera wyszukiwanie", grid()["apps"], grid()); shot("5-szukanie")
    xdo("key", "ctrl+a"); xdo("key", "BackSpace"); time.sleep(0.8); shot("6-aplikacje")
    xdo("key", "Escape"); time.sleep(0.5)
    log.flush()
    errors = [l for l in open(log.name) if any(e in l for e in ("TypeError", "ReferenceError", "Cannot assign", "Unable to assign", "Binding loop"))]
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
sys.exit(1 if bad else 0)
