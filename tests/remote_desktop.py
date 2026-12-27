#!/usr/bin/env python3
"""Portal RemoteDesktop przez prawdziwy xdg-desktop-portal, jak KDE Connect (sama mysz i klawiatura).
Uruchamia scripts/test-remote-desktop.sh; Kafel bez KMS zapisuje zdarzenia do pliku KAFEL_TEST_REMOTE, a zgodę daje KAFEL_SCREENCAST_AUTO=control."""
import json
import os
import subprocess
import sys
import time

from gi.repository import Gio, GLib

RUN, LOG = os.environ["XDG_RUNTIME_DIR"], os.environ["KAFEL_TEST_REMOTE"]
CONFIG = os.path.join(os.environ["XDG_CONFIG_HOME"], "kafel", "system.json")
NAME, PATH, API = "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.RemoteDesktop"
bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
ctx = GLib.MainContext.default()
fail = count = 0
V = GLib.Variant


def check(desc, cond, info=""):
    global fail
    print(("OK    " if cond else "BŁĄD  ") + desc + ("" if cond else f" ({info!r})"), flush=True)
    fail = fail or int(not cond)


def wait(cond, timeout=6.0):
    end = time.time() + timeout
    while not (got := cond()) and time.time() < end:
        ctx.iteration(False)
        time.sleep(0.02)
    return got


def request(method, sig, *args):
    """Metoda z odpowiedzią przez org.freedesktop.portal.Request; ostatni argument to opcje."""
    global count
    count += 1
    token, out = f"t{count}", []
    path = f"/org/freedesktop/portal/desktop/request/{bus.get_unique_name()[1:].replace('.', '_')}/{token}"
    sub = bus.signal_subscribe(NAME, "org.freedesktop.portal.Request", "Response", path, None, 0, lambda *a: out.append(a[5].unpack()))
    args[-1]["handle_token"] = V("s", token)
    bus.call_sync(NAME, PATH, API, method, V(sig, args), None, 0, 8000, None)
    wait(lambda: out)
    bus.signal_unsubscribe(sub)
    return out[0] if out else (None, {})


def session(types=3, token=None, persist=2):
    s = request("CreateSession", "(a{sv})", {"session_handle_token": V("s", f"s{count}")})[1]["session_handle"]
    options = {"types": V("u", types), "persist_mode": V("u", persist)}
    if token:
        options["restore_token"] = V("s", token)
    request("SelectDevices", "(oa{sv})", s, options)
    return s, request("Start", "(osa{sv})", s, "", {})


def notify(name, sig, s, *args):
    try:
        bus.call_sync(NAME, PATH, API, "Notify" + name, V("(oa{sv}" + sig + ")", (s, {}, *args)), None, 0, 4000, None)
    except GLib.Error as e:
        return e.message
    return ""


def close(s):
    bus.call_sync(NAME, s, "org.freedesktop.portal.Session", "Close", None, None, 0, 4000, None)


def lines():
    try:
        with open(LOG) as f:
            return f.read().split("\n")[:-1]
    except OSError:
        return []


def expect(desc, *want):
    start = expect.at
    check(desc, wait(lambda: lines()[start:] == list(want), 3), lines()[start:])
    expect.at = len(lines())


expect.at = 0


def grants():
    with open(CONFIG) as f:
        return json.load(f).get("remoteControl", {})


def state():
    try:
        with open(os.environ["KAFEL_WM_STATE"]) as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


subprocess.Popen([os.environ["XDP"], "-r"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def types():
    try:
        return bus.call_sync(NAME, PATH, "org.freedesktop.DBus.Properties", "Get", V("(ss)", (API, "AvailableDeviceTypes")), None, 0, 3000, None).unpack()[0]
    except GLib.Error:
        return None


check("portal ogłasza klawiaturę i mysz", wait(types, 15) == 3, types())

# ---- zgoda, zdarzenia ----
s, (code, res) = session()
check("zgoda na oba urządzenia, z tokenem na później", code == 0 and res.get("devices") == 3 and res.get("restore_token"), (code, res))
check("zgoda zapisana w Ustawieniach", len(grants()) == 1, grants())
token = res.get("restore_token")
notify("PointerMotion", "dd", s, 5.0, -3.5)
notify("PointerButton", "iu", s, 0x110, 1)
notify("PointerButton", "iu", s, 0x110, 1)
notify("PointerButton", "iu", s, 0x110, 0)
notify("PointerButton", "iu", s, 0x110, 0)
expect("ruch i kliknięcie, powtórzenia pominięte", "move 5 -3.5", "button 272 1", "button 272 0")
notify("PointerAxis", "dd", s, 0.0, 12.0)
notify("PointerAxisDiscrete", "ui", s, 0, -2)
expect("przewijanie", "scroll 0 12 0", "wheel 0 -2")
notify("KeyboardKeysym", "iu", s, ord("a"), 1)
notify("KeyboardKeysym", "iu", s, ord("a"), 0)
notify("KeyboardKeysym", "iu", s, ord("A"), 1)
notify("KeyboardKeysym", "iu", s, ord("A"), 0)
expect("znak z Shiftem", "key 30 1", "key 30 0", "key 42 1", "key 30 1", "key 42 0", "key 30 0")
check("wskaźnik zdalnego sterowania", wait(lambda: len(state().get("controllers", [])) == 1, 3), state().get("controllers"))

# ---- koniec sesji ----
notify("KeyboardKeycode", "iu", s, 29, 1)
notify("PointerButton", "iu", s, 0x111, 1)
expect("trzymane: Ctrl i prawy przycisk", "key 29 1", "button 273 1")
close(s)
expect("koniec sesji puszcza trzymane klawisze i przyciski", "key 29 0", "button 273 0")
check("po zamknięciu sesji nic nie przechodzi", notify("PointerMotion", "dd", s, 1.0, 1.0) != "")
check("wskaźnik zgasł", wait(lambda: state().get("controllers") == [], 3), state().get("controllers"))

# ---- zapamiętana zgoda (KAFEL_SCREENCAST_AUTO starczyło na jedno pytanie) ----
s, (code, res) = session(token=token)
check("z tokenem bez pytania", code == 0 and res.get("devices") == 3, (code, res))
notify("PointerMotion", "dd", s, 1.0, 0.0)
expect("…i działa", "move 1 0")
closed = []
bus.signal_subscribe(NAME, "org.freedesktop.portal.Session", "Closed", s, None, 0, lambda *a: closed.append(1))
with open(CONFIG) as f:
    conf = json.load(f)
conf["remoteControl"] = {}
with open(CONFIG + ".n", "w") as f:
    json.dump(conf, f)
os.replace(CONFIG + ".n", CONFIG)
check("zgoda cofnięta w Ustawieniach kończy sesję", wait(lambda: closed, 5))
notify("PointerMotion", "dd", s, 9.0, 9.0)
expect("…i nic już nie przechodzi")

# ---- bez zgody ----
out = []
bus.signal_subscribe(NAME, "org.freedesktop.portal.Request", "Response", None, None, 0, lambda *a: out.append(a[5].unpack()))
s = request("CreateSession", "(a{sv})", {"session_handle_token": V("s", "pyta")})[1]["session_handle"]
request("SelectDevices", "(oa{sv})", s, {"types": V("u", 3), "restore_token": V("s", token), "persist_mode": V("u", 2)})
out.clear()
bus.call_sync(NAME, PATH, API, "Start", V("(osa{sv})", (s, "", {})), None, 0, 4000, None)
check("bez zapamiętanej zgody: okno pytania", wait(lambda: state().get("share", {}).get("open") and state()["share"]["control"], 5), state().get("share"))
notify("PointerMotion", "dd", s, 9.0, 9.0)
notify("KeyboardKeycode", "iu", s, 28, 1)
expect("przed zgodą mysz i klawiatura nie działają (nie da się samemu zatwierdzić)")
check("portal dalej czeka na odpowiedź", not out, out)
close(s)
check("wycofane pytanie znika", wait(lambda: not state()["share"]["open"], 5), state().get("share"))
sys.exit(fail)
