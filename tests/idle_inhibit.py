#!/usr/bin/env python3
"""Scenariusze wstrzymywania blokady ekranu (uruchamia scripts/test-idle-inhibit.sh na prywatnym D-Bus).

Kafel już działa (headless, KAFEL_WM_STATE); argumenty: plik stanu, katalog build-host.
"""
import json
import os
import subprocess
import sys
import time

from gi.repository import Gio, GLib

STATE, BUILD = sys.argv[1], sys.argv[2]
fail = 0


def state():
    try:
        with open(STATE) as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


def expect(desc, key, want, timeout=3.0):
    global fail
    end = time.time() + timeout
    while True:
        got = state().get(key)
        if got == want:
            print(f"OK    {desc}")
            return
        if time.time() > end:
            print(f"BŁĄD  {desc} (jest: {got!r}, oczekiwano: {want!r})")
            fail = 1
            return
        time.sleep(0.15)


def check(desc, cond):
    global fail
    print(("OK    " if cond else "BŁĄD  ") + desc)
    if not cond:
        fail = 1


def conn():
    """Nowe, osobne połączenie z magistralą – jak osobny program."""
    addr = os.environ["DBUS_SESSION_BUS_ADDRESS"]
    return Gio.DBusConnection.new_for_address_sync(
        addr, Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)


def call(c, dest, path, iface, method, sig=None, args=None):
    v = GLib.Variant(sig, args) if sig else None
    return c.call_sync(dest, path, iface, method, v, None, Gio.DBusCallFlags.NONE, 3000, None).unpack()


SS = ("org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver", "org.freedesktop.ScreenSaver")
PORTAL = "org.freedesktop.impl.portal.desktop.kafel"

expect("na starcie nic nie wstrzymuje blokady", "idleInhibitors", [])

# 1. okno z zwp_idle_inhibitor_v1
client = subprocess.Popen([f"{BUILD}/kafel-idle-inhibit-test", "Odtwarzacz", "30"],
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
expect("okno z inhibitorem wstrzymuje blokadę", "idleInhibitors", ["Odtwarzacz"])
if fail:
    client.kill()
    print("      klient:", client.communicate()[0].strip())
else:
    client.kill(); client.wait()
expect("zamknięcie programu kończy wstrzymanie", "idleInhibitors", [])

# niewidoczne okno nie wstrzymuje blokady (protokół: tylko widoczna powierzchnia)
client = subprocess.Popen([f"{BUILD}/kafel-idle-inhibit-test", "Ukryty", "30", "2"],
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
expect("okno przed minimalizacją wstrzymuje blokadę", "idleInhibitors", ["Ukryty"])
expect("zminimalizowane okno nie wstrzymuje blokady", "idleInhibitors", [], timeout=5)
client.kill(); client.wait()

# 2. org.freedesktop.ScreenSaver
vlc = conn()
cookie = call(vlc, *SS, "Inhibit", "(ss)", ("VLC", "Odtwarzanie wideo"))[0]
check(f"ScreenSaver.Inhibit zwraca ciasteczko ({cookie})", cookie > 0)
expect("ScreenSaver.Inhibit wstrzymuje blokadę", "idleInhibitors", ["VLC"])
other = conn()
call(other, *SS, "UnInhibit", "(u)", (cookie,))
time.sleep(0.5)
expect("cudzy program nie zdejmie wstrzymania", "idleInhibitors", ["VLC"])
call(vlc, *SS, "UnInhibit", "(u)", (cookie,))
expect("ScreenSaver.UnInhibit kończy wstrzymanie", "idleInhibitors", [])

kodi = conn()
call(kodi, *SS, "Inhibit", "(ss)", ("Kodi", "film"))
expect("wstrzymanie trwa, dopóki program działa", "idleInhibitors", ["Kodi"])
kodi.close_sync(None)
expect("program znika bez UnInhibit – wstrzymanie też", "idleInhibitors", [])

# 3. portal org.freedesktop.impl.portal.Inhibit (jak woła go xdg-desktop-portal dla Flatpaka); 8 = INHIBIT_IDLE
xdp = conn()
H = "/org/freedesktop/portal/desktop/request/1_1/test"
call(xdp, PORTAL, "/org/freedesktop/portal/desktop", "org.freedesktop.impl.portal.Inhibit", "Inhibit",
     "(ossua{sv})", (H, "org.videolan.VLC", "", 4, {"reason": GLib.Variant("s", "pobieranie")}))
expect("portal: bez flagi INHIBIT_IDLE blokada nie jest wstrzymana", "idleInhibitors", [])
time.sleep(0.5)
check("…tylko uśpienie (INHIBIT_SUSPEND)", json.load(open(STATE))["power"]["sleepApps"] == ["org.videolan.VLC"])
call(xdp, PORTAL, H, "org.freedesktop.impl.portal.Request", "Close")
call(xdp, PORTAL, "/org/freedesktop/portal/desktop", "org.freedesktop.impl.portal.Inhibit", "Inhibit",
     "(ossua{sv})", (H, "org.videolan.VLC", "", 12, {"reason": GLib.Variant("s", "wideo")}))
expect("portal Inhibit wstrzymuje blokadę", "idleInhibitors", ["org.videolan.VLC"])
call(xdp, PORTAL, H, "org.freedesktop.impl.portal.Request", "Close")
expect("portal Request.Close kończy wstrzymanie", "idleInhibitors", [])

# 3a. portal CreateMonitor: program śledzi stan sesji
PATH, INHIBIT = "/org/freedesktop/portal/desktop", "org.freedesktop.impl.portal.Inhibit"
S1, S2 = "/org/freedesktop/portal/desktop/session/1_1/a", "/org/freedesktop/portal/desktop/session/1_1/b"
states = []
xdp.signal_subscribe(None, INHIBIT, "StateChanged", PATH, None, Gio.DBusSignalFlags.NONE,
                     lambda c, s, p, i, n, args: states.append(args.unpack()))


def got(desc, want, timeout=2.0):
    """Czeka na sygnały StateChanged i porównuje je (kolejność sesji dowolna), potem czyści listę."""
    end = time.time() + timeout
    while time.time() < end and len(states) < max(1, len(want)):
        GLib.MainContext.default().iteration(False)
        time.sleep(0.01)
    seen = sorted((s, v.get("screensaver-active"), v.get("session-state")) for s, v in states)
    check(f"{desc}" + ("" if seen == sorted(want) else f" (jest: {seen})"), seen == sorted(want))
    states.clear()


def monitor(session):
    return call(xdp, PORTAL, PATH, INHIBIT, "CreateMonitor", "(ooss)", (H, session, "org.test.Stan", ""))[0]


check("CreateMonitor: odpowiedź 0", monitor(S1) == 0)
got("…i stan początkowy: odblokowany, sesja trwa", [(S1, False, 1)])
check("CreateMonitor drugi raz na tej samej ścieżce: błąd", monitor(S1) != 0)
check("druga sesja", monitor(S2) == 0)
got("…ma własny stan początkowy", [(S2, False, 1)])
call(xdp, PORTAL, S2, "org.freedesktop.impl.portal.Session", "Close")
time.sleep(0.3)
call(xdp, PORTAL, PATH, INHIBIT, "QueryEndResponse", "(o)", (S1,))
gone = conn()
call(gone, PORTAL, PATH, INHIBIT, "CreateMonitor", "(ooss)", (H, S2, "org.test.Portal", ""))
gone.close_sync(None)
time.sleep(0.5)
states.clear()

# 4. ScreenSaver.Lock / GetActive (KDE używa ścieżki /ScreenSaver)
c = conn()
check("GetActive: odblokowany", call(c, *SS, "GetActive") == (False,))
call(c, SS[0], "/ScreenSaver", SS[2], "Lock")
expect("ScreenSaver.Lock blokuje ekran", "locked", True)
check("GetActive: zablokowany", call(c, *SS, "GetActive") == (True,))
got("blokada: dowiaduje się tylko otwarta sesja (nie zamknięta i nie po zniknięciu portalu)", [(S1, True, 1)])
check("po zniknięciu portalu ścieżka jest wolna", monitor(S2) == 0)
got("nowa sesja od razu zna blokadę", [(S2, True, 1)])

sys.exit(fail)
