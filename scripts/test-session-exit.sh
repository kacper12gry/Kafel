#!/bin/bash
# Zakończenie Kafla (Ctrl+Alt+Backspace, kafel --quit) i wspólne środowisko systemd/D-Bus (nie ruszamy go obok
# innej sesji graficznej, przywracamy po wylogowaniu i po awarii). W kontenerze, w osobnej przestrzeni PID
# i z atrapami narzędzi systemd – działający pulpit (także Kafel na innej konsoli) zostaje nietknięty.
# Użycie: scripts/test-session-exit.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-exit-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" unshare -U --map-current-user -p -f --mount-proc \
    bash tests/session-exit.sh "$PWD" "$OUT" | tee "$OUT/wynik.txt"
! grep -q "^BŁĄD" "$OUT/wynik.txt"
