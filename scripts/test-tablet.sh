#!/bin/bash
# Tryb tabletu (tests/tablet.py) w kontenerze: Kafel na Xvfb, programy testowe (tests/wm-client.qml), xdotool.
# Użycie: scripts/test-tablet.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-tablet-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" python3 tests/tablet.py "$OUT"
