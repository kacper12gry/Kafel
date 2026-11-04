#!/bin/bash
# Test całej sesji bez wylogowania i bez dotykania działającego pulpitu: uruchamia prawdziwy skrypt
# kafel-session (cage headless, prywatna magistrala D-Bus, czysty HOME, bez autostartu i agenta polkit).
# Użycie: scripts/test-session.sh [WYJŚCIE.png] [sekundy]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-session-test.png}")"; DELAY="${2:-6}"
[ -x build-host/kafel ] || scripts/build-host.sh >/dev/null
[ -f build-host/kafel-session ] || { echo "brak build-host/kafel-session – uruchom scripts/build-host.sh"; exit 1; }
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kafel-session-test.XXXXXX")"; mkdir -p "$RUN/home"; chmod 700 "$RUN"
sed -e "s|^KAFEL_BIN=.*|KAFEL_BIN=\"$PWD/build-host/kafel\"|" -e "s|^KAFEL_HOST_BIN=.*|KAFEL_HOST_BIN=\"$PWD/build-host/kafel-host\"|" build-host/kafel-session > "$RUN/kafel-session"; chmod +x "$RUN/kafel-session"
cleanup() {
    for p in $(pgrep -u "$(id -u)"); do
        { tr '\0' '\n' < /proc/$p/environ | grep -q "^XDG_RUNTIME_DIR=$RUN$" && kill -9 "$p"; } 2>/dev/null
    done
    rm -rf "$RUN"
}
trap cleanup EXIT
rm -f "$OUT"
(
    export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_DIRS=/nonexistent XDG_CONFIG_HOME="$RUN/home/.config"
    export WLR_BACKENDS=headless WLR_RENDERER=gles2 WLR_HEADLESS_OUTPUTS=1
    export WLR_RENDER_DRM_DEVICE="$(ls /dev/dri/renderD* | head -1)"
    export KAFEL_SKIP_AGENT=1 KAFEL_GRAB="$OUT:$DELAY"
    export KAFEL_SESSION_MODE=host     # nigdy KMS w teście: nie przejmujemy karty działającego pulpitu
    unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS XDG_SESSION_ID XDG_CURRENT_DESKTOP XDG_SESSION_DESKTOP
    "$RUN/kafel-session" >/dev/null 2>&1 &
    sleep $((DELAY + 3))
)
LOG="$RUN/home/.local/state/kafel/session.log"
fail=0
check() { if grep -qE "$2" "$LOG" 2>/dev/null; then echo "OK    $1"; else echo "BŁĄD  $1"; fail=1; fi; }
check "skrypt sesji wystartował"            "kafel-session: start"
check "klawiatura rozpoznana"               "kafel-session: klawiatura"
check "pierwsze logowanie: ustawienia zapisane" "kafel-session: ustawienia z"
[ -s "$RUN/home/.config/kafel/system.json" ] && echo "OK    system.json utworzony" || { echo "BŁĄD  brak system.json"; fail=1; }
check "host sesji uruchomiony (kafel-host lub cage)" "tryb (kafel-host|cage)"
check "Kafel działa (gniazdo Wayland)"      "kafel [0-9.]+: gniazdo Wayland"
grep -qE "TypeError|ReferenceError|Cannot assign" "$LOG" 2>/dev/null && { echo "BŁĄD  błędy QML w logu:"; grep -E "TypeError|ReferenceError|Cannot assign" "$LOG" | head -5; fail=1; }
[ -s "$OUT" ] && echo "OK    zrzut ekranu: $OUT" || { echo "BŁĄD  brak zrzutu ekranu"; fail=1; }
echo "--- log sesji (ostatnie linie) ---"; tail -8 "$LOG" 2>/dev/null
exit $fail
