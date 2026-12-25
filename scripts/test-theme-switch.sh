#!/bin/bash
# Test przełączania wyglądu (jasny/ciemny, akcent) – w izolacji: własny HOME, XDG_RUNTIME_DIR i prywatny D-Bus,
# nic nie dotyka działającego pulpitu. Sprawdza:
#   - akcent w system.json (przeniesienie ze start.json powłoki),
#   - motyw GTK „Kafel”, schematy KDE i kdeglobals z nowym akcentem (także gdy nazwa schematu się nie zmienia),
#   - styl Qt „Kafel”: otwarty program zmienia paletę na żywo,
#   - zrzuty strony Wygląd w Ustawieniach (jasna i ciemna) do obejrzenia.
# Użycie: scripts/test-theme-switch.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
B=build-host
[ -x $B/kafel-settings ] && [ -x $B/kafel-style-demo ] || { echo "brak $B – uruchom scripts/build-host.sh"; exit 1; }
OUT="$(readlink -f "${1:-/tmp/kafel-theme-test}")"; mkdir -p "$OUT"
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kafel-theme-test.XXXXXX")" || exit 1; chmod 700 "$RUN"
trap 'rm -rf "$RUN"' EXIT
export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_DIRS=/nonexistent XDG_CONFIG_HOME="$RUN/home/.config" XDG_DATA_HOME="$RUN/home/.local/share"
export QT_QPA_PLATFORM=offscreen KAFEL_SAFE_POWER=1
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS XDG_CURRENT_DESKTOP QT_QPA_PLATFORMTHEME QT_STYLE_OVERRIDE
C="$HOME/.config"
mkdir -p "$C/kafel"
fail=0
ok()  { echo "OK    $1"; }
bad() { echo "BŁĄD  $1"; fail=1; }
pixel() { magick "$1" -format "%[hex:p{$2,$3}]" info: 2>/dev/null | cut -c1-6 | tr A-F a-f; }
setjson() {   # $1 = scheme, $2 = accent (atomowo, jak QSaveFile)
    printf '{ "appearance": { "scheme": "%s", "accent": "%s", "gtkTheme": "Kafel", "qtStyle": "kafel" } }\n' "$1" "$2" > "$C/kafel/system.json.new"
    mv "$C/kafel/system.json.new" "$C/kafel/system.json"
}

dbus-run-session -- bash -c '
set -u
C="$HOME/.config"; B="'"$B"'"
# --- 1. dawny zapis akcentu (start.json) przechodzi do system.json ---
printf "{ \"settings\": { \"accent\": \"#a33a24\" } }\n" > "$C/kafel/start.json"
printf "{ \"appearance\": { \"scheme\": \"light\", \"gtkTheme\": \"Kafel\", \"qtStyle\": \"kafel\" } }\n" > "$C/kafel/system.json"
$B/kafel-settings --set-scheme dark
grep -q "\"accent\": \"#a33a24\"" "$C/kafel/system.json" && echo "OK    akcent ze start.json zapisany w system.json" || echo "BŁĄD  akcent nie trafił do system.json: $(grep accent "$C/kafel/system.json")"
[ "$(gsettings get org.gnome.desktop.interface color-scheme)" = "'"'"'prefer-dark'"'"'" ] && echo "OK    ciemny: gsettings color-scheme" || echo "BŁĄD  color-scheme = $(gsettings get org.gnome.desktop.interface color-scheme)"
grep -qi "#a33a24" "$HOME/.local/share/themes/Kafel/gtk-3.0/gtk-dark.css" && echo "OK    motyw GTK Kafel z akcentem" || echo "BŁĄD  motyw GTK bez akcentu"
if command -v plasma-apply-colorscheme >/dev/null; then
    grep -q "^ColorScheme=KafelDark" "$C/kdeglobals" && echo "OK    kdeglobals: schemat KafelDark" || echo "BŁĄD  kdeglobals: $(grep ^ColorScheme "$C/kdeglobals")"
    # --- 2. nowy akcent przy tym samym schemacie (dawniej plasma-apply-colorscheme go pomijał) ---
    sed -i "s/#a33a24/#1f7a5c/" "$C/kafel/system.json"
    $B/kafel-settings --set-scheme dark
    sel=$(sed -n "/^\[Colors:Selection\]/,/^\[/p" "$C/kdeglobals" | grep "^BackgroundNormal=" | head -1)
    [ "$sel" = "BackgroundNormal=31,122,92" ] && echo "OK    kdeglobals: nowy akcent mimo niezmienionej nazwy schematu" || echo "BŁĄD  kdeglobals po zmianie akcentu: $sel"
    grep -q "^ColorScheme=KafelDark" "$C/kdeglobals" && echo "OK    kdeglobals: schemat dalej KafelDark" || echo "BŁĄD  kdeglobals: $(grep ^ColorScheme "$C/kdeglobals")"
    # --- 2b. wysoki kontrast także przy wyglądzie programów „KDE” (schematy Breeze); po wyłączeniu wraca Breeze ---
    look() { printf "{ \"appearance\": { \"scheme\": \"dark\", \"accent\": \"#1f7a5c\", \"gtkTheme\": \"Kafel\", \"qtStyle\": \"kde\" }, \"accessibility\": { \"contrast\": %s } }\n" "$1" > "$C/kafel/system.json"; $B/kafel-settings --set-scheme dark; }
    window() { sed -n "/^\[Colors:Window\]/,/^\[/p" "$C/kdeglobals" | grep "^BackgroundNormal="; }
    look false; gsettings monitor org.gnome.desktop.interface gtk-theme > "$HOME/gtk.log" & mon=$!; sleep 0.3
    look true; sleep 0.3; kill $mon
    grep -q "^ColorScheme=KafelDark" "$C/kdeglobals" && [ "$(window)" = "BackgroundNormal=0,0,0" ] && echo "OK    wygląd KDE: wysoki kontrast w kdeglobals" || echo "BŁĄD  wygląd KDE bez kontrastu: $(grep ^ColorScheme "$C/kdeglobals") $(window)"
    grep -q Adwaita "$HOME/gtk.log" && tail -1 "$HOME/gtk.log" | grep -q Kafel && echo "OK    otwarte programy GTK wczytują motyw od nowa" || echo "BŁĄD  gtk-theme: $(tr "\n" " " < "$HOME/gtk.log")"
    look false
    grep -q "^ColorScheme=BreezeDark" "$C/kdeglobals" && [ "$(window)" != "BackgroundNormal=0,0,0" ] && echo "OK    wygląd KDE: po wyłączeniu wraca Breeze" || echo "BŁĄD  po wyłączeniu kontrastu: $(grep ^ColorScheme "$C/kdeglobals") $(window)"
else
    echo "      (pominięto KDE: brak plasma-apply-colorscheme)"
fi
' 2>&1 | grep -E "^(OK|BŁĄD|  )" | tee "$RUN/part1"
grep -q "^BŁĄD" "$RUN/part1" && fail=1

# --- 3. styl Qt „Kafel” zmienia paletę otwartego programu ---
setjson light "#2d5aa8"
QT_STYLE_OVERRIDE=kafel QT_PLUGIN_PATH="$PWD/$B/qt-plugins" KAFEL_DEMO_GRAB="$OUT/qt-przed.png" KAFEL_DEMO_GRAB_LATE="$OUT/qt-po.png" \
    $B/kafel-style-demo >/dev/null 2>&1 &
demo=$!
sleep 2
setjson dark "#1f7a5c"
wait $demo
b1=$(pixel "$OUT/qt-przed.png" 350 600); b2=$(pixel "$OUT/qt-po.png" 350 600)
[ "$b1" = "f3f3f6" ] && ok "Qt: na starcie jasne tło okna" || bad "Qt: tło na starcie $b1"
[ "$b2" = "1c1c20" ] && ok "Qt: po zmianie ustawień ciemne tło bez ponownego uruchamiania" || bad "Qt: tło po zmianie $b2 (oczekiwane 1c1c20)"

# --- 4. zrzuty strony Wygląd ---
for sc in light dark; do
    setjson $sc "#8c1d4a"
    KAFEL_SETTINGS_GRAB="$OUT/wyglad-$sc.png:1500" $B/kafel-settings --page appearance >/dev/null 2>&1
    [ -s "$OUT/wyglad-$sc.png" ] && ok "Ustawienia → Wygląd ($sc): zrzut $OUT/wyglad-$sc.png" || bad "brak zrzutu Ustawień ($sc)"
done
a=$(pixel "$OUT/wyglad-dark.png" 233 300)
echo "      (tło Ustawień w trybie ciemnym: $a)"
exit $fail
