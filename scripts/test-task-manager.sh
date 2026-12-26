#!/bin/bash
# Menedżer zadań: programy, lista procesów (szukanie, sortowanie, zakończenie i wymuszenie), wykresy, klawiatura po zamknięciu.
# W kontenerze, na Xvfb (tests/task_manager.py), ok. 40 s. Użycie: scripts/test-task-manager.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-task-manager-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] && [ -x build/kafel-proto-test ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" dbus-run-session -- python3 tests/task_manager.py "$OUT"
