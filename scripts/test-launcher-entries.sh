#!/bin/bash
# Licznik, postęp i prośba o uwagę na ikonach programów (src/launcherentries.*): sygnały D-Bus jak od programów Qt, Electrona
# i Spectacle. Kafel bez ekranu, osobny runtime, HOME i D-Bus, scenariusze tests/launcher_entries.py (python3-gobject), ok. 15 s.
# Użycie: scripts/test-launcher-entries.sh [zrzut.png]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
[ -x build-host/kafel ] && [ -x build-host/kafel-proto-test ] || { echo "uruchom scripts/build-host.sh"; exit 1; }
OUT="$(readlink -f "${1:-${XDG_CACHE_HOME:-$HOME/.cache}/kafel-liczniki.png}")"; rm -f "$OUT"
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kle.XXXXXX")" || exit 1; chmod 700 "$RUN"
ours() { for p in $(pgrep -u "$(id -u)"); do
             { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -q "^XDG_RUNTIME_DIR=$RUN$" && echo "$p"; done; }
trap 'kill $(ours) 2>/dev/null; sleep 1; kill -9 $(ours) 2>/dev/null; rm -rf "$RUN"' EXIT
export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_HOME="$RUN/home/.config" XDG_DATA_HOME="$RUN/home/.local/share" XDG_CONFIG_DIRS=/nonexistent
export KAFEL_SESSION=1 KAFEL_SAFE_POWER=1 KAFEL_SKIP_AGENT=1 KAFEL_XWAYLAND=0 QT_FORCE_STDERR_LOGGING=1 KAFEL_WM_STATE="$RUN/state.json"
export KAFEL_GRAB="$OUT:6"
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS
mkdir -p "$XDG_CONFIG_HOME/kafel" "$XDG_DATA_HOME/applications"
app() { printf '[Desktop Entry]\nType=Application\nName=%s\nExec=true\nIcon=%s\n' "$2" "$3" > "$XDG_DATA_HOME/applications/$1.desktop"; }
app org.example.Poczta Poczta internet-mail; app org.example.Pobieranie Pobieranie folder-download; app org.example.Okno Okno utilities-terminal
printf '{"settings":{"taskbarPins":["org.example.Poczta","org.example.Pobieranie"]}}\n' > "$XDG_CONFIG_HOME/kafel/start.json"
dbus-run-session -- bash -c '
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software "$PWD/build-host/kafel" > "$XDG_RUNTIME_DIR/kafel.log" 2>&1 &
    for _ in $(seq 50); do [ -s "$KAFEL_WM_STATE" ] && break; sleep 0.2; done
    [ -s "$KAFEL_WM_STATE" ] || { echo "BŁĄD  Kafel nie wystartował"; tail "$XDG_RUNTIME_DIR/kafel.log"; exit 1; }
    export WAYLAND_DISPLAY=$(ls "$XDG_RUNTIME_DIR" | grep -m1 "^kafel-[0-9]*$")
    timeout 50 python3 tests/launcher_entries.py "$KAFEL_WM_STATE" "$PWD/build-host" "$KAFEL_GRAB"; rc=$?
    if grep -E "TypeError|ReferenceError|Cannot assign|Unable to assign|Binding loop" "$XDG_RUNTIME_DIR/kafel.log"; then echo "BŁĄD  błędy QML w logu"; rc=1; fi
    exit $rc
' 2>/dev/null
rc=$?
echo "zrzut: $OUT"
exit $rc
