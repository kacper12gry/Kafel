#!/usr/bin/env python3
"""Zasilanie z atrapą logind (uruchamia scripts/test-power.sh): „minuta” trwa tu 1 s."""
import json, os, subprocess, time

import desktop_protocols as k
from desktop_protocols import bus, check, env, pump, shot, state, wait, xdo
from gi.repository import Gio, GLib

assert os.environ["DBUS_SYSTEM_BUS_ADDRESS"] != os.environ["DBUS_SESSION_BUS_ADDRESS"]
k.DISPLAY = env["DISPLAY"] = ":84"
cfg, supply = os.path.join(k.home, ".config/kafel/system.json"), os.path.join(k.run, "supply/BAT0")
M = "org.freedesktop.login1.Manager"
STR = ("CanSuspend", "CanHibernate", "CanSuspendThenHibernate")
ACT = ("Suspend", "Hibernate", "SuspendThenHibernate", "PowerOff", "Reboot")
XML = (f"<node><interface name='{M}'>" + "".join(f"<method name='{m}'><arg type='s' direction='out'/></method>" for m in STR)
       + "".join(f"<method name='{m}'><arg type='b' direction='in'/></method>" for m in ACT)
       + "<method name='Inhibit'>" + "<arg type='s' direction='in'/>" * 4 + "<arg type='h' direction='out'/></method>"
       "<property name='BlockInhibited' type='s' access='read'/><signal name='PrepareForSleep'><arg type='b'/></signal></interface></node>")
can = dict.fromkeys(STR, "yes")
calls, taken, held, fail = [], [], [""], [False]


def on_call(conn, sender, path, iface, method, params, inv):
    if method in STR: inv.return_value(GLib.Variant("(s)", (can[method],)))
    elif method == "Inhibit":
        r, w = os.pipe(); fds = Gio.UnixFDList.new(); fds.append(w); os.close(w)
        taken.append(params.unpack()); inv.return_value_with_unix_fd_list(GLib.Variant("(h)", (0,)), fds)
    else:
        calls.append((method, params.unpack()[0]))
        if fail[0]: inv.return_dbus_error("org.freedesktop.login1.OperationInProgress", "atrapa odmawia")
        else: inv.return_value(None)


system = Gio.DBusConnection.new_for_address_sync(os.environ["DBUS_SYSTEM_BUS_ADDRESS"],
    Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
system.register_object("/org/freedesktop/login1", Gio.DBusNodeInfo.new_for_xml(XML).interfaces[0], on_call,
                       lambda *a: GLib.Variant("s", held[0]), None)
Gio.bus_own_name_on_connection(system, "org.freedesktop.login1", Gio.BusNameOwnerFlags.NONE, None, None)


def resumed():
    for start in (True, False):
        system.emit_signal(None, "/org/freedesktop/login1", M, "PrepareForSleep", GLib.Variant("(b)", (start,))); pump(0.4)


def config(**power):
    base = dict(lockMinutes=0, blankMinutes=0, lockOnSleep=False, sleepBattery=0, sleepAc=0)
    with open(cfg + ".tmp", "w") as f: json.dump({"power": {**base, **power}}, f)
    os.replace(cfg + ".tmp", cfg); pump(0.7)


def battery(status, capacity):
    os.makedirs(supply, exist_ok=True)
    for name, v in (("type", "Battery"), ("status", status), ("capacity", capacity)):
        with open(os.path.join(supply, name + ".tmp"), "w") as f: f.write(f"{v}\n")
        os.replace(os.path.join(supply, name + ".tmp"), os.path.join(supply, name))


def key(combo): xdo("key", combo); pump(0.4)
def power(): return state()["power"]


def took(method=None, timeout=3.0):
    """czeka na wywołanie logind i zdejmuje je z listy"""
    end = time.time() + timeout
    while time.time() < end and not calls: pump(0.05)
    got = calls.pop(0) if calls else None
    return got if method is None else got is not None and got[0] == method and got


def quiet(seconds): pump(seconds); got = list(calls); calls.clear(); return not got


def pm(method, args, reply="(u)"):
    return bus.call_sync("org.freedesktop.PowerManagement", "/org/freedesktop/PowerManagement/Inhibit", "org.freedesktop.PowerManagement.Inhibit",
                         method, args, GLib.VariantType(reply) if reply else None, Gio.DBusCallFlags.NONE, 3000, None).unpack()


def main():
    k.procs.append(subprocess.Popen(["Xvfb", k.DISPLAY, "-screen", "0", f"{k.SW}x{k.SH}x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    time.sleep(1)
    os.makedirs(os.path.dirname(cfg), exist_ok=True); battery("Charging", 80); config()
    env.pop("KAFEL_SAFE_POWER", None)
    env.update(KAFEL_SESSION="1", KAFEL_SKIP_AGENT="1", KAFEL_XWAYLAND="0", KAFEL_TEST_MINUTE_MS="1000", KAFEL_TEST_POWER_SUPPLY=os.path.dirname(supply),
               FAKE_ENV=os.path.join(k.run, "env"), PATH=os.path.join(k.ROOT, "tests/session-stubs") + ":" + os.environ["PATH"])
    open(env["FAKE_ENV"], "w").close()
    log = open(os.path.join(k.OUT, "kafel.log"), "w")
    kafel = subprocess.Popen([os.path.join(k.BUILD, "kafel")], env=env, stdout=log, stderr=subprocess.STDOUT)
    k.procs.append(kafel)
    if not wait(lambda s: s.get("screens") and s, 15): check("Kafel wystartował", False); return
    xdo("mousemove", 500, 400); key("Escape")
    check("przyciski przejęte od logind", any("handle-power-key" in t[0] and t[3] == "block" for t in taken), taken)
    check("…bez pokrywy, gdy nie widać jej stanu (poza KMS)", not any("lid" in t[0] for t in taken), taken)

    key("XF86PowerOff"); shot("1-okno")
    p = power()
    check("przycisk zasilania: okno wyboru", p["menu"] and p["items"][:3] == ["suspend", "hibernate", "poweroff"], p)
    key("XF86PowerOff"); check("drugie naciśnięcie zamyka okno", not power()["menu"] and quiet(0.3))
    key("XF86PowerOff"); key("Escape"); check("Esc zamyka okno", not power()["menu"] and quiet(0.3))
    key("XF86PowerOff"); key("Down"); key("Return")
    check("strzałka i Enter: hibernacja", took("Hibernate") and not power()["menu"]); resumed()
    key("XF86PowerOff"); r = power()["rect"]
    xdo("mousemove", r["x"] + 100, r["y"] + 95); pump(0.2); xdo("click", 1)
    got = took(); check("kliknięcie pierwszej pozycji: uśpienie, z pytaniem o hasło w razie potrzeby", got == ("Suspend", True), got); resumed()
    key("XF86Sleep"); check("klawisz uśpienia", took("Suspend")); resumed()

    config(powerButton="nothing"); key("XF86PowerOff"); check("„Nic nie rób”", quiet(0.5) and not power()["menu"])
    config(powerButton="poweroff"); key("XF86PowerOff"); check("„Zamknij komputer”", took("PowerOff"))
    config(powerButton="suspend", hibernateAfterSleep=True); key("XF86PowerOff"); check("hibernacja po dłuższym uśpieniu", took("SuspendThenHibernate")); resumed()

    config(sleepAc=2)
    t = time.time(); key("shift"); got = took(timeout=6)
    check("po bezczynności: uśpienie bez pytania o hasło", got == ("Suspend", False), got)
    check("…po ustawionym czasie", 1.8 < time.time() - t < 4, time.time() - t); resumed()
    fail[0] = True; t = time.time(); took(timeout=6); again = took(timeout=6)
    check("odmowa: ponowna próba dopiero po pełnym czasie, bez dymka", again and time.time() - t > 3.5 and not state()["toasts"], (again, time.time() - t)); fail[0] = False
    held[0] = "shutdown:sleep"; key("shift"); calls.clear(); check("systemd-inhibit wstrzymuje uśpienie", quiet(4))
    cookie = pm("Inhibit", GLib.Variant("(ss)", ("Pobieranie", "plik")))[0]; pump(0.6); held[0] = "handle-power-key"; calls.clear()
    check("program wstrzymuje samo uśpienie (PowerManagement)", quiet(4) and power()["sleepApps"] == ["Pobieranie"] and not state()["idleInhibitors"], power())
    t = time.time(); pm("UnInhibit", GLib.Variant("(u)", (cookie,)), None)
    check("…po jego końcu liczy pełny czas od nowa", took("Suspend", 6) and time.time() - t > 1.5, time.time() - t); resumed()

    config(sleepAc=0, sleepBattery=2); check("przy zasilaczu czas z baterii nie działa", quiet(3.5) and power()["minutes"] == 0, power())
    battery("Discharging", 80); check("na baterii: osobny czas", wait(lambda s: s["power"]["minutes"] == 2) and took("Suspend", 6)); resumed()

    can["CanHibernate"] = "na"; config(powerButton="hibernate", criticalAction="hibernate"); resumed(); pump(0.5)
    check("bez hibernacji nie ma jej w oknie", "hibernate" not in power()["items"] and not power()["hibernate"], power())
    key("XF86PowerOff"); check("wybrana hibernacja, której nie ma, staje się uśpieniem", took("Suspend")); can["CanHibernate"] = "yes"; resumed(); pump(0.5)
    battery("Discharging", 4); s = wait(lambda s: s["battery"]["shown"]); pump(0.5); shot("2-bateria")
    r = state()["battery"]["rect"]; xdo("mousemove", r["x"] + 90, r["y"] + r["h"] - 40); pump(0.2); xdo("click", 1)
    check("prawie pusta bateria: hibernacja", s and took("Hibernate")); battery("Charging", 50); resumed()

    config(powerButton="ask"); key("super+l"); check("ekran zablokowany", wait(lambda s: s["locked"]))
    key("XF86PowerOff"); shot("3-blokada"); check("za blokadą: ekran logowania zamiast okna", not power()["menu"] and quiet(0.3))
    key("XF86Sleep"); check("klawisz uśpienia za blokadą", took("Suspend"))

    for scheme, name in (("light", "4-ustawienia"), ("na", "5-bez-hibernacji")):
        if scheme == "na": can["CanHibernate"] = can["CanSuspendThenHibernate"] = "na"
        png = os.path.join(k.OUT, name + ".png")
        p = subprocess.Popen([os.path.join(k.BUILD, "kafel-settings"), "--page", "power"], env=dict(env, QT_QPA_PLATFORM="offscreen",
                             QT_QUICK_BACKEND="software", KAFEL_SETTINGS_GRAB=png + ":1800", KAFEL_SETTINGS_SIZE="1100x1500"), stdout=log, stderr=log)
        while p.poll() is None: pump(0.1)
        check("strona Ustawień: " + name, os.path.exists(png))
    log.flush()
    bad = [l for l in open(log.name, errors="replace") if any(e in l for e in ("TypeError", "ReferenceError", "Cannot assign", "Binding loop", "is not a type"))]
    check("log bez błędów QML", not bad, bad[:4])


k.run_main(main)
