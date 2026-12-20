#!/bin/bash
# Przechwytywanie myszy przez gry (tests/pointer_constraints.py) w kontenerze: Xvfb, Kafel na platformie xcb,
# program testowy kafel-pointer-test (blokada / zamknięcie w oknie, ruch względny), xdotool.
# Użycie: scripts/test-pointer.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-pointer-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] && [ -x build/kafel-pointer-test ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" python3 tests/pointer_constraints.py "$OUT"
