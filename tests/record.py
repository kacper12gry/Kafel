#!/usr/bin/env python3
"""Nagrywanie ekranu z atrapą ffmpeg (uruchamia scripts/test-record.sh)."""
import glob, json, os, stat, subprocess, time

import desktop_protocols as k
from desktop_protocols import check, env, pump, shot, state, wait, win, xdo

k.DISPLAY = env["DISPLAY"] = ":85"
stubs, folder = os.path.join(k.run, "bin"), os.path.join(k.home, "Videos/Nagrania ekranu")
FAKE = '''#!/usr/bin/env python3
# zamiast filmu: opis (json) w pliku wynikowym i ostatnia klatka obok
import json, os, re, sys, threading
a = sys.argv[1:]
if a[-1] == "-" or "lavfi" in a:
    if "lavfi" not in a: sys.stdin.buffer.read()
    sys.exit(0)
if os.path.exists(os.path.join(os.path.dirname(__file__), "zepsuty")):
    sys.stdin.buffer.read(1000000); print("koder: brak pamięci", file=sys.stderr); sys.exit(1)
w, h = map(int, a[a.index("-s") + 1].split("x")); n = w * h * 3 // 2
out, frames, first, last = a[-1][5:], 0, b"", b""
while len(f := sys.stdin.buffer.read(n)) == n:
    frames += 1; first = first or f; last = f
open(out + ".first", "wb").write(first); open(out + ".last", "wb").write(last)
json.dump(dict(w=w, h=h, frames=frames, fps=int(a[a.index("-framerate") + 1]), args=a), open(out, "w"))
'''


def rec(): return state()["record"]
def click(x, y, b=1): xdo("mousemove", x, y); pump(0.15); xdo("click", b); pump(0.3)
def settled(): return wait(lambda s: s["record"]["state"] == "", 12)
def films(): return sorted(glob.glob(os.path.join(folder, "*.mp4")), key=os.path.getmtime)


def panel():
    xdo("key", "super+shift+r")
    return wait(lambda s: s["record"]["open"] and s["record"])


def go():
    """Odliczanie i pierwsza klatka."""
    return wait(lambda s: s["record"]["state"] == "recording", 8)


def stop():
    xdo("key", "super+shift+r"); settled()
    f = films()[-1]
    d = json.load(open(f)); d["file"] = f
    return d


def png(d, which, name):
    """Klatka jako obraz; zwraca funkcję jasności piksela."""
    raw = open(d["file"] + "." + which, "rb").read()
    with open(os.path.join(k.OUT, name + ".pgm"), "wb") as o: o.write(b"P5 %d %d 255\n" % (d["w"], d["h"]) + raw[:d["w"] * d["h"]])
    subprocess.run(["convert", os.path.join(k.OUT, name + ".pgm"), os.path.join(k.OUT, name + ".png")]); os.remove(os.path.join(k.OUT, name + ".pgm"))
    return raw


def main():
    k.procs.append(subprocess.Popen(["Xvfb", k.DISPLAY, "-screen", "0", f"{k.SW}x{k.SH}x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    os.makedirs(stubs); fake = os.path.join(stubs, "ffmpeg"); open(fake, "w").write(FAKE); os.chmod(fake, 0o755)
    time.sleep(1)
    env.update(PATH=stubs + ":" + os.environ["PATH"], KAFEL_RECORD_ENCODER="libx264")
    log = open(os.path.join(k.OUT, "kafel.log"), "w")
    k.procs.append(subprocess.Popen([os.path.join(k.BUILD, "kafel")], env=env, stdout=log, stderr=subprocess.STDOUT))
    if not wait(lambda s: s.get("screens") and s, 15): check("Kafel wystartował", False); return
    xdo("mousemove", 500, 400); xdo("key", "Escape"); pump(0.5)
    sock = next(f for f in os.listdir(k.run) if f.startswith("kafel-") and f[6:].isdigit())
    k.procs.append(subprocess.Popen([os.path.join(k.BUILD, "kafel-settings"), "--page", "about"], env=dict(env, QT_QPA_PLATFORM="wayland", WAYLAND_DISPLAY=sock), stdout=log, stderr=log))
    settings = k.procs[-1]
    wait(lambda s: win("Ustawienia", s), 10); pump(1)

    # cały ekran
    r = panel(); check("Super+Shift+R otwiera panel", r and r["available"] and r["kind"] == "screen", r); pump(0.4); shot("1-panel")
    xdo("key", "Return"); check("odliczanie", wait(lambda s: s["record"]["count"] == 3)); shot("2-odliczanie")
    xdo("key", "Escape"); pump(0.3); check("Esc przerywa odliczanie", rec()["count"] == 0); pump(3.2)
    check("…i nic się nie nagrywa", rec()["state"] == "" and not films())
    panel(); xdo("key", "Return"); xdo("mousemove", 40, 60)
    check("nagrywa", go()); t = time.time()
    check("…wstrzymuje blokadę i uśpienie", "Nagrywanie ekranu" in state()["idleInhibitors"])
    pump(1); xdo("mousemove", 1200, 60); pump(1.3); shot("3-zegar"); d = stop(); took = time.time() - t
    check("plik w Wideo, cały ekran", d["w"] == k.SW and d["h"] == k.SH, d)
    check("stałe 30 kl./s mimo nieruchomego ekranu", abs(d["frames"] / 30 - took) < 0.7, (d["frames"], took))
    a, b = png(d, "first", "4-pierwsza"), png(d, "last", "5-ostatnia")
    patch = lambda raw, x, y: b"".join(raw[(y + i) * d["w"] + x:(y + i) * d["w"] + x + 16] for i in range(16))
    check("kursor jest na filmie i się przesuwa", patch(a, 1200, 60) != patch(b, 1200, 60) and patch(a, 40, 60) != patch(b, 40, 60))
    check("na pierwszej klatce nie ma odliczania", a[k.SH // 2 * k.SW + k.SW // 2 - 55:][:4] == b[k.SH // 2 * k.SW + k.SW // 2 - 55:][:4])
    check("powiadomienie o pliku", state()["toasts"] >= 1)

    # przerwa przyciskiem obok zegara: jej czas nie trafia na film, zegar stoi
    panel(); xdo("key", "Return"); go(); pump(1); x = state()["traySlots"].get("recordPause", 0); click(x, k.SH - 20)
    check("przycisk przy zegarze wstrzymuje", x and wait(lambda s: s["record"]["state"] == "paused"), x); s = rec()["seconds"]; pump(2.5); shot("3-przerwa")
    check("…zegar stoi", rec()["seconds"] == s, (s, rec()["seconds"])); click(x, k.SH - 20)
    check("…i wznawia", wait(lambda s: s["record"]["state"] == "recording")); pump(1); d = stop()
    check("przerwy nie ma na filmie", 45 < d["frames"] < 105, d["frames"])
    panel(); xdo("key", "Return"); go(); pump(0.5); click(x, k.SH - 20); wait(lambda s: s["record"]["state"] == "paused"); pump(1.5); d = stop()
    check("koniec w trakcie przerwy zapisuje plik", 5 < d["frames"] < 40, d["frames"])

    # obszar
    panel(); xdo("key", "Right"); xdo("key", "Return"); check("wybór obszaru", wait(lambda s: s["picker"] == "area")); pump(0.3)
    xdo("mousemove", 300, 200); xdo("mousedown", 1); pump(0.1); xdo("mousemove", 450, 300); pump(0.1); xdo("mousemove", 701, 501); pump(0.1); xdo("mouseup", 1)
    check("…nagrywa po wyborze", go()); pump(0.6); whole = b
    # zatrzymanie zegarem na pasku
    x = state()["traySlots"].get("record", 0)
    click(x, k.SH - 20) if x else xdo("key", "super+shift+r")
    check("czerwony zegar na pasku kończy", x and settled(), x); d = json.load(open(films()[-1])); d["file"] = films()[-1]
    check("rozmiar obszaru (parzysty)", (d["w"], d["h"]) == (400, 300), (d["w"], d["h"])); area = png(d, "last", "6-obszar")
    same = sum(abs(area[y * 400 + x] - whole[(y + 200) * k.SW + x + 300]) < 6 for y in range(0, 300, 10) for x in range(0, 400, 10))
    check("…i właściwy fragment ekranu", same > 1100, same)

    # okno
    f = win("Ustawienia")["frame"]
    panel(); xdo("key", "Right"); xdo("key", "Right"); xdo("key", "Return"); check("wybór okna", wait(lambda s: s["picker"] == "window")); pump(0.3)
    click(f["gx"] + f["w"] // 2, f["gy"] + f["h"] // 2); check("…nagrywa okno", go()); w = win("Ustawienia"); pump(0.6)
    xdo("key", "super+Left"); pump(1); shot("7-okno-zwezone"); settings.terminate()
    check("zamknięcie okna kończy i zapisuje", settled()); d = json.load(open(films()[-1])); d["file"] = films()[-1]
    check("…samo okno, stały rozmiar filmu", (d["w"], d["h"]) == (w["cw"] & ~1, w["ch"] & ~1), (d["w"], d["h"], w["cw"], w["ch"])); png(d, "first", "8-okno"); png(d, "last", "9-okno-po-zmianie")

    # blokada, błąd kodera, brak ffmpeg
    panel(); xdo("key", "Return"); go(); n = len(films()); xdo("key", "super+l"); wait(lambda s: s["locked"])
    check("blokada ekranu kończy nagranie", settled() and state()["locked"] and len(films()) == n + 1)
    k.procs[1].terminate(); check("Kafel zakończony przy blokadzie", k.procs[1].wait(10) == 0)
    k.procs[1] = subprocess.Popen([os.path.join(k.BUILD, "kafel")], env=env, stdout=log, stderr=subprocess.STDOUT)
    wait(lambda s: s["locked"] is False and s.get("screens"), 15); pump(1); xdo("key", "Escape"); pump(0.3)
    open(os.path.join(stubs, "zepsuty"), "w").close(); n = len(films()); t = state()["toasts"]
    panel(); xdo("key", "Return"); wait(lambda s: s["record"]["state"] != "", 6)
    check("padnięty koder: komunikat, Kafel działa dalej", settled() and state()["toasts"] > t and len(films()) == n); shot("10-blad")
    os.remove(os.path.join(stubs, "zepsuty"))
    panel(); xdo("key", "Return"); go(); pump(0.5); n = len(films())
    k.procs[1].terminate(); check("wyjście z Kafla w trakcie: plik domknięty", k.procs[1].wait(12) == 0 and len(films()) == n + 1, len(films()))
    os.remove(fake); k.procs[1] = subprocess.Popen([os.path.join(k.BUILD, "kafel")], env=env, stdout=log, stderr=subprocess.STDOUT)
    pump(1.5); wait(lambda s: s.get("screens"), 15); pump(1); xdo("key", "Escape"); r = panel(); pump(0.4); shot("11-brak-ffmpeg")
    check("bez ffmpeg: podpowiedź zamiast nagrania", r and not r["available"]); xdo("key", "Return"); pump(0.3); check("…Enter nic nie zaczyna", rec()["open"] and rec()["count"] == 0)
    log.flush()
    bad = [l for l in open(log.name, errors="replace") if any(e in l for e in ("TypeError", "ReferenceError", "Cannot assign", "Binding loop", "is not a type", "Unable to assign"))]
    check("log bez błędów QML", not bad, bad[:4])


k.run_main(main)
