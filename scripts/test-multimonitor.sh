#!/bin/bash
# Kilka monitorów (tests/multimonitor.py) w kontenerze: Xorg z atrapą karty i dwoma wyjściami RandR, Kafel na
# platformie xcb, programy testowe (tests/wm-client.qml), xdotool; wynik OK/BŁĄD dla każdego zachowania.
# Wymaga w kontenerze: xserver-xorg-video-dummy, x11-xserver-utils (xrandr, cvt).
# Użycie: scripts/test-multimonitor.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-mm-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" python3 tests/multimonitor.py "$OUT"
