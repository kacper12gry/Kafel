#!/usr/bin/env python3
"""Przechwytywanie myszy przez gry (uruchamia scripts/test-pointer.sh w kontenerze).

Kafel na Xvfb (platforma xcb), program testowy tools/pointer-test.c jak gra: prosi o zablokowany albo zamknięty
w oknie wskaźnik (zwp_pointer_constraints_v1) i ruch względny (zwp_relative_pointer_v1). Mysz – xdotool.
Kafel w oknie X11 nie może zatrzymać kursora hosta, więc przenosi go z powrotem (QCursor::setPos) – w sesji KMS
kursor po prostu stoi (KmsInput).
"""
import atexit, json, os, queue, shutil, subprocess, sys, tempfile, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.environ.get("KAFEL_BUILD", os.path.join(ROOT, "build"))
OUT = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp(prefix="kafel-pointer-")
DISPLAY = ":95"
SW, SH = 1366, 768          # jak okno Kafla na X11 (pasek zadań na dole widoczny)

run = tempfile.mkdtemp(prefix="kafel-pointer-run-")
os.chmod(run, 0o700)
home = tempfile.mkdtemp(prefix="kafel-pointer-home-")
atexit.register(lambda: [shutil.rmtree(d, ignore_errors=True) for d in (run, home)])      # /tmp bywa w pamięci RAM
state_file = os.path.join(run, "wm.json")
env = dict(os.environ, DISPLAY=DISPLAY, XDG_RUNTIME_DIR=run, HOME=home, LIBGL_ALWAYS_SOFTWARE="1",
           QT_QPA_PLATFORM="xcb", KAFEL_WM_STATE=state_file, LANG="C.UTF-8", LC_ALL="C.UTF-8",
           XKB_DEFAULT_LAYOUT="us", QT_FORCE_STDERR_LOGGING="1", KAFEL_XWAYLAND="0")
env.pop("WAYLAND_DISPLAY", None)
procs, failures, passed = [], [], 0


def sh(*a):
    return subprocess.run(a, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout


def xdo(*a):
    sh("xdotool", *map(str, a))


def mouse():
    out = dict(kv.split(":") for kv in sh("xdotool", "getmouselocation").split() if ":" in kv)
    return int(out["x"]), int(out["y"])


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


class Game:
    """Program testowy; zdarzenia z jego wyjścia w kolejce."""

    def __init__(self, mode, title, *extra):
        sock = next(n for n in os.listdir(run) if n.startswith("kafel-") and not n.endswith(".lock") and "." not in n)
        e = dict(env, WAYLAND_DISPLAY=sock)
        e.pop("DISPLAY", None)
        self.p = subprocess.Popen([os.path.join(BUILD, "kafel-pointer-test"), mode, title, "120", *extra], env=e,
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        procs.append(self.p)
        self.q = queue.Queue()
        self.log = []
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        for line in self.p.stdout:
            self.q.put(line.strip())

    def drain(self, settle=0.4):
        """Zdarzenia, które przyszły do tej chwili (po krótkim czasie na dojście)."""
        time.sleep(settle)
        got = []
        while True:
            try:
                got.append(self.q.get_nowait())
            except queue.Empty:
                break
        self.log += got
        return got

    def expect(self, word, timeout=4.0):
        end = time.time() + timeout
        while time.time() < end:
            try:
                line = self.q.get(timeout=0.1)
            except queue.Empty:
                continue
            self.log.append(line)
            if line == word:
                return True
        return False


def rel_sum(lines):
    dx = dy = 0.0
    for l in lines:
        if l.startswith("rel "):
            v = l.split()
            dx += float(v[1]); dy += float(v[2])
    return dx, dy


def center(title):
    f = win(title)["frame"]
    return f["gx"] + f["w"] // 2, f["gy"] + f["h"] // 2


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
    xdo("key", "Escape")            # Start po zalogowaniu – na pulpit
    time.sleep(0.6)

    # --- blokada (kamera w grze) ---
    g = Game("lock", "Gra", "hint")
    check("program widzi zwp_pointer_constraints_v1 i zwp_relative_pointer_manager_v1", g.expect("ready"), g.log)
    check("okno gry otwarte", wait(lambda s: win("Gra", s)) is not None)
    time.sleep(0.5)
    cx, cy = center("Gra")
    xdo("mousemove", cx, cy)
    xdo("click", 1)                 # aktywacja: fokus klawiatury + kursor nad oknem
    check("kliknięcie w okno gry blokuje wskaźnik (locked)", g.expect("locked"), g.log[-5:])
    g.drain()
    before = mouse()
    for _ in range(10):
        xdo("mousemove_relative", "--", 15, 8)
        time.sleep(0.03)
    ev = g.drain(0.6)
    dx, dy = rel_sum(ev)
    check("ruch względny dociera do gry (ok. 150, 80)", abs(dx - 150) <= 15 and abs(dy - 80) <= 10, (dx, dy))
    check("przy zablokowanym wskaźniku gra nie dostaje zwykłego ruchu", not any(l.startswith("motion") for l in ev),
          [l for l in ev if l.startswith("motion")][:3])
    after = mouse()
    check("kursor stoi w miejscu", abs(after[0] - before[0]) <= 2 and abs(after[1] - before[1]) <= 2, (before, after))
    for _ in range(4):
        xdo("mousemove_relative", "--", -12, -5)
        time.sleep(0.03)
    dx, dy = rel_sum(g.drain(0.5))
    check("ruch w drugą stronę też", dx < -30 and dy < -10, (dx, dy))
    shot("01-zablokowany")

    # Start zawsze uwalnia kursor
    xdo("key", "super")
    check("Super (ekran Start) zdejmuje blokadę (unlocked)", g.expect("unlocked"), g.log[-5:])
    time.sleep(0.4)
    start = mouse()
    xdo("mousemove_relative", "--", 200, 0)
    time.sleep(0.4)
    m = mouse()
    check("po zdjęciu blokady kursor znów się porusza", m[0] >= start[0] + 150, (start, m))
    g.drain()
    for _ in range(3):
        xdo("mousemove_relative", "--", 5, 0)
        time.sleep(0.03)
    check("poza oknem gry nie ma ruchu względnego", rel_sum(g.drain())[0] == 0)
    xdo("key", "Escape")
    time.sleep(0.6)
    cx, cy = center("Gra")
    xdo("mousemove", cx, cy)
    xdo("click", 1)
    check("trwała blokada wraca po powrocie do gry", g.expect("locked"), g.log[-5:])

    # Alt+Tab do innego okna też uwalnia; podpowiedź położenia przenosi kursor na środek okna
    xdo("key", "alt+Tab")
    check("Alt+Tab zdejmuje blokadę", g.expect("unlocked"), g.log[-5:])
    time.sleep(0.6)
    m = mouse()
    w = win("Gra")
    f, side = w["frame"], (w["frame"]["w"] - w["cw"]) / 2      # ramka: boki równe, pasek tytułu u góry
    hx, hy = f["gx"] + side + 40, f["gy"] + f["h"] - side - w["ch"] + 30
    check("kursor po odblokowaniu tam, gdzie podpowiedziała gra (40, 30 w oknie)",
          abs(m[0] - hx) <= 3 and abs(m[1] - hy) <= 3, (m, (hx, hy)))
    g.p.terminate()
    wait(lambda s: win("Gra", s) is None)

    # --- zamknięcie w oknie (strategia) ---
    c = Game("confine", "Strategia")
    c.expect("ready")
    check("okno strategii otwarte", wait(lambda s: win("Strategia", s)) is not None)
    time.sleep(0.5)
    f = win("Strategia")["frame"]
    cx, cy = center("Strategia")
    xdo("mousemove", cx, cy)
    xdo("click", 1)
    check("kliknięcie w okno zamyka w nim kursor (confined)", c.expect("confined"), c.log[-5:])
    for _ in range(20):
        xdo("mousemove_relative", "--", 40, 30)
        time.sleep(0.02)
    time.sleep(0.4)
    m = mouse()
    check("kursor nie wychodzi poza okno", f["gx"] <= m[0] <= f["gx"] + f["w"] and f["gy"] <= m[1] <= f["gy"] + f["h"],
          (m, f))
    ev = c.drain()
    check("zamknięty w oknie wskaźnik dalej daje zwykły ruch", any(l.startswith("motion") for l in c.log), c.log[-5:])
    shot("02-zamkniety")
    xdo("key", "super")
    check("Start uwalnia zamknięty kursor (unconfined)", c.expect("unconfined"), c.log[-5:])
    time.sleep(0.4)
    xdo("mousemove", 20, 20)
    time.sleep(0.3)
    check("po uwolnieniu kursor wychodzi poza okno", mouse() == (20, 20), mouse())
    xdo("key", "Escape")
    time.sleep(0.3)
    check("Kafel działa", kafel.poll() is None)
    with open(os.path.join(OUT, "kafel.log")) as lf:
        errs = [l for l in lf if "TypeError" in l or "ReferenceError" in l]
    check("bez błędów QML w logu", not errs, errs[:3])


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
