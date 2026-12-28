#!/usr/bin/env python3
"""Ustawienia na komponentach Kafel.Ui (uruchamia scripts/test-settings-ui.sh w kontenerze): kliknięcia xdotool
w listę rozwijaną, przełącznik, wyszukiwanie i przełącznik segmentowy – wynik sprawdzany w system.json."""
import atexit, json, os, shutil, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "build", "kafel-settings")
OUT = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp(prefix="kafel-setui-")
DISPLAY = ":98"
home = tempfile.mkdtemp(prefix="kafel-setui-home-")
run = tempfile.mkdtemp(prefix="kafel-setui-run-"); os.chmod(run, 0o700)
atexit.register(lambda: [shutil.rmtree(d, ignore_errors=True) for d in (run, home)])      # /tmp bywa w pamięci RAM
cfg = os.path.join(home, ".config", "kafel", "system.json")
env = dict(os.environ, DISPLAY=DISPLAY, HOME=home, XDG_RUNTIME_DIR=run, LANG="C.UTF-8", KAFEL_SETTINGS_SIZE="1100x800")
procs, failures, passed = [], [], 0


def xdo(*a):
    subprocess.run(["xdotool", *map(str, a)], env=env)


def click(x, y, wait=0.5):
    xdo("mousemove", x, y); time.sleep(0.1); xdo("click", 1); time.sleep(wait)


def conf():
    try:
        with open(cfg) as f:
            return json.load(f)
    except Exception:
        return {}


def wait(pred, timeout=4.0):
    end = time.time() + timeout
    while time.time() < end:
        try:
            if pred(conf()):
                return True
        except (KeyError, TypeError):
            pass
        time.sleep(0.1)
    return False


def check(name, cond, detail=""):
    global passed
    if cond:
        passed += 1; print(f"OK    {name}")
    else:
        failures.append(name); print(f"BŁĄD  {name}  {detail}")


def shot(name):
    subprocess.run(["import", "-display", DISPLAY, "-window", "root", os.path.join(OUT, name + ".png")], env=env)


def main():
    procs.append(subprocess.Popen(["Xvfb", DISPLAY, "-screen", "0", "1100x800x24", "-nolisten", "tcp"],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    time.sleep(1)
    os.makedirs(os.path.dirname(cfg), exist_ok=True)
    with open(cfg, "w") as f:
        json.dump({"appearance": {"scheme": "light"}, "power": {"lockMinutes": 10, "lockOnSleep": True, "blankMinutes": 15}}, f)
    procs.append(subprocess.Popen([BIN, "--page", "power"], env=env, stdout=open(os.path.join(OUT, "settings.log"), "w"),
                                  stderr=subprocess.STDOUT))
    time.sleep(3)
    shot("01-power")
    # lista rozwijana „Blokuj ekran po bezczynności”: otwarta lista ma bieżącą opcję (10 minut, 5. pozycja)
    # w miejscu przycisku – „5 minut” jest wiersz wyżej
    click(960, 322)
    shot("02-lista")
    click(960, 322 - 36)
    check("lista rozwijana: wybór „5 minut” zapisany", wait(lambda c: c["power"]["lockMinutes"] == 5), conf().get("power"))
    # przełącznik „Blokuj ekran przy uśpieniu”
    click(1028, 465)
    check("przełącznik: blokada przy uśpieniu wyłączona", wait(lambda c: c["power"]["lockOnSleep"] is False), conf().get("power"))
    # wyszukiwanie w nawigacji: „tablet” + Enter otwiera stronę Gesty i tablet
    click(135, 87, 0.3)
    xdo("type", "--delay", "40", "tablet"); time.sleep(0.4)
    shot("03-szukaj")
    xdo("key", "Return"); time.sleep(1.2)
    shot("04-gesty")
    # przełącznik segmentowy „Tryb tabletu”: Zawsze
    click(940, 220)
    check("przełącznik segmentowy: tryb tabletu „Zawsze”", wait(lambda c: c["tablet"]["mode"] == "on"), conf().get("tablet"))
    shot("05-zawsze")
    check("Ustawienia działają", procs[-1].poll() is None)
    # strony Klawiatura i Mysz i gładzik (gładzik udawany)
    procs[-1].terminate(); procs[-1].wait()
    for page in ("keyboard", "mouse"):
        p = subprocess.Popen([BIN, "--page", page], env=dict(env, KAFEL_TEST_TOUCHPAD="1"),
                             stdout=open(os.path.join(OUT, page + ".log"), "w"), stderr=subprocess.STDOUT)
        procs.append(p)
        time.sleep(2)
        shot("06-" + page)
        if page == "keyboard":
            xdo("mousemove", 700, 500)
            for _ in range(30): xdo("click", 5)
            time.sleep(0.4); shot("06-keyboard-dol")
            p.terminate(); p.wait()
    # suwak szybkości: przeciągnięcie na koniec zapisuje się po puszczeniu, nie w trakcie
    xdo("mousemove", 941, 194); time.sleep(0.1); xdo("mousedown", 1)
    for x in range(950, 1060, 10): xdo("mousemove", x, 194); time.sleep(0.02)
    time.sleep(0.5)
    during = conf().get("mouse", {}).get("speed", 0)
    xdo("mouseup", 1)
    check("suwak: szybkość myszy zapisana po puszczeniu", during == 0 and wait(lambda c: abs(c["mouse"]["speed"] - 1) < 0.01), (during, conf().get("mouse")))
    click(1028, 258)
    check("przełącznik: przyspieszenie myszy wyłączone", wait(lambda c: c["mouse"]["acceleration"] is False), conf().get("mouse"))
    click(1005, 703)
    check("gładzik: prawy przycisk dwoma palcami", wait(lambda c: c["touchpad"]["clickFinger"] is True), conf().get("touchpad"))
    check("…reszta ustawień zostaje", conf()["power"]["lockMinutes"] == 5 and conf()["mouse"]["speed"] > 0.9, conf())
    shot("07-mysz-po")
    # Data i czas: wygląd zegara (bez systemowej magistrali D-Bus zmiana czasu i strefy jest niedostępna)
    procs[-1].terminate(); procs[-1].wait()
    procs.append(subprocess.Popen([BIN, "--page", "datetime"], env=env, stdout=open(os.path.join(OUT, "datetime.log"), "w"),
                                  stderr=subprocess.STDOUT))
    time.sleep(2.5); shot("08-czas")
    y = 100                 # pasek „niedostępna” nad kartą
    click(975, 214 + y); check("zegar 12-godzinny", wait(lambda c: c["clock"]["hours24"] is False), conf().get("clock"))
    click(1028, 277 + y); check("sekundy na pasku", wait(lambda c: c["clock"]["seconds"] is True), conf().get("clock"))
    click(1005, 401 + y); check("tydzień od niedzieli", wait(lambda c: c["clock"]["weekStart"] == 7), conf().get("clock"))
    shot("09-czas-po")
    # Domyślne aplikacje: terminal (dwa udawane; wybór w kafel-xdg-terminals.list)
    procs[-1].terminate(); procs[-1].wait()
    apps = os.path.join(home, ".local/share/applications"); os.makedirs(apps, exist_ok=True); os.makedirs(home + "/bin")
    for name, prog in (("Alfa", "alfaterm"), ("Beta", "betaterm")):
        with open(f"{home}/bin/{prog}", "w") as f: f.write("#!/bin/sh\n")
        os.chmod(f"{home}/bin/{prog}", 0o755)
        with open(f"{apps}/{prog}.desktop", "w") as f: f.write(f"[Desktop Entry]\nType=Application\nName={name}\nExec={prog}\nCategories=System;TerminalEmulator;\n")
    procs.append(subprocess.Popen([BIN, "--page", "defaults"], env=dict(env, PATH=home + "/bin:" + env["PATH"], XDG_DATA_DIRS=home + "/nic"), stdout=open(os.path.join(OUT, "defaults.log"), "w"),
                                  stderr=subprocess.STDOUT))
    time.sleep(3); xdo("mousemove", 600, 500)
    for _ in range(10): xdo("click", 5)
    time.sleep(0.5); shot("10-domyslne")
    click(960, 593); shot("11-terminale"); click(960, 630)
    chosen = os.path.join(home, ".config/kafel-xdg-terminals.list")
    check("domyślny terminal zapisany", wait(lambda c: open(chosen).read() == "betaterm.desktop\n" if os.path.exists(chosen) else False), os.path.exists(chosen) and open(chosen).read())
    shot("12-terminal-po")


try:
    main()
except Exception:
    import traceback; traceback.print_exc(); failures.append("wyjątek")
finally:
    for p in reversed(procs):
        p.terminate()
    time.sleep(0.3)
    print(f"\nwynik: {passed} OK, {len(failures)} BŁĄD – zrzuty: {OUT}")
    sys.exit(1 if failures else 0)
