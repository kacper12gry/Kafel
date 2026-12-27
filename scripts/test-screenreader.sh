#!/bin/bash
# Czytnik ekranu w powłoce: uruchamianie, klawisze poleceń, zdania, hasło (tests/screenreader.py) w kontenerze: Xvfb, prywatny D-Bus.
# Użycie: scripts/test-screenreader.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-screenreader-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] && [ -x build/kafel-settings ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" dbus-run-session -- python3 tests/screenreader.py "$OUT"
