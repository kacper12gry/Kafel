#!/usr/bin/env python3
"""Czytnik ekranu w powłoce (uruchamia scripts/test-screenreader.sh w kontenerze, prywatny D-Bus): Kafel uruchamia „Orkę” (tu: podstawiony
program, który zapisuje zdania i klawisze), daje jej klawisze poleceń, mówi menu, Start, Uruchom i blokadę, a hasła nie oddaje nikomu."""
import json, os, subprocess, sys, time

import desktop_protocols as k
from desktop_protocols import check, env, pump, state, wait, xdo

k.DISPLAY = env["DISPLAY"] = ":87"
cfg = os.path.join(k.home, ".config", "kafel", "system.json")
heard = os.path.join(k.run, "orka.log")
bindir = os.path.join(k.run, "bin")

FAKE = '''#!/usr/bin/env python3
import sys, gi
from gi.repository import Gio, GLib
out = open(%r, "a", buffering=1)
bus = Gio.bus_get_sync(Gio.BusType.SESSION)
def own(n): bus.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName", GLib.Variant("(su)", (n, 0)), None, 0, -1, None)
loop = GLib.MainLoop()
def call(c, s, p, i, method, args, inv):
    if method == "PresentMessage": out.write("say " + args[0] + "\\n"); inv.return_value(GLib.Variant("(b)", (True,)))
    if method == "Quit": inv.return_value(GLib.Variant("(b)", (True,))); loop.quit()
info = Gio.DBusNodeInfo.new_for_xml("<node><interface name='org.gnome.Orca.Service'><method name='PresentMessage'><arg type='s' direction='in'/><arg type='b' direction='out'/></method><method name='Quit'><arg type='b' direction='out'/></method></interface></node>")
bus.register_object("/org/gnome/Orca/Service", info.interfaces[0], call, None, None)
def mon(m, a=None): bus.call_sync("org.freedesktop.a11y.Manager", "/org/freedesktop/a11y/Manager", "org.freedesktop.a11y.KeyboardMonitor", m, a, None, 0, -1, None)
bus.signal_subscribe(None, "org.freedesktop.a11y.KeyboardMonitor", "KeyEvent", None, None, 0, lambda *a: out.write("key %%s %%x %%x %%d %%d\\n" %% (("+", "-")[a[5][0]], a[5][2], a[5][1], a[5][3], a[5][4])))
own("org.gnome.Orca.KeyboardMonitor")
try:
    mon("WatchKeyboard"); mon("SetKeyGrabs", GLib.Variant("(aua(uu))", ([0xff63, 0xffe5], [(0xffc6, 0)]))); out.write("grabbed\\n")
except GLib.Error as e: out.write("refused " + e.message + "\\n")
own("org.gnome.Orca.Service")
out.write("start\\n"); loop.run()
''' % heard


def lines(kind=""):
    try: return [l.rstrip("\n") for l in open(heard) if l.startswith(kind)]
    except OSError: return []


def said(text, since=0, timeout=4):
    end = time.time() + timeout
    while time.time() < end:
        if any(text in l for l in lines("say ")[since:]): return True
        pump(0.1)
    return False


def key(*a, t=0.4): xdo("key", *a); pump(t)
def mark(): return len(lines("say ")), len(lines("key "))
def orca(): return subprocess.run(["pgrep", "-f", bindir + "/orca"], capture_output=True, text=True).stdout.split()
def conf(on):
    c = json.load(open(cfg)) if os.path.exists(cfg) else {}
    c["accessibility"] = {"screenReader": on}; c["language"] = "pl"; c["shortcuts"] = {"bindings": {"notifications": ["Super+N"]}}
    os.makedirs(os.path.dirname(cfg), exist_ok=True)
    with open(cfg + ".n", "w") as f: json.dump(c, f)
    os.replace(cfg + ".n", cfg)


def step(name, keys, text):
    s, _ = mark(); key(*keys); check(name, said(text, s), lines("say ")[s:])


def main():
    os.makedirs(bindir); open(bindir + "/orca", "w").write(FAKE); os.chmod(bindir + "/orca", 0o755)
    env["PATH"] = bindir + ":" + env["PATH"]; conf(True)
    k.procs.append(subprocess.Popen(["Xvfb", k.DISPLAY, "-screen", "0", f"{k.SW}x{k.SH}x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    time.sleep(1)
    log = open(os.path.join(k.OUT, "kafel.log"), "w")
    kafel = subprocess.Popen([os.path.join(k.BUILD, "kafel")], env=env, stdout=log, stderr=subprocess.STDOUT); k.procs.append(kafel)
    if not wait(lambda s: s.get("screens") and s, 15): check("Kafel wystartował", False); return
    xdo("mousemove", 600, 300)
    end = time.time() + 8
    while time.time() < end and not lines("start"): pump(0.1)
    check("czytnik uruchomiony razem z Kaflem", len(orca()) == 1 and lines("start"), orca())
    check("klawisze poleceń przyznane", lines("grabbed") and not lines("refused"), lines())
    r = subprocess.run(["gdbus", "call", "--session", "-d", "org.freedesktop.a11y.Manager", "-o", "/org/freedesktop/a11y/Manager", "-m", "org.freedesktop.a11y.KeyboardMonitor.WatchKeyboard"],
                       capture_output=True, text=True, env=env)
    check("inny program nie dostanie klawiszy", "AccessDenied" in r.stderr, r.stdout + r.stderr)

    # ekran Start i wyszukiwanie
    if not state()["start"]: key("super+Escape"); xdo("key", "Super_L"); pump(0.6)
    check("ekran Start się przedstawia", said("Ekran Start"), lines("say "))
    s, _ = mark(); key("Right"); check("strzałka: nazwa kafelka", len(lines("say ")) > s, lines("say "))
    _, n = mark(); xdo("keydown", "Insert"); xdo("key", "h"); xdo("keyup", "Insert"); pump(0.5); got = lines("key ")[n:]
    check("Insert+H: tylko do czytnika", len(got) == 4 and got[1].startswith("key + 68 ") and got[1].split()[4] == "104" and state()["search"] == "", (got, state()["search"]))
    step("wpisana litera: wyniki wyszukiwania", ["z"], "wynik")
    check("…i czytnik widzi zwykły klawisz", any(l.startswith("key + 7a ") for l in lines("key ")), lines("key ")[-4:])
    step("skasowana litera", ["Escape"], "Wszystkie aplikacje"); key("Escape"); key("Escape")
    # okna powłoki
    step("Super+R", ["super+r"], "Uruchom. Wpisz"); key("Escape")
    step("Super+V", ["super+v"], "Schowek"); key("Escape")
    step("następny pulpit", ["ctrl+alt+Right"], "Pulpit 2, bez okien")
    step("godzina i sieć na życzenie", ["super+alt+i"], time.strftime("%H:"))
    step("Nie przeszkadzaj / wskaźnik", ["super+equal"], "Lupa, 1"); key("super+0")
    step("powiadomienia: panel", ["super+n"], "owiadomie"); key("Escape")
    s, _ = mark()
    subprocess.run(["gdbus", "call", "--session", "-d", "org.freedesktop.Notifications", "-o", "/org/freedesktop/Notifications", "-m", "org.freedesktop.Notifications.Notify",
                    "Poczta", "0", "", "Nowa <b>wiadomość</b>", "Treść &amp; reszta", "[]", "{}", "5000"], capture_output=True, env=env)
    check("dymek z nazwą programu", said("Poczta: ", s) and said("Treść & reszta", s), lines("say ")[s:])

    # blokada: hasło i jego klawisze nie trafiają do czytnika
    s, n = mark(); key("super+l", t=0.8)
    if state()["locked"]:
        check("blokada się przedstawia", said("Ekran zablokowany", s), lines("say ")[s:])
        n = mark()[1]; key("t"); key("a"); key("j"); key("1"); key("shift+q")
        got = lines("key ")[n:]
        check("hasło: czytnik dostaje najwyżej sam Shift", all(l.split()[2] in ("ffe1", "ffe2") for l in got), got)
        check("prośba o hasło", said("Wpisz hasło", s), lines("say ")[s:])
        n = mark()[1]; xdo("keydown", "Insert"); xdo("key", "t"); xdo("keyup", "Insert"); pump(0.4)
        check("polecenia czytnika działają na blokadzie", len(lines("key ")[n:]) == 4, lines("key ")[n:])
        key("Return", t=3); check("złe hasło usłyszane", said("Nieprawidłowe hasło", s), lines("say ")[s:])
        check("w tym, co powiedziane, nie ma hasła", not any("taj1" in l.lower() for l in lines("say ")), lines("say ")[s:])
    else: print("POMIJAM blokada (brak PAM w tym buildzie)")

    # padł – wraca; wyłączony – kończy się i zwalnia nazwę
    pid = orca(); subprocess.run(["kill", "-9", *pid]); end = time.time() + 6
    while time.time() < end and len(lines("start")) < 2: pump(0.2)
    check("po awarii czytnik wraca z klawiszami", len(orca()) == 1 and orca() != pid and len(lines("grabbed")) == 2, (orca(), lines()[-3:]))
    pump(0.5); key("super+alt+s", t=1.5)
    r = subprocess.run(["gdbus", "call", "--session", "-d", "org.freedesktop.DBus", "-o", "/org/freedesktop/DBus", "-m", "org.freedesktop.DBus.NameHasOwner", "org.freedesktop.a11y.Manager"], capture_output=True, text=True, env=env)
    check("Super+Alt+S wyłącza (także na blokadzie)", not orca() and "false" in r.stdout and json.load(open(cfg))["accessibility"]["screenReader"] is False, (orca(), r.stdout))
    s, _ = mark(); key("super+alt+s", t=2)
    check("…i włącza z powrotem", len(orca()) == 1, orca())
    open(os.path.join(k.OUT, "zdania.txt"), "w").write("\n".join(lines()))
    # koniec sesji zabiera czytnik ze sobą
    kafel.terminate(); kafel.wait(8); time.sleep(0.5)
    check("koniec Kafla kończy czytnik", not orca(), orca())
    bad = [l for l in open(os.path.join(k.OUT, "kafel.log"), errors="replace") if any(w in l for w in ("TypeError", "ReferenceError", "Unable to assign", "Binding loop"))]
    check("dziennik bez błędów", not bad, bad[:5])


if __name__ == "__main__":
    k.run_main(main)
