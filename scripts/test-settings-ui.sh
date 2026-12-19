#!/bin/bash
# Ustawienia na komponentach Kafel.Ui (tests/settings_ui.py) w kontenerze: Xvfb, xdotool, wynik w system.json.
# Użycie: scripts/test-settings-ui.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-setui-test}")"; mkdir -p "$OUT"
[ -x build/kafel-settings ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" python3 tests/settings_ui.py "$OUT"
