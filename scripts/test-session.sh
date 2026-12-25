#!/bin/bash
# Test całej sesji bez wylogowania i bez dotykania działającego pulpitu: uruchamia prawdziwy skrypt
# kafel-session w trybie headless (Kafel bez ekranu i karty: Qt offscreen, rysowanie programowe; prywatna
# magistrala D-Bus, czysty HOME, bez agenta polkit; autostart tylko z wpisów testowych).
# Użycie: scripts/test-session.sh [WYJŚCIE.png] [sekundy]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-session-test.png}")"; DELAY="${2:-6}"
[ -x build-host/kafel ] || scripts/build-host.sh >/dev/null
[ -f build-host/kafel-session ] || { echo "brak build-host/kafel-session – uruchom scripts/build-host.sh"; exit 1; }
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kafel-session-test.XXXXXX")" || exit 1; mkdir -p "$RUN/home"; chmod 700 "$RUN"
sed -e "s|^KAFEL_BIN=.*|KAFEL_BIN=\"$PWD/build-host/kafel\"|" build-host/kafel-session > "$RUN/kafel-session"; chmod +x "$RUN/kafel-session"
ours() { for p in $(pgrep -u "$(id -u)" "$@"); do
             { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -q "^XDG_RUNTIME_DIR=$RUN$" && echo "$p"; done; }
cleanup() {
    # najpierw sam Kafel, łagodnie: usuwa blokadę swojego ekranu X, a cage kończy się za nim i usuwa swoją
    kill $(ours -x kafel) 2>/dev/null && sleep 1.5
    kill -9 $(ours) 2>/dev/null || true
    rm -rf "$RUN"
}
trap cleanup EXIT
rm -f "$OUT"
# autostart: wpis włączony, wpis wyłączony tylko w Kaflu (kopia użytkownika z NotShowIn=Kafel) i atrapa
# xwaylandvideobridge (bez XWaylanda ma zostać pominięta – inaczej pada przy każdym starcie)
mkdir -p "$RUN/xdg/autostart" "$RUN/home/.config/autostart" "$RUN/bin"
printf '[Desktop Entry]\nType=Application\nName=Test\nExec=/usr/bin/touch %s\n' "$RUN/autostart-on" > "$RUN/xdg/autostart/kafel-test-on.desktop"
printf '[Desktop Entry]\nType=Application\nName=Wyłączony\nExec=/usr/bin/touch %s\n' "$RUN/autostart-off" > "$RUN/xdg/autostart/kafel-test-off.desktop"
{ cat "$RUN/xdg/autostart/kafel-test-off.desktop"; echo "NotShowIn=Kafel;"; } > "$RUN/home/.config/autostart/kafel-test-off.desktop"
printf '#!/bin/sh\ntouch %s\n' "$RUN/autostart-bridge" > "$RUN/bin/xwaylandvideobridge"; chmod +x "$RUN/bin/xwaylandvideobridge"
printf '[Desktop Entry]\nType=Application\nName=Mostek\nExec=xwaylandvideobridge\n' > "$RUN/xdg/autostart/kafel-test-bridge.desktop"
(
    export PATH="$RUN/bin:$PATH" XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_DIRS="$RUN/xdg" XDG_CONFIG_HOME="$RUN/home/.config"
    export KAFEL_SKIP_AGENT=1 KAFEL_GRAB="$OUT:$DELAY"
    export KAFEL_SESSION_MODE=headless   # nigdy KMS w teście: nie przejmujemy karty działającego pulpitu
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
check "tryb testowy bez ekranu"             "tryb headless"
check "Kafel działa (gniazdo Wayland)"      "kafel [0-9.]+: gniazdo Wayland"
[ -e "$RUN/autostart-on" ] && echo "OK    autostart: program uruchomiony" || { echo "BŁĄD  autostart: program nie uruchomiony"; fail=1; }
[ -e "$RUN/autostart-off" ] && { echo "BŁĄD  autostart: wyłączony w Kaflu program uruchomiony"; fail=1; } || echo "OK    autostart: wyłączony w Kaflu pominięty"
if grep -q "brak xwayland-satellite" "$LOG"; then
    [ -e "$RUN/autostart-bridge" ] && { echo "BŁĄD  autostart: xwaylandvideobridge uruchomiony bez XWaylanda"; fail=1; } \
        || echo "OK    autostart: xwaylandvideobridge pominięty bez XWaylanda"
fi
grep -qE "TypeError|ReferenceError|Cannot assign" "$LOG" 2>/dev/null && { echo "BŁĄD  błędy QML w logu:"; grep -E "TypeError|ReferenceError|Cannot assign" "$LOG" | head -5; fail=1; }
[ -s "$OUT" ] && echo "OK    zrzut ekranu: $OUT" || { echo "BŁĄD  brak zrzutu ekranu"; fail=1; }
echo "--- log sesji (ostatnie linie) ---"; tail -8 "$LOG" 2>/dev/null
exit $fail
