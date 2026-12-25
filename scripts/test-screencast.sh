#!/bin/bash
# Udostępnianie ekranu przez portal Kafla, jak OBS/przeglądarka – bez wylogowania i bez dotykania pulpitu:
#   Kafel (cage headless na GPU; KAFEL_TEST_SOFT=1: Qt offscreen, rysowanie programowe) na prywatnej magistrali
#   D-Bus, prawdziwy xdg-desktop-portal z plikiem kafel.portal z repozytorium (XDG_DESKTOP_PORTAL_DIR),
#   klient tests/screencast-client.py: CreateSession → SelectSources → Start, odbiór klatki przez GStreamer.
# PipeWire jest własny (test nie rusza dźwięku działającej sesji), a w połowie uruchamiany ponownie – udostępnianie ma wtedy wrócić.
# Wybór w oknie robi KAFEL_SCREENCAST_AUTO.
# Użycie: scripts/test-screencast.sh [KATALOG_WYNIKÓW]
#   KAFEL_TEST_EARLY_PORTAL=1 – jak start z konsoli: magistrala bez XDG_CURRENT_DESKTOP, xdg-desktop-portal
#   aktywowany przed Kaflem (prywatna magistrala Kafla musi go uruchomić ponownie, inaczej brak okna wyboru)
#   KAFEL_TEST_SCREENS=2 – dwa monitory (Qt offscreen, rysowanie programowe): udostępniany jest dodatkowy
# Wymaga: xdg-desktop-portal, python3-gobject, gst-launch-1.0 z pipewiresrc, cage (bez KAFEL_TEST_SOFT).
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUTDIR="$(readlink -f "${1:-/tmp/kafel-screencast-test}")"; mkdir -p "$OUTDIR"; rm -f "$OUTDIR"/*.png
SOFT="${KAFEL_TEST_SOFT:-0}"
SCREENS="${KAFEL_TEST_SCREENS:-1}"; [ "$SCREENS" = 2 ] && { SOFT=1; : "${KAFEL_SCREENCAST_AUTO=screen:extra;kafel-settings;screen}"; }
EARLY="${KAFEL_TEST_EARLY_PORTAL:-0}"
XDP=$(ls /usr/libexec/xdg-desktop-portal /usr/lib/xdg-desktop-portal /usr/lib/*/xdg-desktop-portal 2>/dev/null | head -1)
[ -n "$XDP" ] || { echo "POMINIĘTO: brak xdg-desktop-portal"; exit 77; }
gst-inspect-1.0 pipewiresrc >/dev/null 2>&1 || { echo "POMINIĘTO: brak pipewiresrc (GStreamer)"; exit 77; }
command -v pipewire >/dev/null && command -v wireplumber >/dev/null || { echo "POMINIĘTO: brak pipewire albo wireplumber"; exit 77; }
[ "$SOFT" = 1 ] || command -v cage >/dev/null || { echo "POMINIĘTO: brak cage (albo KAFEL_TEST_SOFT=1)"; exit 77; }
[ -x build-host/kafel ] || scripts/build-host.sh >/dev/null
UIDN=$(id -u)
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kafel-sc.XXXXXX")" || exit 1; mkdir -p "$RUN/home" "$RUN/portals" "$RUN/home/.config/xdg-desktop-portal"; chmod 700 "$RUN"
cp data/kafel.portal "$RUN/portals/"
cp data/kafel-portals.conf "$RUN/home/.config/xdg-desktop-portal/"
ours() { for p in $(pgrep -u "$UIDN" "$@"); do
             { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -q "^XDG_RUNTIME_DIR=$RUN$" && echo "$p"; done; }
cleanup() {
    # najpierw sam Kafel, łagodnie: usuwa blokadę swojego ekranu X, a cage kończy się za nim i usuwa swoją
    kill $(ours -x kafel) 2>/dev/null && sleep 1.5
    kill -9 $(ours) 2>/dev/null || true
    cp "$RUN"/*.log "$OUTDIR/" 2>/dev/null
    mountpoint -q "$RUN/doc" && fusermount3 -uz "$RUN/doc"
    rm -rf --one-file-system "$RUN"
}
trap cleanup EXIT

export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_HOME="$RUN/home/.config" XDG_CURRENT_DESKTOP=Kafel
export XDG_DESKTOP_PORTAL_DIR="$RUN/portals"
export KAFEL_SCREENCAST_AUTO="${KAFEL_SCREENCAST_AUTO-screen;kafel-settings;screen}"   # wybory bez okna dialogowego: ekran, okno Ustawień, znowu ekran
export KAFEL_SESSION=1 KAFEL_SAFE_POWER=1 KAFEL_SKIP_AGENT=1 KAFEL_XWAYLAND=0 QT_FORCE_STDERR_LOGGING=1
export WLR_BACKENDS=headless WLR_RENDERER=gles2 WLR_HEADLESS_OUTPUTS=1 WLR_RENDER_DRM_DEVICE="$(ls /dev/dri/renderD* | head -1)"
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS XDG_SESSION_ID XDG_SESSION_DESKTOP PIPEWIRE_RUNTIME_DIR PIPEWIRE_REMOTE
if [ "$EARLY" = 1 ]; then
    # prawdziwa ścieżka prywatnej magistrali (bez trybu bezpiecznego); autostart systemu wyłączony
    unset XDG_CURRENT_DESKTOP KAFEL_SAFE_POWER
    mkdir -p "$RUN/xdg"; export XDG_CONFIG_DIRS="$RUN/xdg" KAFEL_PRIVATE_BUS=1
fi

PLATFORM=offscreen
if [ "$SCREENS" = 2 ]; then
    # który jest główny, Qt losuje przy starcie – dodatkowy odczytujemy z dziennika
    echo '{"screens":[{"name":"LEWY","x":0,"y":0,"width":1024,"height":600,"logicalDpi":96,"dpr":1},{"name":"PRAWY","x":1024,"y":0,"width":1280,"height":720,"logicalDpi":96,"dpr":1}]}' > "$RUN/ekrany.json"
    PLATFORM="offscreen:configfile=$RUN/ekrany.json"
fi
fail=0
ok() { echo "OK    $1"; }
bad() { echo "BŁĄD  $1"; fail=1; }

dbus-run-session -- bash -c '
    set -u
    LOG="$XDG_RUNTIME_DIR/kafel.log"
    # własny PipeWire (WirePlumber bez sprzętu: profil policy) – test nie rusza dźwięku ani udostępniania w działającej sesji
    sound() {
        pipewire >> "$XDG_RUNTIME_DIR/pipewire.log" 2>&1 & PW=$!
        for _ in $(seq 50); do [ -S "$XDG_RUNTIME_DIR/pipewire-0" ] && break; sleep 0.1; done
        wireplumber -p policy >> "$XDG_RUNTIME_DIR/wireplumber.log" 2>&1 & WP=$!
    }
    sound
    # portal aktywowany przez magistralę, zanim Kafel ustawi środowisko (jak program Qt pytający o ustawienia)
    [ "'"$EARLY"'" = 1 ] && gdbus call --session -d org.freedesktop.portal.Desktop -o /org/freedesktop/portal/desktop \
        -m org.freedesktop.DBus.Peer.Ping > /dev/null 2>&1
    if [ "'"$SOFT"'" = 1 ]; then
        QT_QPA_PLATFORM="'"$PLATFORM"'" QT_QUICK_BACKEND=software ./build-host/kafel > "$LOG" 2>&1 &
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
    for kind in screen window restart; do
        [ $kind = restart ] && { kill $WP $PW; wait $WP $PW; sleep 1; sound; sleep 1; }
        # ekran: kursor w obrazie (cursor_mode=2 – Discord prosi tylko o ten), okno: kursor ukryty
        types=1; cursor=2; [ $kind = window ] && { types=2; cursor=1; }
        rm -f "$XDG_RUNTIME_DIR/node"
        SC_TYPES=$types SC_CURSOR=$cursor SC_NODE_FILE="$XDG_RUNTIME_DIR/node" timeout 40 python3 tests/screencast-client.py 20 8 \
            > "$XDG_RUNTIME_DIR/client-$kind.log" 2>&1 &
        CLIENT=$!
        for _ in $(seq 40); do [ -s "$XDG_RUNTIME_DIR/node" ] && break; sleep 0.5; done
        if [ -s "$XDG_RUNTIME_DIR/node" ]; then
            timeout 15 gst-launch-1.0 -q pipewiresrc path=$(cat "$XDG_RUNTIME_DIR/node") num-buffers=4 ! videoconvert \
                ! pngenc snapshot=true ! filesink location="$XDG_RUNTIME_DIR/$kind.png" > "$XDG_RUNTIME_DIR/gst-$kind.log" 2>&1
        fi
        wait $CLIENT
    done
' > "$RUN/runner.log" 2>&1 &
wait $! 2>/dev/null
cp "$RUN"/*.png "$OUTDIR/" 2>/dev/null

LOG="$RUN/kafel.log"
grep -q "portal udostępniania ekranu Kafla" "$LOG" && ok "Kafel zarejestrował portal na D-Bus" || bad "portal Kafla nie wstał"
[ "$EARLY" = 1 ] && { grep -q "wystartował bez XDG_CURRENT_DESKTOP=Kafel" "$LOG" \
    && ok "portal uruchomiony przed Kaflem został uruchomiony ponownie" || bad "portal sprzed Kafla nie został uruchomiony ponownie"; }
grep -q "PipeWire połączony" "$LOG" && ok "PipeWire połączony" || bad "brak połączenia z PipeWire"
for kind in screen window restart; do
    if grep -q "^Start: odpowiedź 0" "$RUN/client-$kind.log" 2>/dev/null; then
        ok "$kind: portal → Kafel → Start z węzłem PipeWire ($(grep -o "strumienie PipeWire:.*" "$RUN/client-$kind.log" | cut -c1-90))"
    else
        bad "$kind: $(tail -2 "$RUN/client-$kind.log" 2>/dev/null | tr '\n' ' ')"
    fi
    if [ -s "$OUTDIR/$kind.png" ]; then
        info=$(python3 -I - "$OUTDIR/$kind.png" <<'EOF'
import sys
from PyQt6.QtGui import QImage
img = QImage(sys.argv[1])
cols = set()
for y in range(0, img.height(), 16):
    for x in range(0, img.width(), 16):
        c = img.pixelColor(x, y); cols.add((c.red() // 32, c.green() // 32, c.blue() // 32))
print(f"{img.width()}x{img.height()} kolorów:{len(cols)}")
EOF
)
        case "$info" in *"kolorów:1") bad "$kind: klatka jednolita ($info)";; *) ok "$kind: klatka odebrana ($info) → $OUTDIR/$kind.png";; esac
    else
        bad "$kind: brak klatki ze strumienia"
    fi
done
if [ "$SCREENS" = 2 ]; then
    if grep -q "ekran dodatkowy LEWY" "$LOG"; then name=LEWY size="1024 x 600" at="(0, 0)"; else name=PRAWY size="1280 x 720" at="(1024, 0)"; fi
    grep -q "udostępnianie całego ekranu $name" "$LOG" && ok "udostępniony monitor dodatkowy ($name)" || bad "nie ten monitor"
    file "$OUTDIR/screen.png" | grep -q "$size" && ok "klatka ma jego rozmiar" || bad "rozmiar klatki: $(file "$OUTDIR/screen.png")"
    grep -qF "'position': $at" "$RUN/client-screen.log" && ok "program zna położenie monitora $at" || bad "położenie: $(grep strumienie "$RUN/client-screen.log")"
fi
grep -E "udostępnianie|PipeWire: błąd" "$LOG" | sed 's/^/      /'
exit $fail
