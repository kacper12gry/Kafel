#!/usr/bin/env python3
"""Scenariusze słabej baterii (uruchamia scripts/test-battery.sh); każdy na własnym Xvfb, po trzy naraz."""
import json, os, shutil, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = sys.argv[1]
failures = 0


def check(name, cond, detail=""):
    global failures
    print(("OK    " if cond else "BŁĄD  ") + name + ("" if cond else f"  {detail}"))
    failures += not cond


class Session:
    def __init__(self, name, batteries, minute=3000, session=True, steps="", **power):
        self.name = name
        self.run = tempfile.mkdtemp(prefix="kafel-bat-")
        home, self.power = os.path.join(self.run, "home"), os.path.join(self.run, "power")
        os.makedirs(os.path.join(home, ".config/kafel"))
        with open(os.path.join(home, ".config/kafel/system.json"), "w") as f:
            json.dump({"power": dict(lockMinutes=0, blankMinutes=0, **power)}, f)
        for i, b in enumerate(batteries):
            self.battery(i, type="Battery", **b)
        rd, wr = os.pipe()
        self.xvfb = subprocess.Popen(["Xvfb", "-displayfd", str(wr), "-screen", "0", "1366x768x24", "-nolisten", "tcp"],
                                     pass_fds=[wr], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        os.close(wr)
        with os.fdopen(rd) as f:
            display = ":" + f.readline().strip()
        self.file, self.logfile = os.path.join(self.run, "wm.json"), os.path.join(OUT, name + ".log")
        self.env = dict(os.environ, DISPLAY=display, XDG_RUNTIME_DIR=self.run, HOME=home, LIBGL_ALWAYS_SOFTWARE="1",
                        XDG_CONFIG_HOME=os.path.join(home, ".config"), XDG_CONFIG_DIRS="/nonexistent",
                        QT_QPA_PLATFORM="xcb", KAFEL_WM_STATE=self.file, KAFEL_SAFE_POWER="1", KAFEL_SKIP_AGENT="1",
                        KAFEL_XWAYLAND="0", KAFEL_TEST_POWER_SUPPLY=self.power, KAFEL_TEST_MINUTE_MS=str(minute),
                        KAFEL_SELFTEST=steps, FAKE_ENV=os.path.join(self.run, "env"), LANG="C.UTF-8", LC_ALL="C.UTF-8",
                        QT_FORCE_STDERR_LOGGING="1", PATH=os.path.join(ROOT, "tests/session-stubs") + ":" + os.environ["PATH"])
        open(self.env["FAKE_ENV"], "w").close()
        if session:
            self.env["KAFEL_SESSION"] = "1"
        self.kafel = subprocess.Popen([os.path.join(ROOT, "build/kafel")], env=self.env, stdout=open(self.logfile, "w"),
                                      stderr=subprocess.STDOUT)
        check(f"{name}: Kafel wystartował", self.wait(lambda s: True, 15))

    def battery(self, i=0, **values):
        d = os.path.join(self.power, f"BAT{i}")
        os.makedirs(d, exist_ok=True)
        for k, v in values.items():
            with open(os.path.join(d, k + ".tmp"), "w") as f:
                f.write(f"{v}\n")
            os.replace(os.path.join(d, k + ".tmp"), os.path.join(d, k))

    def state(self):
        for _ in range(10):
            try:
                with open(self.file) as f:
                    return json.load(f)
            except (OSError, ValueError):
                time.sleep(0.03)
        return None

    def wait(self, pred, timeout=4.0):
        end = time.time() + timeout
        while time.time() < end:
            s = self.state()
            if s and pred(s):
                return s
            time.sleep(0.05)
        return None

    def log(self):
        with open(self.logfile) as f:
            return f.read()

    def slept(self, timeout):
        try:
            self.kafel.wait(timeout)
        except subprocess.TimeoutExpired:
            return False
        return "pominięto akcję zasilania: suspend" in self.log()

    def shot(self, name):
        subprocess.run(["import", "-window", "root", os.path.join(OUT, name + ".png")], env=self.env)

    def click(self, dx):
        r = self.state()["battery"]["rect"]
        subprocess.run(["xdotool", "mousemove", str(r["x"] + dx), str(r["y"] + r["h"] - 40)], env=self.env)
        time.sleep(0.2)
        subprocess.run(["xdotool", "click", "1"], env=self.env)

    def close(self):
        for p in (self.kafel, self.xvfb):
            if p.poll() is None:
                p.kill()
            p.wait()
        bad = [l for l in self.log().splitlines() if any(e in l for e in ("TypeError", "ReferenceError", "Cannot assign", "Binding loop", "is not a type"))]
        check(f"{self.name}: bez błędów QML", not bad, bad[:3])
        shutil.rmtree(self.run, ignore_errors=True)


DIS = "Discharging"


def t_low():
    s = Session("slaba", [dict(status=DIS, capacity=40)])
    time.sleep(0.7)
    check("40%: bez ostrzeżeń", s.state()["toasts"] == 0 and s.state()["battery"]["level"] == "ok", s.state()["battery"])
    s.battery(capacity=15)
    check("15%: dymek", s.wait(lambda s: s["toasts"] == 1 and s["battery"]["level"] == "low"), s.state()["battery"])
    s.shot("dymek")
    s.battery(capacity=14); time.sleep(0.7); s.battery(capacity=16); time.sleep(0.7); s.battery(capacity=15); time.sleep(0.7)
    check("…tylko raz na rozładowanie", s.state()["unread"] == 1, s.state()["unread"])
    s.battery(status="Charging"); time.sleep(0.7); s.battery(status=DIS)
    check("…po ładowaniu i odłączeniu znowu", s.wait(lambda s: s["unread"] == 2), s.state()["unread"])
    os.remove(os.path.join(s.power, "BAT0/capacity"))
    time.sleep(1)
    check("błąd odczytu nie udaje pustej baterii", s.state()["battery"]["level"] == "low" and s.state()["battery"]["percent"] == 15, s.state()["battery"])
    s.close()


def t_critical():
    s = Session("krytyczna", [dict(status=DIS, capacity=5)], minute=12000)
    check("5%: okno z odliczaniem", s.wait(lambda s: s["battery"]["shown"] and s["battery"]["left"] < 58), s.state()["battery"])
    s.shot("okno")
    s.battery(status="Charging")
    check("ładowarka zamyka okno i zeruje odliczanie", s.wait(lambda s: not s["battery"]["shown"] and s["battery"]["left"] == 60), s.state()["battery"])
    s.battery(status="Not charging", capacity=3); time.sleep(0.8)
    check("podłączony bez ładowania: bez alarmu", not s.state()["battery"]["shown"], s.state()["battery"])
    s.battery(status=DIS)
    check("po odłączeniu okno wraca", s.wait(lambda s: s["battery"]["shown"]))
    s.click(200)
    check("„Nie usypiaj” zamyka okno", s.wait(lambda s: not s["battery"]["shown"]), s.state()["battery"])
    check("…i komputer nie zasypia", not s.slept(13) and s.kafel.poll() is None)
    s.close()


def t_sleep():
    s = Session("uspienie", [dict(status=DIS, capacity=4)])
    check("bez reakcji: uśpienie po odliczeniu", s.slept(8), s.log()[-300:])
    s.close()


def t_locked():
    s = Session("blokada", [dict(status=DIS, capacity=30)], steps="do:lock@1500")
    check("ekran zablokowany", s.wait(lambda s: s["locked"], 6))
    s.battery(capacity=4)
    check("zablokowany ekran: też usypia", s.slept(8), s.log()[-300:])
    s.close()


def t_off():
    s = Session("wylaczone", [dict(status=DIS, capacity=4)], criticalSleep=False)
    check("usypianie wyłączone: samo ostrzeżenie", s.wait(lambda s: s["battery"]["shown"]))
    check("…bez uśpienia", not s.slept(5) and s.kafel.poll() is None)
    s.close()


def t_two():
    s = Session("dwie", [dict(status="Unknown", capacity=2, energy_full=20000000, energy_now=400000),
                         dict(status=DIS, capacity=80, energy_full=60000000, energy_now=48000000)])
    check("dwie baterie: jedna pusta, razem 61% – bez alarmu", s.wait(lambda s: s["battery"]["percent"] == 61 and s["battery"]["level"] == "ok"), s.state()["battery"])
    s.close()


def t_time():
    # 30 Wh przy 9 W = 200 min; do pełna (45 Wh) przy 30 W = 30 min
    s = Session("czas", [dict(status=DIS, capacity=66, energy_full=45000000, energy_now=30000000, power_now=9000000)])
    minutes = lambda n: s.wait(lambda s: s["battery"]["minutes"] == n)
    check("czas pracy na baterii: 3 godz. 20 min", minutes(200), s.state()["battery"])
    subprocess.run(["xdotool", "key", "Escape"], env=s.env); time.sleep(0.8)       # ekran Start
    x = s.state()["traySlots"]["battery"]
    subprocess.run(["xdotool", "mousemove", str(x), "748", "click", "1"], env=s.env); time.sleep(1)
    s.shot("czas-panel")
    s.battery(power_now=18000000); time.sleep(0.4)
    check("…skok poboru nie zmienia go od razu o połowę", 130 < s.state()["battery"]["minutes"] <= 200, s.state()["battery"])
    s.battery(status="Charging", power_now=30000000)
    check("ładowanie: czas do pełna", minutes(30), s.state()["battery"])
    s.battery(status="Not charging", power_now=0)
    check("próg ładowania: bez czasu", minutes(-1), s.state()["battery"])
    s.battery(status=DIS, power_now=0); time.sleep(1)
    check("sterownik bez poboru: bez czasu", s.state()["battery"]["minutes"] == -1, s.state()["battery"])
    s.close()
    s = Session("czas-prad", [dict(status=DIS, capacity=50, charge_full=4000000, charge_now=2000000, current_now=-1000000)])
    check("bateria w µAh i ujemny prąd: 2 godz.", s.wait(lambda s: s["battery"]["minutes"] == 120), s.state()["battery"])
    s.close()


def t_window():
    s = Session("okno-kafla", [dict(status=DIS, capacity=4)], session=False)
    check("Kafel w oknie na innym pulpicie: ostrzega", s.wait(lambda s: s["battery"]["shown"]))
    check("…ale nie usypia komputera", not s.slept(5) and s.kafel.poll() is None)
    s.close()


with ThreadPoolExecutor(3) as pool:
    jobs = [pool.submit(t) for t in (t_critical, t_low, t_sleep, t_locked, t_off, t_two, t_time, t_window)]
for job in jobs:
    if job.exception():
        check("scenariusz bez wyjątku", False, repr(job.exception()))
sys.exit(1 if failures else 0)
