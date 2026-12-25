#!/usr/bin/env python3
"""Do kogo trafiają klawisze (uruchamia scripts/test-keyboard-focus.sh): ekran blokady, „Pokaż pulpit”, pusty pulpit wirtualny,
powrót do okna; do tego tytuł okna z <img …>, który ma zostać zwykłym tekstem."""
import http.server, os, subprocess, threading, time

import desktop_protocols as k
from desktop_protocols import Client, check, env, pump, shot, state, wait, win, xdo

k.DISPLAY = env["DISPLAY"] = ":83"
UNLOCK = 15                       # sekunda od startu Kafla, w której krok testu odblokowuje ekran (hasła nie da się tu sprawdzić)
fetched = []


class Web(http.server.BaseHTTPRequestHandler):
    def do_GET(self): fetched.append(self.path); self.send_response(404); self.end_headers()
    def log_message(self, *a): pass


def window(title):
    c = Client("keys", title)
    wait(lambda s: (w := win(title, s)) and w["mapped"], 8); pump(0.4)
    return c


def typed(c):
    """Klawisze, które program dostał od ostatniego pytania."""
    n = getattr(c, "seen", 0); new = [l for l in list(c.q.queue)[n:] if l.startswith("key ") and l.endswith(" 1")]
    c.seen = c.q.qsize()
    return new


def typ(text): xdo("type", "--delay", "40", text); pump(0.5)


def main():
    k.procs.append(subprocess.Popen(["Xvfb", k.DISPLAY, "-screen", "0", f"{k.SW}x{k.SH}x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    time.sleep(1)
    env["KAFEL_SELFTEST"] = f"do:unlock@{UNLOCK * 1000}"
    log = open(os.path.join(k.OUT, "kafel.log"), "w")
    k.procs.append(subprocess.Popen([os.path.join(k.BUILD, "kafel")], env=env, stdout=log, stderr=subprocess.STDOUT))
    if not wait(lambda s: s.get("screens") and s, 15): check("Kafel wystartował", False); return
    started = time.time()

    # --- ekran blokady ---
    a, b = window("pierwsze"), window("drugie")
    typ("ab"); check("klawisze trafiają do aktywnego okna", len(typed(b)) == 2 and not typed(a))
    xdo("key", "super+l"); check("zablokowany", wait(lambda s: s["locked"])); pump(0.5); typed(a); typed(b)
    xdo("key", "h"); pump(0.3)                                     # kurtyna w górę: widać pole hasła
    c = window("nowe"); b.p.kill(); wait(lambda s: not win("drugie", s)); pump(0.4)       # okno, które otwiera się, i takie, które znika
    typ("tajne"); raised = time.time(); shot("1-blokada")
    check("hasło z ekranu blokady nie trafia do żadnego programu", not typed(a) and not typed(c))
    check("zdążyliśmy przed odblokowaniem", state()["locked"], round(time.time() - started, 1))
    wait(lambda s: not s["locked"], UNLOCK); pump(0.8)
    typ("xy"); check("po odblokowaniu klawisze wracają do okna", len(typed(a)) + len(typed(c)) == 2)
    # kurtyna ekranu blokady opada pół minuty po ostatnim klawiszu; po odblokowaniu nie może już zabrać klawiatury oknu
    pump(max(0, 31.5 - (time.time() - raised)))
    typ("dwa"); check("pół minuty później klawiatura dalej w oknie", len(typed(a)) + len(typed(c)) == 3)

    # --- tytuł okna to zwykły tekst ---
    web = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Web); threading.Thread(target=web.serve_forever, daemon=True).start()
    title = f'<img src="http://127.0.0.1:{web.server_address[1]}/tytul.png">strona'
    d = window(title); xdo("mousemove", 78 + 3 * 60, k.SH - 20); pump(1.0)
    xdo("keydown", "alt"); xdo("key", "Tab"); pump(0.8); shot("2-alt-tab"); xdo("keyup", "alt"); pump(0.4)
    xdo("key", "ctrl+shift+Escape"); pump(1.0); shot("3-menedzer-zadan"); xdo("key", "Escape"); pump(0.4)
    check("obraz z tytułu okna nie jest pobierany", not fetched, fetched)
    d.p.kill(); wait(lambda s: not win(title, s)); pump(0.4)

    # --- schowane okna i pusty pulpit ---
    xdo("key", "super+d"); wait(lambda s: all(w["minimized"] for w in s["windows"])); pump(0.3); typed(a); typed(c)
    typ("abc"); check("„Pokaż pulpit”: klawisze nie trafiają do schowanych okien", not typed(a) and not typed(c))
    xdo("key", "alt+F4"); pump(0.6); check("Alt+F4 nie zamyka schowanego okna", len(state()["windows"]) == 2)
    xdo("key", "alt+Tab"); front = wait(lambda s: next((w["title"] for w in s["windows"] if not w["minimized"]), None)); pump(0.4)
    t = {"pierwsze": a, "nowe": c}.get(front, a); typed(t); typ("d"); check("Alt+Tab przywraca okno razem z klawiaturą", len(typed(t)) == 1, front)
    xdo("key", "ctrl+alt+Right"); wait(lambda s: s["workspace"] == 1); pump(0.4); typed(t)
    typ("xyz"); check("pusty pulpit wirtualny: klawisze nie trafiają do okna z poprzedniego", not typed(t))
    xdo("key", "alt+F4"); pump(0.6); check("Alt+F4 na pustym pulpicie nic nie zamyka", len(state()["windows"]) == 2)
    xdo("key", "ctrl+alt+Left"); wait(lambda s: s["workspace"] == 0); pump(0.4); typed(t)
    typ("q"); check("powrót na pulpit: klawiatura znowu w oknie", len(typed(t)) == 1)

    log.flush()
    bad = [l for l in open(log.name, errors="replace") if any(e in l for e in ("TypeError", "ReferenceError", "Cannot assign", "Binding loop", "is not a type", "Unable to assign"))]
    check("log bez błędów QML", not bad, bad[:4])


k.run_main(main)
