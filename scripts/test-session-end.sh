#!/bin/bash
# Bezpieczne wylogowanie (qml/SessionEnd.qml) w kontenerze: Kafel na Xvfb, programy tests/wm-client.qml (także
# z „niezapisanymi zmianami”), xdotool jako użytkownik. Scenariusze: tests/session_end.py.
# Komputer nie jest wyłączany: KAFEL_SAFE_POWER=1 – zamiast tego Kafel się kończy.
# Użycie: scripts/test-session-end.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-session-end-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" dbus-run-session -- python3 tests/session_end.py "$OUT"
