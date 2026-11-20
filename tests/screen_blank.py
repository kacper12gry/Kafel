#!/usr/bin/env python3
"""Scenariusze wygaszania ekranu (uruchamia scripts/test-screen-blank.sh; KAFEL_TEST_MINUTE_MS=1000).

Kafel już działa (headless, KAFEL_WM_STATE); argumenty: plik stanu, katalog build-host, plik system.json.
"""
import json
import os
import subprocess
import sys
import time

from gi.repository import Gio, GLib

STATE, BUILD, CONFIG = sys.argv[1], sys.argv[2], sys.argv[3]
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


def stays(desc, key, want, seconds):
    global fail
    end = time.time() + seconds
    while time.time() < end:
        got = state().get(key)
        if got != want:
            print(f"BŁĄD  {desc} (zmieniło się na: {got!r})")
            fail = 1
            return
        time.sleep(0.2)
    print(f"OK    {desc}")


def config(**power):
    with open(CONFIG + ".tmp", "w") as f:
        json.dump({"power": power}, f)
    os.replace(CONFIG + ".tmp", CONFIG)


bus = Gio.bus_get_sync(Gio.BusType.SESSION)


def ss(method):
    bus.call_sync("org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver", "org.freedesktop.ScreenSaver",
                  method, None, None, Gio.DBusCallFlags.NONE, 3000, None)


# „minuta” = 1 s; wygaszenie po 2, blokada nigdy
expect("ekran włączony na starcie", "blanked", False, timeout=1)
expect("ekran gaśnie po czasie bezczynności", "blanked", True, timeout=6)
ss("SimulateUserActivity")
expect("aktywność budzi ekran", "blanked", False)

client = subprocess.Popen([f"{BUILD}/kafel-idle-inhibit-test", "Film", "60"],
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
expect("okno z wideo wstrzymuje wygaszanie", "idleInhibitors", ["Film"])
stays("…ekran nie gaśnie, dopóki wideo jest widoczne", "blanked", False, 5)
client.kill(); client.wait()
expect("po zamknięciu wideo ekran znów gaśnie", "blanked", True, timeout=6)
ss("SimulateUserActivity")
expect("…i budzi się po aktywności", "blanked", False)

config(lockMinutes=0, blankMinutes=0)
stays("„Nigdy” – ekran nie gaśnie", "blanked", False, 4)

ss("Lock")
expect("ekran zablokowany", "locked", True)
expect("zablokowany ekran gaśnie po „minucie” bez ruchu (mimo „Nigdy”)", "blanked", True, timeout=4)
ss("SimulateUserActivity")
expect("aktywność budzi zablokowany ekran", "blanked", False)
expect("…który dalej jest zablokowany", "locked", True)

sys.exit(fail)
