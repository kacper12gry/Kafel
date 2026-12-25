#!/bin/bash
# Osobna skala ekranu Start (Ustawienia → Wyświetlacz) bez ekranu i bez dotykania pulpitu: Kafel w trybie
# headless w kilku konfiguracjach (skala reszty × skala Start), rozmiar logiczny ekranu Start ze stanu
# KAFEL_WM_STATE, zmiana na żywo przez system.json i zrzuty do porównania.
# Użycie: scripts/test-start-scale.sh [KATALOG-ZRZUTÓW]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-start-scale}")"; mkdir -p "$OUT"
[ -x build-host/kafel ] || { echo "uruchom scripts/build-host.sh"; exit 1; }
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kafel-scale-test.XXXXXX")" || exit 1; chmod 700 "$RUN"
ours() { for p in $(pgrep -u "$(id -u)"); do
             { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -q "^XDG_RUNTIME_DIR=$RUN$" && echo "$p"; done; }
trap 'kill $(ours) 2>/dev/null; sleep 1; kill -9 $(ours) 2>/dev/null; [ -n "${KEEP:-}" ] || rm -rf "$RUN"' EXIT
export XDG_RUNTIME_DIR="$RUN" KAFEL_SESSION=1 KAFEL_SAFE_POWER=1 QT_FORCE_STDERR_LOGGING=1 KAFEL_XWAYLAND=0
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS
fail=0
st() { python3 -c "import json,sys; d=json.load(open(sys.argv[1])); print(eval(sys.argv[2]))" "$RUN/state.json" "$1" 2>/dev/null; }
expect() {   # opis, wyrażenie na stanie d, oczekiwana wartość (czeka do 4 s)
    for _ in $(seq 20); do [ "$(st "$2")" = "$3" ] && { echo "OK    $1"; return; }; sleep 0.2; done
    echo "BŁĄD  $1 (jest: $(st "$2"), oczekiwano: $3)"; fail=1
}
# nazwa, skala reszty (KAFEL_SCALE), skala Start, oczekiwany rozmiar logiczny ekranu Start
run() {
    local name=$1 scale=$2 start=$3 want=$4
    rm -rf "${RUN:?}/home" "$RUN/state.json"; mkdir -p "$RUN/home/.config/kafel"
    echo "{\"display\": {\"startScale\": $start}}" > "$RUN/home/.config/kafel/system.json"
    HOME="$RUN/home" XDG_CONFIG_HOME="$RUN/home/.config" KAFEL_SCALE=$scale KAFEL_WM_STATE="$RUN/state.json" \
    KAFEL_GRAB="$OUT/$name.png:4" QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
        dbus-run-session -- build-host/kafel > "$RUN/kafel-$name.log" 2>&1 &
    expect "$name: ekran Start $want" "d[\"startSize\"]" "$want"
}
run "start-jak-reszta" 1 0 "[800, 800]"
expect "…skala 1" "d[\"startScale\"]" "1"
# zmiana na żywo (Ustawienia zapisują system.json, powłoka go obserwuje)
echo '{"display": {"startScale": 1.25}}' > "$RUN/home/.config/kafel/system.json"
expect "zmiana na żywo: 125 %" "d[\"startSize\"]" "[640, 640]"
sleep 2; kill $(ours) 2>/dev/null; sleep 1
run "start-75" 1 0.75 "[1067, 1067]"
sleep 3; kill $(ours) 2>/dev/null; sleep 1
run "start-150" 1 1.5 "[533, 533]"
sleep 3; kill $(ours) 2>/dev/null; sleep 1
# reszta powłoki w 150 % (QT_SCALE_FACTOR), Start w 100 % – Start mniejszy niż pasek zadań i okna
run "reszta-150-start-100" 1.5 1.0 "[800, 800]"
expect "…skala Start względem powłoki 2/3" "round(d[\"startScale\"], 3)" "0.667"
sleep 3; kill $(ours) 2>/dev/null; sleep 1
grep -hE "TypeError|ReferenceError|Cannot assign" "$RUN"/kafel-*.log && { echo "BŁĄD  błędy QML w logu"; fail=1; }
echo "zrzuty: $OUT/"
exit $fail
