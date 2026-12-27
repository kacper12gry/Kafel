#!/usr/bin/env python3
"""Portal Settings (src/portal/settingsportal.*) na prywatnym D-Bus z prawdziwym xdg-desktop-portal i atrapą portalu KDE.
Uruchamia scripts/test-settings-portal.sh."""
import json
import os
import subprocess
import sys
import time

from gi.repository import Gio, GLib

RUN = os.environ["XDG_RUNTIME_DIR"]
CONFIG = os.path.join(os.environ["XDG_CONFIG_HOME"], "kafel", "system.json")
LOOK, KDE = "org.freedesktop.appearance", "org.kde.kdeglobals.General"
KAFEL = ("org.freedesktop.impl.portal.desktop.kafel", "/org/freedesktop/portal/desktop", "org.freedesktop.impl.portal.Settings")
PORTAL = ("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.Settings")
bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
ctx = GLib.MainContext.default()
fail = 0


def check(desc, cond, info=""):
    global fail
    print(("OK    " if cond else "BŁĄD  ") + desc + ("" if cond else f" ({info!r})"), flush=True)
    fail = fail or int(not cond)


def wait(cond, timeout=8.0):
    end = time.time() + timeout
    while not (got := cond()) and time.time() < end:
        ctx.iteration(False)
        time.sleep(0.02)
    return got


def call(target, method, sig, args):
    """Asynchronicznie, bo portal w trakcie odpowiedzi pyta też atrapę w tym procesie."""
    out = []

    def done(c, r):
        try:
            out.append(c.call_finish(r))
        except GLib.Error as e:
            out.append(e)
    bus.call(*target, method, GLib.Variant(sig, args), None, Gio.DBusCallFlags.NONE, 8000, None, done)
    wait(lambda: out, 9)
    if not out or isinstance(out[0], GLib.Error):
        raise RuntimeError(out[0].message if out else "brak odpowiedzi")
    return out[0].unpack()


def error(*a):
    try:
        call(*a)
    except RuntimeError as e:
        return str(e)
    return ""


def save(**groups):
    with open(CONFIG) as f:
        data = json.load(f)
    for g, v in groups.items():
        data.setdefault(g, {}).update(v)
    with open(CONFIG + ".nowy", "w") as f:
        json.dump(data, f)
    os.replace(CONFIG + ".nowy", CONFIG)


# atrapa portalu KDE: kłamie o wyglądzie, ma własny klucz
XML = """<node><interface name='org.freedesktop.impl.portal.Settings'>
<method name='ReadAll'><arg type='as' direction='in'/><arg type='a{sa{sv}}' direction='out'/></method>
<method name='Read'><arg type='s' direction='in'/><arg type='s' direction='in'/><arg type='v' direction='out'/></method>
<signal name='SettingChanged'><arg type='s'/><arg type='s'/><arg type='v'/></signal>
<property name='version' type='u' access='read'/></interface></node>"""
FAKE = {LOOK: {"color-scheme": GLib.Variant("u", 1), "contrast": GLib.Variant("u", 1)}, KDE: {"font": GLib.Variant("s", "Noto Sans")}}


def fake(_c, _s, _p, _i, method, args, inv):
    if method == "ReadAll":
        inv.return_value(GLib.Variant("(a{sa{sv}})", (FAKE,)))
        return
    ns, key = args.unpack()
    if key in FAKE.get(ns, {}):
        inv.return_value(GLib.Variant("(v)", (FAKE[ns][key],)))
    else:
        inv.return_dbus_error("org.freedesktop.portal.Error.NotFound", "nie ma")


bus.register_object("/org/freedesktop/portal/desktop", Gio.DBusNodeInfo.new_for_xml(XML).interfaces[0], fake, lambda *_: GLib.Variant("u", 1), None)
bus.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName",
              GLib.Variant("(su)", ("org.freedesktop.impl.portal.desktop.kde", 0)), None, 0, 3000, None)

# ---- 1. sam Kafel ----
got = call(KAFEL, "ReadAll", "(as)", ([],))[0]
check("jedna grupa z czterema ustawieniami", list(got) == [LOOK] and set(got[LOOK]) == {"color-scheme", "accent-color", "contrast", "reduced-motion"}, got)
for ask, there in (([""], True), ([LOOK], True), (["org.freedesktop.*"], True), (["org.gnome.*", LOOK], True), (["org.gnome.*"], False), (["org.freedesktop"], False),
                   (["org.free.*"], False)):
    check(f"filtr {ask}: {'jest' if there else 'pusto'}", (LOOK in call(KAFEL, "ReadAll", "(as)", (ask,))[0]) == there)
check("nieznany klucz: błąd, a nie pusta wartość", "not found" in error(KAFEL, "Read", "(ss)", (LOOK, "cos")))
check("cudza grupa: błąd", "not found" in error(KAFEL, "Read", "(ss)", ("org.gnome.desktop.interface", "font-name")))

# ---- 2. prawdziwy xdg-desktop-portal ----
with open(os.path.join(RUN, "xdp.log"), "w") as log:
    subprocess.Popen([os.environ["XDP"], "-r", "-v"], stdout=log, stderr=log)
wait(lambda: not error(PORTAL, "ReadOne", "(ss)", (LOOK, "color-scheme")), 15)


def one(key, ns=LOOK):
    return call(PORTAL, "ReadOne", "(ss)", (ns, key))[0]


changes = []
bus.signal_subscribe(PORTAL[0], PORTAL[2], "SettingChanged", PORTAL[1], None, 0, lambda *a: changes.append(a[5].unpack()))
check("jasny motyw", one("color-scheme") == 2, one("color-scheme"))
check("kolor akcentu", [round(x * 255) for x in one("accent-color")] == [0x10, 0x80, 0xff], one("accent-color"))
check("kontrast z Kafla, nie z KDE", one("contrast") == 0, one("contrast"))
check("klucze KDE dalej są", one("font", KDE) == "Noto Sans")
everything = call(PORTAL, "ReadAll", "(as)", ([],))[0]
check("wszystko naraz: też pierwszy jest Kafel", everything[LOOK]["color-scheme"] == 2 and everything[LOOK]["contrast"] == 0 and KDE in everything, everything)

# ---- 3. zmiany w Ustawieniach ----
save(appearance={"scheme": "dark"})
check("ciemny: program dostaje sygnał", wait(lambda: (LOOK, "color-scheme", 1) in changes, 5), changes)
check("…i tylko o tym, co się zmieniło", len(changes) == 1, changes)
check("…a pytanie zwraca nową wartość", one("color-scheme") == 1)
changes.clear()
save(appearance={"accent": "#ff0000"}, accessibility={"contrast": True, "reduceMotion": True})
check("akcent, kontrast i mniej animacji", wait(lambda: len(changes) == 3, 5) and (LOOK, "accent-color", (1.0, 0.0, 0.0)) in changes
      and (LOOK, "contrast", 1) in changes and (LOOK, "reduced-motion", 1) in changes, changes)
changes.clear()
save(appearance={"font": "Inny"})
wait(lambda: changes, 1.5)
check("zmiana czcionki nie wysyła nic zbędnego", not changes, changes)
# portal KDE ogłasza swoje zdanie o wyglądzie: program ma dalej wierzyć Kaflowi
bus.emit_signal(None, KAFEL[1], KAFEL[2], "SettingChanged", GLib.Variant("(ssv)", (LOOK, "contrast", GLib.Variant("u", 0))))
bus.emit_signal(None, KAFEL[1], KAFEL[2], "SettingChanged", GLib.Variant("(ssv)", (KDE, "font", GLib.Variant("s", "Nowa"))))
check("zmiana klucza KDE dochodzi", wait(lambda: (KDE, "font", "Nowa") in changes, 3), changes)
check("po sprzecznym kontraście z portalu KDE ostatnia jest wartość Kafla", wait(lambda: [c for c in changes if c[0] == LOOK][-1:] == [(LOOK, "contrast", 1)], 3), changes)
wait(lambda: False, 0.5)
check("…powtórzona raz", len([c for c in changes if c[0] == LOOK]) == 2, changes)
sys.exit(fail)
