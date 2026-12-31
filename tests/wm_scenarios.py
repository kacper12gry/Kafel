#!/usr/bin/env python3
"""Scenariusze zarządzania oknami Kafla (uruchamia scripts/test-windows.sh w kontenerze).

Kafel na Xvfb (platforma xcb), programy testowe tests/wm-client.qml jako klienci Wayland, xdotool jako
użytkownik. Po każdym kroku stan okien z pliku KAFEL_WM_STATE porównywany jest z oczekiwanym.
"""
import atexit, json, os, shutil, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
KAFEL = os.environ.get("KAFEL_BIN", os.path.join(ROOT, "build", "kafel"))
CLIENT = os.path.join(ROOT, "tests", "wm-client.qml")
OUT = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp(prefix="kafel-wm-")
W, H = 1366, 768
DISPLAY = ":93"

run = tempfile.mkdtemp(prefix="kafel-wm-run-")
os.chmod(run, 0o700)
home = tempfile.mkdtemp(prefix="kafel-wm-home-")
atexit.register(lambda: [shutil.rmtree(d, ignore_errors=True) for d in (run, home)])      # /tmp bywa w pamięci RAM
state_file = os.path.join(run, "wm.json")
env = dict(os.environ, DISPLAY=DISPLAY, XDG_RUNTIME_DIR=run, HOME=home, LIBGL_ALWAYS_SOFTWARE="1",
           QT_QPA_PLATFORM="xcb", KAFEL_WM_STATE=state_file, LANG="C.UTF-8", LC_ALL="C.UTF-8",
           XKB_DEFAULT_LAYOUT="us", QT_FORCE_STDERR_LOGGING="1")
procs, failures, passed = [], [], 0


def sh(*a):
    subprocess.run(a, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def xdo(*a):
    sh("xdotool", *map(str, a))


def state():
    # plik jest nadpisywany co 150 ms – przy trafieniu w zapis próbujemy jeszcze raz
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
    last = None
    while time.time() < end:
        st = state()
        if st:
            try:
                last = pred(st)
                if last:
                    return last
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


def drag(x1, y1, x2, y2, steps=12):
    xdo("mousemove", x1, y1)
    time.sleep(0.1)
    xdo("mousedown", 1)
    time.sleep(0.15)
    for i in range(1, steps + 1):
        xdo("mousemove", round(x1 + (x2 - x1) * i / steps), round(y1 + (y2 - y1) * i / steps))
        time.sleep(0.04)
    time.sleep(0.15)
    xdo("mouseup", 1)
    time.sleep(0.4)


def press_at(x, y):
    xdo("mousemove", x, y)
    time.sleep(0.1)
    xdo("mousedown", 1)
    time.sleep(0.15)


def glide(x1, y1, x2, y2, steps=10):
    for i in range(1, steps + 1):
        xdo("mousemove", round(x1 + (x2 - x1) * i / steps), round(y1 + (y2 - y1) * i / steps))
        time.sleep(0.04)
    time.sleep(0.2)


def release():
    xdo("mouseup", 1)
    time.sleep(0.4)


def calm(st):
    """Żadne okno nie jest w trakcie przesuwania/zmiany rozmiaru, nie ma podglądu przyciągania."""
    return not st["snapPreview"] and not st["pointerOp"] and not any(w["dragging"] for w in st["windows"])


def near(a, b, tol=2):
    return abs(a - b) <= tol


def same_rect(a, b, tol=2):
    return all(near(a[k], b[k], tol) for k in ("x", "y", "w", "h"))


def focus(title):
    """Kliknięcie w środek okna (aktywacja + fokus klawiatury programu)."""
    w = win(title)
    f = w["frame"]
    xdo("mousemove", f["x"] + f["w"] // 2, f["y"] + f["h"] // 2)
    xdo("click", 1)
    time.sleep(0.3)


def title_point(title):
    f = win(title)["frame"]
    return f["x"] + 80, f["y"] + 12


# ---------------------------------------------------------------------------------------------------------
def main():
    xvfb = subprocess.Popen(["Xvfb", DISPLAY, "-screen", "0", f"{W}x{H}x24", "-nolisten", "tcp"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    procs.append(xvfb)
    time.sleep(1)
    kafel = subprocess.Popen([KAFEL], env=env, stdout=open(os.path.join(OUT, "kafel.log"), "w"), stderr=subprocess.STDOUT)
    procs.append(kafel)
    if not wait(lambda s: s["area"]["w"] > 0, 15):
        print("BŁĄD  Kafel nie wystartował – log:", os.path.join(OUT, "kafel.log"))
        return
    st = state()
    area, screen = st["area"], st["screen"]
    print(f"      ekran {screen['w']}x{screen['h']}, obszar roboczy {area['w']}x{area['h']}")
    xdo("key", "Escape")      # zamknij ekran Start, jeśli otwarty
    time.sleep(0.5)

    # --- 0. akcent zmieniony w Ustawieniach (system.json) dociera do powłoki na żywo ---
    cfg = os.path.join(home, ".config", "kafel", "system.json")
    try:
        with open(cfg) as f:
            doc = json.load(f)
    except Exception:
        doc = {}
    doc.setdefault("appearance", {})["accent"] = "#1f7a5c"
    with open(cfg + ".new", "w") as f:
        json.dump(doc, f)
    os.replace(cfg + ".new", cfg)
    check("akcent z Ustawień od razu na pulpicie", wait(lambda s: s["accent"] == "#1f7a5c", 4) is not None, state()["accent"])

    # --- 1. rozmieszczenie ---
    client("title=A", "w=600", "h=400")
    a = wait(lambda s: (w := win("A", s)) and w["cw"] == 600 and w)
    check("nowe okno ma rozmiar, o który prosił program", a is not None)
    if not a:
        return
    f0 = a["frame"]
    check("nowe okno na środku obszaru roboczego", near(f0["x"] + f0["w"] / 2, area["w"] / 2, 40) and near(f0["y"] + f0["h"] / 2, area["h"] / 2, 40), f0)
    shot("01-nowe")

    # --- 2. maksymalizacja klawiszem i powrót ---
    xdo("key", "super+Up")
    m = wait(lambda s: (w := win("A", s)) and w["mode"] == "maximized" and same_rect(w["frame"], {"x": 0, "y": 0, "w": area["w"], "h": area["h"]}) and w)
    check("Super+↑: okno wypełnia obszar roboczy (z paskiem tytułu nad paskiem zadań)", m is not None, win("A"))
    xdo("key", "super+Down")
    r = wait(lambda s: (w := win("A", s)) and w["mode"] == "normal" and same_rect(w["frame"], f0) and w)
    check("Super+↓: powrót dokładnie do poprzedniego położenia i rozmiaru", r is not None, win("A"))

    # --- 3. pełny ekran z maksymalizacji (dawny błąd: zły rozmiar po powrocie) ---
    xdo("key", "super+Up")
    wait(lambda s: win("A", s)["mode"] == "maximized")
    focus("A")
    xdo("key", "f")
    fs = wait(lambda s: (w := win("A", s)) and w["mode"] == "fullscreen" and same_rect(w["frame"], {"x": 0, "y": 0, "w": screen["w"], "h": screen["h"]}) and s)
    check("pełny ekran na prośbę programu: cały ekran", fs is not None, win("A"))
    check("pełny ekran: pasek zadań schowany", fs is not None and not fs["taskbarVisible"], fs and fs.get("taskbarVisible"))
    shot("03-pelny-ekran")
    xdo("key", "f")
    back = wait(lambda s: (w := win("A", s)) and w["mode"] == "maximized" and same_rect(w["frame"], {"x": 0, "y": 0, "w": area["w"], "h": area["h"]}) and s)
    check("wyjście z pełnego ekranu wraca do maksymalizacji", back is not None, win("A"))
    check("pasek zadań wraca", back is not None and back["taskbarVisible"])
    xdo("key", "super+Down")
    r = wait(lambda s: (w := win("A", s)) and w["mode"] == "normal" and same_rect(w["frame"], f0) and w)
    check("…a potem do pierwotnego położenia i rozmiaru", r is not None, win("A"))

    # --- 4. maksymalizacja na prośbę programu ---
    focus("A")
    xdo("key", "m")
    m = wait(lambda s: (w := win("A", s)) and w["mode"] == "maximized" and same_rect(w["frame"], {"x": 0, "y": 0, "w": area["w"], "h": area["h"]}) and w)
    check("maksymalizacja na prośbę programu: rozmiar z paskiem tytułu mieści się w obszarze", m is not None, win("A"))
    xdo("key", "m")
    r = wait(lambda s: (w := win("A", s)) and w["mode"] == "normal" and same_rect(w["frame"], f0) and w)
    check("cofnięcie maksymalizacji przez program: pierwotne położenie", r is not None, win("A"))

    # --- 5. przyciąganie przeciągnięciem i odklejenie ---
    tx, ty = title_point("A")
    drag(tx, ty, 1, 300)
    t = wait(lambda s: (w := win("A", s)) and w["mode"] == "tiled" and w["zone"] == "left" and same_rect(w["frame"], {"x": 0, "y": 0, "w": area["w"] // 2, "h": area["h"]}) and w)
    check("przeciągnięcie do lewej krawędzi: lewa połowa", t is not None, win("A"))
    shot("05-przyciagniete")
    tx, ty = title_point("A")
    drag(tx, ty, 700, 300)
    u = wait(lambda s: (w := win("A", s)) and w["mode"] == "normal" and w["cw"] == 600 and w["ch"] == 400 and w)
    check("odklejenie: okno wraca do rozmiaru sprzed przyciągnięcia", u is not None, win("A"))
    if u:
        f = u["frame"]
        check("odklejenie: kursor dalej na pasku tytułu", f["x"] <= 700 <= f["x"] + f["w"] and f["y"] <= 300 <= f["y"] + 32, f)

    # --- 6. zmiana rozmiaru lewą krawędzią (prawa krawędź stoi) ---
    f = win("A")["frame"]
    right = f["x"] + f["w"]
    drag(f["x"] - 2, f["y"] + f["h"] // 2, f["x"] - 102, f["y"] + f["h"] // 2)
    rz = wait(lambda s: (w := win("A", s)) and near(w["cw"], 700, 3) and w)
    check("zmiana rozmiaru lewą krawędzią: szerokość +100", rz is not None, win("A"))
    if rz:
        check("zmiana rozmiaru lewą krawędzią: prawa krawędź w miejscu", near(rz["frame"]["x"] + rz["frame"]["w"], right, 2), rz["frame"])
    f0 = win("A")["frame"]

    # --- 7. dialog ---
    before_items = state()["taskItems"]
    focus("A")
    xdo("key", "d")
    d = wait(lambda s: (w := win("A dialog", s)) and w["frame"]["w"] > 100 and w)
    check("dialog się pojawił i zna rodzica", d is not None and d["parent"] == "A", d)
    if d:
        a = win("A")
        check("dialog na środku okna rodzica", near(d["frame"]["x"] + d["frame"]["w"] / 2, a["frame"]["x"] + a["frame"]["w"] / 2, 3)
              and near(d["frame"]["y"] + d["frame"]["h"] / 2, a["frame"]["y"] + a["frame"]["h"] / 2, 3), (d["frame"], a["frame"]))
        check("dialog nad rodzicem", d["z"] > a["z"])
        check("dialog nie tworzy osobnego przycisku na pasku zadań", state()["taskItems"] == before_items)
        tx, ty = title_point("A")
        xdo("mousemove", tx, ty); xdo("click", 1); time.sleep(0.4)
        check("kliknięcie rodzica: dialog dalej nad nim", win("A dialog")["z"] > win("A")["z"])
        xdo("key", "super+Down")      # zwykłe okno: minimalizacja
        mn = wait(lambda s: win("A", s)["minimized"] and win("A dialog", s)["minimized"])
        check("minimalizacja rodzica zabiera dialog", mn is not None)
        xdo("key", "alt+Tab"); time.sleep(0.6)
        rs = wait(lambda s: not win("A", s)["minimized"] and not win("A dialog", s)["minimized"])
        check("Alt+Tab przywraca okno z dialogiem", rs is not None)
        focus("A dialog")
        xdo("key", "q")
        check("zamknięcie dialogu", wait(lambda s: win("A dialog", s) is None) is not None, win("A dialog"))

    # --- 8. dialog modalny ---
    focus("A")
    xdo("key", "s")
    md = wait(lambda s: (w := win("A modalny", s)) and w["frame"]["w"] > 100 and w)
    check("dialog modalny", md is not None and md["modal"], md)
    if md:
        tx, ty = title_point("A")
        xdo("mousemove", tx, ty); xdo("click", 1); time.sleep(0.5)
        st = state()
        check("kliknięcie okna z dialogiem modalnym aktywuje dialog", win("A modalny", st)["active"], [(w["title"], w["active"]) for w in st["windows"]])
        focus("A modalny")
        xdo("key", "q")
        wait(lambda s: win("A modalny", s) is None)

    # --- 9. menu przy krawędzi ekranu ---
    f = win("A")["frame"]
    tx, ty = title_point("A")
    drag(tx, ty, tx + (area["w"] - 40 - (f["x"] + f["w"])), ty + (area["h"] - 10 - (f["y"] + f["h"])))
    focus("A")
    xdo("key", "p")
    pp = wait(lambda s: s["popups"] and s["popups"][0]["h"] > 40 and s)
    check("menu (xdg_popup) się pojawiło", pp is not None)
    if pp:
        p = pp["popups"][0]
        check("menu przy krawędzi mieści się w obszarze roboczym (nie wchodzi pod pasek zadań)", p["x"] >= 0 and p["y"] >= 0 and p["x"] + p["w"] <= area["w"] and p["y"] + p["h"] <= area["h"], p)
        # program prosił o menu w punkcie (szerokość−10, wysokość−10) treści okna: po przesunięciu przy krawędzi
        # ten punkt leży na menu (dawniej menu Qt Quick zostawało w lewym górnym rogu okna)
        a = win("A")
        ax, ay = a["frame"]["x"] + 1 + a["cw"] - 10, a["frame"]["y"] + 31 + a["ch"] - 10
        check("menu w miejscu, o które prosił program (xdg_popup.reposition)", p["x"] - 2 <= ax <= p["x"] + p["w"] + 2 and p["y"] - 2 <= ay <= p["y"] + p["h"] + 2, (p, ax, ay))
        shot("09-menu")
        check("menu ma grab (klawiatura w menu)", pp["grab"], pp["grab"])
        xdo("mousemove", 60, 60); xdo("click", 1)
        gone = wait(lambda s: not s["popups"] and not s["grab"])
        check("kliknięcie obok zamyka menu", gone is not None, state()["popups"])
        # menu nie może zniknąć, zanim program dostanie kliknięcie (GTK: „O programie”, Dolphin: „Otwórz terminal”)
        client("title=Menu", "w=420", "h=300")
        wait(lambda s: (w := win("Menu", s)) and w["active"] and w["cw"] == 420 and w)
        xdo("key", "p")
        pp = wait(lambda s: s["popups"] and s["popups"][0]["h"] > 40 and s)
        if pp:
            p = pp["popups"][0]
            xdo("mousemove", p["x"] + p["w"] // 2, p["y"] + 20); time.sleep(0.2); xdo("click", 1)
        chosen = wait(lambda s: win("Menu wybrane", s) and not s["popups"])
        check("kliknięcie w pozycję menu ją wybiera", chosen is not None, [w["title"] for w in state()["windows"]])
        if win("Menu wybrane") or win("Menu"):
            xdo("key", "q"); wait(lambda s: win("Menu wybrane", s) is None and win("Menu", s) is None)

    # --- 9b. klawiatura wraca do okna po Starcie i oknie Uruchom (sprawdza klawisz M w programie: maksymalizacja) ---
    client("title=Pisanie", "w=420", "h=300")
    wait(lambda s: (w := win("Pisanie", s)) and w["active"] and w["cw"] == 420 and w)
    for name, opening, closing in (("Starcie zamkniętym Super", "super", "super"), ("Starcie zamkniętym Esc", "super", "Escape"),
                                   ("oknie Uruchom zamkniętym Esc", "super+r", "Escape")):
        before = win("Pisanie")["mode"]
        xdo("key", opening); time.sleep(0.8); xdo("key", closing); time.sleep(0.8); xdo("key", "m")
        check("po " + name + " klawisze trafiają do okna", wait(lambda s: win("Pisanie", s)["mode"] != before) is not None, win("Pisanie"))
    xdo("key", "q"); wait(lambda s: win("Pisanie", s) is None)

    # --- 10. okno o stałym rozmiarze ---
    client("title=B", "w=420", "h=300", "fixed")
    b = wait(lambda s: (w := win("B", s)) and w["cw"] == 420 and w)
    check("okno o stałym rozmiarze", b is not None and not b["resizable"], b)
    if b:
        xdo("key", "super+Up"); time.sleep(0.6)
        check("stały rozmiar: bez maksymalizacji", win("B")["mode"] == "normal")
        focus("B"); xdo("key", "q")
        wait(lambda s: win("B", s) is None)

    # --- 11. okno z własną dekoracją (xdg_toplevel.move/resize) ---
    client("title=C", "w=500", "h=350", "frameless")
    c = wait(lambda s: (w := win("C", s)) and w["cw"] == 500 and w["frame"]["x"] > 0 and w)   # już rozmieszczone
    check("okno z własną dekoracją", c is not None and not c["decorated"], c)
    if c:
        time.sleep(1)         # chwycenie w trakcie otwierania okna czasem nie dociera do programu (człowiek tak szybko nie kliknie)
        f = win("C")["frame"]
        drag(f["x"] + 200, f["y"] + 10, f["x"] + 350, f["y"] + 90)
        mv = wait(lambda s: (w := win("C", s)) and near(w["frame"]["x"], f["x"] + 150, 3) and near(w["frame"]["y"], f["y"] + 80, 3) and w)
        check("przesuwanie przez program: okno idzie dokładnie za kursorem", mv is not None, (f, win("C")["frame"]))
        f = win("C")["frame"]
        drag(f["x"] + f["w"] - 8, f["y"] + f["h"] - 8, f["x"] + f["w"] + 92, f["y"] + f["h"] + 52)
        rs = wait(lambda s: (w := win("C", s)) and near(w["cw"], 600, 4) and near(w["ch"], 410, 4) and w)
        check("zmiana rozmiaru przez program (róg)", rs is not None, win("C"))
        f = win("C")["frame"]
        right = f["x"] + f["w"]
        drag(f["x"] + 6, f["y"] + f["h"] // 2, f["x"] - 94, f["y"] + f["h"] // 2)
        rl = wait(lambda s: (w := win("C", s)) and near(w["cw"], f["w"] + 100, 4) and w)
        check("zmiana rozmiaru przez program lewą krawędzią: prawa krawędź stoi", rl is not None and near(rl["frame"]["x"] + rl["frame"]["w"], right, 3), win("C"))
        f = win("C")["frame"]
        drag(f["x"] + 200, f["y"] + 10, area["w"] - 1, 300)
        tr = wait(lambda s: (w := win("C", s)) and w["mode"] == "tiled" and w["zone"] == "right" and w)
        check("przyciąganie okna z własną dekoracją do prawej", tr is not None, win("C"))
        shot("11-wlasna-dekoracja")

    # --- 12. zamknięcie aktywnego okna nie przywraca zminimalizowanego ---
    xdo("key", "alt+Tab"); time.sleep(0.6)            # A (C je zasłania – bez klikania)
    check("Alt+Tab aktywuje poprzednie okno", wait(lambda s: win("A", s)["active"]) is not None)
    xdo("key", "super+Down")
    check("Super+↓ na zwykłym oknie minimalizuje", wait(lambda s: win("A", s)["minimized"] and win("C", s)["active"]) is not None, win("A"))
    focus("C")
    xdo("key", "q")
    wait(lambda s: win("C", s) is None)
    time.sleep(0.5)
    check("zamknięcie okna: zminimalizowane okno zostaje zminimalizowane", win("A")["minimized"], win("A"))

    # --- 13. zmiana rozmiaru ekranu: okna wracają w obszar ---
    xdo("key", "alt+Tab"); time.sleep(0.6)
    f = win("A")["frame"]
    wid = subprocess.run(["xdotool", "search", "--onlyvisible", "--class", "kafel"], env=env, capture_output=True, text=True).stdout.split()
    if wid:
        xdo("windowsize", wid[0], 900, 560)
        sm = wait(lambda s: s["area"]["w"] == 900 and s)
        if sm:
            a = win("A", sm)
            ok = a["frame"]["x"] + 96 <= 900 and a["frame"]["y"] + 32 <= sm["area"]["h"]
            check("mniejszy ekran: okno zostaje w zasięgu (pasek tytułu widoczny)", ok, a["frame"])
        else:
            print("      (pominięto: okna Kafla nie da się zmniejszyć na tym serwerze X)")
    shot("13-koniec")

    drag_scenarios()
    cursor_scenarios()
    presentation_scenario()
    fifo_scenario()
    single_pixel_scenario()


def single_pixel_scenario():
    """wp_single_pixel_buffer: bufor 1×1 rozciągnięty przez wp_viewporter wypełnia okno zadanym kolorem."""
    tool = os.path.join(os.path.dirname(KAFEL), "kafel-pixel-test")
    if not os.path.exists(tool):
        print("      (pominięto wp_single_pixel_buffer: brak kafel-pixel-test)")
        return
    sock = next((n for n in os.listdir(run) if n.startswith("kafel-") and n[6:].isdigit()), None)
    e = dict(env, WAYLAND_DISPLAY=sock)
    e.pop("DISPLAY", None)
    log = os.path.join(OUT, "pixel.log")
    p = subprocess.Popen([tool, "Piksel", "30", "ff0000ff", "0000ffff"], env=e, stdout=open(log, "w"), stderr=subprocess.STDOUT)
    procs.append(p)
    w = wait(lambda s: (x := win("Piksel", s)) and x["mapped"] and x)
    check("wp_single_pixel_buffer: program dostał protokół i okno się pokazało", w is not None, open(log).read()[-200:])
    if not w:
        return
    f = w["frame"]
    check("…okno ma rozmiar z wp_viewporter (300×200)", near(w["cw"], 300) and near(w["ch"], 200), (w["cw"], w["ch"]))
    xdo("mousemove", 5, 5); time.sleep(0.5)
    f = win("Piksel")["frame"]          # po ustaleniu położenia (przy obciążonym komputerze później niż mapped)
    cx, cy = f["x"] + f["w"] // 2, f["y"] + f["h"] // 2
    def pixel_at(x, y):
        path = os.path.join(OUT, "pixel.png")
        sh("import", "-display", DISPLAY, "-window", "root", path)
        return subprocess.run(["convert", path, "-format", f"%[pixel:p{{{x},{y}}}]", "info:"], env=env,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout.strip()
    c1 = pixel_at(cx, cy)
    check("…kolor bufora na ekranie (czerwony)", c1 in ("srgb(255,0,0)", "red"), c1)
    wait(lambda s: "changed" in open(log).read(), 5)
    time.sleep(0.5)
    c2 = pixel_at(cx, cy)
    check("…nowy bufor – nowy kolor (niebieski)", c2 in ("srgb(0,0,255)", "blue"), c2)
    p.terminate()


def presentation_scenario():
    """wp_presentation bez KMS (Kafel w oknie X11): czas zamiany buforów, bez flag vsync; zastąpiona treść – discarded."""
    tool = os.path.join(os.path.dirname(KAFEL), "kafel-presentation-test")
    if not os.path.exists(tool):
        print("      (pominięto wp_presentation: brak kafel-presentation-test)")
        return
    sock = next((n for n in os.listdir(run) if n.startswith("kafel-") and n[6:].isdigit()), None)
    e = dict(env, WAYLAND_DISPLAY=sock)
    e.pop("DISPLAY", None)
    try:
        r = subprocess.run([tool, "Wideo", "60"], env=e, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=40).stdout
    except subprocess.TimeoutExpired:
        r = ""
    lines = r.splitlines()
    pres = [l.split() for l in lines if l.startswith("presented ")]
    check("wp_presentation: zegar CLOCK_MONOTONIC", "clock 1" in lines, lines[:2])
    check("wp_presentation: czasy wyświetlenia klatek (Kafel w oknie)", len(pres) >= 55, (len(pres), lines[-1:] if lines else ""))
    check("…bez flag vsync (czas zamiany buforów, nie z karty)", pres and all(p[5] == "0" for p in pres), set(p[5] for p in pres))
    times = [int(p[1]) * 10**9 + int(p[2]) for p in pres]
    check("…czasy rosną", all(b > a for a, b in zip(times, times[1:])), times[:3])
    check("wp_presentation: treść zastąpiona przed wyświetleniem – discarded", "discarded" in lines, lines[:4])
    # program zamyka się zaraz po commitach (jak zamknięcie mpv): dawniej odłożone zniszczenie obiektu prośby
    # trafiało w zwolnioną pamięć i Kafel padał
    for _ in range(10):
        subprocess.run([tool, "Wideo", "5", "quit"], env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=10)
    time.sleep(1)
    check("wp_presentation: zamknięcie programu w trakcie nie wywraca Kafla", procs[1].poll() is None and state() is not None,
          procs[1].poll())


def fifo_scenario():
    """wp_fifo_v1 i wp_commit_timing_v1: klatki wysłane naprzód pokazywane po jednej, po kolei, nie przed czasem."""
    tool = os.path.join(os.path.dirname(KAFEL), "kafel-fifo-test")
    if not os.path.exists(tool):
        print("      (pominięto wp_fifo: brak kafel-fifo-test)")
        return
    sock = next((n for n in os.listdir(run) if n.startswith("kafel-") and n[6:].isdigit()), None)
    e = dict(env, WAYLAND_DISPLAY=sock)
    e.pop("DISPLAY", None)
    try:
        out = subprocess.run([tool, "Klatki"], env=e, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=40).stdout
    except subprocess.TimeoutExpired as x:
        out = (x.stdout or b"").decode()
    r = {l.split()[0]: dict(p.split("=") for p in l.split()[1:]) for l in out.splitlines() if l.strip()}
    f, free, t, h = (r.get(k, {}) for k in ("fifo", "free", "timing", "hidden"))
    check("wp_fifo: 30 klatek wysłanych naraz pokazanych co do jednej", f.get("shown") == "30" and f.get("dropped") == "0", out[:300])
    check("…po kolei, każda w osobnym odświeżeniu", f.get("order") == "1" and f.get("same") == "0", f)
    check("bez bariery zostaje najnowsza treść", free.get("all") == "1" and int(free.get("dropped", 0)) >= 20, free)
    check("wp_commit_timing: nie przed podanym czasem i niedługo po nim", 0 <= float(t.get("late_ms", -1)) < 60, t)
    check("…następna klatka jej nie wyprzedza", float(t.get("next_ms", -1)) > 0, t)
    check("bariera w commicie bez treści też opada", r.get("empty", {}).get("all") == "1", r.get("empty"))
    check("niewidoczna powierzchnia nie zatrzymuje programu", int(h.get("released", 0)) >= 3, h)
    for _ in range(3):
        subprocess.run([tool, "Klatki"], env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=40)
    time.sleep(0.5)
    check("zamknięcie programu z pełną kolejką nie wywraca Kafla", procs[1].poll() is None and state() is not None, procs[1].poll())


def cursor_scenarios():
    """Kursor programu: spóźniona prośba programu w tle (stary numer seryjny – np. GTK po zmianie rozmiaru okna)
    nie podmienia kursora nad oknem innego programu (dawniej strzałki zmiany rozmiaru zostawały)."""
    tool = os.path.join(os.path.dirname(KAFEL), "kafel-tablet-test")
    if not os.path.exists(tool):
        print("      (pominięto kursory programów: brak kafel-tablet-test)")
        return
    sock = next((n for n in os.listdir(run) if n.startswith("kafel-") and n[6:].isdigit()), None)
    e = dict(env, WAYLAND_DISPLAY=sock)
    e.pop("DISPLAY", None)
    logs = {}
    def start(title, mode):
        logs[title] = os.path.join(OUT, f"cursor-{title}.log")
        p = subprocess.Popen([tool, title, "60", mode], env=e, stdout=open(logs[title], "w"), stderr=subprocess.STDOUT)
        procs.append(p)
        wait(lambda s: win(title, s) and win(title, s)["mapped"])
        return p
    pa = start("KA", "stale")
    focus("KA"); xdo("key", "super+Left"); wait(lambda s: win("KA", s)["mode"] == "tiled")
    pb = start("KB", "cursor")
    focus("KB"); xdo("key", "super+Right"); wait(lambda s: win("KB", s)["mode"] == "tiled")
    def center(t):
        f = win(t)["frame"]
        return f["x"] + f["w"] // 2, f["y"] + f["h"] // 2
    ax, ay = center("KA"); bx, by = center("KB")
    xdo("mousemove", ax, ay); time.sleep(0.2); xdo("mousemove", ax + 5, ay + 5)
    st = wait(lambda s: s["cursorPid"] == pa.pid and s, 3)
    check("kursor programu nad jego oknem", st is not None, (state()["cursorPid"], pa.pid))
    xdo("mousemove", bx, by); time.sleep(0.2); xdo("mousemove", bx + 5, by + 5)
    st = wait(lambda s: s["cursorPid"] == pb.pid and s, 3)
    check("nad drugim programem – jego kursor", st is not None, (state()["cursorPid"], pb.pid))
    wait(lambda s: "stale_cursor" in open(logs["KA"]).read(), 3)
    time.sleep(0.5)
    xdo("mousemove", bx + 10, by + 10); time.sleep(0.3)
    stale = "stale_cursor" in open(logs["KA"]).read()
    check("spóźniona prośba programu w tle nie podmienia kursora nad innym oknem",
          stale and state()["cursorPid"] == pb.pid, (stale, state()["cursorPid"], pa.pid, pb.pid))
    xdo("mousemove", ax, ay); time.sleep(0.2); xdo("mousemove", ax + 5, ay + 5)
    check("powrót nad pierwszy program – znów jego kursor", wait(lambda s: s["cursorPid"] == pa.pid and s, 3) is not None,
          state()["cursorPid"])
    pa.terminate(); pb.terminate()


def drag_scenarios():
    """Przerwane i nietypowe przeciąganie okien – stan nie może „utknąć” ani zmienić się sam."""
    xdo("key", "Escape"); time.sleep(0.3)
    st = state()
    area = st["area"]
    for t in [w["title"] for w in st["windows"]]:
        if win(t)["minimized"]:
            xdo("key", "alt+Tab"); time.sleep(0.6)
    a = win("A")
    if not a or a["minimized"]:
        print("      (pominięto przeciąganie: brak okna A)")
        return
    if a["mode"] != "normal":
        xdo("key", "super+Down"); wait(lambda s: win("A", s)["mode"] == "normal")

    # --- 14. minimalizacja w trakcie przeciągania przy górnej krawędzi (dawniej: okno się maksymalizowało) ---
    tx, ty = title_point("A")
    f = win("A")["frame"]
    press_at(tx, ty)
    glide(tx, ty, tx + 40, ty - f["y"])            # ramka dosuwa się do y = 0, kursor poza strefą przyciągania
    xdo("key", "super+Down")
    wait(lambda s: win("A", s)["minimized"])
    release()
    st = wait(lambda s: calm(s) and s)
    check("minimalizacja w trakcie przeciągania kończy je bez śladu", st is not None, state() and (state()["snapPreview"], state()["pointerOp"]))
    xdo("key", "alt+Tab"); time.sleep(0.6)
    a = wait(lambda s: (w := win("A", s)) and not w["minimized"] and w)
    check("…i nie zmienia trybu okna (bez samoczynnej maksymalizacji)", a is not None and a["mode"] == "normal", win("A"))

    # --- 15. Super+↑ w trakcie przeciągania: okno od razu zmaksymalizowane, przeciąganie przerwane ---
    tx, ty = title_point("A")
    press_at(tx, ty)
    glide(tx, ty, tx + 60, ty + 50)
    xdo("key", "super+Up")
    mx = wait(lambda s: (w := win("A", s)) and w["mode"] == "maximized" and same_rect(w["frame"], {"x": 0, "y": 0, "w": area["w"], "h": area["h"]}) and w, 3)
    check("Super+↑ w trakcie przeciągania: okno od razu na całym obszarze", mx is not None, win("A"))
    glide(tx + 60, ty + 50, tx + 160, ty + 90)
    release()
    st = state()
    check("…dalsze ruchy myszy go nie przesuwają", same_rect(win("A", st)["frame"], {"x": 0, "y": 0, "w": area["w"], "h": area["h"]}) and calm(st), win("A", st))
    xdo("key", "super+Down"); wait(lambda s: win("A", s)["mode"] == "normal")

    # --- 16. zamknięcie okna w trakcie przeciągania (podgląd przyciągania nie może zostać) ---
    client("title=D", "w=400", "h=260")
    d = wait(lambda s: (w := win("D", s)) and w["cw"] == 400 and w["active"] and w)
    if d:
        time.sleep(1)         # jak wyżej: dopiero po otwarciu
        tx, ty = title_point("D")
        press_at(tx, ty)
        glide(tx, ty, 1, ty + 20)
        sp = wait(lambda s: s["snapPreview"] == "left" and s, 2)
        xdo("key", "q")
        gone = wait(lambda s: win("D", s) is None)
        st = wait(lambda s: calm(s) and s, 2)
        check("zamknięcie przeciąganego okna chowa podgląd przyciągania", sp is not None and gone is not None and st is not None, state()["snapPreview"])
        release()

    # --- 17. pulpit wirtualny w trakcie przeciągania: okno jedzie z kursorem ---
    a = win("A")
    tx, ty = title_point("A")
    press_at(tx, ty)
    glide(tx, ty, tx + 50, ty + 30)
    xdo("key", "super+ctrl+Right")
    time.sleep(0.6)
    glide(tx + 50, ty + 30, tx + 80, ty + 40, 4)
    release()
    st = wait(lambda s: s["workspace"] == 1 and s)
    a1 = st and win("A", st)
    check("przełączenie pulpitu w trakcie przeciągania przenosi okno", a1 is not None and a1["workspace"] == 1 and a1["visible"] and a1["mode"] == "normal" and calm(st), a1)
    if a1:
        check("…i okno dalej jest pod kursorem", near(a1["frame"]["x"], a["frame"]["x"] + 80, 3) and near(a1["frame"]["y"], a["frame"]["y"] + 40, 3), (a["frame"], a1["frame"]))
    xdo("key", "super+ctrl+shift+Left"); time.sleep(0.6)
    wait(lambda s: s["workspace"] == 0 and win("A", s)["workspace"] == 0)

    # puszczenie zaraz po przełączeniu: okno nie odskakuje w bok
    a = win("A"); tx, ty = title_point("A")
    press_at(tx, ty); glide(tx, ty, tx - 200, ty + 10)
    xdo("key", "super+ctrl+Right")
    for i in range(1, 5): xdo("mousemove", tx - 200 + i, ty + 10)
    release(); time.sleep(0.4)
    st = state(); a1 = win("A", st)
    check("puszczenie okna zaraz po przełączeniu pulpitu: zostaje pod kursorem", st["workspace"] == 1 and a1["workspace"] == 1 and near(a1["frame"]["x"], a["frame"]["x"] - 196, 3), (a["frame"], a1["frame"]))
    xdo("key", "super+ctrl+shift+Left"); time.sleep(0.6)
    wait(lambda s: s["workspace"] == 0 and win("A", s)["workspace"] == 0)

    # --- 18. zmiana rozmiaru: kursor strzałek nie znika, gdy mysz wyprzedzi krawędź ---
    f = win("A")["frame"]
    ex, ey = f["x"] - 1, f["y"] + f["h"] // 2           # lewa krawędź (prawa może być poza ekranem)
    xdo("mousemove", ex + 3, ey); time.sleep(0.1); xdo("mousemove", ex, ey)
    hov = wait(lambda s: s["cursor"] != -1 and s, 2)
    check("kursor zmiany rozmiaru nad krawędzią okna", hov is not None, (state()["cursor"], f))
    press_at(ex, ey)
    xdo("mousemove", ex - 60, ey)      # jednym skokiem – kursor poza uchwytem, zanim program się powiększy
    time.sleep(0.2)
    cur = state()["cursor"]
    glide(ex - 60, ey, ex - 80, ey, 3)
    release()
    check("zmiana rozmiaru: kursor zmiany rozmiaru przez cały czas przeciągania", cur != -1, cur)
    xdo("mousemove", 20, 20); time.sleep(0.3)
    check("…a po wszystkim zwykły kursor", state()["cursor"] == -1, state()["cursor"])
    # kursor faktycznie ustawiony na oknie powłoki (ShellKeys.setCursor) zgodny ze stanem przy przejściach przez
    # krawędź (dawniej stary kształt: strzałki zmiany rozmiaru zostawały po zejściu z krawędzi)
    def expect_cursor(st):
        if st["clientCursor"]: return 10          # Qt.BlankCursor – kursor rysuje program
        return st["cursor"] if st["cursor"] >= 0 else st["clientShape"]
    f = win("A")["frame"]
    pts = [(f["x"] - 1, f["y"] + f["h"] // 2), (f["x"] + 30, f["y"] + f["h"] // 2), (f["x"] - 40, f["y"] + f["h"] // 2),
           (f["x"] + f["w"] // 2, f["y"] + f["h"] - 1), (f["x"] + f["w"] // 2, f["y"] + f["h"] + 30),
           (f["x"] + f["w"] // 2, f["y"] + f["h"] // 2), (f["x"] + 2, f["y"] + f["h"] // 2)]
    wrong = []
    for (x, y) in pts * 2:
        xdo("mousemove", x, y); time.sleep(0.25)
        st = state()
        if st["applied"] != expect_cursor(st):
            wrong.append((x, y, st["applied"], st["cursor"], st["clientShape"]))
    check("kursor na oknie zgodny ze stanem przy przejściach przez krawędź", not wrong, wrong[:4])
    xdo("mousemove", 20, 20); time.sleep(0.3)
    check("…i zwykły kursor po zejściu z okna", state()["applied"] in (-1, 0), state()["applied"])

    # --- 19. okno z własną dekoracją: spóźniona prośba o przesuwanie (przycisk już puszczony) ---
    client("title=E", "w=420", "h=280", "frameless", "latemove")
    e = wait(lambda s: (w := win("E", s)) and w["cw"] == 420 and w["frame"]["x"] > 0 and w)
    if e:
        f = e["frame"]
        xdo("mousemove", f["x"] + 150, f["y"] + 10); time.sleep(0.1)
        xdo("click", 1); time.sleep(0.4)
        glide(f["x"] + 150, f["y"] + 10, f["x"] + 300, f["y"] + 120)
        st = state()
        check("spóźniona prośba o przesuwanie nie przykleja okna do kursora", same_rect(win("E", st)["frame"], f) and calm(st), (f, win("E", st)["frame"], st["pointerOp"]))
        xdo("mousedown", 1); xdo("mouseup", 1); time.sleep(0.3)
        focus("E"); xdo("key", "q")
        wait(lambda s: win("E", s) is None)

    # --- 20. okno z własną dekoracją zmaksymalizowane: kliknięcie paska bez ruchu go nie odkleja ---
    client("title=F", "w=420", "h=280", "frameless")
    fw = wait(lambda s: (w := win("F", s)) and w["cw"] == 420 and w["frame"]["x"] > 0 and w)
    if fw:
        xdo("key", "super+Up")
        wait(lambda s: win("F", s)["mode"] == "maximized")
        xdo("mousemove", 300, 10); time.sleep(0.1)
        xdo("click", 1); time.sleep(0.6)
        st = state()
        check("kliknięcie paska zmaksymalizowanego okna (własna dekoracja) nic nie zmienia", win("F", st)["mode"] == "maximized" and calm(st), win("F", st))
        tx, ty = 300, 10
        drag(tx, ty, tx + 100, ty + 150)
        u = wait(lambda s: (w := win("F", s)) and w["mode"] == "normal" and w["cw"] == 420 and w)
        check("…a przeciągnięcie odkleja je pod kursorem", u is not None and u["frame"]["x"] <= tx + 100 <= u["frame"]["x"] + u["frame"]["w"], win("F"))
        focus("F"); xdo("key", "q")
        wait(lambda s: win("F", s) is None)
    shot("20-przeciaganie")

    # --- 21. program startuje zmaksymalizowany: odklejenie paskiem zostawia okno pod kursorem ---
    for extra, name in ((), "G"), (("frameless",), "H"):
        client(f"title={name}", "w=500", "h=320", "max", *extra)
        g = wait(lambda s: (w := win(name, s)) and w["mode"] == "maximized" and w["frame"]["w"] >= area["w"] - 2 and w)
        if not g:
            check(f"{name}: start zmaksymalizowany", False, win(name))
            continue
        for px in (area["w"] - 150, 150):          # chwyt z prawej i z lewej strony paska
            if win(name)["mode"] != "maximized":
                xdo("key", "super+Up"); wait(lambda s: win(name, s)["mode"] == "maximized")
            press_at(px, 12)
            glide(px, 12, px, 220, 12)
            time.sleep(0.6)                            # program zatwierdza nowy rozmiar w trakcie
            glide(px, 220, px, 240, 2)
            u = state() and win(name)
            release()
            f = u["frame"]
            inside = u["mode"] == "normal" and f["x"] <= px <= f["x"] + f["w"] and f["y"] <= 240 <= f["y"] + 32
            what = "własna dekoracja" if extra else "pasek Kafla"
            check(f"start zmaksymalizowany ({what}), chwyt x={px}: kursor na pasku odklejonego okna", inside, (px, u["mode"], f))
        focus(name); xdo("key", "q")
        wait(lambda s: win(name, s) is None)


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
