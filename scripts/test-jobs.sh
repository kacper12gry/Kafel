#!/bin/bash
# Kopiowanie i inne długie operacje programów KDE (src/jobviews.*): postęp, wstrzymanie, anulowanie, błąd, koniec. Kafel bez
# ekranu, osobny runtime, HOME i D-Bus, scenariusze tests/jobs.py (python3-gobject) i prawdziwy Ark, ok. 25 s.
# Użycie: scripts/test-jobs.sh [zrzut.png]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
[ -x build-host/kafel ] || { echo "uruchom scripts/build-host.sh"; exit 1; }
OUT="$(readlink -f "${1:-${XDG_CACHE_HOME:-$HOME/.cache}/kafel-zadania.png}")"; rm -f "$OUT"
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kjv.XXXXXX")" || exit 1; chmod 700 "$RUN"
ours() { for p in $(pgrep -u "$(id -u)"); do
             { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -q "^XDG_RUNTIME_DIR=$RUN$" && echo "$p"; done; }
trap 'kill $(ours) 2>/dev/null; sleep 1; kill -9 $(ours) 2>/dev/null; rm -rf --one-file-system "$RUN"' EXIT
export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_HOME="$RUN/home/.config" XDG_DATA_HOME="$RUN/home/.local/share" XDG_CONFIG_DIRS=/nonexistent
export XDG_CACHE_HOME="$RUN/home/.cache" XDG_DESKTOP_PORTAL_DIR="$RUN/portals" LC_ALL=pl_PL.UTF-8
export KAFEL_SESSION=1 KAFEL_SAFE_POWER=1 KAFEL_SKIP_AGENT=1 KAFEL_XWAYLAND=0 QT_FORCE_STDERR_LOGGING=1 KAFEL_WM_STATE="$RUN/state.json"
export KAFEL_GRAB="$OUT:5" KAFEL_TEST_JOB_SECONDS=0 KAFEL_SELFTEST="job:pause@7500;job:resume@9500;job:cancel@11500"
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS
mkdir -p "$XDG_CONFIG_HOME/kafel" "$XDG_DATA_HOME/applications" "$RUN/portals" "$RUN/work"
printf '[Desktop Entry]\nType=Application\nName=Dolphin\nExec=true\nIcon=system-file-manager\n' > "$XDG_DATA_HOME/applications/org.kde.dolphin.desktop"
printf '{"settings":{"taskbarPins":["org.kde.dolphin"]}}\n' > "$XDG_CONFIG_HOME/kafel/start.json"
dbus-run-session -- bash -c '
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software "$PWD/build-host/kafel" > "$XDG_RUNTIME_DIR/kafel.log" 2>&1 &
    for _ in $(seq 50); do [ -s "$KAFEL_WM_STATE" ] && break; sleep 0.2; done
    [ -s "$KAFEL_WM_STATE" ] || { echo "BŁĄD  Kafel nie wystartował"; tail "$XDG_RUNTIME_DIR/kafel.log"; exit 1; }
    export WAYLAND_DISPLAY=$(ls "$XDG_RUNTIME_DIR" | grep -m1 "^kafel-[0-9]*$") QT_QPA_PLATFORM=wayland
    timeout 80 python3 tests/jobs.py "$KAFEL_WM_STATE" "$KAFEL_GRAB" "$XDG_RUNTIME_DIR/work"; rc=$?
    if grep -E "TypeError|ReferenceError|Cannot assign|Unable to assign|Binding loop" "$XDG_RUNTIME_DIR/kafel.log"; then echo "BŁĄD  błędy QML w logu"; rc=1; fi
    exit $rc
' 2>"$RUN/err" || { rc=$?; grep -v "dbus-daemon\|^$" "$RUN/err" | tail -8; }
echo "zrzut: $OUT"
exit "${rc:-0}"
