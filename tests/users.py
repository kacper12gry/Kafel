#!/usr/bin/env python3
"""Odblokowanie palcem, dodawanie odcisku i „Zmień użytkownika” z atrapami usług systemowych (uruchamia scripts/test-users.sh)."""
import json, os, subprocess, time

import desktop_protocols as k
from desktop_protocols import check, env, pump, shot, state, wait, xdo
from gi.repository import Gio, GLib

assert os.environ["DBUS_SYSTEM_BUS_ADDRESS"] != os.environ["DBUS_SESSION_BUS_ADDRESS"]
k.DISPLAY = env["DISPLAY"] = ":86"
cfg = os.path.join(k.home, ".config/kafel/system.json")
FP, DEV = "net.reactivated.Fprint", "/net/reactivated/Fprint/Device/0"


def iface(name, methods, props="", signals=""):
    return f"<interface name='{name}'>" + "".join(
        f"<method name='{m}'>" + "".join(f"<arg type='{t}' direction='in'/>" for t in i) + "".join(f"<arg type='{t}' direction='out'/>" for t in o) + "</method>"
        for m, i, o in methods) + props + signals + "</interface>"


XML = "<node>" + iface(FP + ".Manager", [("GetDefaultDevice", [], ["o"])]) + iface(FP + ".Device", [
    ("Claim", ["s"], []), ("Release", [], []), ("ListEnrolledFingers", ["s"], ["as"]), ("EnrollStart", ["s"], []), ("EnrollStop", [], []),
    ("VerifyStart", ["s"], []), ("VerifyStop", [], []), ("DeleteEnrolledFingers2", [], [])],
    "<property name='name' type='s' access='read'/><property name='num-enroll-stages' type='i' access='read'/>",
    "<signal name='EnrollStatus'><arg type='s'/><arg type='b'/></signal><signal name='VerifyStatus'><arg type='s'/><arg type='b'/></signal>") + iface(
    "org.freedesktop.DisplayManager.Seat", [("SwitchToGreeter", [], [])]) + iface("org.freedesktop.login1.Manager", [],
    signals="<signal name='PrepareForSleep'><arg type='b'/></signal>") + "</node>"
prints, calls = ["right-index-finger"], []
fp = dict(claimed=False, verifying=False, enrolling=None)


def on_call(conn, sender, path, iface_, method, params, inv):
    calls.append(method)
    err = lambda n: inv.return_dbus_error(f"{FP}.Error.{n}", n)
    if method == "GetDefaultDevice": return inv.return_value(GLib.Variant("(o)", (DEV,)))
    if method == "ListEnrolledFingers":
        return inv.return_value(GLib.Variant("(as)", (prints,))) if prints else err("NoEnrolledPrints")
    if method == "Claim":
        if fp["claimed"]: return err("AlreadyInUse")
        fp["claimed"] = True
    elif method in ("Release", "VerifyStart", "VerifyStop", "EnrollStart", "EnrollStop", "DeleteEnrolledFingers2") and not fp["claimed"]: return err("ClaimDevice")
    elif method == "Release": fp.update(claimed=False, verifying=False, enrolling=None)
    elif method == "VerifyStart":
        if fp["verifying"]: return err("AlreadyInUse")
        fp["verifying"] = True
    elif method == "VerifyStop": fp["verifying"] = False
    elif method == "EnrollStart": fp["enrolling"] = params.unpack()[0]
    elif method == "DeleteEnrolledFingers2": prints.clear()
    inv.return_value(None)


system = Gio.DBusConnection.new_for_address_sync(os.environ["DBUS_SYSTEM_BUS_ADDRESS"],
    Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
info = Gio.DBusNodeInfo.new_for_xml(XML)
get = lambda conn, sender, path, i, name: GLib.Variant("s", "Atrapa czytnika") if name == "name" else GLib.Variant("i", 3)
for path, i in (("/net/reactivated/Fprint/Manager", 0), (DEV, 1), ("/org/freedesktop/DisplayManager/Seat0", 2), ("/org/freedesktop/login1", 3)):
    system.register_object(path, info.interfaces[i], on_call, get, None)
for name in (FP, "org.freedesktop.DisplayManager", "org.freedesktop.login1"):
    Gio.bus_own_name_on_connection(system, name, Gio.BusNameOwnerFlags.NONE, None, None)


def emit(signal, status, done): system.emit_signal(None, DEV, FP + ".Device", signal, GLib.Variant("(sb)", (status, done))); pump(0.3)
def sleep(on): system.emit_signal(None, "/org/freedesktop/login1", "org.freedesktop.login1.Manager", "PrepareForSleep", GLib.Variant("(b)", (on,)))


def until(pred, timeout=4):
    end = time.time() + timeout
    while time.time() < end and not pred(): pump(0.05)
    return pred()


def lock(): xdo("key", "super+l"); return wait(lambda s: s["locked"])
def locked(): return state()["locked"]
def click(x, y): xdo("mousemove", x, y); pump(0.1); xdo("click", 1); pump(0.4)


def config(**power):
    with open(cfg + ".tmp", "w") as f: json.dump({"power": dict(lockMinutes=0, blankMinutes=0, **power)}, f)
    os.replace(cfg + ".tmp", cfg); pump(0.6)


def main():
    k.procs.append(subprocess.Popen(["Xvfb", k.DISPLAY, "-screen", "0", f"{k.SW}x{k.SH}x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    time.sleep(1)
    os.makedirs(os.path.dirname(cfg), exist_ok=True); config()
    env.update(KAFEL_SESSION="1", KAFEL_SAFE_POWER="1", KAFEL_SKIP_AGENT="1", FAKE_ENV=os.path.join(k.run, "env"),
               PATH=os.path.join(k.ROOT, "tests/session-stubs") + ":" + os.environ["PATH"])
    open(env["FAKE_ENV"], "w").close()
    log = open(os.path.join(k.OUT, "kafel.log"), "w")
    k.procs.append(subprocess.Popen([os.path.join(k.BUILD, "kafel")], env=env, stdout=log, stderr=subprocess.STDOUT))
    if not wait(lambda s: s.get("screens") and s, 15): check("Kafel wystartował", False); return
    xdo("mousemove", 500, 400); xdo("key", "Escape"); pump(0.5)
    check("bez blokady czytnik jest wolny", not fp["claimed"])

    lock(); check("blokada: czytnik czeka na palec", until(lambda: fp["verifying"]))
    xdo("key", "space"); pump(0.6); shot("1-blokada")
    emit("VerifyStatus", "verify-retry-scan", False); check("zły odczyt nie odblokowuje", locked())
    emit("VerifyStatus", "verify-no-match", True); shot("2-nie-rozpoznano")
    check("obcy palec nie odblokowuje, czytnik czeka dalej", locked() and until(lambda: fp["verifying"]) and "VerifyStop" in calls)
    emit("VerifyStatus", "verify-match", True)
    check("właściwy palec odblokowuje", wait(lambda s: not s["locked"])); check("…czytnik zwolniony", until(lambda: not fp["claimed"]))
    emit("VerifyStatus", "verify-match", True); lock(); until(lambda: fp["verifying"])
    check("spóźniony sygnał sprzed blokady nic nie robi", locked())

    for _ in range(5): until(lambda: fp["verifying"]); emit("VerifyStatus", "verify-no-match", True)
    pump(1.5); check("po pięciu próbach zostaje hasło", locked() and not fp["claimed"]); shot("3-piec-prob")
    emit("VerifyStatus", "verify-match", True); check("…i palec już nie działa", locked())
    k.procs[-1].terminate(); check("Kafel zakończony przy blokadzie", k.procs.pop().wait(10) == 0)

    k.procs.append(subprocess.Popen([os.path.join(k.BUILD, "kafel")], env=env, stdout=log, stderr=subprocess.STDOUT))
    wait(lambda s: s["locked"] is False and s.get("screens"), 15); pump(1); xdo("key", "Escape"); pump(0.3)
    lock(); until(lambda: fp["verifying"]); sleep(True); check("uśpienie zwalnia czytnik", until(lambda: not fp["claimed"]))
    sleep(False); check("wybudzenie: znowu czeka", until(lambda: fp["verifying"]))
    config(fingerprint=False); check("wyłączone w Ustawieniach", until(lambda: not fp["claimed"]))
    config(); until(lambda: fp["verifying"]); xdo("key", "space"); pump(0.6); calls.clear()
    # przycisk „Zmień użytkownika” jest pierwszy z lewej w rzędzie na dole
    click(*SWITCH); check("„Zmień użytkownika”: ekran logowania", until(lambda: "SwitchToGreeter" in calls) and locked(), calls)
    emit("VerifyStatus", "verify-match", True); wait(lambda s: not s["locked"])

    prints.clear()
    env2 = dict(env, QT_QPA_PLATFORM="wayland", WAYLAND_DISPLAY=next(f for f in os.listdir(k.run) if f.startswith("kafel-") and f[6:].isdigit()))
    k.procs.append(subprocess.Popen([os.path.join(k.BUILD, "kafel-settings"), "--page", "users"], env=env2, stdout=log, stderr=log))
    wait(lambda s: next((w for w in s["windows"] if w["title"] == "Ustawienia"), None), 10); pump(1.5); shot("4-ustawienia")
    click(*ADD); shot("5-palec"); xdo("key", "Tab"); click(*NEXT)
    check("dodawanie odcisku", until(lambda: fp["enrolling"] == "right-index-finger"), fp)
    emit("EnrollStatus", "enroll-stage-passed", False); emit("EnrollStatus", "enroll-finger-not-centered", False); shot("6-w-trakcie")
    prints.append("right-index-finger"); emit("EnrollStatus", "enroll-completed", True); shot("7-gotowe")
    check("…po zakończeniu czytnik wolny", until(lambda: not fp["claimed"]))
    xdo("key", "Escape"); pump(0.4); shot("8-dodany")
    log.flush()
    bad = [l for l in open(log.name, errors="replace") if any(e in l for e in ("TypeError", "ReferenceError", "Cannot assign", "Binding loop", "is not a type", "Unable to assign"))]
    check("log bez błędów QML", not bad, bad[:4])


SWITCH, ADD, NEXT = (956, 722), (1122, 565), (478, 429)
k.run_main(main)
