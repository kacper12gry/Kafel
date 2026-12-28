#!/bin/bash
# Zrzuty ekranu Kafla do README (docs/zrzuty): Kafel na Xvfb w kontenerze (scripts/test-headless.sh), programy
# Ustawienia, demo stylu Qt i programy z ../Kafel-Pliki (python3-pillow na hoście) jako klienci Wayland. Odtwarzalne – po zmianach wyglądu wystarczy uruchomić ponownie.
# Użycie: scripts/zrzuty.sh [katalog [scena…]]   (domyślnie docs/zrzuty i wszystkie: start pulpit-jasny pulpit-ciemny blokada
#         ustawienia tablet monitory programy); różne sceny mogą iść naraz w osobnych wywołaniach
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
DEST="$(readlink -f "${1:-docs/zrzuty}")"; mkdir -p "$DEST"; shift; ONLY=" $* "
[ -x build/kafel ] && [ -x build/kafel-settings ] || scripts/build.sh >/dev/null
TMP=$(mktemp -d) || exit 1
# programy na pasku zadań z ikonami: pliki .desktop dla Ustawień i demo stylu (katalog widoczny w kontenerze)
APPS="$(mktemp -d "$PWD/build/zrzuty-apps-XXXX")"; DATA="$(mktemp -d "$PWD/build/zrzuty-dane-XXXX")"
trap 'rm -rf "$TMP" "$APPS" "$DATA"' EXIT
sed -e "s|^Icon=.*|Icon=$PWD/data/kafel-settings.svg|" -e "s|^Exec=.*|Exec=$PWD/build/kafel-settings|" build/kafel-settings.desktop > "$APPS/kafel-settings.desktop"
printf '[Desktop Entry]\nType=Application\nName=Demo stylu Qt\nExec=kafel-style-demo\nIcon=applications-graphics\n' > "$APPS/kafel-style-demo.desktop"
export KAFEL_TEST_APPS="$APPS" KAFEL_TEST_USER=Ania
SETTINGS="run build/kafel-settings --page"
DEMO="run env QT_STYLE_OVERRIDE=kafel QT_PLUGIN_PATH=$PWD/build/qt-plugins build/kafel-style-demo"

# scena NAZWA [zmienne środowiska] < kroki  – zrzuty z kroków „shot X” trafiają do $DEST/X.png
scene() {
    local name=$1; shift
    [ "$ONLY" = "  " ] || [[ "$ONLY" == *" $name "* ]] || return 0
    env "$@" KAFEL_TEST_APPS="$KAFEL_TEST_APPS" scripts/test-headless.sh "$TMP/$name" >/dev/null 2>&1
    for f in "$TMP/$name"/*.png; do [ -e "$f" ] && cp "$f" "$DEST/"; done
    echo "      $name: $(cd "$TMP/$name" && ls *.png 2>/dev/null | tr '\n' ' ')"
}

# pulpit: Ustawienia i program Qt obok siebie; w jasnym – menu okna i kalendarz, w ciemnym – zasobnik i Alt+Tab
for scheme in jasny ciemny; do
    s=light; [ $scheme = ciemny ] && s=dark
    if [ $scheme = jasny ]; then
        extra="rclick 1000 15
sleep 1
shot menu-okna
key Escape
sleep 0.5
click 1305 748
sleep 1
shot kalendarz"
    else
        extra="click 1185 748
sleep 1
shot zasobnik
click 900 400
sleep 0.5
keydown alt
key Tab
sleep 1
shot alttab
keyup alt"
    fi
    scene pulpit-$scheme KAFEL_TEST_SCHEME=$s <<EOF
sleep 3
key Escape
$SETTINGS appearance
sleep 4
key super+Left
$DEMO
sleep 4
key super+Right
sleep 1.5
shot pulpit-$scheme
$extra
EOF
done

# ekran blokady
scene blokada KAFEL_TEST_SCHEME=dark <<'EOF'
sleep 3
key Escape
key super+l
sleep 2
shot blokada
EOF

# Ustawienia na całym ekranie
scene ustawienia KAFEL_TEST_SCHEME=light <<EOF
sleep 3
key Escape
$SETTINGS accessibility
sleep 4
key super+Up
sleep 1.5
shot ustawienia
EOF

# tryb tabletu: program na całym ekranie, lista okien, klawiatura ekranowa przy polu tekstowym
scene tablet KAFEL_TEST_SCHEME=dark KAFEL_TEST_TABLET=1 <<EOF
sleep 3
key Escape
$DEMO
sleep 4
$SETTINGS mouse
sleep 4
click 76 748
sleep 1.5
shot tablet-lista
key Escape
sleep 0.5
click 135 117
sleep 1.5
shot klawiatura
EOF

# dwa monitory
scene monitory KAFEL_TEST_SCHEME=light KAFEL_TEST_MONITORS=1280x720,1024x768 <<EOF
sleep 3
key Escape
move 400 300
run env KAFEL_SETTINGS_SIZE=980x600 build/kafel-settings --page notifications
sleep 4
move 1700 300
$DEMO
sleep 4
shot monitory
EOF

# sceny z własnymi programami (../Kafel-Pliki zbudowane w kontenerze do build/), na zmyślonych plikach
PLIKI="$(readlink -f ../Kafel-Pliki)"
if [ -x "$PLIKI/build/kafel-terminal" ]; then
    python3 tests/zrzuty-dane.py "$DATA"
    for p in pliki zdjecia edytor terminal; do
        sed -e "s|^Icon=.*|Icon=$PLIKI/data/kafel-$p.svg|" -e "s|^Exec=.*|Exec=$PLIKI/build/kafel-$p|" -e /^TryExec/d "$PLIKI/build/kafel-$p.desktop" > "$APPS/kafel-$p.desktop"
    done
    # cztery okna w rogach ekranu; client KAWAŁEK_POLECENIA: program Wayland z katalogu domowego sceny (gwiazdki i polskie znaki)
    client() { echo "sh cd ~; SHELL=/bin/bash WAYLAND_DISPLAY=\$(ls \$XDG_RUNTIME_DIR | grep -m1 '^kafel-[0-9]*\$') QT_QPA_PLATFORM=wayland $PLIKI/build/kafel-$*"; }
    scene programy KAFEL_TEST_SCHEME=light KAFEL_TEST_SIZE=1920x1080 KAFEL_TEST_HOME="$DATA" <<EOF
sh xdotool search --class kafel windowsize 1920 1080
sleep 3
key Escape
$(client pliki "~/Obrazy/Góry")
sleep 3
key super+Left
key super+Up
$(client zdjecia "~/Obrazy/Góry/Świt*.jpg")
sleep 3
key super+Right
key super+Up
$(client edytor "~/Dokumenty/Plan*.md")
sleep 3
key super+Left
key super+Down
$(client terminal)
sleep 3
key super+Right
key super+Down
sleep 1
type ls -go
key Return
sleep 1.5
shot programy
EOF

    # ekran Start: kafelki z tests/zrzuty-dane.py; programy z tego komputera (nazwa i ikona), których brak, są pomijane
    for p in org.mozilla.firefox gimp blender org.kde.krita org.kde.elisa org.kde.haruna; do
        for d in /usr/share /var/lib/flatpak/exports/share; do
            f="$d/applications/$p.desktop"; [ -e "$f" ] || continue
            n="$(sed -n 's/^Icon=//p' "$f" | head -1)"
            icon="$(find -L "$d/icons/hicolor" \( -path "*/scalable/apps/$n.svg" -o -path "*/256x256/apps/$n.png" -o -path "*/128x128/apps/$n.png" \) 2>/dev/null | sort -r | head -1)"
            [ -n "$icon" ] || continue
            cp -L "$icon" "$APPS/$p.${icon##*.}"
            printf '[Desktop Entry]\nType=Application\nName=%s\nExec=true\nIcon=%s\n' "$(sed -n 's/^Name=//p' "$f" | head -1 | sed 's/^GNU Image.*/GIMP/')" "$APPS/$p.${icon##*.}" > "$APPS/$p.desktop"
            break
        done
    done
    # zrzut zaraz po starcie: żywe kafelki pokazują jeszcze pierwszą stronę
    scene start KAFEL_TEST_SCHEME=dark KAFEL_TEST_HOME="$DATA" <<EOF
move 1360 400
sleep 0.5
shot start
EOF
fi
echo "zrzuty: $DEST"
