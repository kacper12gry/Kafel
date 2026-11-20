#!/usr/bin/env python3
"""Klient portalu ScreenCast jak OBS/przeglądarka: CreateSession -> SelectSources(monitor) -> Start.
Wypisuje wynik każdego kroku; kod 0, gdy portal zwrócił strumień PipeWire.
Zmienne: SC_TYPES (1 = ekran, 2 = okno; domyślnie 1), SC_CURSOR (cursor_mode: 1 ukryty, 2 w obrazie – jak Discord), SC_NODE_FILE (gdzie zapisać numer węzła; /tmp/sc.node)."""
import os, sys, random
from gi.repository import Gio, GLib

bus = Gio.bus_get_sync(Gio.BusType.SESSION)
sender = bus.get_unique_name()[1:].replace(".", "_")
loop = GLib.MainLoop()
result = {}

def call(method, args, step):
    token = "kafel%d" % random.randint(0, 1 << 30)
    path = "/org/freedesktop/portal/desktop/request/%s/%s" % (sender, token)
    def on_response(conn, snd, obj, iface, sig, params):
        code, res = params.unpack()
        result[step] = (code, res)
        print(f"{step}: odpowiedź {code} {dict(res) if code == 0 else ''}", flush=True)
        loop.quit()
    sub = bus.signal_subscribe(None, "org.freedesktop.portal.Request", "Response", path, None, 0, on_response)
    a = list(args)
    a[-1]["handle_token"] = GLib.Variant("s", token)
    bus.call_sync("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.ScreenCast",
                  method, GLib.Variant(sig[method], tuple(a)), None, 0, 60000, None)
    GLib.timeout_add_seconds(int(sys.argv[1]) if len(sys.argv) > 1 else 40, lambda: (print(f"{step}: brak odpowiedzi"), loop.quit()))
    loop.run()
    bus.signal_unsubscribe(sub)
    return result.get(step, (None, None))

sig = {"CreateSession": "(a{sv})", "SelectSources": "(oa{sv})", "Start": "(osa{sv})"}
code, res = call("CreateSession", [{"session_handle_token": GLib.Variant("s", "kafelsess")}], "CreateSession")
if code != 0: sys.exit(1)
session = res["session_handle"]
code, _ = call("SelectSources", [session, {"types": GLib.Variant("u", int(os.environ.get("SC_TYPES", "1"))), "multiple": GLib.Variant("b", False),
                                        "cursor_mode": GLib.Variant("u", int(os.environ.get("SC_CURSOR", "1")))}], "SelectSources")
if code != 0: sys.exit(2)
code, res = call("Start", [session, "", {}], "Start")
if code != 0: sys.exit(3)
print("strumienie PipeWire:", res.get("streams"), flush=True)
open(os.environ.get("SC_NODE_FILE", "/tmp/sc.node"), "w").write(str(res["streams"][0][0]))
if len(sys.argv) > 2: GLib.timeout_add_seconds(int(sys.argv[2]), loop.quit); loop.run()     # sesja otwarta (odbiór klatek)
sys.exit(0)
