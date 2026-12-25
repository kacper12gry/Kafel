#!/usr/bin/env python3
"""Długie operacje programów KDE (uruchamia scripts/test-jobs.sh na prywatnym D-Bus).

Argumenty: plik stanu Kafla, zrzut (ścieżka:sekundy – chwila po starcie Kafla), katalog roboczy.
Program udaje KUiServerV2JobTracker z KJobWidgets; na końcu wypakowuje prawdziwy Ark, jeśli jest.
"""
import json
import os
import shutil
import subprocess
import sys
import time

from gi.repository import Gio, GLib

STATE, GRAB, WORK = sys.argv[1:4]
DOLPHIN = "org.kde.dolphin"
fail = 0


def check(desc, cond, info=""):
    global fail
    print(("OK    " if cond else "BŁĄD  ") + desc + ("" if cond else f" ({info!r})"), flush=True)
    fail = fail or int(not cond)


def state(key=None, default=None):
    try:
        with open(STATE) as f:
            s = json.load(f)
        return s if key is None else s.get(key, default)
    except (OSError, ValueError):
        return {} if key is None else default


def jobs():
    return state("jobs", {})


def job():
    return next(iter(jobs().values()), {})


def toasts():
    return state("toastTexts", [])


def wait(cond, timeout=4.0):
    end = time.time() + timeout
    while True:
        got = cond()
        if got or time.time() > end:
            return got
        GLib.MainContext.default().iteration(False)
        time.sleep(0.05)


class Program:
    def __init__(self):
        self.c = Gio.DBusConnection.new_for_address_sync(
            os.environ["DBUS_SESSION_BUS_ADDRESS"],
            Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
        self.heard = []
        self.c.signal_subscribe(None, "org.kde.JobViewV3", None, None, None, Gio.DBusSignalFlags.NONE,
                                lambda c, s, path, i, name, p: self.heard.append((path, name)))

    def call(self, service, path, iface, method, args=None):
        return self.c.call_sync(service, path, iface, method, args, None, Gio.DBusCallFlags.NONE, 3000, None).unpack()

    def begin(self, app=DOLPHIN, caps=3, **hints):
        return self.call("org.kde.JobViewServer", "/JobViewServer", "org.kde.JobViewServerV2", "requestView",
                         GLib.Variant("(sia{sv})", (app, caps, variants(hints))))[0]

    def update(self, path, **values):
        self.call("org.kde.JobViewServer", path, "org.kde.JobViewV3", "update", GLib.Variant("(a{sv})", (variants(values),)))

    def end(self, path, error=0, text=""):
        self.call("org.kde.JobViewServer", path, "org.kde.JobViewV3", "terminate", GLib.Variant("(usa{sv})", (error, text, {})))


def variants(values):
    kinds = {bool: "b", str: "s", int: "t"}
    return {k: GLib.Variant("u" if k == "percent" else kinds[type(v)], v) for k, v in values.items()}


p, other = Program(), Program()

# to samo, o co pyta KDynamicJobTracker, zanim zrezygnuje z własnego okienka
xml = p.call("org.kde.kuiserver", "/JobViewServer", "org.freedesktop.DBus.Introspectable", "Introspect")[0]
check("org.kde.kuiserver ogłasza JobViewServerV2", '<interface name="org.kde.JobViewServerV2">' in xml, xml[:200])
check("program nie musi pokazywać własnego okienka",
      p.call("org.kde.kuiserver", "/JobViewServer", "org.kde.kuiserver", "requiresJobTracker") == (False,))
check("na starcie nic nie trwa", jobs() == {} and state("jobProgress") == -1, state("jobProgress"))

a = p.begin(title="Kopiowanie", immediate=True)
check("nowe zadanie: karta w rogu", wait(lambda: len(state("jobCards", [])) == 1 and job().get("title") == "Kopiowanie"), jobs())
check("postęp jeszcze nieznany", job().get("progress") == -1 and state("jobCards")[0]["detail"] == "Przygotowywanie…", state("jobCards"))
p.update(a, descriptionLabel1="Źródło", descriptionValue1="/home/ktoś/Wideo/film <b>.mkv", destUrl="file://" + WORK, totalBytes=3 << 30, processedBytes=3 << 28,
         totalFiles=12, processedFiles=3, speed=20 << 20, percent=25)
check("plik, ilość i postęp", wait(lambda: job().get("progress") == 0.25 and job()["subject"] == "film <b>.mkv"), job())
detail = wait(lambda: next((c["detail"] for c in state("jobCards", []) if "pliki: 3 z 12" in c["detail"]), ""))
check("opis: rozmiar, pliki, prędkość, pozostały czas", "20,0 MB/s" in detail and "768,0 MB z 3,0 GB" in detail and "około 2 min" in detail, detail)
check("postęp na ikonie programu", wait(lambda: abs(state("badges", {}).get(DOLPHIN, {}).get("progress", 0) - 0.25) < 0.01), state("badges"))
check("…i pod dzwonkiem", state("jobProgress") == 0.25, state("jobProgress"))
grab, _, delay = GRAB.rpartition(":")
wait(lambda: os.path.exists(grab), float(delay) + 4)

other.update(a, percent=99, processedBytes=3 << 30)
other.end(a)
time.sleep(0.4)
check("obcy program nie zmieni ani nie zakończy zadania", job().get("progress") == 0.25, jobs())

# kroki job:pause, job:resume i job:cancel wykonuje Kafel (KAFEL_SELFTEST)
check("wstrzymanie dociera do programu", wait(lambda: (a, "suspendRequested") in p.heard, 12), p.heard)
p.update(a, suspended=True)
check("karta pokazuje wstrzymanie", wait(lambda: job().get("paused") is True), job())
check("wznowienie dociera do programu", wait(lambda: (a, "resumeRequested") in p.heard, 6), p.heard)
p.update(a, suspended=False)
check("anulowanie dociera do programu", wait(lambda: (a, "cancelRequested") in p.heard, 6), p.heard)
check("karta czeka na program", wait(lambda: job().get("cancelling") is True), job())
before = len(toasts())
p.end(a, 1, "Przerwane")
check("po anulowaniu cicho", wait(lambda: jobs() == {}) == True and len(toasts()) == before and state("badges") == {}, (jobs(), toasts()))

b, c = p.begin(title="Pierwsze", percent=20), other.begin(title="Drugie", percent=60)
check("dwa programy: średni postęp", wait(lambda: abs(state("badges", {}).get(DOLPHIN, {}).get("progress", 0) - 0.4) < 0.01), state("badges"))
p.update(b, totalBytes=100, processedBytes=900, totalFiles=7, descriptionValue1="/a/ostatni")
check("postęp ponad 100% obcięty", wait(lambda: any(j["progress"] == 1 for j in jobs().values())), jobs())
p.end(b)
check("koniec z powiadomieniem i liczbą plików", wait(lambda: "Zakończono: Pierwsze: pliki: 7" in toasts()), toasts())
other.end(c, 111, "Brak miejsca na <dysku>")
check("błąd z treścią od programu", wait(lambda: any(t == "Nie udało się: Drugie: Brak miejsca na &lt;dysku>" for t in toasts())), toasts())
d = p.begin(title="Ciche", transient=True)
p.end(d)
time.sleep(0.3)
check("zadanie „transient” kończy się bez powiadomienia", not any("Ciche" in t for t in toasts()), toasts())

plain = p.begin(caps=0, title="Bez przycisków")
check("bez możliwości anulowania i wstrzymania", wait(lambda: job().get("canCancel") is False and job().get("canPause") is False), jobs())
p.end(plain)
many = [other.begin(title=str(i)) for i in range(40)]
try:
    other.begin(title="za dużo")
    limited = False
except GLib.Error as e:
    limited = "LimitsExceeded" in e.message
check("limit zadań jednego programu", limited)
other.c.close_sync(None)
check("program zniknął: zadania też, z jednym powiadomieniem", wait(lambda: jobs() == {}) == True and sum("zakończył się w trakcie" in t for t in toasts()) == 1, toasts())

# KInhibitionJobTracker: po kilku sekundach pracy prosi o niewyłączanie komputera – ta nazwa, nie org.freedesktop.PowerManagement
INHIBIT = ("org.freedesktop.PowerManagement.Inhibit", "/org/freedesktop/PowerManagement/Inhibit", "org.freedesktop.PowerManagement.Inhibit")
cookie = p.call(*INHIBIT, "Inhibit", GLib.Variant("(ss)", ("Dolphin", "Kopiowanie")))
check("kopiowanie wstrzymuje uśpienie", wait(lambda: state("power", {}).get("sleepApps") == ["Dolphin"]), state("power"))
p.call(*INHIBIT, "UnInhibit", GLib.Variant("(u)", cookie))
check("…a po nim znów wolno", wait(lambda: state("power", {}).get("sleepApps") == []), state("power"))

# Prawdziwy KDynamicJobTracker z KIO (kioclient nie podaje nazwy programu i się nie zgłasza). Zadanie dociera dopiero po pół sekundy,
# więc plik o tej samej nazwie czeka już w katalogu docelowym: Ark pyta, co z nim zrobić, i zadanie trwa.
if shutil.which("ark"):
    for d in ("źródło", "cel"):
        os.mkdir(f"{WORK}/{d}")
        with open(f"{WORK}/{d}/plik.txt", "w") as f:
            f.write(d)
    shutil.make_archive(WORK + "/paczka", "gztar", WORK + "/źródło")
    ark = subprocess.Popen(["ark", "--batch", "--destination", WORK + "/cel", WORK + "/paczka.tar.gz"], cwd=WORK, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    seen = wait(lambda: next((j for j in jobs().values() if j["app"] == "org.kde.ark"), None), 15)
    check("prawdziwy Ark: wypakowywanie widać w Kaflu", bool(seen and seen["title"] and seen["subject"] == "paczka.tar.gz"), seen)
    ark.kill()
    ark.wait()
    check("…i znika razem z nim", wait(lambda: jobs() == {}) is True, jobs())
sys.exit(fail)
