#!/bin/bash
# Wideo YUV przez GPU bez kopiowania: Kafel w izolacji jako klient cage (headless, prawdziwe GPU – cage służy
# tu tylko za ekran testowy z GPU i zrzutem screencopy; sesja Kafla go nie używa),
# w nim GStreamer wysyła klatki NV12/P010 jako dmabuf (VA-API → waylandsink). Sprawdza, że kafel-dmabuf
# przyjął bufory YUV (bez „odrzucono bufor”) i że na wyjściu widać paski obrazu testowego we właściwych
# kolorach (zrzut przez screencopy hosta – grabWindow Qt nie pokazuje podpowierzchni, a waylandsink ich używa).
# Użycie: scripts/test-yuv.sh [WYJŚCIE.png] [format: NV12|I420|YU24|P010|P012|AR24|shm] [SZERxWYS]
# (rozmiar < 720 linii: GStreamer koduje w BT.601, Kafel bez informacji od programu też tak zgaduje)
# Wymaga: cage, grim, gst-launch-1.0 z waylandsink i vapostproc (gstreamer1-plugins-bad, sterownik VA-API).
# Uwaga: YV12 z vapostproc ma zamienione Cb/Cr (tak samo pokazuje go wlroots) – błąd GStreamera/VA, nie Kafla.
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-yuv-test.png}")"; FMT="${2:-NV12}"; SIZE="${3:-1280x720}"; DELAY=12
[ -x build-host/kafel ] || scripts/build-host.sh >/dev/null
for t in cage grim; do command -v $t >/dev/null || { echo "POMINIĘTO: brak $t (narzędzie testowe)"; exit 77; }; done
for el in waylandsink vapostproc; do
    gst-inspect-1.0 "$el" >/dev/null 2>&1 || { echo "POMINIĘTO: brak elementu GStreamer $el"; exit 77; }
done
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kafel-yuv-test.XXXXXX")" || exit 1; mkdir -p "$RUN/home"; chmod 700 "$RUN"
ours() { for p in $(pgrep -u "$(id -u)" "$@"); do
             { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -q "^XDG_RUNTIME_DIR=$RUN$" && echo "$p"; done; }
cleanup() {
    # najpierw sam Kafel, łagodnie: usuwa blokadę swojego ekranu X, a cage kończy się za nim i usuwa swoją
    kill $(ours -x kafel) 2>/dev/null && sleep 1.5
    kill -9 $(ours) 2>/dev/null || true
    cp "$RUN/kafel.log" "${OUT%.png}.session.log" 2>/dev/null
    cp "$RUN/gst.log" "${OUT%.png}.gst.log" 2>/dev/null
    rm -rf "$RUN"
}
trap cleanup EXIT
rm -f "$OUT"
export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_DIRS=/nonexistent XDG_CONFIG_HOME="$RUN/home/.config"
export WLR_BACKENDS=headless WLR_RENDERER=gles2 WLR_HEADLESS_OUTPUTS=1
export WLR_RENDER_DRM_DEVICE="$(ls /dev/dri/renderD* | head -1)"
export KAFEL_SKIP_AGENT=1 KAFEL_GRAB="$OUT:$DELAY" KAFEL_DMABUF_DEBUG=1 KAFEL_SESSION=1 KAFEL_SAFE_POWER=1
export QT_FORCE_STDERR_LOGGING=1
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS XDG_SESSION_ID XDG_CURRENT_DESKTOP XDG_SESSION_DESKTOP
LOG="$RUN/kafel.log"
dbus-run-session -- env QT_QPA_PLATFORM=wayland cage -d -- "$PWD/build-host/kafel" >"$LOG" 2>&1 &

# gniazdo Kafla (nie cage): nazwa z logu
SOCK=""
for _ in $(seq 40); do
    SOCK="$(grep -oE 'gniazdo Wayland [^ ,]+' "$LOG" 2>/dev/null | tail -1 | awk '{print $NF}')"
    [ -n "$SOCK" ] && [ -S "$RUN/$SOCK" ] && break
    sleep 0.25
done
[ -n "$SOCK" ] || { echo "BŁĄD  Kafel nie wystartował"; tail -20 "$LOG"; exit 1; }
sleep 2
case "$FMT" in          # nazwy GStreamer → fourcc DRM
    YUY2) DRM=YUYV ;;
    I420) DRM=YU12 ;;
    *)    DRM="$FMT" ;;
esac
# modyfikator (np. kafelkowanie AMD) bierzemy z szablonu vapostproc – bez niego negocjacja się nie uda
MOD="$(gst-inspect-1.0 vapostproc | grep -oE "\b$DRM:0x[0-9a-f]+" | head -1)"
CAPS="video/x-raw(memory:DMABuf),format=DMA_DRM,drm-format=${MOD:-$DRM}"
POSTPROC="vapostproc !"
if [ "$FMT" = shm ]; then   # próba kontrolna: klatki BGRx przez wl_shm (bez GPU)
    DRM=BGRx; CAPS="video/x-raw,format=BGRx"; POSTPROC="videoconvert !"
fi
WAYLAND_DISPLAY="$SOCK" GST_DEBUG=${KAFEL_TEST_GST_DEBUG:-waylandsink:3} gst-launch-1.0 -q \
    videotestsrc pattern=smpte is-live=true ! "video/x-raw,width=${SIZE%x*},height=${SIZE#*x},framerate=30/1" \
    ! $POSTPROC "$CAPS" ! waylandsink fullscreen=false >"$RUN/gst.log" 2>&1 &
GST_PID=$!
sleep $((DELAY - 2))
# zrzut tego, co Kafel naprawdę wysłał na wyjście (screencopy hosta), gdy jest grim; inaczej zrzut Kafla
HOSTSOCK="$(ls "$RUN" | grep -E '^wayland-[0-9]+$' | head -1)"
if command -v grim >/dev/null && [ -n "$HOSTSOCK" ]; then
    WAYLAND_DISPLAY="$HOSTSOCK" grim "${OUT%.png}.host.png" 2>/dev/null && SHOT="${OUT%.png}.host.png"
fi

fail=0
grep -q "kafel-dmabuf: aktywne" "$LOG" && echo "OK    kafel-dmabuf aktywne: $(grep -o 'YUV: [0-9]*' "$LOG" | head -1)" \
    || { echo "BŁĄD  kafel-dmabuf nieaktywne"; fail=1; }
grep -q "wp_color_representation_v1 aktywne" "$LOG" && echo "OK    wp_color_representation_v1" \
    || { echo "BŁĄD  brak wp_color_representation_v1"; fail=1; }
if grep -q "odrzucono bufor\|import bufora nieudany" "$LOG"; then
    echo "BŁĄD  bufory YUV odrzucone:"; grep "odrzucono bufor\|import bufora nieudany" "$LOG" | head -3; fail=1
else
    echo "OK    bufory $FMT przyjęte"
fi
if kill -0 "$GST_PID" 2>/dev/null; then echo "OK    GStreamer odtwarza ($CAPS)"
else echo "BŁĄD  GStreamer nie działa:"; head -5 "$RUN/gst.log"; fail=1; fi
sleep 3
SHOT="${SHOT:-$OUT}"
[ -s "$SHOT" ] || { echo "BŁĄD  brak zrzutu"; exit 1; }
# pasy SMPTE (videotestsrc: 100%): w jednym wierszu muszą wystąpić po kolei biały, żółty, cyjan, zielony, magenta, czerwony
# i niebieski (z tolerancją) – złe przeliczenie YUV→RGB albo puste okno nie przejdą
# poza 720p vapostproc koduje z odchyłką ~25 (wlroots pokazuje te same wartości) – większa tolerancja
TOL=24; [ "$SIZE" = 1280x720 ] || TOL=32
python3 -I - "$SHOT" "$TOL" <<'EOF' || fail=1
import sys
from PyQt6.QtGui import QImage
img = QImage(sys.argv[1])
bars = [("biały", (255, 255, 255)), ("żółty", (255, 255, 0)), ("cyjan", (0, 255, 255)), ("zielony", (0, 255, 0)),
        ("magenta", (255, 0, 255)), ("czerwony", (255, 0, 0)), ("niebieski", (0, 0, 255))]
TOL = int(sys.argv[2])
best = []
for y in range(0, img.height(), 4):
    i, found = 0, []
    for x in range(img.width()):
        c = img.pixelColor(x, y)
        ref = bars[i][1]
        if max(abs(c.red() - ref[0]), abs(c.green() - ref[1]), abs(c.blue() - ref[2])) <= TOL:
            found.append(bars[i][0]); i += 1
            if i == len(bars):
                break
    if len(found) > len(best):
        best = found
    if len(best) == len(bars):
        break
ok = len(best) == len(bars)
print(("OK    " if ok else "BŁĄD  ") + "paski SMPTE na ekranie: " + (", ".join(best) or "brak"))
sys.exit(0 if ok else 1)
EOF
echo "zrzut: $SHOT"
exit $fail
