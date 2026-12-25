#!/bin/bash
# Zrzuty ekranu Kafla do README (docs/zrzuty): Kafel na Xvfb w kontenerze (scripts/test-headless.sh), programy
# Ustawienia i demo stylu Qt jako klienci Wayland. Odtwarzalne – po zmianach wyglądu wystarczy uruchomić ponownie.
# Użycie: scripts/zrzuty.sh [katalog]   (domyślnie docs/zrzuty)
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
DEST="$(readlink -f "${1:-docs/zrzuty}")"; mkdir -p "$DEST"
[ -x build/kafel ] && [ -x build/kafel-settings ] || scripts/build.sh >/dev/null
TMP=$(mktemp -d) || exit 1
# programy na pasku zadań z ikonami: pliki .desktop dla Ustawień i demo stylu (katalog widoczny w kontenerze)
APPS="$PWD/build/zrzuty-apps"; mkdir -p "$APPS"
sed "s|^Exec=.*|Exec=$PWD/build/kafel-settings|" build/kafel-settings.desktop > "$APPS/kafel-settings.desktop"
printf '[Desktop Entry]\nType=Application\nName=Demo stylu Qt\nExec=kafel-style-demo\nIcon=applications-graphics\n' > "$APPS/kafel-style-demo.desktop"
export KAFEL_TEST_APPS="$APPS"
SETTINGS="run build/kafel-settings --page"
DEMO="run env QT_STYLE_OVERRIDE=kafel QT_PLUGIN_PATH=$PWD/build/qt-plugins build/kafel-style-demo"

# scena NAZWA [zmienne środowiska] < kroki  – zrzuty z kroków „shot X” trafiają do $DEST/X.png
scene() {
    local name=$1; shift
    env "$@" KAFEL_TEST_APPS="$KAFEL_TEST_APPS" scripts/test-headless.sh "$TMP/$name" >/dev/null 2>&1
    for f in "$TMP/$name"/*.png; do [ -e "$f" ] && cp "$f" "$DEST/"; done
    echo "      $name: $(cd "$TMP/$name" && ls *.png 2>/dev/null | tr '\n' ' ')"
}

# ekran Start: zrzut z prawdziwej sesji (docs/zrzuty/start.png) – w kontenerze jest tylko kilka programów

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
$SETTINGS power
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
$SETTINGS display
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
run env KAFEL_SETTINGS_SIZE=980x600 build/kafel-settings --page display
sleep 4
move 1700 300
$DEMO
sleep 4
shot monitory
EOF

rm -rf "$TMP" "$APPS"
echo "zrzuty: $DEST"
