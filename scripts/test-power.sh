#!/bin/bash
# Zasilanie (src/powercontrol.*): przyciski, okno „Zasilanie”, uśpienie po bezczynności, hibernacja, prawie pusta bateria.
# W kontenerze, na Xvfb; systemową magistralę D-Bus zastępuje prywatna z atrapą logind (tests/power.py) – nic nie zasypia.
# Użycie: scripts/test-power.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-power-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] && [ -x build/kafel-settings ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" dbus-run-session -- bash -c '
    export DBUS_SYSTEM_BUS_ADDRESS="$DBUS_SESSION_BUS_ADDRESS"
    dbus-run-session -- python3 tests/power.py "$1"' _ "$OUT"
