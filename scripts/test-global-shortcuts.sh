#!/bin/bash
# Skróty programów działające w tle – portal GlobalShortcuts (tests/global_shortcuts.py) w kontenerze: Xvfb, prywatny D-Bus.
# Użycie: scripts/test-global-shortcuts.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-global-shortcuts-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] && [ -x build/kafel-settings ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" dbus-run-session -- python3 tests/global_shortcuts.py "$OUT"
