#!/bin/bash
# Metody wprowadzania (src/inputmethod.*): Kafel na Xvfb w kontenerze, prawdziwy fcitx5 z chińskim pinyinem, klawisze z xdotool.
# Scenariusze: tests/input_method.py. W kontenerze potrzebne: fcitx5 fcitx5-chinese-addons fonts-noto-cjk. Ok. 45 s.
# Użycie: scripts/test-input-method.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-input-method}")"; mkdir -p "$OUT"
[ -x build/kafel ] || scripts/build.sh >/dev/null
docker exec "${CONTAINER:-debian}" sh -c 'command -v fcitx5' >/dev/null || { echo "brak fcitx5 w kontenerze – test pominięty"; exit 0; }
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" timeout 120 python3 -B tests/input_method.py "$OUT"; rc=$?
echo "zrzuty i logi: $OUT"
exit $rc
