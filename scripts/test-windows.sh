#!/bin/bash
# Scenariusze zarządzania oknami (tests/wm_scenarios.py) w kontenerze: Kafel na Xvfb, programy testowe
# (tests/wm-client.qml) jako klienci Wayland, xdotool jako użytkownik; wynik OK/BŁĄD dla każdego zachowania.
# Do tego testy jednostkowe geometrii (tests/tst_windowgeometry.cpp).
# Użycie: scripts/test-windows.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-wm-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" bash -c '
    [ -x build/tst_windowgeometry ] && { build/tst_windowgeometry 2>&1 | grep -E "^Totals|FAIL" ; }
    python3 tests/wm_scenarios.py "$1"' _ "$OUT"
