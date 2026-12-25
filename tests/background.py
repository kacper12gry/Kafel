#!/usr/bin/env python3
"""Programy z Flatpaka bez okna (uruchamia scripts/test-background.sh na prywatnym D-Bus).

Argumenty: plik stanu Kafla, katalog build-host. Atrapa instancji Flatpaka to katalog .flatpak/<numer> z opisem, zablokowanym
plikiem .ref (jak robi bwrap) i numerem procesu sleep – prawdziwy portal nie odróżnia jej od programu.
"""
import fcntl
import json
import os
import shutil
import subprocess
import sys
import time

from gi.repository import Gio, GLib

STATE, BUILD = sys.argv[1], sys.argv[2]
RUN = os.environ["XDG_RUNTIME_DIR"]
BOXED = "org.example.Piaskownica"          # nazwa, którą podaje kafel-proto-test secctx
KAFEL = ("org.freedesktop.impl.portal.desktop.kafel", "/org/freedesktop/portal/desktop", "org.freedesktop.impl.portal.Background")
STORE = ("org.freedesktop.impl.portal.PermissionStore", "/org/freedesktop/impl/portal/PermissionStore", "org.freedesktop.impl.portal.PermissionStore")
fail = 0
bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)


def check(desc, cond, info=""):
    global fail
    print(("OK    " if cond else "BŁĄD  ") + desc + ("" if cond else f" ({info!r})"), flush=True)
    fail = fail or int(not cond)


def wait(cond, timeout=8.0):
    end = time.time() + timeout
    while True:
        got = cond()
        if got or time.time() > end:
            return got
        time.sleep(0.1)


def state():
    try:
        with open(STATE) as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


def call(target, method, sig=None, args=None):
    return bus.call_sync(*target, method, GLib.Variant(sig, args) if sig else None, None, Gio.DBusCallFlags.NONE, 5000, None).unpack()


def apps():
    return call(KAFEL, "GetAppState")[0]


def consent(app):
    try:
        return call(STORE, "Lookup", "(ss)", ("background", "background"))[0].get(app)
    except GLib.Error:
        return None


def toasts():
    return [t for t in state().get("toastTexts", []) if t.startswith("Program działa w tle")]


class Fake:
    """Działający „program z Flatpaka”."""
    number = 100

    def __init__(self, app, sockets="wayland"):
        Fake.number += 1
        self.p = subprocess.Popen(["sleep", "300"])
        self.dir = d = os.path.join(RUN, ".flatpak", str(Fake.number))
        context = f"sockets={sockets};\n" if sockets else ""
        os.makedirs(d)
        self.ref = open(os.path.join(d, ".ref"), "w+")
        fcntl.lockf(self.ref, fcntl.LOCK_SH)
        for name, text in (("info", f"[Application]\nname={app}\n\n[Context]\n{context}"), ("pid", str(self.p.pid)),
                           ("bwrapinfo.json", json.dumps({"child-pid": self.p.pid}))):
            with open(os.path.join(d, name), "w") as f:
                f.write(text)

    def remove(self):
        self.p.kill()
        self.ref.close()
        shutil.rmtree(self.dir)

    def alive(self):
        return self.p.poll() is None


class Window:
    def __init__(self, title, display=None):
        self.p = subprocess.Popen([f"{BUILD}/kafel-proto-test", "inhibit", title], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                                  env=dict(os.environ, WAYLAND_DISPLAY=display or os.environ["WAYLAND_DISPLAY"]))
        self.title = title
        if not wait(lambda: any(w["title"] == title for w in state().get("windows", []))):
            check(f"okno {title} otwarte", False)

    def close(self):
        self.p.kill()
        self.p.wait()
        wait(lambda: not any(w["title"] == self.title for w in state().get("windows", [])))


def button(label):
    return wait(lambda: next((b for row in state().get("noteButtons", []) for b in row if b["label"] == label), None))


# ---- 1. co Kafel mówi portalowi ----
time.sleep(1.6)                             # koniec okresu po starcie (KAFEL_TEST_BACKGROUND_MS)
check("bez programów lista jest pusta", apps() == {}, apps())
sock = os.path.join(RUN, "flatpak-test.sock")
box = subprocess.Popen([f"{BUILD}/kafel-proto-test", "secctx", "-", sock], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
wait(lambda: os.path.exists(sock))
one = Window("Okno A", sock)
check("aktywne okno programu z piaskownicy: 2", wait(lambda: apps() == {BOXED: 2}), apps())
host = Window("Zwykłe")
check("okno w tle: 1, zwykłego programu nie ma na liście", wait(lambda: apps() == {BOXED: 1}), apps())
one.close()
check("chwilę po zamknięciu okna program dalej liczy się jako otwarty", apps() == {BOXED: 1}, apps())
check("…a potem znika z listy", wait(lambda: apps() == {}, 4), apps())

# okno X11 nie mówi, czyje jest: programy, które mogą używać X11 (albo nie wiadomo), liczą się jako otwarte
os.makedirs(os.path.join(RUN, ".flatpak"))
with open(os.path.join(RUN, "kafel.log")) as f:
    display = next((w.rstrip(",.;") for line in f if "ekran :" in line for w in line.split() if w.startswith(":")), None)
if display and shutil.which("xmessage") and shutil.which("xwayland-satellite"):
    fakes = [Fake("org.example.Iks", "x11;wayland"), Fake("org.example.Nieznany", None), Fake("org.example.Wayland", "wayland")]
    check("bez okien X11 nikt nie jest na liście", apps() == {}, apps())
    x = subprocess.Popen(["xmessage", "X11"], env=dict(os.environ, DISPLAY=display), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    check("okno X11: programy, które mogą go używać, są „otwarte”", wait(lambda: apps() == {"org.example.Iks": 1, "org.example.Nieznany": 1}), apps())
    x.kill()
    check("…a po jego zamknięciu już nie", wait(lambda: apps() == {}), apps())
    for f in fakes:
        f.remove()
else:
    print("      (pominięto X11: brak xmessage albo xwayland-satellite)")

# prawdziwy portal startuje w tle dalszych prób
DBUS = ("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus")
call(DBUS, "RequestName", "(su)", ("org.example.Dostep", 0))
with open(os.path.join(RUN, "xdp.log"), "w") as log:
    subprocess.Popen([os.environ["XDP"], "-r", "-v"], stdout=log, stderr=log)

# ---- 2. odpowiedzi wprost do Kafla (jak pyta portal) ----
answers = {}


def ask(app, path):
    bus.call(*KAFEL, "NotifyBackground", GLib.Variant("(oss)", (path, app, app)), None, Gio.DBusCallFlags.NONE, 60000, None,
             lambda c, r: answers.__setitem__(path, c.call_finish(r).unpack()))


def pump(cond, timeout=5.0):
    ctx = GLib.MainContext.default()
    return wait(lambda: (ctx.iteration(False), cond())[1], timeout)


H = "/org/freedesktop/portal/desktop/notify/test"
ask(BOXED, H + "1")
check("pytanie o program: powiadomienie", pump(lambda: any(BOXED in t for t in toasts())), toasts())
w = Window("Okno B", sock)
check("program otworzył okno: pytanie znika, odpowiedź „tym razem”", pump(lambda: answers.get(H + "1") == (0, {"result": 2})), answers)
check("…a powiadomienie też", wait(lambda: not any(BOXED in t for t in toasts())), toasts())
w.close()
ask("org.example.Wycofany", H + "2")
pump(lambda: any("Wycofany" in t for t in toasts()))
bus.call_sync(KAFEL[0], H + "2", "org.freedesktop.impl.portal.Request", "Close", None, None, Gio.DBusCallFlags.NONE, 3000, None)
check("portal wycofał pytanie: powiadomienie znika", pump(lambda: answers.get(H + "2") == (0, {"result": 2}) and not any("Wycofany" in t for t in toasts())), (answers, toasts()))

# ---- 3. prawdziwy portal: pytanie, a zapisana odmowa kończy program bez okna – z oknem nigdy ----
check("xdg-desktop-portal działa", wait(lambda: "org.freedesktop.portal.Desktop" in call(DBUS, "ListNames")[0], 15))
call(STORE, "SetPermission", "(sbssas)", ("background", True, "background", BOXED, ["no"]))
w = Window("Okno C", sock)
guarded, quiet = Fake(BOXED), Fake("org.example.Cichy")
other = Window("Zwykłe 2")
got = wait(toasts, 22)                      # portal sprawdza dwa razy co 5 s
check("program bez okna: jedno pytanie z jego nazwą", len(got) == 1 and "org.example.Cichy" in got[0], got)
check("w powiadomieniu są oba przyciski", button("Zawsze pozwalaj") and button("Nie pozwalaj"))
check("do odpowiedzi program działa, a zgody nie ma", quiet.alive() and not consent("org.example.Cichy"), consent("org.example.Cichy"))
check("odmowa, ale okno otwarte: program działa", guarded.alive())
w.close()
check("odmowa i brak okna: portal kończy program", wait(lambda: not guarded.alive(), 22))

for p in (box, host.p, other.p, quiet.p):
    p.kill()
sys.exit(fail)
