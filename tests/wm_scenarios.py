#!/usr/bin/env python3
"""Scenariusze zarządzania oknami Kafla (uruchamia scripts/test-windows.sh w kontenerze).

Kafel na Xvfb (platforma xcb), programy testowe tests/wm-client.qml jako klienci Wayland, xdotool jako
użytkownik. Po każdym kroku stan okien z pliku KAFEL_WM_STATE porównywany jest z oczekiwanym.
"""
import json, os, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
KAFEL = os.environ.get("KAFEL_BIN", os.path.join(ROOT, "build", "kafel"))
CLIENT = os.path.join(ROOT, "tests", "wm-client.qml")
OUT = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp(prefix="kafel-wm-")
W, H = 1366, 768
DISPLAY = ":93"

run = tempfile.mkdtemp(prefix="kafel-wm-run-")
os.chmod(run, 0o700)
home = tempfile.mkdtemp(prefix="kafel-wm-home-")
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
    try:
        with open(state_file) as f:
            return json.load(f)
    except Exception:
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
    sock = next((n for n in os.listdir(run) if n.startswith("kafel-") and not n.endswith(".lock") and "." not in n), None)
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
        f = c["frame"]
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
