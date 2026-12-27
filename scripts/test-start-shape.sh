#!/bin/bash
# Ekran Start na ekranie poziomym, kwadratowym i pionowym (tests/start_shape.py) w kontenerze, pięć rozmiarów naraz.
# Użycie: scripts/test-start-shape.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-start-shape}")"; mkdir -p "$OUT"
[ -x build/kafel ] || scripts/build.sh >/dev/null
rc=0; pids=()
for s in 1366x768 800x1280 1000x1200 1200x1200 900x760; do
    docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" timeout 100 python3 -B tests/start_shape.py "$OUT" "$s" > "$OUT/$s.txt" 2>&1 & pids+=($!)
done
for p in "${pids[@]}"; do wait "$p" || rc=1; done
cat "$OUT"/*x*.txt; echo "zrzuty i logi: $OUT"
exit $rc
