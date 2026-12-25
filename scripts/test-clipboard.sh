#!/bin/bash
# Schowek bez ekranu i bez dotykania działającego pulpitu (Kafel headless, prywatny D-Bus, czysty HOME):
# schowek zachowany po zamknięciu programu, historia (kolejność, powtórki, hasła z menedżerów haseł).
# Klient testowy: tools/clipboard-test.c (kafel-clipboard-test). Scenariusze: tests/clipboard.py.
# Super+V i wklejanie klawiszami: scripts/test-headless.sh z krokami z tests/clipboard-steps.txt (Xvfb).
# Użycie: scripts/test-clipboard.sh
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
[ -x build-host/kafel ] && [ -x build-host/kafel-clipboard-test ] || { echo "uruchom scripts/build-host.sh"; exit 1; }
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kafel-clip-test.XXXXXX")" || exit 1; mkdir -p "$RUN/home/.config/kafel"; chmod 700 "$RUN"
ours() { for p in $(pgrep -u "$(id -u)"); do
             { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -q "^XDG_RUNTIME_DIR=$RUN$" && echo "$p"; done; }
trap 'kill $(ours) 2>/dev/null; sleep 1; kill -9 $(ours) 2>/dev/null; rm -rf "$RUN"' EXIT
export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_HOME="$RUN/home/.config" XDG_CONFIG_DIRS=/nonexistent
export KAFEL_SESSION=1 KAFEL_SAFE_POWER=1 QT_FORCE_STDERR_LOGGING=1 KAFEL_WM_STATE="$RUN/state.json" KAFEL_XWAYLAND=0
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS
dbus-run-session -- bash -c '
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software "$PWD/build-host/kafel" > "$XDG_RUNTIME_DIR/kafel.log" 2>&1 &
    K=$!
    for _ in $(seq 50); do [ -s "$KAFEL_WM_STATE" ] && break; sleep 0.2; done
    [ -s "$KAFEL_WM_STATE" ] || { echo "BŁĄD  Kafel nie wystartował"; tail "$XDG_RUNTIME_DIR/kafel.log"; exit 1; }
    export WAYLAND_DISPLAY=$(ls "$XDG_RUNTIME_DIR" | grep -m1 "^kafel-[0-9]*$")
    python3 tests/clipboard.py "$KAFEL_WM_STATE" "$PWD/build-host" "$XDG_RUNTIME_DIR"; rc=$?
    if grep -E "TypeError|ReferenceError|Cannot assign" "$XDG_RUNTIME_DIR/kafel.log"; then echo "BŁĄD  błędy QML w logu"; rc=1; fi
    kill $K
    exit $rc
'
rc=$?

# Super+V i wklejanie prawdziwymi klawiszami (Xvfb w kontenerze, build/ z scripts/build.sh): historia, strzałka,
# Enter – okno testowe ma dostać Ctrl+V i wkleić wybrany wpis
if docker ps --format '{{.Names}}' 2>/dev/null | grep -qx "${CONTAINER:-debian}" && [ -x build/kafel-clipboard-test ]; then
    OUT="$(mktemp -d /tmp/kafel-clip-keys.XXXXXX)" || exit 1; chmod 777 "$OUT"
    sed "s#OUTFILE#$OUT/wklejone.txt#" tests/clipboard-steps.txt | scripts/test-headless.sh "$OUT" >/dev/null 2>&1
    if grep -q "^start: Drugi-wpis$" "$OUT/wklejone.txt" 2>/dev/null; then echo "OK    Xvfb: schowek po zamknięciu programu"
    else echo "BŁĄD  Xvfb: schowek po zamknięciu programu ($(cat "$OUT/wklejone.txt" 2>/dev/null))"; rc=1; fi
    if grep -q "^wklejono: Pierwszy-wpis$" "$OUT/wklejone.txt" 2>/dev/null; then echo "OK    Super+V → ↓ → Enter: wklejony wybrany wpis (Ctrl+V do okna)"
    else echo "BŁĄD  Super+V: nic nie wklejono ($(cat "$OUT/wklejone.txt" 2>/dev/null))"; rc=1; fi
    echo "      zrzuty: $OUT"
else
    echo "POMINIĘTO: Super+V klawiszami (brak kontenera ${CONTAINER:-debian} albo build/ – scripts/build.sh)"
fi
exit $rc
