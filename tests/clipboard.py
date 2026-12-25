#!/usr/bin/env python3
"""Scenariusze schowka (uruchamia scripts/test-clipboard.sh). Kafel już działa (headless, KAFEL_WM_STATE).

Argumenty: plik stanu, katalog build-host, katalog roboczy.
"""
import json
import os
import subprocess
import sys
import time

STATE, BUILD, WORK = sys.argv[1:4]
TOOL = f"{BUILD}/kafel-clipboard-test"
fail = 0


def clip():
    try:
        with open(STATE) as f:
            return json.load(f).get("clipboard", {})
    except (OSError, ValueError):
        return {}


def check(desc, cond, detail=""):
    global fail
    print(("OK    " if cond else "BŁĄD  ") + desc + ("" if cond else f" ({detail})"))
    if not cond:
        fail = 1


def wait(desc, cond, timeout=6.0):
    end = time.time() + timeout
    while time.time() < end:
        if cond():
            break
        time.sleep(0.15)
    check(desc, cond(), f"historia: {clip().get('texts')}")


def copy(text, extra=()):
    r = subprocess.run([TOOL, "copy", text, "2", *extra], capture_output=True, text=True, timeout=10)
    return r.returncode == 0


def paste_now():
    """Nowe okno: co zastaje w schowku po otrzymaniu fokusu."""
    out = os.path.join(WORK, "paste.txt")
    if os.path.exists(out):
        os.remove(out)
    subprocess.run([TOOL, "target", out, "2"], timeout=10)
    try:
        with open(out) as f:
            return f.read().splitlines()[0].removeprefix("start: ")
    except (OSError, IndexError):
        return None


check("program kopiuje (wl_data_device)", copy("Ala ma kota"))
wait("tekst w historii", lambda: clip().get("texts") == ["Ala ma kota"])
got = paste_now()
check("wklejanie po zamknięciu programu, z którego skopiowano", got == "Ala ma kota", repr(got))

copy("Drugi tekst")
wait("najnowszy na górze", lambda: clip().get("texts") == ["Drugi tekst", "Ala ma kota"])
copy("Ala ma kota")
wait("ponowne skopiowanie: na górę, bez powtórki", lambda: clip().get("texts") == ["Ala ma kota", "Drugi tekst"])

# menedżer haseł: działa w tle, gdy wklejamy (hasło zostaje u niego – nie przejmujemy go)
manager = subprocess.Popen([TOOL, "copy", "tajne-haslo-123", "6", "secret"], stdout=subprocess.DEVNULL)
time.sleep(1.5)
check("hasło z menedżera haseł nie trafia do historii", "tajne-haslo-123" not in (clip().get("texts") or []), clip().get("texts"))
got = paste_now()
check("…ale wkleić się je da, póki menedżer działa", got == "tajne-haslo-123", repr(got))
manager.wait()
got = paste_now()
check("po zamknięciu menedżera hasła nie ma w schowku", got != "tajne-haslo-123", repr(got))

zolw = "Zażółć gęślą jaźń 🐢\nwiele linii"
copy(zolw)
wait("polskie znaki, emoji i wiele linii bez zmian", lambda: (clip().get("texts") or [None])[0] == zolw)
check("…i po wklejeniu też", paste_now() == "Zażółć gęślą jaźń 🐢", "pierwsza linia")

# Firefox ustawia przy jednym kopiowaniu dwa razy to samo źródło i niszczy je, gdy dostanie „cancelled”
copy("z Firefoksa", ("dwa",))
wait("to samo źródło ustawione dwa razy (Firefox): tekst w historii", lambda: (clip().get("texts") or [None])[0] == "z Firefoksa")
got = paste_now()
check("…i da się go wkleić", got == "z Firefoksa", repr(got))


# Odbiorca, który przerywa albo zwleka, nie może zatrzymać ani zakończyć pulpitu (rura mieści 64 KB, tu jest więcej)
def tool(*args):
    r = subprocess.run([TOOL, *args], capture_output=True, text=True, timeout=15)
    return r.returncode == 0, r.stdout.strip().replace("\n", ", ")


copy("@200000")
wait("duży tekst w historii", lambda: ((clip().get("texts") or [""])[0] or "").startswith("aaaa"))
ok, out = tool("late", "4")
check("program, który pyta kompozytor przed czytaniem, dostaje całość", ok and out == "odczytano 200000", out)
ok, out = tool("drop", "4")
check("program zamyka rurę bez czytania: pulpit działa dalej", ok and out == "odczytano 0", out)
ok, out = tool("tool-drop")
check("narzędzie przerywa czytanie (wl-paste | head): pulpit działa dalej", ok and out == "odczytano 10", out)
ok, out = tool("tool-copy", "@150000")
check("narzędzie kopiuje jednym write", ok, out)
ok, out = tool("late", "4")
check("…i nic z tego nie ginie", ok and out == "odczytano 150000", out)

sys.exit(fail)
