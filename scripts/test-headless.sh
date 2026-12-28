#!/bin/bash
# Test bez ekranu: Xvfb + Kafel w kontenerze, kroki z pliku/stdin, zrzuty ekranu do katalogu.
# Użycie: scripts/test-headless.sh <katalog-wyników> < kroki
#   kroki (po jednym w linii):  sleep N | shot NAZWA | key KLAWISZ | type TEKST | click/rclick/dclick X Y
#                               move X Y | drag X1 Y1 X2 Y2 | down X Y | glide X1 Y1 X2 Y2 | up
#                               ctrlwheel 4|5 | keydown/keyup KLAWISZ | run POLECENIE (klient Wayland)
#                               sh POLECENIE (powłoka w tle, z magistralą D-Bus Kafla – np. gdbus do portalu)
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "$1")"; mkdir -p "$OUT"
STEPS="$(cat)"
# KAFEL_TEST_SCHEME=light|dark – tryb wyglądu na starcie (system.json w czystym HOME); KAFEL_TEST_GAMMA=plik – światło
# nocne bez karty (mnożniki krzywych do pliku)
docker exec -i -u "$(id -u)" -e LANG=C.UTF-8 -e KAFEL_TEST_SCHEME="${KAFEL_TEST_SCHEME:-}" -e KAFEL_TEST_GAMMA="${KAFEL_TEST_GAMMA:-}" -e KAFEL_TEST_TABLET="${KAFEL_TEST_TABLET:-}" -e KAFEL_TEST_MONITORS="${KAFEL_TEST_MONITORS:-}" -e KAFEL_WM_STATE="${KAFEL_WM_STATE:-}" -e KAFEL_TEST_APPS="${KAFEL_TEST_APPS:-}" -e KAFEL_TEST_SIZE="${KAFEL_TEST_SIZE:-1366x768}" -e KAFEL_TEST_HOME="${KAFEL_TEST_HOME:-}" -e KAFEL_TEST_USER="${KAFEL_TEST_USER:-}" -w "$PWD" "${CONTAINER:-debian}" bash -s "$OUT" "$STEPS" <<'INNER'
OUT=$1; STEPS=$2
# wolny ekran 60–79: kilka takich testów może iść naraz (blokada znika z ich procesami). Nie -displayfd – /tmp jest wspólne
# z hostem i serwer X w kontenerze uznałby blokadę ekranu działającej sesji za porzuconą
for n in $(seq 60 79); do exec 9> "/tmp/.kafel-test-display-$n"; flock -n 9 && break; done
export DISPLAY=:$n XDG_RUNTIME_DIR=$(mktemp -d) HOME=$(mktemp -d) LIBGL_ALWAYS_SOFTWARE=1 \
       QT_QPA_PLATFORM=xcb XKB_DEFAULT_LAYOUT=pl LANG=pl_PL.UTF-8 LC_ALL=C.UTF-8
chmod 700 "$XDG_RUNTIME_DIR"
# KAFEL_TEST_APPS=katalog – pliki .desktop dostępne dla Kafla od startu (ikony programów na pasku zadań)
if [ -n "$KAFEL_TEST_APPS" ]; then mkdir -p "$HOME/.local/share/applications"; cp "$KAFEL_TEST_APPS"/*.desktop "$HOME/.local/share/applications/"; fi
if [ -n "$KAFEL_TEST_SCHEME" ]; then mkdir -p "$HOME/.config/kafel"
    printf '{ "appearance": { "scheme": "%s" } }\n' "$KAFEL_TEST_SCHEME" > "$HOME/.config/kafel/system.json"; fi
# KAFEL_TEST_SIZE=1920x1080 – inny rozmiar ekranu; KAFEL_TEST_HOME=katalog – jego zawartość trafia do katalogu domowego
if [ -n "$KAFEL_TEST_HOME" ]; then cp -a "$KAFEL_TEST_HOME"/. "$HOME/"; fi
# KAFEL_TEST_MONITORS="1366x768,1024x768": kilka monitorów obok siebie (od lewej; pierwszy główny) – Xorg z atrapą
# karty (tests/xorg-dummy.conf), bo Xvfb ma tylko jedno wyjście RandR
if [ -n "$KAFEL_TEST_MONITORS" ]; then
  /usr/lib/xorg/Xorg $DISPLAY -config tests/xorg-dummy.conf -configdir /nonexistent -noreset -nolisten tcp \
      -logfile "$OUT/xorg.log" >/dev/null 2>&1 & XPID=$!
  sleep 2
  setxkbmap -rules evdev -model pc105 -layout us     # jak w Xvfb (Xorg bez urządzeń: reguły „base”)
  IFS=, read -ra MONS <<< "$KAFEL_TEST_MONITORS"; X=0; i=0; H=0; ARGS=()
  for m in "${MONS[@]}"; do
    w=${m%x*}; h=${m#*x}
    # tryb CVT dla rozmiaru (atrapa przyjmie dowolny)
    xrandr --newmode "k$i" $(cvt "$w" "$h" | sed -n 's/^Modeline "[^"]*" //p') 2>>"$OUT/xrandr.log"
    xrandr --addmode "DUMMY$i" "k$i" 2>>"$OUT/xrandr.log"
    ARGS+=(--output "DUMMY$i" --mode "k$i" --pos "${X}x0"); [ $i = 0 ] && ARGS+=(--primary)
    X=$((X + w)); [ "$h" -gt "$H" ] && H=$h; i=$((i + 1))
  done
  xrandr --fb "${X}x${H}" "${ARGS[@]}" 2>>"$OUT/xrandr.log"
  xrandr --listmonitors >>"$OUT/xrandr.log" 2>&1
else
Xvfb $DISPLAY -screen 0 ${KAFEL_TEST_SIZE}x24 -nolisten tcp >/dev/null 2>&1 & XPID=$!
fi
# prywatna magistrala sesji (portal udostępniania ekranu, powiadomienia…)
# (--print-pid: magistralę trzeba zamknąć na końcu – pozostawiona trzyma instancję inotify użytkownika, a limit
#  jest wspólny z jego prawdziwą sesją; dziesiątki zapomnianych magistral kończyły go Plasmie)
BUS=$(dbus-daemon --session --fork --print-address=1 --print-pid=1 2>/dev/null) && {
  DBUS_SESSION_BUS_ADDRESS=$(echo "$BUS" | sed -n 1p); DBUS_PID=$(echo "$BUS" | sed -n 2p); export DBUS_SESSION_BUS_ADDRESS; }
sleep 1
# KAFEL_TEST_USER="Imię" – Kafel widzi zmyśloną nazwę konta i komputera (własna przestrzeń nazw; prawdziwe konto bez zmian)
AS=(); if [ -n "$KAFEL_TEST_USER" ]; then
  sed "s|^\([^:]*:[^:]*:$(id -u):[^:]*:\)[^:]*|\1$KAFEL_TEST_USER|" /etc/passwd > "$XDG_RUNTIME_DIR/passwd"
  AS=(unshare --map-current-user --mount --uts --keep-caps sh -c 'mount --bind "$XDG_RUNTIME_DIR/passwd" /etc/passwd && hostname kafel; exec "$@"' sh)
fi
"${AS[@]}" ./build/kafel >"$OUT/kafel.log" 2>&1 & KPID=$!
sleep 3
SOCK=$(ls "$XDG_RUNTIME_DIR" | grep -m1 '^kafel-[0-9]*$' || true)
while IFS= read -r line; do
  set -- $line
  case "${1:-}" in
    sleep) sleep "$2" ;;
    shot) import -window root "$OUT/$2.png" ;;
    key) xdotool key "$2" ;;
    type) shift; xdotool type --delay 60 "$*" ;;
    move) xdotool mousemove "$2" "$3" ;;
    down) xdotool mousemove "$2" "$3" mousedown 1 ;;
    up) xdotool mouseup 1 ;;
    keydown) xdotool keydown "$2" ;;
    keyup) xdotool keyup "$2" ;;
    glide) for i in 1 2 3 4 5 6 7 8 9 10; do   # płynny ruch z wciśniętym przyciskiem: glide X1 Y1 X2 Y2
             xdotool mousemove $(( $2 + ($4-$2)*i/10 )) $(( $3 + ($5-$3)*i/10 )); sleep 0.04; done ;;
    ctrlwheel) xdotool keydown ctrl click "$2" keyup ctrl ;;   # 4 = w górę, 5 = w dół
    click) xdotool mousemove "$2" "$3" click 1 ;;
    rclick) xdotool mousemove "$2" "$3" click 3 ;;
    dclick) xdotool mousemove "$2" "$3" click --repeat 2 --delay 80 1 ;;
    drag) xdotool mousemove "$2" "$3" mousedown 1; sleep 0.2
          for i in 1 2 3 4 5 6 7 8; do xdotool mousemove $(( $2 + ($4-$2)*i/8 )) $(( $3 + ($5-$3)*i/8 )); sleep 0.05; done
          xdotool mouseup 1 ;;
    run) shift; WAYLAND_DISPLAY=$SOCK QT_QPA_PLATFORM=wayland setsid "$@" >>"$OUT/clients.log" 2>&1 & ;;
    sh) shift; bash -c "$*" >>"$OUT/sh.log" 2>&1 & ;;
  esac
done <<< "$STEPS"
kill $KPID $XPID 2>/dev/null; wait 2>/dev/null
[ -n "${DBUS_PID:-}" ] && kill "$DBUS_PID" 2>/dev/null
echo "socket=$SOCK"; cat "$OUT/kafel.log" | grep -v "^$" | head -40
INNER
