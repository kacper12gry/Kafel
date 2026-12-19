#!/bin/bash
# Klawiatura ekranowa przesuwa ekran (tests/osk_pan.py) w kontenerze: Kafel na Xvfb w trybie tabletu, xdotool.
# Użycie: scripts/test-osk-pan.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-osk-pan-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" python3 tests/osk_pan.py "$OUT"
