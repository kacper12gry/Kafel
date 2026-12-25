#!/bin/bash
# Wstrzymywanie automatycznej blokady ekranu bez ekranu i bez dotykania działającego pulpitu (Kafel w trybie
# headless, prywatny D-Bus, czysty HOME): okno z zwp_idle_inhibitor_v1 (tools/idle-inhibit-test.c),
# org.freedesktop.ScreenSaver (Inhibit/UnInhibit, zniknięcie programu, Lock) i portal
# org.freedesktop.impl.portal.Inhibit. Scenariusze: tests/idle_inhibit.py (python3-gobject).
# Użycie: scripts/test-idle-inhibit.sh
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
[ -x build-host/kafel ] && [ -x build-host/kafel-idle-inhibit-test ] || { echo "uruchom scripts/build-host.sh"; exit 1; }
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kafel-idle-test.XXXXXX")" || exit 1; mkdir -p "$RUN/home/.config/kafel"; chmod 700 "$RUN"
ours() { for p in $(pgrep -u "$(id -u)"); do
             { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -q "^XDG_RUNTIME_DIR=$RUN$" && echo "$p"; done; }
trap 'kill $(ours) 2>/dev/null; sleep 1; kill -9 $(ours) 2>/dev/null; rm -rf "$RUN"' EXIT
export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_HOME="$RUN/home/.config" XDG_CONFIG_DIRS=/nonexistent
export KAFEL_SESSION=1 KAFEL_SAFE_POWER=1 QT_FORCE_STDERR_LOGGING=1 KAFEL_WM_STATE="$RUN/state.json" KAFEL_XWAYLAND=0
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS
echo '{"power": {"lockMinutes": 5}}' > "$RUN/home/.config/kafel/system.json"
dbus-run-session -- bash -c '
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software "$PWD/build-host/kafel" > "$XDG_RUNTIME_DIR/kafel.log" 2>&1 &
    K=$!
    for _ in $(seq 50); do [ -s "$KAFEL_WM_STATE" ] && break; sleep 0.2; done
    [ -s "$KAFEL_WM_STATE" ] || { echo "BŁĄD  Kafel nie wystartował"; tail "$XDG_RUNTIME_DIR/kafel.log"; exit 1; }
    export WAYLAND_DISPLAY=$(ls "$XDG_RUNTIME_DIR" | grep -m1 "^kafel-[0-9]*$")
    python3 tests/idle_inhibit.py "$KAFEL_WM_STATE" "$PWD/build-host"; rc=$?
    if grep -E "TypeError|ReferenceError|Cannot assign" "$XDG_RUNTIME_DIR/kafel.log"; then echo "BŁĄD  błędy QML w logu"; rc=1; fi
    kill $K
    exit $rc
'
