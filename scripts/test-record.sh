#!/bin/bash
# Nagrywanie ekranu (src/recorder.*, qml/RecordPanel.qml): panel, odliczanie, ekran / obszar / okno, kursor, blokada, błędy. W kontenerze,
# na Xvfb; zamiast ffmpeg atrapa zapisująca surowe klatki (tests/record.py). Prawdziwy film z dźwiękiem: scripts/test-vm.sh record.
# Użycie: scripts/test-record.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-record-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] && [ -x build/kafel-settings ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" dbus-run-session -- python3 tests/record.py "$OUT"
