#!/usr/bin/env python3
"""Atrapa PackageKit i NetworkManagera na prywatnej magistrali systemowej (tests/notifications.py): dwa pakiety, w tym jedna
poprawka bezpieczeństwa. Zapisuje do pliku z argumentu, o co ją proszono."""
import sys
from gi.repository import Gio, GLib

PK, TR = "org.freedesktop.PackageKit", "/org/freedesktop/PackageKit/t"
XML = """<node><interface name="org.freedesktop.PackageKit"><method name="CreateTransaction"><arg type="o" direction="out"/></method></interface>
<interface name="org.freedesktop.PackageKit.Offline"><property name="UpdatePrepared" type="b" access="read"/><property name="UpdateTriggered" type="b" access="read"/></interface>
<interface name="org.freedesktop.PackageKit.Transaction"><method name="SetHints"><arg type="as" direction="in"/></method>
<method name="RefreshCache"><arg type="b" direction="in"/></method><method name="GetUpdates"><arg type="t" direction="in"/></method></interface>
<interface name="org.freedesktop.NetworkManager"><property name="Metered" type="u" access="read"/></interface></node>"""
bus = Gio.bus_get_sync(Gio.BusType.SYSTEM, None)
faces = {i.name: i for i in Gio.DBusNodeInfo.new_for_xml(XML).interfaces}
count = 0


def log(*a):
    with open(sys.argv[1], "a") as f: print(*a, file=f)


def call(conn, sender, path, iface, method, args, inv):
    global count
    if method == "CreateTransaction":
        count += 1
        bus.register_object(TR + str(count), faces[PK + ".Transaction"], call, None, None)
        inv.return_value(GLib.Variant("(o)", (TR + str(count),))); return
    log(method, *args.unpack()); inv.return_value(None)
    if method == "SetHints": return
    emit = lambda name, v: bus.emit_signal(sender, path, PK + ".Transaction", name, v)
    if method == "GetUpdates":
        for info, name in ((8, "openssl"), (5, "nano")): emit("Package", GLib.Variant("(uss)", (info, name + ";2;x86_64;updates", "Opis")))
    emit("Finished", GLib.Variant("(uu)", (1, 10)))


def get(conn, sender, path, iface, name):
    return GLib.Variant("u", 4) if name == "Metered" else GLib.Variant("b", False)


bus.register_object("/org/freedesktop/PackageKit", faces[PK], call, None, None)
bus.register_object("/org/freedesktop/PackageKit", faces[PK + ".Offline"], call, get, None)
bus.register_object("/org/freedesktop/NetworkManager", faces["org.freedesktop.NetworkManager"], call, get, None)
for n in (PK, "org.freedesktop.NetworkManager"): Gio.bus_own_name_on_connection(bus, n, 0, None, None)
GLib.MainLoop().run()
