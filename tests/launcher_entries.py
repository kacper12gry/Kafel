#!/usr/bin/env python3
"""Liczniki i postęp na ikonach programów (uruchamia scripts/test-launcher-entries.sh na prywatnym D-Bus).

Argumenty: plik stanu Kafla, katalog build-host, zrzut (ścieżka:sekundy – chwila po starcie Kafla).
"""
import json
import os
import subprocess
import sys
import time

from gi.repository import Gio, GLib

STATE, BUILD, GRAB = sys.argv[1:4]
MAIL, LOAD, WIN = "org.example.Poczta", "org.example.Pobieranie", "org.example.Okno"
fail = 0


def check(desc, cond, info=""):
    global fail
    print(("OK    " if cond else "BŁĄD  ") + desc + ("" if cond else f" ({info!r})"), flush=True)
    fail = fail or int(not cond)


def state():
    try:
        with open(STATE) as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


def badges():
    return state().get("badges", {})


def wait(cond, timeout=4.0):
    end = time.time() + timeout
    while True:
        got = cond()
        if got or time.time() > end:
            return got
        time.sleep(0.1)


class Program:
    """Osobne połączenie z magistralą – jak osobny program."""

    def __init__(self):
        self.c = Gio.DBusConnection.new_for_address_sync(
            os.environ["DBUS_SESSION_BUS_ADDRESS"],
            Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)

    def send(self, uri, path="/com/canonical/unity/launcherentry/1", **props):
        kinds = {"count": "x", "progress": "d"}
        values = {k.replace("_", "-"): GLib.Variant(kinds.get(k, "b"), v) for k, v in props.items()}
        self.c.emit_signal(None, path, "com.canonical.Unity.LauncherEntry", "Update", GLib.Variant("(sa{sv})", (uri, values)))
        self.c.flush_sync(None)

    def quit(self):
        self.c.close_sync(None)


mail, load, win = Program(), Program(), Program()
owner = mail.c.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner",
                         GLib.Variant("(s)", ("com.canonical.Unity",)), None, Gio.DBusCallFlags.NONE, 3000, None).unpack()[0]
check("nazwa com.canonical.Unity zajęta (bez niej Electron milczy)", owner)
check("na starcie bez znaczków", badges() == {}, badges())

mail.send(f"application://{MAIL}.desktop", count=7, count_visible=True)
load.send(LOAD, path="/org/kde/Spectacle", progress=0.4, progress_visible=True)
check("licznik (adres application://…desktop)", wait(lambda: badges().get(MAIL, {}).get("count") == 7), badges())
check("postęp (sama nazwa, jak Spectacle)", wait(lambda: abs(badges().get(LOAD, {}).get("progress", 0) - 0.4) < 0.01), badges())

window = subprocess.Popen([f"{BUILD}/kafel-proto-test", "inhibit", WIN], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
other = None
wait(lambda: state().get("windows"))
grab, _, delay = GRAB.rpartition(":")
wait(lambda: os.path.exists(grab), float(delay) + 6)

mail.send(f"application://{MAIL}.desktop", count=12)
check("sama nowa liczba, widoczność bez zmian", wait(lambda: badges().get(MAIL, {}).get("count") == 12), badges())
mail.send(f"application://{MAIL}.desktop", count_visible=False)
check("ukryty licznik znika", wait(lambda: MAIL not in badges()), badges())
mail.send(f"application://{MAIL}.desktop", count=-5, count_visible=True)
time.sleep(0.4)
check("ujemna liczba to brak licznika", MAIL not in badges(), badges())
load.send(LOAD, progress=7.5)
check("postęp ponad 100% obcięty", wait(lambda: badges().get(LOAD, {}).get("progress") == 1), badges())
load.send(LOAD, progress=float("nan"))
check("postęp nieliczbowy to 0", wait(lambda: badges().get(LOAD, {}).get("progress") == 0), badges())
load.send("application://../../etc/passwd", count=1, count_visible=True)
time.sleep(0.3)
check("adres z ukośnikiem pominięty", list(badges()) == [LOAD], badges())

# uwaga: okno aktywne ją kasuje, nieaktywne dopiero po przejściu na nie
win.send(f"application://{WIN}.desktop", urgent=True)
time.sleep(0.6)
check("prośba o uwagę od aktywnego okna od razu zgaszona", WIN not in badges(), badges())
other = subprocess.Popen([f"{BUILD}/kafel-proto-test", "inhibit", "Drugie"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
wait(lambda: any(w["title"] == "Drugie" and w["active"] for w in state().get("windows", [])))
win.send(f"application://{WIN}.desktop", urgent=True)
check("…od okna w tle zostaje", wait(lambda: badges().get(WIN, {}).get("urgent") is True), badges())
other.kill()
other.wait()
check("…i gaśnie, gdy okno staje się aktywne", wait(lambda: WIN not in badges()), badges())

for _ in range(300):
    load.send(LOAD, progress=0.5)
load.send(LOAD, progress=0.9)
check("seria zmian: liczy się ostatnia", wait(lambda: abs(badges().get(LOAD, {}).get("progress", 0) - 0.9) < 0.01), badges())
# dwa procesy tego samego programu (dwa okna Plików)
second = Program()
second.send(LOAD, progress=0.5, progress_visible=True)
check("dwa procesy: średni postęp", wait(lambda: abs(badges().get(LOAD, {}).get("progress", 0) - 0.7) < 0.01), badges())
second.send(LOAD, progress_visible=False)
check("koniec w jednym nie gasi drugiego", wait(lambda: abs(badges().get(LOAD, {}).get("progress", 0) - 0.9) < 0.01), badges())
second.quit()
load.quit()
check("program zniknął: znaczek też", wait(lambda: badges() == {}), badges())
window.kill()
sys.exit(fail)
