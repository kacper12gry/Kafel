#!/usr/bin/env python3
"""Portal RemoteDesktop przez prawdziwy xdg-desktop-portal, jak KDE Connect (sama mysz i klawiatura).
Uruchamia scripts/test-remote-desktop.sh; Kafel bez KMS zapisuje zdarzenia do pliku KAFEL_TEST_REMOTE, a zgodę daje KAFEL_SCREENCAST_AUTO=control."""
import ctypes
import json
import os
import socket
import struct
import subprocess
import sys
import time

from gi.repository import Gio, GLib

RUN, LOG = os.environ["XDG_RUNTIME_DIR"], os.environ["KAFEL_TEST_REMOTE"]
CONFIG = os.path.join(os.environ["XDG_CONFIG_HOME"], "kafel", "system.json")
NAME, PATH, API = "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.RemoteDesktop"
bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
ctx = GLib.MainContext.default()
fail = count = 0
V = GLib.Variant


def check(desc, cond, info=""):
    global fail
    print(("OK    " if cond else "BŁĄD  ") + desc + ("" if cond else f" ({info!r})"), flush=True)
    fail = fail or int(not cond)


def wait(cond, timeout=6.0):
    end = time.time() + timeout
    while not (got := cond()) and time.time() < end:
        ctx.iteration(False)
        time.sleep(0.02)
    return got


def request(method, sig, *args, api=API):
    """Metoda z odpowiedzią przez org.freedesktop.portal.Request; ostatni słownik to opcje."""
    global count
    count += 1
    token, out = f"t{count}", []
    path = f"/org/freedesktop/portal/desktop/request/{bus.get_unique_name()[1:].replace('.', '_')}/{token}"
    sub = bus.signal_subscribe(NAME, "org.freedesktop.portal.Request", "Response", path, None, 0, lambda *a: out.append(a[5].unpack()))
    next(a for a in reversed(args) if isinstance(a, dict))["handle_token"] = V("s", token)
    bus.call_sync(NAME, PATH, api, method, V(sig, args), None, 0, 8000, None)
    wait(lambda: out)
    bus.signal_unsubscribe(sub)
    return out[0] if out else (None, {})


def session(types=3, token=None, persist=2):
    s = request("CreateSession", "(a{sv})", {"session_handle_token": V("s", f"s{count}")})[1]["session_handle"]
    options = {"types": V("u", types), "persist_mode": V("u", persist)}
    if token:
        options["restore_token"] = V("s", token)
    request("SelectDevices", "(oa{sv})", s, options)
    return s, request("Start", "(osa{sv})", s, "", {})


def notify(name, sig, s, *args):
    try:
        bus.call_sync(NAME, PATH, API, "Notify" + name, V("(oa{sv}" + sig + ")", (s, {}, *args)), None, 0, 4000, None)
    except GLib.Error as e:
        return e.message
    return ""


def close(s):
    bus.call_sync(NAME, s, "org.freedesktop.portal.Session", "Close", None, None, 0, 4000, None)


def lines():
    try:
        with open(LOG) as f:
            return f.read().split("\n")[:-1]
    except OSError:
        return []


def expect(desc, *want):
    start = expect.at
    check(desc, wait(lambda: lines()[start:] == list(want), 3), lines()[start:])
    expect.at = len(lines())


expect.at = 0


def grants():
    with open(CONFIG) as f:
        return json.load(f).get("remoteControl", {})


def state():
    try:
        with open(os.environ["KAFEL_WM_STATE"]) as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


subprocess.Popen([os.environ["XDP"], "-r"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def types():
    try:
        return bus.call_sync(NAME, PATH, "org.freedesktop.DBus.Properties", "Get", V("(ss)", (API, "AvailableDeviceTypes")), None, 0, 3000, None).unpack()[0]
    except GLib.Error:
        return None


check("portal ogłasza klawiaturę i mysz", wait(types, 15) == 3, types())

# ---- zgoda, zdarzenia ----
s, (code, res) = session()
check("zgoda na oba urządzenia, z tokenem na później", code == 0 and res.get("devices") == 3 and res.get("restore_token"), (code, res))
check("zgoda zapisana w Ustawieniach", len(grants()) == 1, grants())
token = res.get("restore_token")
notify("PointerMotion", "dd", s, 5.0, -3.5)
notify("PointerButton", "iu", s, 0x110, 1)
notify("PointerButton", "iu", s, 0x110, 1)
notify("PointerButton", "iu", s, 0x110, 0)
notify("PointerButton", "iu", s, 0x110, 0)
expect("ruch i kliknięcie, powtórzenia pominięte", "move 5 -3.5", "button 272 1", "button 272 0")
notify("PointerAxis", "dd", s, 0.0, 12.0)
notify("PointerAxisDiscrete", "ui", s, 0, -2)
expect("przewijanie", "scroll 0 12 0", "wheel 0 -240")
notify("KeyboardKeysym", "iu", s, ord("a"), 1)
notify("KeyboardKeysym", "iu", s, ord("a"), 0)
notify("KeyboardKeysym", "iu", s, ord("A"), 1)
notify("KeyboardKeysym", "iu", s, ord("A"), 0)
expect("znak z Shiftem", "key 30 1", "key 30 0", "key 42 1", "key 30 1", "key 42 0", "key 30 0")
check("wskaźnik zdalnego sterowania", wait(lambda: len(state().get("controllers", [])) == 1, 3), state().get("controllers"))

# ---- koniec sesji ----
notify("KeyboardKeycode", "iu", s, 29, 1)
notify("PointerButton", "iu", s, 0x111, 1)
expect("trzymane: Ctrl i prawy przycisk", "key 29 1", "button 273 1")
close(s)
expect("koniec sesji puszcza trzymane klawisze i przyciski", "key 29 0", "button 273 0")
check("po zamknięciu sesji nic nie przechodzi", notify("PointerMotion", "dd", s, 1.0, 1.0) != "")
check("wskaźnik zgasł", wait(lambda: state().get("controllers") == [], 3), state().get("controllers"))

# ---- zapamiętana zgoda (KAFEL_SCREENCAST_AUTO starczyło na jedno pytanie) ----
s, (code, res) = session(token=token)
check("z tokenem bez pytania", code == 0 and res.get("devices") == 3, (code, res))
notify("PointerMotion", "dd", s, 1.0, 0.0)
expect("…i działa", "move 1 0")
closed = []
bus.signal_subscribe(NAME, "org.freedesktop.portal.Session", "Closed", s, None, 0, lambda *a: closed.append(1))
with open(CONFIG) as f:
    conf = json.load(f)
conf["remoteControl"] = {}
with open(CONFIG + ".n", "w") as f:
    json.dump(conf, f)
os.replace(CONFIG + ".n", CONFIG)
check("zgoda cofnięta w Ustawieniach kończy sesję", wait(lambda: closed, 5))
notify("PointerMotion", "dd", s, 9.0, 9.0)
expect("…i nic już nie przechodzi")

# ---- ConnectToEIS: prawdziwe libei jako program ----
E = ctypes.CDLL("libei.so.1")
for name in ("new_sender", "new_receiver", "get_event", "event_get_seat", "event_get_device", "device_keyboard_get_keymap", "device_get_name", "device_get_region",
             "region_get_mapping_id", "device_ref"):
    getattr(E, "ei_" + name).restype = ctypes.c_void_p
E.ei_now.restype = ctypes.c_uint64
P, D, U = ctypes.c_void_p, ctypes.c_double, ctypes.c_uint64
CONNECT, DISCONNECT, SEAT, DEVICE, REMOVED, RESUMED = 1, 2, 3, 5, 6, 8
POINTER, ABSOLUTE, KEYBOARD, SCROLL, BUTTON, TEXT = 1, 2, 4, 16, 32, 64


def connect(s):
    """Wprost do Kafla: portal pozwala na jedno połączenie na sesję."""
    return bus.call_with_unix_fd_list_sync("org.freedesktop.impl.portal.desktop.kafel", PATH, "org.freedesktop.impl.portal.RemoteDesktop", "ConnectToEIS",
                                           V("(osa{sv})", (s, "", {})), None, 0, 4000, None, None)


class Ei:
    def __init__(self, s, direct=False, api=API, receiver=False):
        reply, fds = connect(s) if direct else bus.call_with_unix_fd_list_sync(NAME, PATH, api, "ConnectToEIS", V("(oa{sv})", (s, {})), None, 0, 4000, None, None)
        self.ei, self.events, self.devices = P(E.ei_new_receiver(None) if receiver else E.ei_new_sender(None)), [], []
        self.receiver = receiver
        E.ei_configure_name(self.ei, b"test")
        E.ei_setup_backend_fd(self.ei, fds.get(reply.unpack()[0]))

    def pump(self):
        E.ei_dispatch(self.ei)
        while e := E.ei_get_event(self.ei):
            e = P(e)
            kind = E.ei_event_get_type(e)
            self.events.append(kind)
            if kind == SEAT:
                E.ei_seat_bind_capabilities(P(E.ei_event_get_seat(e)), KEYBOARD, TEXT, POINTER, ABSOLUTE, BUTTON, SCROLL, None)
            elif kind == RESUMED:
                self.devices.append(P(E.ei_device_ref(P(E.ei_event_get_device(e)))))
                if not self.receiver:
                    E.ei_device_start_emulating(self.devices[-1], 1)
            elif kind == REMOVED:
                gone = E.ei_event_get_device(e)
                self.devices = [d for d in self.devices if d.value != gone]
            E.ei_event_unref(e)
        return True

    def device(self, cap):
        return next((d for d in self.devices if E.ei_device_has_capability(d, cap)), None)

    def frame(self, d):
        E.ei_device_frame(d, U(E.ei_now(self.ei)))
        E.ei_dispatch(self.ei)


s, (code, res) = session(persist=0)
check("nowa zgoda do EI", code == 0, code)
ei = Ei(s)
check("libei: połączenie, mysz i klawiatura gotowe", wait(lambda: ei.pump() and len(ei.devices) == 2 and CONNECT in ei.events, 5), ei.events)
mouse, keys = ei.device(POINTER), ei.device(KEYBOARD)
check("mysz ma przyciski, przewijanie i położenie, klawiatura tekst",
      all(E.ei_device_has_capability(mouse, c) for c in (BUTTON, SCROLL, ABSOLUTE)) and E.ei_device_has_capability(keys, TEXT))
keymap = P(E.ei_device_keyboard_get_keymap(keys))
size = E.ei_keymap_get_size(keymap)
text = os.pread(E.ei_keymap_get_fd(keymap), size, 0)
check("mapa klawiszy z polskimi znakami", text.startswith(b"xkb_keymap") and (b"aogonek" in text or b"0x1b1" in text) and text.endswith(b"\0"), (size, text[:40], text[-10:], text.count(b"ogonek")))
region = P(E.ei_device_get_region(mouse, ctypes.c_size_t(0)))
check("obszar ekranu z nazwą", E.ei_region_get_width(region) > 0 and E.ei_region_get_mapping_id(region))
E.ei_device_pointer_motion(mouse, D(4), D(-2.5))
E.ei_dispatch(ei.ei)
time.sleep(0.2)
expect("ruch czeka na koniec ramki")
E.ei_device_button_button(mouse, 0x110, True)
ei.frame(mouse)
E.ei_device_button_button(mouse, 0x110, False)
E.ei_device_scroll_delta(mouse, D(0), D(7))
ei.frame(mouse)
E.ei_device_scroll_discrete(mouse, 0, 120)
ei.frame(mouse)
E.ei_device_pointer_motion_absolute(mouse, D(30), D(40))
ei.frame(mouse)
expect("mysz przez EI", "move 4 -2.5", "button 272 1", "button 272 0", "scroll 0 7 0", "wheel 0 120", "to 30 40")
E.ei_device_text_utf8(keys, b"aA")
ei.frame(keys)
expect("tekst przez EI", "key 30 1", "key 30 0", "key 42 1", "key 30 1", "key 42 0", "key 30 0")
E.ei_device_keyboard_key(keys, 29, True)
ei.frame(keys)
expect("Ctrl trzymany", "key 29 1")
E.ei_unref(ei.ei)
expect("rozłączenie programu puszcza klawisze", "key 29 0")

# zepsute i złośliwe wiadomości: połączenie się kończy, Kafel działa dalej
def raw(data):
    reply, fds = connect(s)
    with socket.socket(fileno=fds.get(reply.unpack()[0])) as k:
        k.settimeout(3)
        try:
            k.sendall(data)
            while k.recv(4096):
                pass
            return True
        except ConnectionError:
            return True
        except OSError:
            return False


def msg(obj, op, body=b""):
    return struct.pack("=QII", obj, 16 + len(body), op) + body


HELLO = msg(0, 0, struct.pack("=I", 1))
bad = {"zła długość": struct.pack("=QII", 0, 3, 0), "ogromna długość": struct.pack("=QII", 0, 0xfffffff0, 0), "bez powitania": msg(0, 1),
       "napis dłuższy niż wiadomość": HELLO + msg(0, 3, struct.pack("=I", 0xffffffff)), "odbiorca zamiast nadawcy": HELLO + msg(0, 1),
       "nieznany obiekt": HELLO + msg(77, 1), "śmieci": bytes(range(256)) * 20}
wrong = [k for k, data in bad.items() if not raw(data)]
check("błędne wiadomości kończą połączenie", not wrong, wrong)
ei = Ei(s, direct=True)
check("po nich zwykły program dalej się łączy", wait(lambda: ei.pump() and len(ei.devices) == 2, 5), ei.events)
close(s)
check("koniec sesji rozłącza program", wait(lambda: ei.pump() and DISCONNECT in ei.events, 4), ei.events)

# ---- InputCapture: wspólna mysz i klawiatura (samo przejęcie: scripts/test-vm.sh capture) ----
CAPTURE = "org.freedesktop.portal.InputCapture"


def capture(token):
    return bus.call_sync(NAME, PATH, CAPTURE, "CreateSession2", V("(a{sv})", ({"session_handle_token": V("s", token)},)), None, 0, 4000, None).unpack()[0]["session_handle"]


def barriers(s, zone_set, *lines):
    items = [{"barrier_id": V("u", i + 1), "position": V("(iiii)", line)} for i, line in enumerate(lines)]
    return request("SetPointerBarriers", "(oa{sv}aa{sv}u)", s, {}, items, zone_set, api=CAPTURE)


s = capture("przejmij")
code, res = request("Start", "(osa{sv})", s, "", {"capabilities": V("u", 3), "persist_mode": V("u", 2)}, api=CAPTURE)
check("InputCapture: zgoda na mysz i klawiaturę", code == 0 and res.get("capabilities") == 3, (code, res))
check("zgoda zapisana osobno od zdalnego sterowania", [g.get("capture") for g in grants().values()].count(True) == 1, grants())
code, res = request("GetZones", "(oa{sv})", s, {}, api=CAPTURE)
w, h, x, y = res["zones"][0] if res.get("zones") else (0, 0, 0, 0)
check("obszary ekranów", code == 0 and len(res["zones"]) == 1 and w and h, res)
code, bad = barriers(s, res["zone_set"], (x + w, y, x + w, y + h - 1), (x, y, x, y + h - 1), (x, y, x + w - 1, y), (x + 50, y, x + 50, y + h - 1),
                     (x, y, x + w, y + h), (x + w, y, x + w, y + h + 500))
check("bariery tylko na krawędziach ekranu", code == 0 and sorted(bad["failed_barriers"]) == [4, 5, 6], bad)
code, bad = barriers(s, res["zone_set"] + 7, (x, y, x, y + h - 1))
check("nieaktualne obszary odrzucone", code != 0 or bad["failed_barriers"] == [1], (code, bad))
barriers(s, res["zone_set"], (x + w, y, x + w, y + h - 1))
ei = Ei(s, api=CAPTURE, receiver=True)
check("libei jako odbiorca: mysz i klawiatura", wait(lambda: ei.pump() and len(ei.devices) == 2, 5), ei.events)
bus.call_sync(NAME, PATH, CAPTURE, "Enable", V("(oa{sv})", (s, {})), None, 0, 4000, None)
check("program z barierami widać w pasku", wait(lambda: len(state().get("capture", {}).get("programs", [])) == 1, 4), state().get("capture"))
at = len(lines())
try:
    bus.call_with_unix_fd_list_sync("org.freedesktop.impl.portal.desktop.kafel", PATH, "org.freedesktop.impl.portal.RemoteDesktop", "ConnectToEIS", V("(osa{sv})", (s, "", {})), None, 0, 4000, None, None)
    check("ta zgoda nie daje sterowania", False)
except GLib.Error:
    check("ta zgoda nie daje sterowania", True)
close(s)
check("koniec sesji: rozłączony, bariery zdjęte", wait(lambda: ei.pump() and DISCONNECT in ei.events and state()["capture"]["programs"] == [], 4), state().get("capture"))

# ---- bez zgody ----
out = []
bus.signal_subscribe(NAME, "org.freedesktop.portal.Request", "Response", None, None, 0, lambda *a: out.append(a[5].unpack()))
s = request("CreateSession", "(a{sv})", {"session_handle_token": V("s", "pyta")})[1]["session_handle"]
request("SelectDevices", "(oa{sv})", s, {"types": V("u", 3), "restore_token": V("s", token), "persist_mode": V("u", 2)})
out.clear()
bus.call_sync(NAME, PATH, API, "Start", V("(osa{sv})", (s, "", {})), None, 0, 4000, None)
check("bez zapamiętanej zgody: okno pytania", wait(lambda: state().get("share", {}).get("open") and state()["share"]["control"], 5), state().get("share"))
notify("PointerMotion", "dd", s, 9.0, 9.0)
notify("KeyboardKeycode", "iu", s, 28, 1)
expect("przed zgodą mysz i klawiatura nie działają (nie da się samemu zatwierdzić)")
check("portal dalej czeka na odpowiedź", not out, out)
close(s)
check("wycofane pytanie znika", wait(lambda: not state()["share"]["open"], 5), state().get("share"))
sys.exit(fail)
