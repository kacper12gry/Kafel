#!/bin/bash
# Test programów X11 bez ekranu: Kafel (Qt offscreen, rysowanie programowe) + xwayland-satellite + klienci X11.
# Nie rusza działającego pulpitu (prywatny D-Bus, czysty HOME, osobny XDG_RUNTIME_DIR).
# Użycie: scripts/test-xwayland.sh [WYJŚCIE.png]
#   KAFEL_XWAYLAND_SATELLITE=/ścieżka/xwayland-satellite – gdy satellite nie jest zainstalowany
#   (np. rozpakowany pakiet: dnf download xwayland-satellite && rpm2cpio *.rpm | cpio -idm)
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-xwayland-test.png}")"
[ -x build-host/kafel ] || { echo "brak build-host/kafel – uruchom scripts/build-host.sh"; exit 1; }
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kafel-xwayland-test.XXXXXX")" || exit 1; mkdir -p "$RUN/home"; chmod 700 "$RUN"
ours() { for p in $(pgrep -u "$(id -u)"); do
             { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -q "^XDG_RUNTIME_DIR=$RUN$" && echo "$p"; done; }
# tylko Kafel tego testu (po XDG_RUNTIME_DIR) – obok mogą iść inne zestawy z tym samym plikiem programu
stop_kafel() { for p in $(pgrep -u "$(id -u)" -f "^$PWD/build-host/kafel\$"); do
                   { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -qx "XDG_RUNTIME_DIR=$RUN" && kill "-$1" "$p"; done; }
stop_all() {
    # najpierw łagodnie – Kafel usuwa wtedy blokadę i gniazdo ekranu X
    stop_kafel TERM 2>/dev/null; sleep 2
    kill $(ours) 2>/dev/null; sleep 1; kill -9 $(ours) 2>/dev/null
}
trap 'stop_all; rm -rf "$RUN"' EXIT
rm -f "$OUT"
export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" KAFEL_SESSION=1 KAFEL_SAFE_POWER=1 QT_FORCE_STDERR_LOGGING=1
export KAFEL_GRAB="$OUT:9"
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS
LOG="$RUN/kafel.log"
dbus-run-session -- bash -c '
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software "$PWD/build-host/kafel" > "$XDG_RUNTIME_DIR/kafel.log" 2>&1 &
    sleep 3
    D=$(grep -o "ekran :[0-9]*" "$XDG_RUNTIME_DIR/kafel.log" | head -1 | cut -d" " -f2)
    [ -n "$D" ] || exit 1
    echo "$D" > "$XDG_RUNTIME_DIR/display"
    # programy X11 jak z Kafla: Qt przez xcb, xmessage (czysty Xlib), glxgears (OpenGL przez GLX)
    DISPLAY=$D QT_QPA_PLATFORM=xcb "$PWD/build-host/kafel-settings" >"$XDG_RUNTIME_DIR/x11-qt.log" 2>&1 &
    DISPLAY=$D xmessage -center "Program X11 w Kaflu" >"$XDG_RUNTIME_DIR/x11-xmessage.log" 2>&1 &
    command -v glxgears >/dev/null && { DISPLAY=$D timeout 6 glxgears -info >"$XDG_RUNTIME_DIR/x11-glx.log" 2>&1 & }
    sleep 8
'
D="$(cat "$RUN/display" 2>/dev/null)"
cp "$LOG" "${OUT%.png}.log"
fail=0
check() { if grep -qE "$2" "$LOG"; then echo "OK    $1"; else echo "BŁĄD  $1"; fail=1; fi; }
check "ekran X zarezerwowany (${D:-brak})"   "XWayland: ekran :[0-9]+ czeka"
check "xwayland-satellite uruchomiony"     "uruchamiam xwayland-satellite"   # satellite 0.8+ nic nie wypisuje
check "okno X11 (Qt/xcb) w Kaflu"          "okno zmapowane: kafel-settings"
check "okno X11 (Xlib) w Kaflu"            "okno zmapowane: Xmessage"
grep -qE "panicked|zakończony \(" "$LOG" && { echo "BŁĄD  satellite się zakończył:"; grep -A1 "panicked" "$LOG" | head -3; fail=1; }
if [ -s "$RUN/x11-glx.log" ]; then
    echo "      OpenGL programów X11: $(grep -m1 GL_RENDERER "$RUN/x11-glx.log" | cut -d= -f2-)"
fi
stop_all
if [ -n "$D" ] && [ -e "/tmp/.X11-unix/X${D#:}" -o -e "/tmp/.X${D#:}-lock" ]; then
    echo "BŁĄD  po zakończeniu zostały gniazdo/blokada ekranu $D"; fail=1
else
    echo "OK    po zakończeniu gniazdo i blokada ekranu X usunięte"
fi
[ -s "$OUT" ] && echo "OK    zrzut ekranu: $OUT" || { echo "BŁĄD  brak zrzutu ekranu"; fail=1; }
exit $fail
