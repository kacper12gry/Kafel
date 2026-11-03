#!/bin/bash
# Zrzut ekranu Kafla w trybie sesji na hoście, bez wyświetlania czegokolwiek (cage headless, GPU).
# Użycie: scripts/snapshot-host.sh WYJŚCIE.png [sekundy] [szerokośćxwysokość]
# Używa czystego, tymczasowego HOME (domyślny układ ekranu Start) i po sobie sprząta wszystkie procesy.
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "$1")"; DELAY="${2:-5}"; MODE="${3:-1366x768}"
[ -x build-host/kafel ] || scripts/build-host.sh >/dev/null
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kafel-snapshot.XXXXXX")"; mkdir -p "$RUN/home"; chmod 700 "$RUN"
cleanup() {
    for p in $(pgrep -u "$(id -u)"); do
        { tr '\0' '\n' < /proc/$p/environ | grep -q "^XDG_RUNTIME_DIR=$RUN$" && kill -9 "$p"; } 2>/dev/null
    done
    rm -rf "$RUN"
}
trap cleanup EXIT
(
    export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" WLR_BACKENDS=headless WLR_RENDERER=gles2 WLR_HEADLESS_OUTPUTS=1
    export WLR_RENDER_DRM_DEVICE="$(ls /dev/dri/renderD* | head -1)"
    export KAFEL_SESSION=1 KAFEL_SAFE_POWER=1 QT_WAYLAND_DISABLE_WINDOWDECORATION=1 QT_FORCE_STDERR_LOGGING=1
    export KAFEL_GRAB="$OUT:$DELAY"
    unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS
    # cage nie ma opcji rozdzielczości headless – ustawiamy ją przez wlr-randr, jeśli jest; inaczej 1280x720
    HOSTBIN=cage; [ -x ./build-host/kafel-host ] && HOSTBIN=./build-host/kafel-host
    QT_QPA_PLATFORM=wayland $HOSTBIN -d -- ./build-host/kafel > "$RUN/kafel.log" 2>&1 &
    sleep $((DELAY + 2))
)
grep -E "zrzut|qrc:|TypeError|ReferenceError|screencast" "$RUN/kafel.log" | grep -v "^$"
