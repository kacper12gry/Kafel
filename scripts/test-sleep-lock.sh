#!/bin/bash
# Blokada ekranu przed uśpieniem (src/sessionevents.*) bez usypiania komputera: Kafel headless, a zamiast
# systemowej magistrali D-Bus – prywatna z atrapą logind (tests/sleep_lock.py).
# Użycie: scripts/test-sleep-lock.sh
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
[ -x build-host/kafel ] || { echo "uruchom scripts/build-host.sh"; exit 1; }
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kafel-sleep-test.XXXXXX")" || exit 1; mkdir -p "$RUN/home/.config/kafel"; chmod 700 "$RUN"
trap 'rm -rf "$RUN"' EXIT
export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_HOME="$RUN/home/.config" XDG_CONFIG_DIRS=/nonexistent
export KAFEL_SESSION=1 KAFEL_SAFE_POWER=1 KAFEL_SKIP_AGENT=1 QT_FORCE_STDERR_LOGGING=1 KAFEL_WM_STATE="$RUN/state.json" KAFEL_XWAYLAND=0
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS
# zewnętrzna magistrala udaje systemową, wewnętrzna jest sesyjną
dbus-run-session -- bash -c '
    export DBUS_SYSTEM_BUS_ADDRESS="$DBUS_SESSION_BUS_ADDRESS"
    dbus-run-session -- python3 tests/sleep_lock.py "$PWD/build-host/kafel" "$XDG_RUNTIME_DIR"'
