#!/bin/bash
# Nagrywanie ekranu spoza portalu (wlr-screencopy: grim, wf-recorder): domyślnie odmowa, po włączeniu w Ustawieniach pytanie
# z nazwą programu, zgoda tylko dla tego programu. W kontenerze, na Xvfb (tests/capture_consent.py).
# Użycie: scripts/test-capture-consent.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-capture-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] && [ -x build/kafel-screencopy-test ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" dbus-run-session -- python3 tests/capture_consent.py "$OUT"
