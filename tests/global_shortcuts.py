#!/usr/bin/env python3
"""Portal GlobalShortcuts (uruchamia scripts/test-global-shortcuts.sh w kontenerze, prywatny D-Bus): test udaje xdg-desktop-portal
i woła Kafla wprost. Okno zgody, nagrywanie klawiszy, wciśnięcie i puszczenie, blokada ekranu, pamięć zgody, zmiana w Ustawieniach."""
import json, os, subprocess, time

import desktop_protocols as k
from desktop_protocols import Gio, GLib, check, env, pump, shot, state, wait, xdo

k.DISPLAY = env["DISPLAY"] = ":87"
cfg = os.path.join(k.home, ".config", "kafel", "system.json")
NAME, PATH, IFACE = "org.freedesktop.impl.portal.desktop.kafel", "/org/freedesktop/portal/desktop", "org.freedesktop.impl.portal.GlobalShortcuts"
SESSION = "/org/freedesktop/portal/desktop/session/1_1/"
events = []


class Portal:
    """Połączenie jak xdg-desktop-portal (osobne, żeby dało się je zerwać)."""
    def __init__(self):
        self.bus = Gio.DBusConnection.new_for_address_sync(os.environ["DBUS_SESSION_BUS_ADDRESS"], Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT
                                                           | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
        self.bus.set_exit_on_close(False)
        self.replies = []

    def call(self, method, sig, *args, iface=IFACE, path=PATH):
        self.bus.call(NAME, path, iface, method, GLib.Variant(sig, args), None, Gio.DBusCallFlags.NONE, 60000, None, self.done)

    def done(self, c, r):
        try: self.replies.append(c.call_finish(r).unpack())
        except GLib.Error as e: self.replies.append(("błąd", e.message))

    def reply(self, t=5):
        end = time.time() + t
        while not self.replies and time.time() < end: pump(0.05)
        return self.replies.pop(0) if self.replies else None

    def session(self, name, app):
        self.call("CreateSession", "(oosa{sv})", PATH + "/request/1_1/c", SESSION + name, app, {})
        return self.reply()

    def bind(self, name, shortcuts):
        self.call("BindShortcuts", "(ooa(sa{sv})sa{sv})", PATH + "/request/1_1/b", SESSION + name,
                  [(i, {"description": GLib.Variant("s", d), **({"preferred_trigger": GLib.Variant("s", t)} if t else {})}) for i, d, t in shortcuts], "", {})

    def list(self, name):
        self.call("ListShortcuts", "(oo)", PATH + "/request/1_1/l", SESSION + name); return self.reply()

    def close(self, name): self.call("Close", "()", iface="org.freedesktop.impl.portal.Session", path=SESSION + name); self.reply()


def triggers(r): return {i: p["trigger_description"] for i, p in r[1]["shortcuts"]} if r and r[0] == 0 else r
def got(*want, t=2):
    """Dokładnie te sygnały od ostatniego sprawdzenia"""
    end = time.time() + t
    while len(events) < len(want) and time.time() < end: pump(0.05)
    pump(0.25); now = [(e[0], e[1].removeprefix(SESSION), e[2]) for e in events]; events.clear()
    return now == list(want) or print("   sygnały:", now)
def ask(s=None): return (s or state())["shortcutAsk"]
def shown(on=True): return wait(lambda s: ask(s)["shown"] == on) is not None
def key(*a, t=0.4): xdo("key", *a); pump(t)
def click(x, y, t=0.4): xdo("mousemove", int(x), int(y)); pump(0.1); xdo("click", 1); pump(t)
def row(i): f = ask()["fields"][i]; click(f["x"] + 60, f["y"] + 20)
def button(i): r = ask()["rect"]; click(r["x"] + (70, 170)[i], r["y"] + r["h"] - 40)
def conf(): return json.load(open(cfg))["shortcuts"]


def main():
    k.procs.append(subprocess.Popen(["Xvfb", k.DISPLAY, "-screen", "0", f"{k.SW}x{k.SH}x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    time.sleep(1)
    log = open(os.path.join(k.OUT, "kafel.log"), "w")
    k.procs.append(subprocess.Popen([os.path.join(k.BUILD, "kafel")], env=env, stdout=log, stderr=subprocess.STDOUT))
    if not wait(lambda s: s.get("screens") and s, 15): check("Kafel wystartował", False); return
    xdo("mousemove", 600, 300); key("Escape")
    p = Portal()
    k.bus.signal_subscribe(None, IFACE, None, PATH, None, Gio.DBusSignalFlags.NONE, lambda c, s, o, i, name, v: events.append((name, *v.unpack())))
    p.call("Get", "(ss)", IFACE, "version", iface="org.freedesktop.DBus.Properties"); r = p.reply()
    check("interfejs portalu w wersji 2", r == (2,), r)

    # ================= okno zgody =================
    TALK, MUTE, LOCK = ("talk", "Naciśnij i mów", "CTRL+ALT+k"), ("mute", "Wycisz mikrofon", ""), ("steal", "Przejmij blokadę", "LOGO+l")
    r = p.session("a", "org.test.Glos"); check("CreateSession", r and r[0] == 0, r)
    p.bind("a", [TALK, MUTE, LOCK])
    check("okno zgody", shown(), ask())
    check("propozycja programu wpisana, zajęta przez Kafla – pusta", ask()["combos"] == ["Ctrl+Alt+K", "", ""], ask()); shot("1-okno")
    key("Return"); check("Enter nic nie potwierdza", ask()["shown"] and not p.replies)
    row(1); key("a"); check("sama litera: odmowa", ask()["errors"][1] != "" and ask()["combos"][1] == "", ask()); shot("2-litera")
    key("super+j"); check("nagrany Super+J", ask()["combos"][1] == "Super+J" and ask()["errors"][1] == "", ask())
    row(2); key("super+j"); check("ten sam skrót w drugim wierszu przechodzi", ask()["combos"] == ["Ctrl+Alt+K", "", "Super+J"], ask())
    key("BackSpace"); check("Backspace czyści", ask()["combos"][2] == "", ask())
    key("super+l"); check("Super+L w trakcie nagrywania nie blokuje ekranu", not state()["locked"] and ask()["combos"][2] == "Super+L"); shot("3-zajety")
    key("BackSpace"); key("Tab"); check("Tab za ostatnim wierszem kończy nagrywanie", ask()["active"] == -1, ask())
    row(1); key("F8"); button(0); r = p.reply()
    check("zgoda: odpowiedź z klawiszami", triggers(r) == {"talk": "Ctrl+Alt+K", "mute": "F8", "steal": ""}, r)
    check("okno zamknięte, zapisane w ustawieniach", shown(False) and [(e["app"], e["id"], e["combo"]) for e in conf()["programs"]] ==
          [("org.test.Glos", "talk", "Ctrl+Alt+K"), ("org.test.Glos", "mute", "F8"), ("org.test.Glos", "steal", "")], conf())

    # ================= naciśnięcie i puszczenie =================
    app = k.Client("keys", "Okno"); wait(lambda s: any(w["mapped"] for w in s["windows"])); pump(0.3)
    events.clear()
    for d in ("ctrl", "alt", "k"): xdo("keydown", d)
    check("wciśnięcie: Activated", got(("Activated", "a", "talk")))
    pump(1.2); check("trzymanie nie powtarza", got(t=0.1))
    xdo("keyup", "k"); check("puszczenie: Deactivated", got(("Deactivated", "a", "talk"))); xdo("keyup", "alt"); xdo("keyup", "ctrl")
    for d in ("ctrl", "alt", "k"): xdo("keydown", d)
    pump(0.2); xdo("keyup", "ctrl"); check("puszczony sam Ctrl też kończy", got(("Activated", "a", "talk"), ("Deactivated", "a", "talk")))
    pump(0.8); xdo("keyup", "k"); xdo("keyup", "alt"); check("…i tylko raz", got(t=0.1))
    key("F8"); check("skrót bez modyfikatora", got(("Activated", "a", "mute"), ("Deactivated", "a", "mute")))
    for d in ("ctrl", "alt", "k"): xdo("keydown", d)
    pump(0.2); xdo("keyup", "alt"); xdo("keyup", "ctrl"); xdo("keyup", "k"); got(("Activated", "a", "talk"), ("Deactivated", "a", "talk"))

    app.expect(lambda l: False, 0.3)
    seen = [l for l in app.log if l.startswith("key ")]
    check("okno z fokusem nie widzi klawiszy skrótów (K = 37, F8 = 66)", seen and not [l for l in seen if l.split()[1] in ("37", "66")], seen)
    vm = k.Client("inhibit", "Maszyna"); vm.expect(lambda l: l == "active"); pump(0.3); events.clear(); key("F8"); vm.expect(lambda l: l == "key 66 1", 1)
    check("okno, które przejęło skróty (maszyna wirtualna), dostaje i ten", got(t=0.3) and "key 66 1" in vm.log, vm.log)
    vm.p.terminate(); wait(lambda s: len(s["windows"]) == 1); pump(0.3)
    xdo("keydown", "F8"); pump(0.2); events.clear()
    key("super+l"); check("ekran zablokowany", wait(lambda s: s["locked"]) is not None)
    check("blokada przy trzymanym skrócie: od razu Deactivated", got(("Deactivated", "a", "mute"))); xdo("keyup", "F8")
    key("F8"); check("za blokadą skróty milczą", got(t=0.3))

    # ================= koniec, drugie uruchomienie bez pytania =================
    # (z blokady nie wyjdziemy bez hasła – odpowiedź bez okna też ma działać)
    p.close("a"); p.session("b", "org.test.Glos"); r = p.list("b")
    check("ListShortcuts: zgoda z poprzedniego razu", triggers(r) == {"talk": "Ctrl+Alt+K", "mute": "F8", "steal": ""}, r)
    p.bind("b", [TALK, MUTE]); r = p.reply()
    check("znane skróty: odpowiedź bez pytania", triggers(r) == {"talk": "Ctrl+Alt+K", "mute": "F8"} and not ask()["shown"], r)
    p.bind("b", [TALK]); r = p.reply(); check("drugi BindShortcuts w sesji: odmowa", r and r[0] == 2, r)
    p.session("c", "org.test.Inny"); p.bind("c", [TALK]); pump(0.5)
    check("pytanie przy zablokowanym ekranie czeka", not ask()["shown"] and not p.replies, ask())
    app.p.terminate()


def unlocked():
    """Druga część w nowym Kaflu (ekran odblokowany), z zapisanymi zgodami."""
    for q in k.procs[1:]: q.terminate()
    k.procs[1].wait(10); del k.procs[1:]
    log = open(os.path.join(k.OUT, "kafel2.log"), "w")
    for f in (k.STATE,) if hasattr(k, "STATE") else ():
        if os.path.exists(f): os.remove(f)
    k.procs.append(subprocess.Popen([os.path.join(k.BUILD, "kafel")], env=env, stdout=log, stderr=subprocess.STDOUT))
    time.sleep(2)
    if not wait(lambda s: s.get("screens") and not s["locked"], 15): check("Kafel wystartował drugi raz", False); return
    xdo("mousemove", 600, 300); key("Escape"); events.clear()
    key("F8"); check("program nie działa: klawisz wolny, bez sygnału", got(t=0.3))
    p = Portal(); p.session("a", "org.test.Glos"); p.bind("a", [("talk", "Naciśnij i mów", ""), ("mute", "Wycisz mikrofon", "")]); r = p.reply()
    check("po ponownym uruchomieniu Kafla bez pytania", triggers(r) == {"talk": "Ctrl+Alt+K", "mute": "F8"}, r)

    # drugi program chce tych samych klawiszy
    q = Portal(); q.session("b", "org.test.Inny"); q.bind("b", [("x", "Zajęte", "CTRL+ALT+k"), ("y", "Nowe", "LOGO+F5")])
    check("drugi program: zajęty skrót pusty", shown() and ask()["combos"] == ["", "Super+F5"], ask())
    row(0); key("F8"); shot("4-przejecie"); events.clear(); button(0); r = q.reply()
    check("użytkownik oddał F8 drugiemu programowi", triggers(r) == {"x": "F8", "y": "Super+F5"}, r)
    check("pierwszy dowiaduje się o utracie (ShortcutsChanged)", wait(lambda s: events) is not None and events[0][0] == "ShortcutsChanged"
          and {i: v["trigger_description"] for i, v in events[0][2]} == {"talk": "Ctrl+Alt+K", "mute": ""}, events)
    events.clear(); key("F8"); check("F8 trafia tylko do drugiego", got(("Activated", "b", "x"), ("Deactivated", "b", "x")))
    q.bus.close_sync(None); pump(0.5); events.clear(); key("F8"); check("portal zerwał połączenie: klawisz wolny", got(t=0.3))

    # zmiana klawiszy na prośbę programu i w pliku ustawień
    p.call("ConfigureShortcuts", "(osa{sv})", SESSION + "a", "", {}); p.reply()
    check("ConfigureShortcuts: to samo okno", shown() and ask()["combos"] == ["Ctrl+Alt+K", ""], ask())
    row(1); key("super+j"); events.clear(); button(0)
    check("…zmiana ogłoszona", wait(lambda s: events) is not None and dict(events[0][2])["mute"]["trigger_description"] == "Super+J", events)
    c = json.load(open(cfg)); events.clear()
    c["shortcuts"]["programs"] = [dict(e, combo="F9") if e["id"] == "mute" and e["app"] == "org.test.Glos" else e for e in c["shortcuts"]["programs"]]
    open(cfg + ".n", "w").write(json.dumps(c)); os.replace(cfg + ".n", cfg)
    check("zmiana w Ustawieniach działa od razu", wait(lambda s: events) is not None and dict(events[0][2])["mute"]["trigger_description"] == "F9", events)
    events.clear(); key("F9"); check("…nowym klawiszem", got(("Activated", "a", "mute"), ("Deactivated", "a", "mute")))

    # odmowa, zamknięcie w trakcie pytania, program bez nazwy
    p.session("d", "org.test.Trzeci"); p.bind("d", [("x", "Odmówię", "F7")]); shown(); key("Escape"); r = p.reply()
    check("Esc: odpowiedź 1, nic nie zapisane", r and r[0] == 1 and "org.test.Trzeci" not in json.dumps(conf()), r)
    p.session("e", "org.test.Trzeci"); p.bind("e", [("x", "Zniknę", "F7")]); shown(); p.close("e")
    check("program zniknął w trakcie pytania: okno też", shown(False), ask()); p.replies.clear()
    for n in ("f", "g"):
        p.session(n, ""); p.bind(n, [("x", "Bez <b>nazwy</b>", "F7")])
        check(f"program bez nazwy: pyta za każdym razem ({n})", shown(), ask()); shot("5-bez-nazwy"); button(0); r = p.reply()
        check("…zgoda", triggers(r) == {"x": "F7"}, r); p.close(n)

    check("opis programu bez znaczników HTML", conf()["programs"][-1]["description"] == "Bez ‹b›nazwy‹/b›", conf()["programs"][-1])

    # strona w Ustawieniach
    sock = next(n for n in os.listdir(k.run) if n.startswith("kafel-") and not n.endswith(".lock") and "." not in n)
    k.procs.append(subprocess.Popen([os.path.join(k.BUILD, "kafel-settings"), "--page", "shortcuts"], stdout=log, stderr=log, env=dict(env, QT_QPA_PLATFORM="wayland", WAYLAND_DISPLAY=sock)))
    check("Ustawienia otwarte", wait(lambda s: any(w["mapped"] for w in s["windows"]), 8) is not None); key("super+Up", t=1); shot("6-ustawienia")
    text = open(os.path.join(k.OUT, "kafel.log")).read() + open(os.path.join(k.OUT, "kafel2.log")).read()
    bad = [l for l in text.splitlines() if ("Error" in l and ".qml" in l) or "Unable to assign" in l or "Binding loop" in l]
    check("log bez błędów QML", not bad, bad[:3])


if __name__ == "__main__":
    k.run_main(lambda: (main(), unlocked()))
