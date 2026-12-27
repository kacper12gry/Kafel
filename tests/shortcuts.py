#!/usr/bin/env python3
"""Własne skróty (uruchamia scripts/test-shortcuts.sh w kontenerze, prywatny D-Bus): Ustawienia jako okno Waylanda w Kaflu
nagrywają skrót (także zajęty przez Kafla), nowy skrót działa od razu, stary przestaje; własne polecenie, Print, Super."""
import json, os, re, subprocess, time

import desktop_protocols as k
from desktop_protocols import check, env, pump, shot, state, wait, win, xdo

k.DISPLAY = env["DISPLAY"] = ":89"
cfg = os.path.join(k.home, ".config", "kafel", "system.json")
COMMAND = (582, 197)          # „Polecenie” w oknie nowego skrótu
mark = os.path.join(k.run, "znak")


def conf():
    try: return json.load(open(cfg)).get("shortcuts", {})
    except Exception: return {}


def until(pred, timeout=4):
    end = time.time() + timeout
    while time.time() < end:
        try:
            if pred(): return True
        except (OSError, KeyError, ValueError, IndexError, TypeError): pass
        pump(0.1)
    return False


def click(x, y, wait=0.6): xdo("mousemove", x, y); pump(0.1); xdo("click", 1); pump(wait)
def key(*a, wait=0.4): xdo("key", *a); pump(wait)
def write(**kw):
    c = json.load(open(cfg)) if os.path.exists(cfg) else {}
    c["shortcuts"] = kw
    os.makedirs(os.path.dirname(cfg), exist_ok=True)
    with open(cfg + ".n", "w") as f: json.dump(c, f)
    os.replace(cfg + ".n", cfg); pump(0.6)


def main():
    k.procs.append(subprocess.Popen(["Xvfb", k.DISPLAY, "-screen", "0", f"{k.SW}x{k.SH}x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    time.sleep(1)
    log = open(os.path.join(k.OUT, "kafel.log"), "w")
    kafel = subprocess.Popen([os.path.join(k.BUILD, "kafel")], env=env, stdout=log, stderr=subprocess.STDOUT)
    k.procs.append(kafel)
    if not wait(lambda s: s.get("screens") and s, 15): check("Kafel wystartował", False); return
    xdo("mousemove", 600, 300); key("Escape")

    sock = next(n for n in os.listdir(k.run) if n.startswith("kafel-") and n[6:].isdigit())
    ust = subprocess.Popen([os.path.join(k.BUILD, "kafel-settings"), "--page", "shortcuts"], stdout=log, stderr=log,
                           env=dict(env, WAYLAND_DEBUG="client", QT_QPA_PLATFORM="wayland", WAYLAND_DISPLAY=sock))
    k.procs.append(ust)
    check("Ustawienia otwarte", wait(lambda s: any(w["mapped"] for w in s["windows"]), 8), state()["windows"])
    # menu okna z klawiatury: Alt+spacja, strzałki, Enter – klawisze nie trafiają do programu, a wskaźnik nie jest potrzebny
    key("alt+space"); st = state()
    check("Alt+spacja otwiera menu okna z wybraną pozycją", st["windowMenu"] and st["menuItem"], (st["windowMenu"], st["menuItem"])); shot("0-menu-okna")
    first = st["menuItem"]; key("Down"); second = state()["menuItem"]
    check("strzałka w dół: następna pozycja", second and second != first, (first, second))
    key("Up"); check("strzałka w górę: z powrotem", state()["menuItem"] == first, state()["menuItem"])
    key("Escape"); check("Esc zamyka menu", not state()["windowMenu"])
    key("alt+space"); key("Return", wait=0.8); st = state()       # pierwsza dostępna: „Maksymalizuj”
    check("Enter wybiera i zamyka menu", not st["windowMenu"] and any(w["mode"] == "maximized" for w in st["windows"]), st["windows"])
    key("super+Up", wait=1); shot("1-strona")
    # Okno Uruchom: Super+R zmienione na Super+L, który ma blokada ekranu
    click(800, 536)
    check("pole nagrywania dostaje klawisze Kafla", wait(lambda s: s["shortcutsInhibited"]), state()["shortcutsInhibited"])
    check("…bez dymka o przejętych skrótach", state()["toasts"] == 0, state()["toastTexts"])
    # stan modyfikatorów u programu: Super i Num Lock nie gasną przed klawiszem (QWaylandKeyboard „poprawia” je po swojemu)
    def held(code):
        log.flush(); mods = None
        for l in open(os.path.join(k.OUT, "kafel.log"), errors="replace"):
            if m := re.search(r"wl_keyboard#\d+\.modifiers\(\d+, (\d+), \d+, (\d+)", l): mods = (int(m[1]), int(m[2]))
            elif re.search(rf"wl_keyboard#\d+\.key\(\d+, \d+, {code}, 1\)", l): got = mods
        return got
    xdo("keydown", "Super_L"); xdo("key", "k"); xdo("keyup", "Super_L"); pump(0.3)
    check("program widzi Super razem z klawiszem", held(37)[0] & 64, held(37))
    key("Num_Lock"); xdo("key", "KP_5"); pump(0.3)
    check("cyfra z klawiatury numerycznej: Num Lock dalej włączony", held(76)[1] & 16, held(76)); key("Num_Lock")
    key("a"); shot("2-zly-klawisz")
    key("super+l"); shot("3-zajety")
    check("Super+L w trakcie nagrywania nie blokuje ekranu", not state()["locked"])
    key("Return")
    check("zapisane: skrót przeszedł od blokady do Uruchom", until(lambda: conf()["bindings"] == {"run": ["Super+L", "Alt+F2"], "lock": []}), conf())
    check("po zapisaniu Kafel ma klawisze z powrotem", wait(lambda s: not s["shortcutsInhibited"]))
    key("super+l")
    check("nowy skrót działa od razu", wait(lambda s: s["runDialog"] and not s["locked"]), (state()["runDialog"], state()["locked"]))
    key("Escape"); key("super+r")
    check("stary już nie", not state()["runDialog"]); shot("4-zmienione")

    # własne polecenie pod Ctrl+Alt+Shift+1 (z Shiftem „1” to „!”) i pod Print
    click(800, 223); shot("5-nowy-program")
    click(*COMMAND); xdo("type", "--delay", "20", f"sh -c 'echo x >> {mark}'"); pump(0.2); key("Return"); key("ctrl+alt+shift+1"); shot("6-polecenie"); key("Return")
    check("własny skrót zapisany", until(lambda: conf()["custom"][0]["combo"] == "Ctrl+Alt+Shift+1"), conf())
    key("ctrl+alt+shift+1")
    check("własny skrót uruchamia polecenie", until(lambda: open(mark).read() == "x\n"), os.path.exists(mark))
    click(600, 223); key("Print"); shot("6b-print")
    check("Print w polu nagrywania: bez zrzutu", state()["toasts"] == 0, state()["toastTexts"])
    key("Escape")
    check("Esc zamyka okno bez zapisu", wait(lambda s: not s["shortcutsInhibited"]) and conf()["custom"][0]["combo"] == "Ctrl+Alt+Shift+1", conf())
    c = conf()["custom"][0]
    write(bindings=conf()["bindings"], custom=[dict(c, combo="Print")], superStart=False); before = state()["toasts"]
    key("Print")
    check("Print przejęty przez własny skrót: polecenie zamiast zrzutu", until(lambda: open(mark).read() == "x\nx\n") and state()["toasts"] == before, state()["toastTexts"])
    key("super"); check("samo Super wyłączone", not state()["start"])
    write(bindings={"start": ["Super+Space"], "notifications": ["Super+N"], "dnd": ["Super+B"]}, custom=[])
    key("super+space"); check("Start pod innym skrótem", wait(lambda s: s["start"])); key("super+space")
    key("super+n"); check("lista powiadomień", wait(lambda s: s["trayPanel"] == "notifications"), state()["trayPanel"]); key("super+n")
    key("super+b"); check("„Nie przeszkadzaj” skrótem", wait(lambda s: s["dnd"] and s["osd"] == "dnd")); shot("7-osd"); key("super+b")
    key("ctrl+alt+Right"); check("domyślne dalej działają: pulpit", wait(lambda s: s["workspace"] == 1), state()["workspace"]); key("super+ctrl+Left")
    check("…drugi skrót tego samego działania", wait(lambda s: s["workspace"] == 0), state()["workspace"])
    key("super+l"); check("blokada znów pod Super+L", wait(lambda s: s["locked"])); key("ctrl+alt+Right"); key("super+n")
    check("za blokadą skróty nie działają", state()["workspace"] == 0 and state()["trayPanel"] == "", (state()["workspace"], state()["trayPanel"]))
    log.flush(); text = open(os.path.join(k.OUT, "kafel.log")).read()
    bad = [l for l in text.splitlines() if ("Error" in l and ".qml" in l) or "Unable to assign" in l or "Binding loop" in l]
    check("log bez błędów QML", not bad, bad[:3])


if __name__ == "__main__":
    k.run_main(main)
