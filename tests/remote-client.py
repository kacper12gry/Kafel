#!/usr/bin/env python3
"""Zdalne sterowanie jak KDE Connect (bez obrazu) albo RustDesk (argument „ekran”) – do scripts/test-vm.sh remote.
Po zgodzie wykonuje wiersze z potoku /tmp/zdalnie.fifo: „tekst …”, „klawisz SYMBOL[+SYMBOL]”, „klik X Y” (względem obrazu), „ruch DX DY”, „koniec”."""
import os
import sys
import time

from gi.repository import Gio, GLib

NAME, PATH = "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop"
REMOTE, CAST = "org.freedesktop.portal.RemoteDesktop", "org.freedesktop.portal.ScreenCast"
SYMS = {"Return": 0xff0d, "Escape": 0xff1b, "Super": 0xffeb, "Ctrl": 0xffe3, "BackSpace": 0xff08}
V, bus, loop = GLib.Variant, Gio.bus_get_sync(Gio.BusType.SESSION, None), GLib.MainLoop()
screen, n = "ekran" in sys.argv, 0


def request(api, method, sig, *args):
    global n
    n += 1
    out = []
    path = f"/org/freedesktop/portal/desktop/request/{bus.get_unique_name()[1:].replace('.', '_')}/z{n}"
    sub = bus.signal_subscribe(NAME, "org.freedesktop.portal.Request", "Response", path, None, 0, lambda *a: (out.append(a[5].unpack()), loop.quit()))
    args[-1]["handle_token"] = V("s", f"z{n}")
    bus.call_sync(NAME, PATH, api, method, V(sig, args), None, 0, 20000, None)
    timer = GLib.timeout_add_seconds(60, loop.quit)
    if not out:
        loop.run()
    GLib.source_remove(timer)
    bus.signal_unsubscribe(sub)
    return out[0] if out else (None, {})


s = request(REMOTE, "CreateSession", "(a{sv})", {"session_handle_token": V("s", "zdalna")})[1]["session_handle"]
request(REMOTE, "SelectDevices", "(oa{sv})", s, {"types": V("u", 3), "persist_mode": V("u", 2)})
if screen:
    request(CAST, "SelectSources", "(oa{sv})", s, {"types": V("u", 1), "cursor_mode": V("u", 2)})
code, res = request(REMOTE, "Start", "(osa{sv})", s, "", {})
print("start:", code, res, flush=True)
if code:
    sys.exit(1)
stream = res["streams"][0][0] if res.get("streams") else 0


def notify(name, sig, *args):
    try:
        bus.call_sync(NAME, PATH, REMOTE, "Notify" + name, V("(oa{sv}" + sig + ")", (s, {}, *args)), None, 0, 4000, None)
    except GLib.Error as e:
        print("odmowa:", e.message, flush=True)


def sym(c, down):
    notify("KeyboardKeysym", "iu", c, down)
    time.sleep(0.03)


def keysym(ch):
    latin2 = {"ą": 0x1b1, "ć": 0x1e6, "ę": 0x1ea, "ł": 0x1b3, "ń": 0x1f1, "ś": 0x1b6, "ź": 0x1bc, "ż": 0x1bf}
    return latin2.get(ch) or (ord(ch) if ord(ch) < 0x100 else 0x1000000 + ord(ch))


while True:
    with open("/tmp/zdalnie.fifo") as f:
        for line in f:
            what, _, rest = line.rstrip("\n").partition(" ")
            if what == "tekst":
                for ch in rest:
                    sym(keysym(ch), 1)
                    sym(keysym(ch), 0)
            elif what == "klawisz":
                codes = [SYMS.get(k) or ord(k) for k in rest.split("+")]
                for c in codes:
                    sym(c, 1)
                for c in reversed(codes):
                    sym(c, 0)
            elif what == "klik":
                x, y = map(float, rest.split())
                notify("PointerMotionAbsolute", "udd", stream, x, y)
                time.sleep(0.1)
                notify("PointerButton", "iu", 0x110, 1)
                time.sleep(0.05)
                notify("PointerButton", "iu", 0x110, 0)
            elif what == "ruch":
                notify("PointerMotion", "dd", *map(float, rest.split()))
            elif what == "koniec":
                sys.exit(0)
            print("zrobione:", line.strip(), flush=True)
