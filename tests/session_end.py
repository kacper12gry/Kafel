#!/usr/bin/env python3
"""Scenariusze końca sesji (uruchamia scripts/test-session-end.sh w kontenerze).

Każdy scenariusz to osobny Kafel na własnym Xvfb (po trzy naraz); wylogowanie rusza krokiem KAFEL_SELFTEST „power:…@ms”, resztę klika xdotool.
"""
import json, os, shutil, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = sys.argv[1]
START = 6.0                 # s od startu Kafla do polecenia zasilania
failures = 0


def check(name, cond, detail=""):
    global failures
    print(("OK    " if cond else "BŁĄD  ") + name + ("" if cond else f"  {detail}"))
    failures += not cond


class Session:
    def __init__(self, name, steps, clients):
        self.name = name
        self.run = tempfile.mkdtemp(prefix="kafel-end-")
        self.home = tempfile.mkdtemp(prefix="kafel-end-home-")
        self.state_file = os.path.join(self.run, "wm.json")
        rd, wr = os.pipe()          # wolny numer ekranu wybiera Xvfb
        self.xvfb = subprocess.Popen(["Xvfb", "-displayfd", str(wr), "-screen", "0", "1366x768x24", "-nolisten", "tcp"],
                                     pass_fds=[wr], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        os.close(wr)
        with os.fdopen(rd) as f:
            self.display = ":" + f.readline().strip()
        self.env = dict(os.environ, DISPLAY=self.display, XDG_RUNTIME_DIR=self.run, HOME=self.home, LIBGL_ALWAYS_SOFTWARE="1",
                        QT_QPA_PLATFORM="xcb", KAFEL_WM_STATE=self.state_file, KAFEL_SAFE_POWER="1", KAFEL_SELFTEST=steps,
                        LANG="C.UTF-8", LC_ALL="C.UTF-8", XKB_DEFAULT_LAYOUT="us", QT_FORCE_STDERR_LOGGING="1")
        self.log = os.path.join(OUT, name + ".log")
        self.began = time.time()
        self.kafel = subprocess.Popen([os.path.join(ROOT, "build", "kafel")], env=self.env, stdout=open(self.log, "w"),
                                      stderr=subprocess.STDOUT)
        self.wait(lambda s: True)
        sock = next(n for n in os.listdir(self.run) if n.startswith("kafel-") and n[6:].isdigit())
        self.clients = []
        for args in clients:
            e = dict(self.env, WAYLAND_DISPLAY=sock, QT_QPA_PLATFORM="wayland")
            e.pop("DISPLAY")
            log = open(os.path.join(OUT, f"{name}-{args[0]}.log"), "w")
            self.clients.append(subprocess.Popen(["qml6", os.path.join(ROOT, "tests", "wm-client.qml"), "--", *args],
                                                 env=e, stdout=log, stderr=subprocess.STDOUT))
        ok = self.wait(lambda s: len([w for w in s["windows"] if w["mapped"]]) == len(clients))
        check(f"{name}: programy uruchomione przed poleceniem", ok and time.time() - self.began < START, self.state())

    def state(self):
        for _ in range(10):
            try:
                with open(self.state_file) as f:
                    return json.load(f)
            except (OSError, ValueError):
                time.sleep(0.03)
        return None

    def wait(self, pred, timeout=8.0):
        end = time.time() + timeout
        while time.time() < end:
            s = self.state()
            if s and pred(s):
                return s
            time.sleep(0.1)
        return None

    def ended(self, timeout):
        try:
            self.kafel.wait(timeout)
            return True
        except subprocess.TimeoutExpired:
            return False

    def xdo(self, *a):
        subprocess.run(["xdotool", *map(str, a)], env=self.env)

    def shot(self, name):
        subprocess.run(["import", "-display", self.display, "-window", "root", os.path.join(OUT, name + ".png")])

    def click(self, x, y):
        self.xdo("mousemove", x, y)
        time.sleep(0.2)
        self.xdo("click", 1)
        time.sleep(0.4)

    def output(self, i):
        with open(os.path.join(OUT, f"{self.name}-{self.args(i)}.log")) as f:
            return f.read()

    def args(self, i):
        return self.clients[i].args[3]

    def close(self):
        for p in [self.kafel, *self.clients, self.xvfb]:
            if p.poll() is None:
                p.kill()
                p.wait()
        with open(self.log) as f:
            bad = [l for l in f if any(e in l for e in ("TypeError", "ReferenceError", "Cannot assign", "Binding loop"))]
        check(f"{self.name}: bez błędów QML", not bad, bad[:3])
        shutil.rmtree(self.run, ignore_errors=True)
        shutil.rmtree(self.home, ignore_errors=True)


CMD = f"power:logout@{int(START * 1000)}"
SHOWN = lambda s: s["ending"]["shown"]


def t_puste():
    s = Session("puste", CMD, [])
    check("bez programów: wylogowanie od razu", s.ended(START + 3))
    s.close()


def t_zapisane():
    s = Session("zapisane", CMD, [("title=A",), ("title=B",)])
    check("programy bez zmian zamykają się i sesja się kończy", s.ended(START + 5))
    check("…programy zamknęły się same (kod 0, nie sygnał)", all(p.wait(2) == 0 for p in s.clients), [p.returncode for p in s.clients])
    s.close()


def t_zapis():
    s = Session("zapis", CMD, [("title=A",), ("title=N", "unsaved")])
    st = s.wait(lambda s: SHOWN(s) and s["ending"]["remaining"] == 1, START + 5)
    check("niezapisany program: karta z listą, drugi już zamknięty", st, s.state() and s.state()["ending"])
    check("…okno pytania o zapis jest aktywne", s.wait(lambda s: any(w["title"] == "N zapis" and w["active"] for w in s["windows"])))
    s.shot("karta")
    time.sleep(3)
    check("…sesja czeka na odpowiedź", s.kafel.poll() is None)
    s.xdo("key", "y")
    check("…po zapisaniu sesja kończy się sama", s.ended(6))
    check("…a program zdążył zapisać", "ZAPISANO N" in s.output(1), s.output(1))
    s.close()


def t_anuluj():
    s = Session("anuluj", CMD, [("title=N", "unsaved")])
    st = s.wait(SHOWN, START + 5)
    if st:
        s.xdo("key", "n")                       # program: anuluj zamykanie
        st = s.wait(lambda s: len(s["windows"]) == 1)
        r = st["ending"]["rect"]
        s.click(r["x"] + 210, r["y"] + r["h"] - 40)
    check("„Anuluj” przerywa wylogowanie", st and s.wait(lambda s: s["ending"]["action"] == ""), s.state() and s.state()["ending"])
    time.sleep(3)
    check("…sesja i program działają dalej", s.kafel.poll() is None and s.clients[0].poll() is None)
    s.close()


def t_mimo():
    s = Session("mimo", CMD, [("title=N", "unsaved")])
    st = s.wait(SHOWN, START + 5)
    if st:
        r = st["ending"]["rect"]
        s.click(r["x"] + 80, r["y"] + r["h"] - 40)
    check("„Wyloguj mimo to” kończy sesję bez odpowiedzi programu", st and s.ended(5))
    s.close()


def t_blokada():
    lock_at = int(START * 1000)
    s = Session("blokada", f"do:lock@{lock_at};power:poweroff@{lock_at + 1000}", [("title=N", "unsaved")])
    check("zablokowany ekran (po potwierdzeniu): okno pytania nie wstrzymuje wyłączenia dłużej niż ok. 5 s", s.ended(START + 10))
    s.close()


with ThreadPoolExecutor(3) as pool:
    jobs = [pool.submit(t) for t in (t_puste, t_zapisane, t_zapis, t_anuluj, t_mimo, t_blokada)]
for job in jobs:
    if job.exception():
        check("scenariusz bez wyjątku", False, repr(job.exception()))
sys.exit(1 if failures else 0)
