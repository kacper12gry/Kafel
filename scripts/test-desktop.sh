#!/bin/bash
# Pliki z katalogu Pulpit na pulpicie (tests/desktop_files.py) w kontenerze: Kafel na Xvfb i kafel-pliki --desktop.
# Wymaga build/ tego projektu (scripts/build.sh) i ../Kafel-Pliki/build (budowanie: Kafel-Pliki, scripts/test-drag.sh).
# Użycie: scripts/test-desktop.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-pulpit-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] && [ -x ../Kafel-Pliki/build/kafel-pliki ] || { echo "zbuduj w kontenerze oba projekty"; exit 1; }
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" timeout 120 python3 -B tests/desktop_files.py "$OUT"
