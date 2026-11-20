#!/bin/bash
# Koniec udostępniania w trakcie przesyłania klatek (jak „Zakończ live” w Discordzie), wiele razy z rzędu:
#   Kafel (cage headless na GPU) z animowanym wideo na ekranie, kursor w obrazie (cursor_mode=2), odbiorca
#   pipewiresrc pobiera klatki, a program zamyka sesję portalu. Kafel nie może przy tym paść (wyścig wątku
#   renderowania z usuwaniem strumienia).
# Użycie: scripts/test-screencast-stop.sh [KATALOG_WYNIKÓW]   (ITER=liczba powtórzeń, domyślnie 15)
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUTDIR="$(readlink -f "${1:-/tmp/kafel-screencast-test}")"; mkdir -p "$OUTDIR"; rm -f "$OUTDIR"/*.png
SOFT="${KAFEL_TEST_SOFT:-0}"
EARLY="${KAFEL_TEST_EARLY_PORTAL:-0}"
XDP=$(ls /usr/libexec/xdg-desktop-portal /usr/lib/xdg-desktop-portal /usr/lib/*/xdg-desktop-portal 2>/dev/null | head -1)
[ -n "$XDP" ] || { echo "POMINIĘTO: brak xdg-desktop-portal"; exit 77; }
gst-inspect-1.0 pipewiresrc >/dev/null 2>&1 || { echo "POMINIĘTO: brak pipewiresrc (GStreamer)"; exit 77; }
[ "$SOFT" = 1 ] || command -v cage >/dev/null || { echo "POMINIĘTO: brak cage (albo KAFEL_TEST_SOFT=1)"; exit 77; }
[ -x build-host/kafel ] || scripts/build-host.sh >/dev/null
UIDN=$(id -u)
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kafel-sc.XXXXXX")"; mkdir -p "$RUN/home" "$RUN/portals" "$RUN/home/.config/xdg-desktop-portal"; chmod 700 "$RUN"
cp data/kafel.portal "$RUN/portals/"
cp data/kafel-portals.conf "$RUN/home/.config/xdg-desktop-portal/"
cleanup() {
    for p in $(pgrep -u "$UIDN"); do
        { tr '\0' '\n' < /proc/$p/environ | grep -q "^XDG_RUNTIME_DIR=$RUN$" && kill -9 "$p"; } 2>/dev/null
    done
    cp "$RUN"/*.log "$OUTDIR/" 2>/dev/null
    rm -rf "$RUN"
}
trap cleanup EXIT

export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_HOME="$RUN/home/.config" XDG_CURRENT_DESKTOP=Kafel
export XDG_DESKTOP_PORTAL_DIR="$RUN/portals" PIPEWIRE_RUNTIME_DIR="/run/user/$UIDN"
export KAFEL_SCREENCAST_AUTO="$(printf "screen;%.0s" $(seq ${ITER:-15}))"   # wybory bez okna dialogowego: najpierw ekran, potem okno Ustawień
export KAFEL_SESSION=1 KAFEL_SAFE_POWER=1 KAFEL_SKIP_AGENT=1 KAFEL_XWAYLAND=0 QT_FORCE_STDERR_LOGGING=1
export WLR_BACKENDS=headless WLR_RENDERER=gles2 WLR_HEADLESS_OUTPUTS=1 WLR_RENDER_DRM_DEVICE="$(ls /dev/dri/renderD* | head -1)"
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS XDG_SESSION_ID XDG_SESSION_DESKTOP
if [ "$EARLY" = 1 ]; then
    # prawdziwa ścieżka prywatnej magistrali (bez trybu bezpiecznego); autostart systemu wyłączony
    unset XDG_CURRENT_DESKTOP KAFEL_SAFE_POWER
    mkdir -p "$RUN/xdg"; export XDG_CONFIG_DIRS="$RUN/xdg" KAFEL_PRIVATE_BUS=1
fi

fail=0
ok() { echo "OK    $1"; }
bad() { echo "BŁĄD  $1"; fail=1; }

dbus-run-session -- bash -c '
    set -u
    LOG="$XDG_RUNTIME_DIR/kafel.log"
    # portal aktywowany przez magistralę, zanim Kafel ustawi środowisko (jak program Qt pytający o ustawienia)
    [ "'"$EARLY"'" = 1 ] && gdbus call --session -d org.freedesktop.portal.Desktop -o /org/freedesktop/portal/desktop \
        -m org.freedesktop.DBus.Peer.Ping > /dev/null 2>&1
    if [ "'"$SOFT"'" = 1 ]; then
        QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ./build-host/kafel > "$LOG" 2>&1 &
    else
        QT_QPA_PLATFORM=wayland cage -d -- ./build-host/kafel > "$LOG" 2>&1 &
    fi
    for _ in $(seq 40); do grep -q "gniazdo Wayland" "$LOG" 2>/dev/null && break; sleep 0.25; done
    SOCK=$(grep -oE "gniazdo Wayland [^ ,]+" "$LOG" | tail -1 | cut -d" " -f3)
    [ "'"$EARLY"'" = 1 ] || "'"$XDP"'" > "$XDG_RUNTIME_DIR/portal.log" 2>&1 &
    sleep 2
    # okno do udostępnienia: Ustawienia Kafla
    WAYLAND_DISPLAY=$SOCK QT_QPA_PLATFORM=wayland ./build-host/kafel-settings > "$XDG_RUNTIME_DIR/settings.log" 2>&1 &
    sleep 3
    WAYLAND_DISPLAY=$SOCK gst-launch-1.0 -q videotestsrc pattern=ball is-live=true ! video/x-raw,width=640,height=480,framerate=60/1 ! waylandsink > "$XDG_RUNTIME_DIR/anim.log" 2>&1 &
    sleep 2
    for i in $(seq ${ITER:-15}); do
        rm -f "$XDG_RUNTIME_DIR/node"
        SC_TYPES=1 SC_CURSOR=2 SC_NODE_FILE="$XDG_RUNTIME_DIR/node" timeout 30 python3 tests/screencast-client.py 10 2 > "$XDG_RUNTIME_DIR/c.log" 2>&1 &
        C=$!
        for _ in $(seq 40); do [ -s "$XDG_RUNTIME_DIR/node" ] && break; sleep 0.25; done
        gst-launch-1.0 -q pipewiresrc path=$(cat "$XDG_RUNTIME_DIR/node" 2>/dev/null || echo 0) ! fakesink > /dev/null 2>&1 &
        G=$!
        wait $C
        sleep 0.3; kill $G 2>/dev/null; wait $G 2>/dev/null
        if pgrep -f "build-host/kafel$" >/dev/null; then echo "iter $i ok"; else echo "iter $i KAFEL PADŁ"; break; fi
    done
' > "$RUN/runner.log" 2>&1 &
wait $! 2>/dev/null
cp "$RUN"/*.png "$OUTDIR/" 2>/dev/null

n=$(grep -c "^iter .* ok" "$RUN/runner.log")
cp "$RUN/kafel.log" "$OUTDIR/" 2>/dev/null
if grep -q "PADŁ" "$RUN/runner.log" || [ "$n" -lt "${ITER:-15}" ]; then
    echo "BŁĄD  Kafel padł po $n zakończeniach udostępniania"; exit 1
fi
echo "OK    $n × zakończenie udostępniania w trakcie przesyłania klatek – Kafel działa"
exit 0
