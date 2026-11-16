#!/bin/bash
# Część wewnętrzna scripts/test-session-exit.sh – działa w osobnej przestrzeni PID (widać tylko procesy testu,
# więc „kafel --quit” nie zamknie prawdziwej sesji) i z atrapami systemctl/loginctl/dbus-update-activation-environment
# (tests/session-stubs) – prawdziwe środowisko systemd użytkownika zostaje nietknięte.
cd "$1"; OUT=$2; S=$PWD/tests/session-stubs
export XDG_RUNTIME_DIR=$(mktemp -d) HOME=$(mktemp -d) LIBGL_ALWAYS_SOFTWARE=1 QT_QPA_PLATFORM=xcb QT_FORCE_STDERR_LOGGING=1
chmod 700 $XDG_RUNTIME_DIR
# wolny numer ekranu od samego Xvfb: stała blokada /tmp/.X86-lock z PID z poprzedniej przestrzeni PID blokowałaby test
Xvfb -displayfd 3 -screen 0 1024x700x24 -nolisten tcp 3>"$OUT/display" >/dev/null 2>&1 & XVFB=$!
for i in $(seq 50); do [ -s "$OUT/display" ] && break; sleep 0.1; done
export DISPLAY=:$(cat "$OUT/display")
trap 'kill $XVFB 2>/dev/null' EXIT
gone() { for i in $(seq 40); do kill -0 $1 2>/dev/null || return 0; sleep 0.1; done; kill -9 $1; return 1; }

# --- zakończenie ---
./build/kafel > $OUT/cab.log 2>&1 & K=$!; sleep 4
xdotool key ctrl+alt+BackSpace
gone $K && echo "OK    Ctrl+Alt+Backspace zamyka Kafel" || echo "BŁĄD  Ctrl+Alt+Backspace: Kafel dalej działa"
./build/kafel > $OUT/quit.log 2>&1 & K=$!; sleep 4
./build/kafel --quit 2>/dev/null
gone $K && echo "OK    kafel --quit zamyka Kafel" || echo "BŁĄD  kafel --quit: dalej działa"
./build/kafel --quit 2>/dev/null && echo "BŁĄD  kafel --quit bez Kafla: kod 0" || echo "OK    kafel --quit bez działającego Kafla: kod błędu"

# --- wspólne środowisko systemd/D-Bus ---
export PATH=$S:$PATH XDG_SESSION_ID=7 KAFEL_SESSION=1 KAFEL_SKIP_AGENT=1 KAFEL_XWAYLAND=0
plasma() { export FAKE_ENV=$OUT/env-$1; printf 'WAYLAND_DISPLAY=wayland-0\nDISPLAY=:0\nXDG_CURRENT_DESKTOP=KDE\nQT_QPA_PLATFORMTHEME=kde\n' > $FAKE_ENV; cp $FAKE_ENV $FAKE_ENV.before; rm -f $FAKE_ENV.log; }
same() { diff <(sort $FAKE_ENV.before) <(sort $FAKE_ENV) >/dev/null; }
run() { ./build/kafel > $OUT/$1.log 2>&1 & K=$!; sleep 5; cp $FAKE_ENV $FAKE_ENV.during; xdotool key ctrl+alt+BackSpace; gone $K; }
plasma obok; FAKE_OTHER=1 run obok
cmp -s $FAKE_ENV.during $FAKE_ENV.before && [ ! -e $FAKE_ENV.log ] && echo "OK    obok innej sesji graficznej: wspólne środowisko nietknięte" || echo "BŁĄD  zmieniono środowisko obok innej sesji"
plasma sam; FAKE_OTHER= run sam
grep -q "^WAYLAND_DISPLAY=kafel-" $FAKE_ENV.during && echo "OK    jedyna sesja: środowisko wskazuje na Kafel" || echo "BŁĄD  jedyna sesja: brak WAYLAND_DISPLAY Kafla"
same && echo "OK    po wylogowaniu środowisko jak przed sesją" || echo "BŁĄD  po wylogowaniu: $(diff <(sort $FAKE_ENV.before) <(sort $FAKE_ENV) | tr '\n' ' ')"
plasma awaria; ./build/kafel > $OUT/awaria.log 2>&1 & K=$!; sleep 5; kill -9 $K; wait $K 2>/dev/null
./build/kafel --restore-shared-appearance 2>/dev/null       # tak robi kafel-session po awarii
same && echo "OK    po awarii: przywrócone przez skrypt sesji" || echo "BŁĄD  po awarii: $(diff <(sort $FAKE_ENV.before) <(sort $FAKE_ENV) | tr '\n' ' ')"
