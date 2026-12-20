#!/bin/bash
# Schowek zaznaczenia (środkowy przycisk), xdg-activation, akcje powiadomień i klawisze multimediów
# (tests/selection_activation.py) w kontenerze: Xvfb, Kafel na platformie xcb, prywatny D-Bus, kafel-proto-test, xdotool.
# Użycie: scripts/test-desktop-protocols.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-proto-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] && [ -x build/kafel-proto-test ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" dbus-run-session -- python3 tests/selection_activation.py "$OUT"
