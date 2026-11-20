#!/usr/bin/env python3
"""Scenariusze klawiatury ekranowej (uruchamia scripts/test-osk.sh). Kafel już działa (headless, KAFEL_WM_STATE).

Argumenty: plik stanu, katalog build-host, katalog roboczy, faza: desk (zwykły laptop) | tablet (KAFEL_TEST_TABLET=1).
"""
import json
import os
import subprocess
import sys
import time

STATE, BUILD, WORK, PHASE = sys.argv[1:5]
TOOL = f"{BUILD}/kafel-clipboard-test"
fail = 0


def osk():
    try:
        with open(STATE) as f:
            return json.load(f).get("osk", {})
    except (OSError, ValueError):
        return {}


def wait(desc, cond, timeout=5.0):
    global fail
    end = time.time() + timeout
    while time.time() < end:
        if cond():
            print(f"OK    [{PHASE}] {desc}")
            return
        time.sleep(0.15)
    print(f"BŁĄD  [{PHASE}] {desc} (stan: {osk()})")
    fail = 1


def field():
    return subprocess.Popen([TOOL, "target", os.path.join(WORK, "osk.txt"), "30", "tekst"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


wait("na starcie schowana", lambda: osk().get("shown") is False)
if PHASE == "desk":
    wait("zwykły laptop: nie tryb tabletu", lambda: osk().get("tablet") is False)
    p = field()
    wait("pole tekstowe programu rozpoznane (text-input-v3)", lambda: osk().get("textField") is True)
    time.sleep(0.8)
    wait("…ale klawiatura się nie pokazuje (pole wybrane bez dotyku)", lambda: osk().get("shown") is False, 1)
    p.kill(); p.wait()
    wait("zamknięcie programu: pole nieaktywne", lambda: osk().get("textField") is False)
else:
    wait("tryb tabletu", lambda: osk().get("tablet") is True)
    p = field()
    wait("pole tekstowe w trybie tabletu: klawiatura pokazuje się sama", lambda: osk().get("shown") is True and osk().get("auto") is True)
    p.kill(); p.wait()
    wait("pole znika: klawiatura chowa się sama", lambda: osk().get("shown") is False)
    p = field()
    wait("ponownie pole: znowu się pokazuje", lambda: osk().get("shown") is True)
    p.kill(); p.wait()
    wait("…i chowa", lambda: osk().get("shown") is False)
sys.exit(fail)
