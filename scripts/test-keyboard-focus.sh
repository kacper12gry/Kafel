#!/bin/bash
# Do kogo trafiają klawisze: za ekranem blokady nigdy do programu, przy schowanych oknach i na pustym pulpicie donikąd,
# a po odblokowaniu z powrotem do okna. Do tego tytuł okna z „<img src=…>”, z którego Kafel nie może niczego pobierać.
# W kontenerze, na Xvfb (tests/keyboard_focus.py). Użycie: scripts/test-keyboard-focus.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-keyboard-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] && [ -x build/kafel-proto-test ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" dbus-run-session -- python3 tests/keyboard_focus.py "$OUT"
