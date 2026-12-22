#!/usr/bin/env python3
"""Podstawiony BlueZ (org.bluez na magistrali systemowej maszyny testowej): woła zarejestrowanego agenta tak, jak robi to
bluetoothd przy klawiaturach i starszych urządzeniach. Polecenia z potoku /tmp/bz.cmd, odpowiedzi agenta w /tmp/bz.out.
Uruchamia scripts/test-vm.sh bluetooth; do niczego innego nie służy."""
import os
import dbus, dbus.service, dbus.mainloop.glib
from gi.repository import GLib

dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SystemBus()
DEV = dbus.ObjectPath("/org/bluez/hci0/dev_11_22_33_44_55_66")
agent = None


def log(*a):
    with open("/tmp/bz.out", "a") as f:
        print(*a, file=f)


class Manager(dbus.service.Object):
    @dbus.service.method("org.bluez.AgentManager1", in_signature="os", sender_keyword="s")
    def RegisterAgent(self, path, capability, s=None):
        global agent
        agent = dbus.Interface(bus.get_object(s, path, introspect=False), "org.bluez.Agent1")
        log("agent", capability)

    @dbus.service.method("org.bluez.AgentManager1", in_signature="o")
    def RequestDefaultAgent(self, path):
        log("default")


class Device(dbus.service.Object):
    @dbus.service.method("org.freedesktop.DBus.Properties", in_signature="ss", out_signature="v")
    def Get(self, iface, name):
        return "Klawiatura <b>K380</b>"

    @dbus.service.method("org.freedesktop.DBus.Properties", in_signature="ssv")
    def Set(self, iface, name, value):
        log("set", name, bool(value))

    @dbus.service.signal("org.freedesktop.DBus.Properties", signature="sa{sv}as")
    def PropertiesChanged(self, iface, changed, invalidated):
        pass

    @dbus.service.method("org.bluez.Device1")
    def CancelPairing(self):
        log("cancel-pairing")


def command(line):
    a = line.split()
    ok = lambda *r: log(a[0], "ok", *[str(x) for x in r])
    bad = lambda e: log(a[0], "error", e.get_dbus_name())
    h = dict(reply_handler=ok, error_handler=bad, timeout=60)
    if a[0] == "pin": agent.RequestPinCode(DEV, **h)
    elif a[0] == "passkey": agent.RequestPasskey(DEV, **h)
    elif a[0] == "service": agent.AuthorizeService(DEV, "0000110b-0000-1000-8000-00805f9b34fb", **h)
    elif a[0] == "show": agent.DisplayPasskey(DEV, dbus.UInt32(int(a[1])), dbus.UInt16(int(a[2])), **h)
    elif a[0] == "cancel": agent.Cancel(**h)
    elif a[0] == "paired": device.PropertiesChanged("org.bluez.Device1", {"Paired": True}, [])


def readable(fd, cond):
    for line in os.read(fd, 4096).decode().splitlines():
        command(line)
    return True


manager = Manager(bus, "/org/bluez")
device = Device(bus, DEV)
name = dbus.service.BusName("org.bluez", bus, do_not_queue=True)
if os.path.exists("/tmp/bz.cmd"): os.unlink("/tmp/bz.cmd")
os.mkfifo("/tmp/bz.cmd"); os.chmod("/tmp/bz.cmd", 0o666)
GLib.io_add_watch(os.open("/tmp/bz.cmd", os.O_RDWR | os.O_NONBLOCK), GLib.IO_IN, readable)
GLib.MainLoop().run()
