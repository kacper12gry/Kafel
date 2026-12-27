#!/usr/bin/env python3
"""Powiadomienia (uruchamia scripts/test-notifications.sh w kontenerze, na prywatnym D-Bus): obrazki w danych, odpowiedź
w dymku i z listy, wygasanie, „Nie przeszkadzaj”, reguły programów (system.json i strona Ustawień)."""
import json, os, subprocess, time

import desktop_protocols as k
from desktop_protocols import bus, check, env, pump, shot, state, wait, xdo
from gi.repository import Gio, GLib

k.DISPLAY = env["DISPLAY"] = ":88"
NAME, PATH = "org.freedesktop.Notifications", "/org/freedesktop/Notifications"
cfg = os.path.join(k.home, ".config", "kafel", "system.json")
signals = []


def notify(app="Czat", summary="Nowa wiadomość", body="Cześć!", actions=(), timeout=-1, replaces=0, icon="", **hints):
    h = {key.replace("_", "-"): v for key, v in hints.items()}
    return bus.call_sync(NAME, PATH, NAME, "Notify", GLib.Variant("(susssasa{sv}i)", (app, replaces, icon, summary, body, list(actions), h, timeout)),
                         None, Gio.DBusCallFlags.NONE, 3000, None).unpack()[0]


def S(v): return GLib.Variant("s", v)
def B(v): return GLib.Variant("b", v)


def click(p):
    xdo("mousemove", p["x"], p["y"]); pump(0.1); xdo("click", 1); pump(0.3)


def button(label, lst="noteButtons", which=-1):
    return wait(lambda s: next(b for b in s[lst][which] if b["label"] == label) if s[lst] else None)


def away(): xdo("mousemove", 500, 400)
def conf(): return json.load(open(cfg)).get("notifications", {}) if os.path.exists(cfg) else {}


def until(pred, timeout=5):
    end = time.time() + timeout
    while time.time() < end:
        try:
            if pred(): return True
        except (KeyError, ValueError, IndexError): pass
        pump(0.1)
    return False


def image(w, h, data=None):
    row = b"".join(bytes((255 * x // w, 40, 255 - 255 * x // w)) for x in range(w))
    return GLib.Variant("(iiibiiay)", (w, h, w * 3, False, 8, 3, data if data is not None else row * h))


def main():
    k.procs.append(subprocess.Popen(["Xvfb", k.DISPLAY, "-screen", "0", f"{k.SW}x{k.SH}x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    time.sleep(1)
    log = open(os.path.join(k.OUT, "kafel.log"), "w")
    pk_log = os.path.join(k.run, "pk.log")
    k.procs.append(subprocess.Popen(["python3", os.path.join(k.ROOT, "tests", "fake_packagekit.py"), pk_log], stdout=log, stderr=log))
    os.makedirs(os.path.join(k.home, "bin")); opened = os.path.join(k.home, "opened")
    with open(os.path.join(k.home, "bin", "xdg-open"), "w") as f: f.write(f'#!/bin/sh\necho "$1" >> {opened}\n')
    os.chmod(os.path.join(k.home, "bin", "xdg-open"), 0o755)
    env.update(KAFEL_UPDATES_DELAY="1500", PATH=os.path.join(k.home, "bin") + ":" + env["PATH"])
    kafel = subprocess.Popen([os.path.join(k.BUILD, "kafel")], env=env, stdout=log, stderr=subprocess.STDOUT)
    k.procs.append(kafel)
    if not wait(lambda s: s.get("screens") and s, 15): check("Kafel wystartował", False); return
    away(); xdo("key", "Escape"); pump(0.5)

    # aktualizacje: Kafel sprawdza w tle (PackageKit to atrapa) i mówi o nich raz
    check("powiadomienie o aktualizacjach", wait(lambda s: any("Są aktualizacje" in t and "poprawki bezpieczeństwa: 1" in t for t in s["toastTexts"]), 10), state()["toastTexts"])
    shot("0-aktualizacje")
    asked = open(pk_log).read()
    check("…sprawdzone w tle, bez pytań do użytkownika", "background=true" in asked and "interactive=false" in asked and "UpdatePackages" not in asked, asked)
    told = os.path.join(k.home, ".local", "state", "kafel", "updates.json")
    check("…zapamiętane", until(lambda: json.load(open(told))["security"] == ["openssl;2;x86_64;updates"]), os.path.exists(told))
    click(button("zamknij")); away()
    bus.signal_subscribe(None, NAME, None, PATH, None, Gio.DBusSignalFlags.NONE, lambda c, s, p, i, n, a: signals.append((n, a.unpack())))
    caps = bus.call_sync(NAME, PATH, NAME, "GetCapabilities", None, None, Gio.DBusCallFlags.NONE, 3000, None).unpack()[0]
    check("serwer zgłasza odpowiedzi i dźwięk", {"inline-reply", "sound", "persistence"} <= set(caps), caps)

    # obrazek i znaczniki
    nid = notify(body="<b>Ala</b> 2 < 3 <img src='http://127.0.0.1:9/x.png'>", image_data=image(64, 64), desktop_entry=S("czat"))
    check("obrazek z danych na dymku", wait(lambda s: s["notePictures"] == [True]), state()["notePictures"])
    check("…treść bez obcych znaczników", state()["notes"][0]["body"] == "<b>Ala</b> 2 &lt; 3 ", state()["notes"][0])
    shot("1-obrazek")
    notify(replaces=nid, summary="Zmienione", image_data=image(64, 64, b"za krotko"))
    check("aktualizacja: jeden dymek i jeden wpis, zły obrazek pominięty",
          wait(lambda s: s["toastTexts"] == ["Zmienione: Cześć!"] and len(s["notes"]) == 2 and s["notePictures"] == [False]), state()["toastTexts"])
    click(button("zamknij"))
    check("krzyżyk zamyka", until(lambda: ("NotificationClosed", (nid, 2)) in signals), signals)
    away()

    # postęp i odnośniki
    nid = notify(summary="Pobieranie", body='<a href="https://example.org/a?b=1&amp;c=2">Strona wydania</a>', value=GLib.Variant("i", 40), timeout=20000)
    check("postęp z programu", wait(lambda s: s["noteProgress"] == [40]), state()["noteProgress"]); shot("1b-postep")
    link = state()["noteLinks"][0]; click(link)
    check("odnośnik otwiera stronę", until(lambda: open(opened).read().split() == ["https://example.org/a?b=1&c=2"]), os.path.exists(opened) and open(opened).read())
    check("…a powiadomienie zostaje", state()["toasts"] == 1, state()["toasts"])
    notify(replaces=nid, summary="Pobrane"); check("…bez postępu po zakończeniu", wait(lambda s: s["noteProgress"] == [-1]), state()["noteProgress"])
    click(button("zamknij")); away()

    # odpowiedź w dymku
    nid = notify(actions=["default", "Otwórz", "inline-reply", "Odpowiedz", "read", "Przeczytane"], x_kde_reply_placeholder_text=S("Odpowiedz Ali"))
    click(button("Odpowiedz")); away()
    xdo("type", "--delay", "30", "juz ide"); pump(0.3); shot("2-odpowiedz")
    pump(6.5)
    check("w trakcie pisania dymek nie znika", state()["toasts"] == 1, state()["toasts"])
    xdo("key", "Return")
    check("odpowiedź trafia do programu", until(lambda: ("NotificationReplied", (nid, "juz ide")) in signals), signals)
    check("…dymek zamknięty", until(lambda: ("NotificationClosed", (nid, 2)) in signals and state()["toasts"] == 0), signals)
    check("D-Bus: tylko sygnały ze specyfikacji", {n for n, _ in signals} <= {"NotificationClosed", "NotificationReplied", "ActionInvoked", "ActivationToken"}, signals)

    # wygaśnięcie: bez podanego czasu czeka na liście, z podanym – koniec
    signals.clear()
    a = notify(summary="Czeka", actions=["default", "", "inline-reply", "Odpowiedz"])
    b = notify(summary="Znika", timeout=1500)
    c = notify(summary="Pilne", urgency=GLib.Variant("y", 2))
    check("czas z programu: zamknięte z powodem 1", until(lambda: ("NotificationClosed", (b, 1)) in signals, 4), signals)
    check("dymek bez czasu znika, pilny zostaje", wait(lambda s: s["toastTexts"] == ["Pilne: Cześć!"], 9), state()["toastTexts"])
    check("…a powiadomienie czeka na liście", not any(x[1][0] == a for x in signals) and [n["live"] for n in state()["notes"][:3]] == [True, False, True], state()["notes"])
    xdo("mousemove", state()["traySlots"]["notifications"], k.SH - 20); pump(0.1); xdo("click", 1); pump(0.8)
    shot("3-lista")
    click(button("Odpowiedz", "noteList", 2)); xdo("type", "--delay", "30", "z listy"); pump(0.3); shot("4-lista-odpowiedz"); xdo("key", "Return")
    check("odpowiedź z listy", until(lambda: ("NotificationReplied", (a, "z listy")) in signals), signals)
    click(button("zamknij", "noteList", 0))
    check("usunięcie z listy zamyka pilne", until(lambda: ("NotificationClosed", (c, 2)) in signals and state()["toasts"] == 0), signals)
    away(); xdo("key", "Escape"); xdo("click", 1); pump(0.4)

    # program wycofuje powiadomienie
    d = notify(summary="Wycofane")
    bus.call_sync(NAME, PATH, NAME, "CloseNotification", GLib.Variant("(u)", (d,)), None, Gio.DBusCallFlags.NONE, 3000, None)
    check("program zamyka własne powiadomienie", until(lambda: ("NotificationClosed", (d, 3)) in signals and state()["toasts"] == 0), signals)

    # reguły: programy zapisane po pierwszym powiadomieniu
    check("program na liście reguł", until(lambda: {"czat", "Czat"} <= set(conf()["apps"])), conf())
    ust = subprocess.Popen([os.path.join(k.BUILD, "kafel-settings"), "--page", "notifications"], stdout=log, stderr=log,
                           env=dict(env, KAFEL_SETTINGS_SIZE="1100x700"))
    k.procs.append(ust)
    pump(3); shot("5-ustawienia")

    def rule(**kw):
        c = json.load(open(cfg)); c["notifications"].update({key: v for key, v in kw.items() if key != "apps"})
        for app, r in kw.get("apps", {}).items(): c["notifications"]["apps"][app].update(r)
        with open(cfg + ".n", "w") as f: json.dump(c, f)
        os.replace(cfg + ".n", cfg); pump(0.6)
    rule(dnd=True)
    check("„Nie przeszkadzaj” z pliku ustawień", wait(lambda s: s["dnd"]), state()["dnd"])
    notify(summary="Cicho"); pump(0.5)
    check("…bez dymku, jest na liście", state()["toasts"] == 0 and state()["notes"][0]["summary"] == "Cicho", state()["notes"][0])
    rule(apps={"Czat": {"priority": True}}); notify(summary="Ważne")
    check("ważny program przebija „Nie przeszkadzaj”", wait(lambda s: s["toastTexts"] == ["Ważne: Cześć!"]), state()["toastTexts"])
    rule(dnd=False, apps={"Czat": {"show": "list"}}); notify(summary="Lista"); pump(0.5)
    check("„tylko lista”: bez dymku", "Lista: Cześć!" not in state()["toastTexts"] and state()["notes"][0]["summary"] == "Lista", state()["toastTexts"])
    rule(apps={"Czat": {"show": "off"}}); signals.clear(); e = notify(summary="Nic"); pump(0.5)
    check("„wyłączone”: nic, a program dostaje zamknięcie", state()["notes"][0]["summary"] == "Lista" and ("NotificationClosed", (e, 1)) in signals, signals)
    shot("6-reguly")

    # według godzin: w oknie włącza się samo, ręczna zmiana zostaje, koniec okna wyłącza
    at = lambda m: time.strftime("%H:%M", time.localtime(time.time() + m * 60))
    rule(quietHours=True, quietFrom=at(120), quietTo=at(240)); pump(0.5)
    check("godziny „Nie przeszkadzaj”: poza nimi wyłączone", not state()["dnd"])
    rule(quietFrom=at(-120), quietTo=at(120))
    check("…w ich trakcie włączone i zapisane", wait(lambda s: s["dnd"]) and until(lambda: conf()["dnd"] is True), conf())
    rule(dnd=False); pump(1)
    check("…ręczne wyłączenie zostaje", not state()["dnd"])
    rule(dnd=True); rule(quietFrom=at(120), quietTo=at(240))
    check("…po nich wyłączone", wait(lambda s: not s["dnd"]), state()["dnd"])
    rule(quietHours=False)

    # ekran blokady: domyślnie sama liczba, potem nazwy programów, potem treść
    rule(apps={"Czat": {"show": "all", "priority": False}})
    notify(summary="Sprzed blokady"); pump(0.5)
    ust.terminate(); pump(0.5)         # w tym teście okno Ustawień leży nad oknem Kafla
    xdo("key", "super+l"); check("ekran zablokowany", wait(lambda s: s["locked"])); pump(0.3)
    notify(summary="Pierwsza"); notify(summary="Druga", body="<b>Tajne</b>"); notify(app="Poczta", summary="List"); pump(0.6)
    check("blokada: domyślnie bez treści i nazw", state()["lockNotes"] == [], state()["lockNotes"]); shot("7-blokada-liczba")
    rule(lock="apps")
    check("…nazwy programów z liczbą", wait(lambda s: [(n["app"], n["count"], n["summary"], n["body"]) for n in s["lockNotes"]] == [("Poczta", 1, "", ""), ("Czat", 2, "", "")]), state()["lockNotes"])
    shot("8-blokada-programy")
    rule(lock="all")
    check("…cała treść, bez starszych niż blokada", wait(lambda s: [n["summary"] for n in s["lockNotes"]] == ["List", "Druga", "Pierwsza"]), state()["lockNotes"])
    f = notify(summary="Odwołane", timeout=0); check("…nowe dochodzi od razu", wait(lambda s: s["lockNotes"][0]["summary"] == "Odwołane"))
    rule(dnd=True); notify(summary="W ciszy"); pump(0.5)
    check("…z „Nie przeszkadzaj” nic nowego", state()["lockNotes"][0]["summary"] == "Odwołane", state()["lockNotes"][0])
    shot("9-blokada-tresc"); rule(dnd=False)

    # skala wybrana w Ustawieniach przeżywa zapis z powłoki (KAFEL_SCALE to skala tej sesji)
    ust.terminate(); kafel.terminate(); kafel.wait(10); pump(0.5)
    env["KAFEL_SCALE"] = "1.00"
    kafel = subprocess.Popen([os.path.join(k.BUILD, "kafel")], env=env, stdout=log, stderr=subprocess.STDOUT)
    k.procs.append(kafel)
    os.remove(k.state_file) if os.path.exists(k.state_file) else None
    wait(lambda s: s.get("screens"), 15); pump(0.5)
    c = json.load(open(cfg)); c["display"]["scale"] = 1.5
    with open(cfg + ".n", "w") as f: json.dump(c, f)
    os.replace(cfg + ".n", cfg); pump(0.6)
    notify(app="Nowy program")
    check("nowy program zapisany, wybrana skala zostaje", until(lambda: "Nowy program" in conf()["apps"]) and json.load(open(cfg))["display"]["scale"] == 1.5,
          json.load(open(cfg))["display"]["scale"])
    log.flush(); text = open(os.path.join(k.OUT, "kafel.log")).read()
    bad = [l for l in text.splitlines() if "Error" in l and ".qml" in l or "Unable to assign" in l or "Binding loop" in l]
    check("log bez błędów QML", not bad, bad[:3])


if __name__ == "__main__":
    k.run_main(main)
