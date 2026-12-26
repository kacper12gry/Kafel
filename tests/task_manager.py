#!/usr/bin/env python3
"""Menedżer zadań (uruchamia scripts/test-task-manager.sh): prawdziwe procesy, kliknięcia w okno, wykresy."""
import os, subprocess, time

import desktop_protocols as k
from desktop_protocols import Client, check, env, pump, shot, state, wait, win, xdo

k.DISPLAY = env["DISPLAY"] = ":81"


def tasks(): return (state() or {}).get("tasks")
def click(x, y): xdo("mousemove", x, y); xdo("click", 1); pump(0.4)
def middle(r): click(r["gx"] + r["w"] // 2, r["gy"] + r["h"] // 2)
def tab(n): r = tasks()["tabs"]; click(r["gx"] + r["w"] * (2 * n + 1) // 6, r["gy"] + r["h"] // 2)


def search(text):
    r = tasks()["search"]; click(r["gx"] + r["w"] // 2, r["gy"] + r["h"] // 2)
    xdo("key", "ctrl+a"); xdo("type", "--delay", "20", text); pump(0.5)


def first():
    r = tasks()["list"]; click(r["gx"] + 60, r["gy"] + 14)
    return tasks()["picked"] or {}


def end(p):
    """Kontener widzi procesy całego komputera: „Zakończ” tylko przy zaznaczonym procesie tego testu."""
    got = tasks()["picked"] or {}
    if got.get("pid") != p.pid: check(f"zaznaczony właściwy proces ({p.pid})", False, got); raise SystemExit(1)
    middle(tasks()["end"])


def main():
    k.procs.append(subprocess.Popen(["Xvfb", k.DISPLAY, "-screen", "0", f"{k.SW}x{k.SH}x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    time.sleep(1)
    log = open(os.path.join(k.OUT, "kafel.log"), "w")
    kafel = subprocess.Popen([os.path.join(k.BUILD, "kafel")], env=env, stdout=log, stderr=subprocess.STDOUT); k.procs.append(kafel)
    if not wait(lambda s: s.get("screens") and s, 15): check("Kafel wystartował", False); return
    c = Client("keys", "okno"); opened = wait(lambda s: (w := win("okno", s)) and w["mapped"], 8); pump(0.5)
    check("okno programu otwarte", opened, list(c.q.queue)[:5])
    busy = subprocess.Popen(["sh", "-c", "while :; do :; done; : zajety"]); k.procs.append(busy)
    hard = subprocess.Popen(["sh", "-c", "trap '' TERM; while :; do sleep 0.2; done; : uparty"]); k.procs.append(hard)

    check("zamknięty: nic nie czyta", tasks() is None)
    xdo("key", "ctrl+shift+Escape")
    check("skrót otwiera", wait(lambda s: s["tasks"] and s["tasks"]["tab"] == "programs"))
    check("zużycie po chwili", wait(lambda s: s["tasks"]["samples"] >= 1 and s["tasks"]["totals"]["cpu"] > 0, 4))
    shot("1-programy")

    tab(1); check("zakładka procesów", tasks()["tab"] == "processes" and tasks()["count"] > 5, tasks())
    check("najpierw najbardziej obciążające", tasks()["sort"] == "cpu" and first().get("pid") == busy.pid, (tasks()["picked"], busy.pid)); shot("2-procesy")
    search("zajety"); check("szukanie w poleceniach", wait(lambda s: s["tasks"]["count"] == 1, 5), tasks()["count"])
    check("zaznaczony", first().get("pid") == busy.pid)
    end(busy)
    try: check("zakończony", busy.wait(3) == -15)
    except subprocess.TimeoutExpired: check("zakończony", False)
    check("znika z listy, zaznaczenie zdjęte", wait(lambda s: s["tasks"]["count"] == 0 and not s["tasks"]["picked"], 6), tasks())

    search("uparty"); check("drugi proces", first().get("pid") == hard.pid, tasks())
    end(hard); pump(0.8)
    check("prośba nie wystarczyła", hard.poll() is None and tasks()["asked"], tasks()); shot("3-wymuszenie")
    end(hard)
    try: check("wymuszony koniec", hard.wait(3) == -9)
    except subprocess.TimeoutExpired: check("wymuszony koniec", False)

    search(str(kafel.pid)); own = first(); end(kafel); pump(0.5)
    check("Kafla nie da się zakończyć", own.get("own") is False and kafel.poll() is None and not tasks()["asked"], own)
    xdo("key", "Escape"); pump(0.3)
    if tasks(): search("nic"); xdo("key", "Escape"); pump(0.3); check("Esc w polu najpierw czyści", tasks() and tasks()["count"] > 1); xdo("key", "ctrl+shift+Escape"); pump(0.3)
    check("zamknięty", tasks() is None)

    seen = c.q.qsize(); xdo("key", "a"); pump(0.5)
    check("po zamknięciu klawiatura wraca do okna", any(l.startswith("key ") for l in list(c.q.queue)[seen:]))
    xdo("key", "ctrl+shift+Escape"); pump(0.5); tab(2); check("wykresy", tasks()["tab"] == "usage")
    check("próbki przybywają", wait(lambda s: s["tasks"]["samples"] >= 5, 14), tasks()["samples"]); shot("4-wydajnosc")
    seen = c.q.qsize(); xdo("key", "b"); pump(0.3)
    check("przy otwartym klawisze nie idą do okna", not any(l.startswith("key ") for l in list(c.q.queue)[seen:]))
    xdo("key", "Escape"); pump(0.4); check("Esc zamyka", tasks() is None)

    log.flush()
    bad = [l for l in open(log.name, errors="replace") if any(e in l for e in ("TypeError", "ReferenceError", "Cannot assign", "Binding loop", "is not a type", "Unable to assign", "Unable to determine"))]
    check("log bez błędów QML", not bad, bad[:4])


k.run_main(main)
