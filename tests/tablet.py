#!/usr/bin/env python3
"""Tryb tabletu (uruchamia scripts/test-tablet.sh w kontenerze).

Kafel na Xvfb, programy testowe tests/wm-client.qml, xdotool. Tryb tabletu włączany zmianą system.json w trakcie
pracy (jak z Ustawień) – jedno okno na raz, zmaksymalizowane; lista okien z boku; powrót do Startu po zamknięciu
ostatniego okna; po wyłączeniu okna wracają do stanu sprzed trybu tabletu.
"""
import atexit, json, os, shutil, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
KAFEL = os.environ.get("KAFEL_BIN", os.path.join(ROOT, "build", "kafel"))
CLIENT = os.path.join(ROOT, "tests", "wm-client.qml")
OUT = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp(prefix="kafel-tablet-")
W, H = 1366, 768
DISPLAY = ":92"

run = tempfile.mkdtemp(prefix="kafel-tablet-run-")
os.chmod(run, 0o700)
home = tempfile.mkdtemp(prefix="kafel-tablet-home-")
atexit.register(lambda: [shutil.rmtree(d, ignore_errors=True) for d in (run, home)])      # /tmp bywa w pamięci RAM
state_file = os.path.join(run, "wm.json")
cfg = os.path.join(home, ".config", "kafel", "system.json")
env = dict(os.environ, DISPLAY=DISPLAY, XDG_RUNTIME_DIR=run, HOME=home, LIBGL_ALWAYS_SOFTWARE="1",
           QT_QPA_PLATFORM="xcb", KAFEL_WM_STATE=state_file, LANG="C.UTF-8", LC_ALL="C.UTF-8",
           XKB_DEFAULT_LAYOUT="us", QT_FORCE_STDERR_LOGGING="1")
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
    p = subprocess.Popen(["qml6", CLIENT, "--"] + list(args), env=e, stdout=open(os.path.join(OUT, "clients.log"), "a"),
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
def main():
    xvfb = subprocess.Popen(["Xvfb", DISPLAY, "-screen", "0", f"{W}x{H}x24", "-nolisten", "tcp"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    procs.append(xvfb)
    time.sleep(1)
    kafel = subprocess.Popen([KAFEL], env=env, stdout=open(os.path.join(OUT, "kafel.log"), "w"), stderr=subprocess.STDOUT)
    procs.append(kafel)
    st = wait(lambda s: s["area"]["w"] > 0 and s, 15)
    if not st:
        print("BŁĄD  Kafel nie wystartował")
        return
    area = st["area"]
    check("domyślnie tryb pulpitu (bez złożonego laptopa)", not st["tablet"]["on"], st["tablet"])
    xdo("key", "Escape")
    time.sleep(0.5)

    # --- pulpit: dwa zwykłe okna ---
    client("title=A", "w=600", "h=400")
    a0 = wait(lambda s: (w := win("A", s)) and w["cw"] == 600 and w["frame"]["x"] > 0 and w)
    client("title=B", "w=500", "h=300")
    wait(lambda s: (w := win("B", s)) and w["cw"] == 500 and w["frame"]["x"] > 0)
    time.sleep(0.5)
    st = state()
    check("pulpit: oba okna widoczne, w zwykłym rozmiarze", visible(st) == ["A", "B"] and win("A", st)["mode"] == "normal", visible(st))

    # --- włączenie trybu tabletu (Ustawienia) ---
    set_tablet("on")
    st = wait(lambda s: s["tablet"]["on"] and (w := win("B", s)) and w["mode"] == "maximized" and near(w["frame"]["w"], area["w"]) and s)
    check("tryb tabletu: aktywne okno zmaksymalizowane", st is not None, state() and win("B"))
    st = wait(lambda s: visible(s) == ["B"] and s)
    check("tryb tabletu: widać tylko jedno okno", st is not None, state() and visible(state()))
    a = wait(lambda s: (w := win("A", s)) and w["mode"] == "maximized" and w)
    check("okno w tle też zmaksymalizowane (gotowe do przełączenia)", a is not None, win("A"))
    shot("01-tablet")

    # --- program chce wyjść z maksymalizacji / pasek tytułu przeciągany: okno zostaje ---
    xdo("key", "m")          # wm-client: przełącz maksymalizację (prośba programu)
    time.sleep(0.8)
    check("prośba programu o zwykły rozmiar: okno zostaje zmaksymalizowane", win("B")["mode"] == "maximized", win("B"))
    xdo("key", "super+Down")
    time.sleep(0.5)
    check("Super+↓: okno zostaje zmaksymalizowane", win("B")["mode"] == "maximized", win("B"))
    xdo("mousemove", 400, 12); time.sleep(0.1); xdo("mousedown", 1); time.sleep(0.15)
    for i in range(1, 9):
        xdo("mousemove", 400 + i * 25, 12 + i * 20); time.sleep(0.04)
    xdo("mouseup", 1); time.sleep(0.5)
    b = win("B")
    check("przeciąganie paska tytułu nie rusza okna", b["mode"] == "maximized" and b["frame"]["x"] == 0 and b["frame"]["y"] == 0, b)

    # --- okno o stałym rozmiarze: na środku, samo na ekranie ---
    client("title=C", "w=400", "h=260", "fixed")
    c = wait(lambda s: (w := win("C", s)) and w["visible"] and w["cw"] == 400 and w)
    time.sleep(0.6)
    st = state(); c = win("C", st)
    check("okno o stałym rozmiarze: zwykły rozmiar, na środku", c["mode"] == "normal" and near(c["frame"]["x"] + c["frame"]["w"] / 2, area["w"] / 2, 4)
          and near(c["frame"]["y"] + c["frame"]["h"] / 2, area["h"] / 2, 4), c["frame"])
    check("…i tylko ono widoczne", visible(st) == ["C"], visible(st))

    # --- lista okien: przycisk na pasku zadań, stuknięcie karty ---
    click(76, H - 20)
    st = wait(lambda s: s["tablet"]["list"] and s)
    check("przycisk na pasku zadań otwiera listę okien", st is not None, state()["tablet"])
    time.sleep(0.5)
    shot("02-lista")
    # karty od najnowszej: C, B, A – druga to B
    card_h = round((min(380, max(260, W * 0.34)) - 24) * 0.62) + 40
    first_y = 18 + 30 + 14 + 20
    click(150, first_y + 1 * (card_h + 12) + card_h // 2)
    st = wait(lambda s: not s["tablet"]["list"] and s["tablet"]["front"] == "B" and s)
    check("stuknięcie karty przełącza na okno i zamyka listę", st is not None, state()["tablet"])
    check("…widać tylko wybrane okno", st is not None and visible(st) == ["B"], st and visible(st))

    # --- dialog razem z oknem ---
    xdo("key", "d")
    d = wait(lambda s: (w := win("B dialog", s)) and w["visible"] and w)
    st = state()
    check("dialog widoczny razem z oknem, w swoim rozmiarze", d is not None and d["mode"] == "normal" and visible(st) == ["B", "B dialog"],
          st and visible(st))
    if d:
        xdo("key", "q")          # dialog wm-client zamyka się klawiszem Q
        check("dialog zamknięty, okno zostaje", wait(lambda s: win("B dialog", s) is None and win("B", s)["visible"], 3) is not None)

    # --- miniatury na liście: zrzuty okien zostają w pamięci także po dłuższej chwili (sprzątanie pamięci QML) ---
    time.sleep(38)               # Qt trzyma zwolnione obrazy do ok. 30 s – dopiero potem widać brak miniatury
    click(76, H - 20)
    wait(lambda s: s["tablet"]["list"])
    time.sleep(0.8)
    shot("02-lista-miniatury")
    xdo("key", "Escape")
    wait(lambda s: not s["tablet"]["list"])
    with open(os.path.join(OUT, "kafel.log")) as f:
        lost = [l.strip() for l in f if "itemgrabber" in l]
    check("miniatury okien na liście wczytują się", not lost, f"{len(lost)}× {lost[:1]}")

    # --- przeciągnięcie od lewej krawędzi = lista okien (ekran dotykowy) – tu Esc zamyka listę ---
    click(76, H - 20)
    wait(lambda s: s["tablet"]["list"])
    xdo("key", "Escape")
    check("Esc zamyka listę okien", wait(lambda s: not s["tablet"]["list"]) is not None, state()["tablet"])

    # --- zamknięcie wszystkich: ekran Start ---
    # zamykamy przez listę: „Zamknij wszystkie”
    click(76, H - 20)
    wait(lambda s: s["tablet"]["list"])
    pw = min(380, max(260, W * 0.34))
    click(12 + (pw - 32) / 2 + 8 + (pw - 32) / 4, area["h"] - 12 - 20)
    st = wait(lambda s: not s["windows"] and s, 8)
    check("„Zamknij wszystkie” zamyka programy", st is not None, state() and [w["title"] for w in state()["windows"]])
    check("po zamknięciu ostatniego okna – ekran Start", wait(lambda s: s["start"]) is not None, state()["start"])
    shot("03-start")
    xdo("key", "Escape"); time.sleep(0.4)

    # --- wyłączenie trybu tabletu: tryby sprzed niego ---
    client("title=E", "w=520", "h=320")
    e = wait(lambda s: (w := win("E", s)) and w["mode"] == "maximized" and w)
    check("nowe okno w trybie tabletu od razu zmaksymalizowane", e is not None, win("E"))
    set_tablet("off")
    e = wait(lambda s: not s["tablet"]["on"] and (w := win("E", s)) and w["mode"] == "normal" and near(w["cw"], 520, 2) and w)
    check("po wyłączeniu trybu tabletu okno wraca do zwykłego rozmiaru", e is not None, win("E"))
    check("…i jest widoczne na pulpicie", e is not None and e["visible"], win("E"))
    shot("04-pulpit")
    check("Kafel działa", kafel.poll() is None)


def edge_vs_drag():
    """Gest od górnej krawędzi a przesuwanie okna dotykiem: kiedy palec przesuwa okno za pasek tytułu, ruch w dół
    od krawędzi nie otwiera menu okna (ani go nie zamyka). Palec podaje samotest Kafla (Gestures.feedTouch), okno
    przesuwa mysz xdotool – w tym samym czasie. Próba kontrolna: ten sam ruch palca bez przesuwania otwiera menu."""
    global kafel2
    steps = "touch:press-top@7000;touch:drag-down@7300;touch:release@7600;touch:press-top@11000;touch:drag-down@12600;touch:release@12900"
    e = dict(env, KAFEL_SELFTEST=steps)
    t0 = time.time()
    k = subprocess.Popen([KAFEL], env=e, stdout=open(os.path.join(OUT, "kafel-edge.log"), "w"), stderr=subprocess.STDOUT)
    procs.append(k)
    if not wait(lambda s: s["area"]["w"] > 0, 15):
        check("Kafel (próba gestu) wystartował", False)
        return
    set_tablet("off")
    xdo("key", "Escape"); time.sleep(0.4)
    client("title=G", "w=600", "h=400")
    wait(lambda s: (w := win("G", s)) and w["cw"] == 600 and w["frame"]["x"] > 0)
    xdo("key", "super+Up")
    wait(lambda s: (w := win("G", s)) and w["mode"] == "maximized")
    # próba kontrolna (7,0–7,6 s): sam palec od górnej krawędzi – menu okna
    # Kafel odlicza kroki od chwili, gdy sam wstanie – dalszy czas liczymy od menu, nie od uruchomienia programu
    st = wait(lambda s: s["windowMenu"] and s, 9, 0.03)
    check("kontrola: przeciągnięcie od górnej krawędzi otwiera menu okna", st is not None, state()["windowMenu"])
    late = time.time() - t0 - 7.6
    print(f"      (kroki Kafla później o {late:.1f} s)")
    t0 += max(0, late)
    xdo("key", "Escape"); time.sleep(0.5)
    # 11 s: palec na krawędzi; 11,3–12,3 s: mysz przesuwa okno za pasek tytułu; 12,6 s: palec dalej w dół; puszczenie
    while time.time() - t0 < 11.3: time.sleep(0.02)
    xdo("mousemove", 500, 10); time.sleep(0.05); xdo("mousedown", 1); time.sleep(0.1)
    for i in range(1, 9):
        xdo("mousemove", 500 + i * 10, 10 + i * 30); time.sleep(0.05)
    while time.time() - t0 < 13.3: time.sleep(0.02)
    xdo("mouseup", 1); time.sleep(0.6)
    st = state()
    g = win("G", st)
    check("przesuwanie okna wygrywa z gestem: menu okna się nie otwiera", not st["windowMenu"], st["windowMenu"])
    check("…okno nie zamknięte, odklejone z maksymalizacji za palcem", g is not None and g["mode"] == "normal", g)


try:
    main()
    for p in procs[1:]:          # Kafel i programy z pierwszej części
        p.terminate()
    time.sleep(1)
    if os.path.exists(state_file):
        os.remove(state_file)    # stan poprzedniego Kafla udawałby, że nowy już działa
    edge_vs_drag()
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
