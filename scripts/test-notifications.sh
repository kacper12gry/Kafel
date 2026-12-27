#!/bin/bash
# Powiadomienia: obrazki, odpowiedzi, lista, reguły programów (tests/notifications.py) w kontenerze: Xvfb, prywatny D-Bus.
# Użycie: scripts/test-notifications.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-notes-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] && [ -x build/kafel-settings ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" dbus-run-session -- bash -c '
    export DBUS_SYSTEM_BUS_ADDRESS="$DBUS_SESSION_BUS_ADDRESS"        # magistrala systemowa: prywatna, z atrapą PackageKit
    dbus-run-session -- python3 tests/notifications.py "$1"' _ "$OUT"
