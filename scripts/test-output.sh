#!/bin/bash
# Test zmiany rozdzielczości, gdy Kafel jest klientem innego kompozytora (zwlr_output_manager_v1): cage
# (headless, tylko narzędzie testowe) + Kafel + wywołania D-Bus org.kafel.Output.
# Użycie: scripts/test-output.sh [WYJŚCIE.png]    (tryb „custom” – headless nie ma listy trybów)
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-output-test.png}")"
command -v cage >/dev/null || { echo "POMINIĘTO: brak cage (narzędzie testowe)"; exit 77; }
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kafel-output-test.XXXXXX")" || exit 1; mkdir -p "$RUN/home"; chmod 700 "$RUN"
ours() { for p in $(pgrep -u "$(id -u)" "$@"); do
             { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -q "^XDG_RUNTIME_DIR=$RUN$" && echo "$p"; done; }
cleanup() {
    # najpierw sam Kafel, łagodnie: usuwa blokadę swojego ekranu X, a cage kończy się za nim i usuwa swoją
    kill $(ours -x kafel) 2>/dev/null && sleep 1.5
    kill -9 $(ours) 2>/dev/null || true
    rm -rf "$RUN"
}
trap cleanup EXIT
export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" WLR_BACKENDS=headless WLR_RENDERER=gles2 WLR_HEADLESS_OUTPUTS=1
export WLR_RENDER_DRM_DEVICE="$(ls /dev/dri/renderD* | head -1)" KAFEL_SESSION=1 KAFEL_SAFE_POWER=1 QT_FORCE_STDERR_LOGGING=1
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS
dbus-run-session -- bash -c '
    QT_QPA_PLATFORM=wayland cage -d -- ./build-host/kafel > "$XDG_RUNTIME_DIR/kafel.log" 2>&1 &
    sleep 4
    call() { gdbus call --session --dest org.kafel.Shell --object-path /org/kafel/Output --method "org.kafel.Output.$1" "${@:2}" 2>&1; }
    echo "== Describe (start)";  call Describe
    HEAD=$(call Describe | grep -o "\"name\":\"[^\"]*\"" | head -1 | cut -d\" -f4)
    echo "głowica: $HEAD"
    echo "== SetMode 1024x600 (custom)"; call SetMode "$HEAD" 1024 600 60.0 true
    sleep 2
    echo "== Describe (po zmianie)"; call Describe
    echo "== Confirm"; call Confirm
    echo "== zapisany tryb:"; grep -A6 "\"display\"" "$HOME/.config/kafel/system.json" | tr -d "\n "; echo
    echo "== SetMode 800x480 bez potwierdzenia (cofnięcie po 20 s)"; call SetMode "$HEAD" 800 480 60.0 true
    sleep 3; call Describe | grep -o "\"current\":{[^}]*}"
    sleep 20; echo "== po 20 s:"; call Describe | grep -o "\"current\":{[^}]*}"
    grep -E "przywracam|zarządzanie wyjściami" "$XDG_RUNTIME_DIR/kafel.log"
'
