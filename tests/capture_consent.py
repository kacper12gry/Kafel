#!/usr/bin/env python3
"""Nagrywanie ekranu spoza portalu – wlr-screencopy: grim, wf-recorder (uruchamia scripts/test-capture-consent.sh). Domyślnie
odmowa; po włączeniu w Ustawieniach pytanie z nazwą programu, a zgoda tylko dla niego i tylko do przerwy w nagrywaniu."""
import json, os, shutil, subprocess, time

import desktop_protocols as k
from desktop_protocols import check, env, pump, shot, state, wait, xdo

k.DISPLAY = env["DISPLAY"] = ":82"


def capture(name, frames=1):
    """Program testowy pod inną nazwą – Kafel ma go traktować jak osobny program."""
    path = os.path.join(k.run, name)
    if not os.path.exists(path): shutil.copy2(os.path.join(k.BUILD, "kafel-screencopy-test"), path)
    sock = next(n for n in os.listdir(k.run) if n.startswith("kafel-") and not n.endswith(".lock") and "." not in n)
    out = path + ".ppm"
    if os.path.exists(out): os.remove(out)
    e = dict(env, WAYLAND_DISPLAY=sock); e.pop("DISPLAY", None)
    p = subprocess.Popen([path, out, str(frames), "damage"], env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    k.procs.append(p); p.out = out
    return p


def done(p, timeout=5.0):
    """Kod wyjścia: 0 = ma obraz, 2 = odmowa, None = dalej czeka."""
    wait(lambda s: p.poll() is not None, timeout)
    return p.poll()


def asked(name): return wait(lambda s: s["consent"]["shown"] and s["consent"]["app"] == name, 3)


def allow():
    r = state().get("consent", {}).get("rect") or {"gx": (k.SW - 460) // 2, "gy": round(k.SH * 0.28), "h": 226}
    xdo("mousemove", r["gx"] + 60, r["gy"] + r["h"] - 38); pump(0.2); xdo("click", 1); pump(0.3)


def main():
    k.procs.append(subprocess.Popen(["Xvfb", k.DISPLAY, "-screen", "0", f"{k.SW}x{k.SH}x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    time.sleep(1)
    log = open(os.path.join(k.OUT, "kafel.log"), "w")
    k.procs.append(subprocess.Popen([os.path.join(k.BUILD, "kafel")], env=env, stdout=log, stderr=subprocess.STDOUT))
    if not wait(lambda s: s.get("screens") and s, 15): check("Kafel wystartował", False); return
    pump(1)

    # --- domyślnie wyłączone ---
    p = capture("nagrywarka")
    check("domyślnie program spoza portalu nie dostaje obrazu", done(p) == 2 and not os.path.exists(p.out), p.poll())
    named = lambda s: sum("nagrywarka" in t for t in s["toastTexts"])
    check("powiadomienie mówi, który program próbował", wait(named, 3))
    for _ in range(4): done(capture("nagrywarka"))
    pump(0.5); check("program, który próbuje w kółko, nie zasypuje powiadomieniami", named(state()) == 1, named(state()))

    # --- włączone w Ustawieniach ---
    config = os.path.join(k.home, ".config/kafel/system.json")
    data = json.load(open(config)) if os.path.exists(config) else {}
    data["screencast"] = {"allowAny": True}
    os.makedirs(os.path.dirname(config), exist_ok=True)
    with open(config + ".nowy", "w") as f: json.dump(data, f)
    os.replace(config + ".nowy", config); pump(1.5)
    a = capture("nagrywarka", 1000000); pump(1)
    check("pytanie podaje nazwę programu", asked("nagrywarka")); shot("1-pytanie")
    check("przed odpowiedzią program nic nie dostaje", a.poll() is None and not state().get("sharing", {}).get("on"), a.poll())
    allow()
    check("po zgodzie nagrywa, a wskaźnik w zasobniku zna jego nazwę", wait(lambda s: s["sharing"]["on"] and s["sharing"]["by"] == "nagrywarka", 3), state().get("sharing"))
    b = capture("podglad"); pump(1.5)
    check("zgoda nie przechodzi na inny program", b.poll() is None and not os.path.exists(b.out), b.poll())
    check("inny program ma własne pytanie", asked("podglad")); shot("2-drugie-pytanie")
    xdo("key", "Escape")
    check("odmowa dotyczy tylko jego", done(b) == 2 and a.poll() is None, (b.poll(), a.poll()))
    a.kill(); pump(7.5)

    # --- po przerwie, dwa programy naraz ---
    a = capture("nagrywarka")
    check("po przerwie w nagrywaniu Kafel pyta od nowa", asked("nagrywarka") and a.poll() is None, a.poll())
    b = capture("podglad"); pump(0.5); allow()
    check("pierwszy program dostaje obraz", done(a) == 0 and os.path.getsize(a.out) > 3 * k.SW * 400, a.poll())
    check("drugi czeka na swoje pytanie", asked("podglad") and b.poll() is None, b.poll())
    allow(); check("i po zgodzie też dostaje obraz", done(b) == 0, b.poll())

    log.flush()
    bad = [l for l in open(log.name, errors="replace") if any(e in l for e in ("TypeError", "ReferenceError", "Cannot assign", "Binding loop", "is not a type", "Unable to assign"))]
    check("log bez błędów QML", not bad, bad[:4])


k.run_main(main)
