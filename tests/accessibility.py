#!/usr/bin/env python3
"""Ustawienia i programy z Kafel-Pliki oczami czytnika ekranu (uruchamia scripts/test-accessibility.sh w kontenerze, prywatny D-Bus): każda strona przez
AT-SPI – kontrolka, na którą da się wejść klawiszem Tab, musi mieć nazwę i rolę; fokus po Tab, wartości i naciśnięcie z czytnika."""
import json, os, re, shutil, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "build", "kafel-settings")
run = tempfile.mkdtemp(prefix="kafel-a11y-", dir="/var/tmp"); os.chmod(run, 0o700)
os.environ.update(DISPLAY=":81", XDG_RUNTIME_DIR=run, HOME=run + "/home", LANG="pl_PL.UTF-8", LC_ALL="C.UTF-8", QT_QPA_PLATFORM="xcb",
                  QT_LINUX_ACCESSIBILITY_ALWAYS_ON="1", KAFEL_SAFE_POWER="1", LIBGL_ALWAYS_SOFTWARE="1")
os.environ.pop("WAYLAND_DISPLAY", None)
os.makedirs(run + "/home/.config/kafel")
cfg = run + "/home/.config/kafel/system.json"
json.dump({"language": "pl"}, open(cfg, "w"))
procs, failed, passed = [], [], 0


def check(name, ok, detail=""):
    global passed
    if ok: passed += 1; print(f"OK    {name}")
    else: failed.append(name); print(f"BŁĄD  {name}  {detail}")


def main():
    procs.append(subprocess.Popen(["Xvfb", ":81", "-screen", "0", "1100x800x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    procs.append(subprocess.Popen(["/usr/libexec/at-spi-bus-launcher", "--launch-immediately"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
    time.sleep(1)
    import gi
    gi.require_version("Atspi", "2.0")
    from gi.repository import Atspi, GLib
    Atspi.init()
    st = Atspi.StateType

    def app(pid):
        desk = Atspi.get_desktop(0)
        for i in range(desk.get_child_count()):
            a = desk.get_child_at_index(i)
            try:
                if a and a.get_process_id() == pid: return a
            except GLib.Error: pass

    def walk(n, depth=0):
        if n is None or depth > 60: return
        yield n
        for i in range(n.get_child_count()):
            yield from walk(n.get_child_at_index(i), depth + 1)

    def nodes(pid):
        a = app(pid)
        out = []
        for n in walk(a) if a else []:
            try:
                n.clear_cache()
                s = n.get_state_set()
                out.append(dict(n=n, role=n.get_role_name(), name=n.get_name() or "", focusable=s.contains(st.FOCUSABLE), focused=s.contains(st.FOCUSED),
                                shown=s.contains(st.SHOWING), checked=s.contains(st.CHECKED)))
            except GLib.Error: pass         # zniknęło w trakcie czytania
        return out

    def until(f, t=5):
        end = time.time() + t
        while True:
            r = f()
            if r or time.time() > end: return r
            time.sleep(0.15)

    pages = re.findall(r'\{ id: "(\w+)",\s+label:', open(os.path.join(ROOT, "qml/settings/SettingsMain.qml")).read())
    if len(sys.argv) > 1: pages = sys.argv[1].split(",")
    start = lambda page: subprocess.Popen([BIN, "--page", page], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for k in range(0, len(pages), 4):               # po cztery naraz
        group = [(p, start(p)) for p in pages[k:k + 4]]; procs.extend(x for _, x in group)
        for page, proc in group:
            last = [0]
            def settled():                          # strona wczytana: liczba elementów przestała rosnąć
                n, old = len(nodes(proc.pid)), last[0]; last[0] = n
                return n > 15 and n == old
            until(settled, 10); all_ = nodes(proc.pid)
            bad = sorted({(x["role"], x["n"].get_description() or "") for x in all_ if x["focusable"] and x["shown"] and not x["name"] and x["role"] not in ("frame", "application")})
            check(f"{page}: wszystko ma nazwę ({sum(x['focusable'] for x in all_)} kontrolek)", len(all_) > 15 and not bad, bad or len(all_))
        for _, proc in group: proc.terminate(); proc.wait(5)

    # programy z Kafel-Pliki (zbudowane w kontenerze); bez nich ta część odpada
    other = os.path.join(ROOT, "..", "Kafel-Pliki", "build")
    if os.path.exists(other + "/kafel-edytor") and len(sys.argv) < 2:
        docs = run + "/home/Dokumenty"; os.makedirs(docs + "/Projekt")
        open(docs + "/Umowa.txt", "w").write("tekst\n"); open(docs + "/Notatki.txt", "w").write("a\n")
        shutil.copy(os.path.join(ROOT, "docs/zrzuty", sorted(f for f in os.listdir(os.path.join(ROOT, "docs/zrzuty")) if f.endswith(".png"))[0]), docs + "/Obraz.png")
        group = [(n, subprocess.Popen([f"{other}/{n}", *a], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL), want) for n, a, want in
                 (("kafel-pliki", [docs], "Projekt, katalog"), ("kafel-zdjecia", [docs + "/Obraz.png"], "Do kosza"), ("kafel-edytor", [docs + "/Umowa.txt", docs + "/Notatki.txt"], "Umowa.txt"))]
        procs.extend(x for _, x, _ in group)
        for name, proc, want in group:
            until(lambda: any(x["name"] == want for x in nodes(proc.pid)), 8); all_ = nodes(proc.pid)
            bad = sorted({(x["role"], x["n"].get_description() or "") for x in all_ if x["focusable"] and x["shown"] and not x["name"] and x["role"] not in ("frame", "application")})
            check(f"{name}: wszystko ma nazwę ({sum(x['focusable'] for x in all_)} kontrolek)", any(x["name"] == want for x in all_) and not bad, bad or [x["name"] for x in all_][:40])
        for _, proc, _ in group: proc.terminate(); proc.wait(12)

    # obsługa: fokus, przełącznik naciśnięty z czytnika, stan po zmianie
    p = start("accessibility"); procs.append(p)
    find = lambda role, name: next((x for x in nodes(p.pid) if x["role"] == role and x["name"].startswith(name)), None)
    sw = until(lambda: find("check box", "Mniej animacji") or find("check box", "Ogranicz"), 8)
    boxes = [x["name"] for x in nodes(p.pid) if x["role"] == "check box"]
    check("przełączniki mają nazwy swoich wierszy", len(boxes) >= 2 and len(set(boxes)) == len(boxes), boxes)
    name = "Mniej animacji"; before = find("check box", name)["checked"]
    find("check box", name)["n"].do_action(0)
    check(f"„{name}” przełączone z czytnika", until(lambda: find("check box", name)["checked"] != before), before)
    subprocess.run("xdotool search --onlyvisible --name Ustawienia windowfocus --sync", shell=True)       # bez menedżera okien nikt go nie daje
    seen = []
    for _ in range(6):
        subprocess.run(["xdotool", "key", "Tab"]); time.sleep(0.25)
        f = [x for x in nodes(p.pid) if x["focused"] and x["role"] != "frame"]
        seen.append((f[-1]["role"], f[-1]["name"]) if f else None)
    check("fokus po Tab widać w czytniku", all(seen) and len(set(seen)) >= 4 and all(s[1] for s in seen), seen)


try:
    main()
except Exception:
    import traceback; traceback.print_exc(); failed.append("wyjątek")
finally:
    for x in reversed(procs):
        if x.poll() is None: x.terminate()
    time.sleep(0.3)
    shutil.rmtree(run, ignore_errors=True)
    print(f"\nwynik: {passed} OK, {len(failed)} BŁĄD")
    sys.exit(1 if failed else 0)
