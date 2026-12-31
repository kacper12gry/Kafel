#!/bin/bash
# Tryb tabletu (tests/tablet.py) w kontenerze: Kafel na Xvfb, programy testowe (tests/wm-client.qml), xdotool.
# Użycie: scripts/test-tablet.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-tablet-test}")"; mkdir -p "$OUT/tlo"
[ -x build/kafel ] || scripts/build.sh >/dev/null
# drugi test (okna w tle nie rysują) idzie obok, z własnym ekranem
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" bash -c '
    python3 -B tests/tablet_resting.py "$1/tlo" > "$1/tlo.txt" 2>&1 & P=$!
    python3 -B tests/tablet.py "$1"; R=$?
    wait $P || R=1
    cat "$1/tlo.txt"; exit $R' _ "$OUT"
