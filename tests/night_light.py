#!/usr/bin/env python3
"""Scenariusze światła nocnego (uruchamia scripts/test-night-light.sh).

Kafel już działa (headless, KAFEL_WM_STATE, KAFEL_TEST_GAMMA); argumenty: plik stanu, plik mnożników, system.json.
"""
import json
import sys
import time
from datetime import datetime, timedelta

STATE, GAMMA, CONFIG = sys.argv[1:4]
fail = 0


def night():
    try:
        with open(STATE) as f:
            return json.load(f).get("nightLight", {})
    except (OSError, ValueError):
        return {}


def gamma():
    try:
        with open(GAMMA) as f:
            return [float(x) for x in f.read().split()]
    except (OSError, ValueError):
        return []


def wait(desc, cond, timeout=6.0):
    global fail
    end = time.time() + timeout
    while time.time() < end:
        if cond():
            print(f"OK    {desc}")
            return
        time.sleep(0.15)
    print(f"BŁĄD  {desc} (stan: {night()}, gamma: {gamma()})")
    fail = 1


def configure(**nl):
    with open(CONFIG) as f:
        cfg = json.load(f)
    cfg["nightLight"] = {**cfg.get("nightLight", {}), **nl}
    with open(CONFIG + ".tmp", "w") as f:
        json.dump(cfg, f)
    import os
    os.replace(CONFIG + ".tmp", CONFIG)       # jak QSaveFile w Ustawieniach


wait("start z „zawsze”: od razu 3400 K, bez przejścia od neutralnej",
     lambda: night().get("temperature") == 3400 and night().get("wanted") is True)
wait("krzywe: czerwony pełny, niebieski mocno obniżony",
     lambda: len(gamma()) == 3 and gamma()[0] == 1.0 and gamma()[2] < 0.7 and gamma()[1] > gamma()[2])
wait("dostępne (mnożniki przyjęte)", lambda: night().get("available") is True)

configure(mode="off")
wait("„wyłączone”: płynnie do 6500 K i krzywe neutralne",
     lambda: night().get("temperature") == 6500 and gamma() == [1.0, 1.0, 1.0])

now = datetime.now()
hm = lambda d: d.strftime("%H:%M")
configure(mode="schedule", temperature=3000, **{"from": hm(now - timedelta(hours=1)), "to": hm(now + timedelta(hours=2))})
wait("harmonogram obejmujący teraz: 3000 K", lambda: night().get("temperature") == 3000)

configure(temperature=4500)
wait("zmiana barwy w Ustawieniach: 4500 K", lambda: night().get("temperature") == 4500)

configure(**{"from": hm(now + timedelta(hours=1)), "to": hm(now + timedelta(hours=3))})
wait("harmonogram poza oknem: neutralne", lambda: night().get("temperature") == 6500 and night().get("wanted") is False)

sys.exit(fail)
