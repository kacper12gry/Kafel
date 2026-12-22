#!/usr/bin/env python3
"""Atrapa logind i scenariusze blokady przed uśpieniem (uruchamia scripts/test-sleep-lock.sh)."""
import json, os, select, subprocess, sys, time

from gi.repository import Gio, GLib

KAFEL, RUN = sys.argv[1], sys.argv[2]
STATE, CONFIG = os.path.join(RUN, "state.json"), os.path.join(RUN, "home/.config/kafel/system.json")
LOG = os.path.join(RUN, "kafel.log")
assert os.environ["DBUS_SYSTEM_BUS_ADDRESS"] != os.environ["DBUS_SESSION_BUS_ADDRESS"]
XML = """<node><interface name='org.freedesktop.login1.Manager'>
<method name='Inhibit'><arg type='s' direction='in'/><arg type='s' direction='in'/><arg type='s' direction='in'/>
<arg type='s' direction='in'/><arg type='h' direction='out'/></method>
<signal name='PrepareForSleep'><arg type='b'/></signal></interface></node>"""
failures = 0
taken = []                  # (argumenty, nasz koniec rury)


def check(name, cond, detail=""):
    global failures
    print(("OK    " if cond else "BŁĄD  ") + name + ("" if cond else f"  {detail}"))
    failures += not cond


def on_call(conn, sender, path, iface, method, params, inv):
    r, w = os.pipe()
    fds = Gio.UnixFDList.new()
    fds.append(w)           # kopia; oryginał zamykamy – koniec rury widać, gdy Kafel puści swój
    os.close(w)
    taken.append((params.unpack(), r))
    inv.return_value_with_unix_fd_list(GLib.Variant("(h)", (0,)), fds)


bus = Gio.DBusConnection.new_for_address_sync(
    os.environ["DBUS_SYSTEM_BUS_ADDRESS"],
    Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
bus.register_object("/org/freedesktop/login1", Gio.DBusNodeInfo.new_for_xml(XML).interfaces[0], on_call, None, None)
Gio.bus_own_name_on_connection(bus, "org.freedesktop.login1", Gio.BusNameOwnerFlags.NONE, None, None)
ctx = GLib.MainContext.default()


def until(pred, timeout):
    end = time.time() + timeout
    while time.time() < end:
        while ctx.iteration(False):
            pass
        if pred():
            return True
        time.sleep(0.005)
    return False


def state(key):
    try:
        with open(STATE) as f:
            return json.load(f).get(key)
    except (OSError, ValueError):
        return None


def released(fd):
    return bool(select.select([fd], [], [], 0)[0])


def sleep_signal(start):
    bus.emit_signal(None, "/org/freedesktop/login1", "org.freedesktop.login1.Manager", "PrepareForSleep",
                    GLib.Variant("(b)", (start,)))


def log():
    with open(LOG) as f:
        return f.read()


def config(**power):
    with open(CONFIG + ".tmp", "w") as f:
        json.dump({"power": dict(lockMinutes=0, blankMinutes=0, **power)}, f)
    os.replace(CONFIG + ".tmp", CONFIG)


config(lockOnSleep=True)
until(lambda: False, 0.3)
kafel = subprocess.Popen([KAFEL], stdout=open(LOG, "w"), stderr=subprocess.STDOUT,
                         env=dict(os.environ, QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software"))
try:
    check("Kafel wystartował", until(lambda: state("locked") is False, 15), log()[-800:])
    check("blokada „delay” na uśpienie wzięta przy starcie", until(lambda: len(taken) == 1, 3) and
          taken[0][0][0] == "sleep" and taken[0][0][3] == "delay", taken)
    fd = taken[0][1]
    until(lambda: False, 1)
    check("…i trzymana", not released(fd))

    t = time.time()
    sleep_signal(True)
    check("uśpienie dozwolone po zablokowaniu", until(lambda: released(fd), 4))
    took = time.time() - t
    check("…szybko (bez limitu czasu)", took < 1.5, f"{took:.2f} s")
    check("…dopiero po klatkach z ekranem blokady", "uśpienie dozwolone – ekran blokady widoczny" in log(), log()[-600:])
    check("…ekran zablokowany", until(lambda: state("locked") is True, 1))

    sleep_signal(False)
    check("po wybudzeniu nowa blokada na następne uśpienie", until(lambda: len(taken) == 2, 3))
    check("…ekran dalej zablokowany", state("locked") is True)
    sleep_signal(True)
    check("drugie uśpienie przy zablokowanym ekranie też dozwolone", until(lambda: released(taken[1][1]), 4))
    sleep_signal(False)
    until(lambda: len(taken) == 3, 3)
finally:
    kafel.terminate()
    kafel.wait(10)

config(lockOnSleep=False)
BAT = os.path.join(RUN, "power", "BAT0")        # sztuczna bateria: prawie pusta
os.makedirs(BAT)
for name, value in (("type", "Battery"), ("status", "Discharging"), ("capacity", "4")):
    with open(os.path.join(BAT, name), "w") as f:
        f.write(value + "\n")
kafel = subprocess.Popen([KAFEL], stdout=open(LOG, "w"), stderr=subprocess.STDOUT,
                         env=dict(os.environ, KAFEL_TEST_POWER_SUPPLY=os.path.dirname(BAT), QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software"))
try:
    until(lambda: len(taken) == 4, 15)
    until(lambda: False, 1.5)
    sleep_signal(True)
    check("blokowanie wyłączone w Ustawieniach: uśpienie od razu", len(taken) == 4 and until(lambda: released(taken[3][1]), 1))
    until(lambda: False, 0.5)
    check("…bez blokady ekranu", state("locked") is False)
    left = lambda: (state("battery") or {}).get("left", 99)
    check("prawie pusta bateria: trwa odliczanie", until(lambda: left() <= 57, 6), left())
    sleep_signal(False)
    check("po wybudzeniu odliczanie od nowa", until(lambda: left() >= 59, 1), left())
finally:
    kafel.terminate()
    kafel.wait(10)
sys.exit(1 if failures else 0)
