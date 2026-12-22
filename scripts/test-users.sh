#!/bin/bash
# Czytnik palców i zmiana użytkownika na ekranie blokady (src/fingerprint.*, src/accounts.*). W kontenerze, na Xvfb; zamiast systemowej
# magistrali D-Bus prywatna z atrapami fprintd, logind i menedżera logowania (tests/users.py). Konta i hasła: scripts/test-vm.sh users.
# Użycie: scripts/test-users.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-users-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] && [ -x build/kafel-settings ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" dbus-run-session -- bash -c '
    export DBUS_SYSTEM_BUS_ADDRESS="$DBUS_SESSION_BUS_ADDRESS"
    dbus-run-session -- python3 tests/users.py "$1"' _ "$OUT"
