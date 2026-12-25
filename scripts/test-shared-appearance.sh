#!/bin/bash
# Test wspólnych ustawień wyglądu: w sesji Kafla programy GTK/KDE mają wygląd Kafla, a po wylogowaniu
# (i po awarii Kafla) wraca konfiguracja sprzed sesji, np. Plasmy. Prawdziwy kafel-session w izolacji
# (headless, prywatny D-Bus, czysty HOME udający konfigurację Plasmy) – nie rusza działającego pulpitu.
# Użycie: scripts/test-shared-appearance.sh
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
[ -x build-host/kafel ] && [ -f build-host/kafel-session ] || { echo "brak build-host – uruchom scripts/build-host.sh"; exit 1; }
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kafel-appearance-test.XXXXXX")" || exit 1; chmod 700 "$RUN"
ours() { for p in $(pgrep -u "$(id -u)"); do
             { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -q "^XDG_RUNTIME_DIR=$RUN$" && echo "$p"; done; }
# tylko Kafel tego testu (po XDG_RUNTIME_DIR) – obok mogą iść inne zestawy z tym samym plikiem programu
stop_kafel() { for p in $(pgrep -u "$(id -u)" -f "^$PWD/build-host/kafel\$"); do
                   { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -qx "XDG_RUNTIME_DIR=$RUN" && kill "-$1" "$p"; done; }
export RUN; export -f stop_kafel
cleanup() { kill -9 $(ours) 2>/dev/null; rm -rf "$RUN"; }
trap cleanup EXIT
sed -e "s|^KAFEL_BIN=.*|KAFEL_BIN=\"$PWD/build-host/kafel\"|" \
    build-host/kafel-session > "$RUN/kafel-session"; chmod +x "$RUN/kafel-session"

export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_DIRS=/nonexistent XDG_CONFIG_HOME="$RUN/home/.config"
export KAFEL_SKIP_AGENT=1 KAFEL_XWAYLAND=0
export KAFEL_SESSION_MODE=headless   # nigdy KMS w teście: nie przejmujemy karty działającego pulpitu
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS XDG_SESSION_ID XDG_CURRENT_DESKTOP XDG_SESSION_DESKTOP
C="$HOME/.config"
gs() { gsettings get org.gnome.desktop.interface "$1" 2>/dev/null; }

plasma_config() {   # stan „jak w Plasmie”
    rm -rf "${RUN:?}/home"; mkdir -p "$C/gtk-3.0" "$C/gtk-4.0" "$C/kafel"
    printf '[Settings]\ngtk-font-name=Noto Sans,  10\ngtk-theme-name=Breeze\ngtk-cursor-theme-name=breeze_cursors\n' > "$C/gtk-3.0/settings.ini"
    cp "$C/gtk-3.0/settings.ini" "$C/gtk-4.0/settings.ini"
    printf "@import 'colors.css';\n" > "$C/gtk-4.0/gtk.css"
    printf '[General]\nColorScheme=BreezeDark\n' > "$C/kdeglobals"
    printf '{ "appearance": { "scheme": "light", "gtkTheme": "Kafel", "qtStyle": "kafel" }, "accessibility": { "contrast": true, "reduceMotion": true } }\n' > "$C/kafel/system.json"
    dbus-run-session -- gsettings set org.gnome.desktop.interface gtk-theme Breeze
    dbus-run-session -- gsettings set org.gnome.desktop.interface color-scheme prefer-dark
    sha1sum "$C/gtk-3.0/settings.ini" "$C/gtk-4.0/gtk.css" > "$RUN/before.sum"
}
fail=0
ok()  { echo "OK    $1"; }
bad() { echo "BŁĄD  $1"; fail=1; }
check_restored() {   # $1 = opis
    if sha1sum -c --quiet "$RUN/before.sum" 2>/dev/null; then ok "$1: settings.ini i gtk-4.0/gtk.css jak przed sesją"
    else bad "$1: pliki GTK inne niż przed sesją"; diff <(printf '[Settings]\ngtk-font-name=Noto Sans,  10\n') "$C/gtk-3.0/settings.ini" | head -5; fi
    [ "$(dbus-run-session -- gsettings get org.gnome.desktop.interface gtk-theme)" = "'Breeze'" ] && ok "$1: gsettings gtk-theme = Breeze" || bad "$1: gsettings gtk-theme nie wrócił"
    [ "$(dbus-run-session -- gsettings get org.gnome.desktop.interface color-scheme)" = "'prefer-dark'" ] && ok "$1: gsettings color-scheme = prefer-dark" || bad "$1: color-scheme nie wrócił"
    grep -q "^ColorScheme=BreezeDark$" "$C/kdeglobals" && ok "$1: schemat kolorów KDE = BreezeDark" || bad "$1: kdeglobals ColorScheme = $(grep ^ColorScheme "$C/kdeglobals")"
    [ "$(dbus-run-session -- bash -c 'gsettings get org.gnome.desktop.interface enable-animations; gsettings get org.gnome.desktop.a11y.interface high-contrast' | tr '\n' ' ')" = "true false " ] \
        && ! grep -q AnimationDurationFactor "$C/kdeglobals" && ok "$1: animacje i kontrast jak przed sesją" || bad "$1: animacje albo kontrast nie wróciły"
    [ ! -e "$HOME/.local/state/kafel/shared-appearance.json" ] && ok "$1: migawka usunięta" || bad "$1: migawka została"
}

# --- 1. sesja i zwykłe wylogowanie (Kafel kończy się sam) ---
plasma_config
dbus-run-session -- bash -c '
    "$XDG_RUNTIME_DIR/kafel-session" &
    sleep 7
    gsettings get org.gnome.desktop.interface gtk-theme > "$XDG_RUNTIME_DIR/during.gtk"
    gsettings get org.gnome.desktop.interface color-scheme > "$XDG_RUNTIME_DIR/during.scheme"
    cp "$HOME/.config/gtk-4.0/gtk.css" "$XDG_RUNTIME_DIR/during.css" 2>/dev/null
    cp "$HOME/.config/gtk-3.0/settings.ini" "$XDG_RUNTIME_DIR/during.ini"
    gsettings get org.gnome.desktop.interface enable-animations > "$XDG_RUNTIME_DIR/during.access"
    gsettings get org.gnome.desktop.a11y.interface high-contrast >> "$XDG_RUNTIME_DIR/during.access"
    grep "^AnimationDurationFactor=" "$HOME/.config/kdeglobals" >> "$XDG_RUNTIME_DIR/during.access"
    grep "^ColorScheme=" "$HOME/.config/kdeglobals" > "$XDG_RUNTIME_DIR/during.kde"
    stop_kafel TERM      # wylogowanie: Kafel kończy się, host i skrypt za nim
    wait
'
[ "$(cat "$RUN/during.gtk")" = "'Kafel'" ] && ok "w sesji: gsettings gtk-theme = Kafel" || bad "w sesji: gtk-theme = $(cat "$RUN/during.gtk")"
[ "$(cat "$RUN/during.scheme")" = "'default'" ] && ok "w sesji: jasny motyw z ustawień Kafla" || bad "w sesji: color-scheme = $(cat "$RUN/during.scheme")"
grep -q "kafel-theme" "$RUN/during.css" 2>/dev/null && ok "w sesji: nakładka libadwaita Kafla (mimo kolorów Plasmy w gtk.css)" || bad "w sesji: brak nakładki gtk-4.0/gtk.css"
grep -q "^gtk-font-name=Noto Sans,  10$" "$RUN/during.ini" && grep -q "^gtk-theme-name=Kafel$" "$RUN/during.ini" \
    && ok "w sesji: settings.ini zmieniony bez utraty innych kluczy" || { bad "w sesji: settings.ini uszkodzony"; cat "$RUN/during.ini"; }
if command -v plasma-apply-colorscheme >/dev/null; then
    grep -q "^ColorScheme=Kafel$" "$RUN/during.kde" && ok "w sesji: schemat kolorów KDE = Kafel" || bad "w sesji: kdeglobals $(cat "$RUN/during.kde")"
fi
[ "$(tr '\n' ' ' < "$RUN/during.access")" = "false true AnimationDurationFactor=0 " ] && ok "w sesji: programy dostają wysoki kontrast i mniej animacji" || bad "w sesji: dostępność = $(tr '\n' ' ' < "$RUN/during.access")"
grep -q "theme_bg_color #ffffff" "$RUN/during.css" && ok "w sesji: kolory GTK w wysokim kontraście" || bad "w sesji: gtk.css bez kontrastu"
check_restored "po wylogowaniu"
grep -q "przywrócono ustawienia sprzed sesji" "$HOME/.local/state/kafel/session.log" || bad "brak wpisu o przywróceniu w session.log"

# --- 2. awaria, której strażnik nie naprawia (SIGKILL; wznawianie: test-crash.sh) – przywraca skrypt sesji ---
plasma_config
dbus-run-session -- bash -c '
    KAFEL_NO_RECOVERY=1 "$XDG_RUNTIME_DIR/kafel-session" &
    sleep 7
    gsettings get org.gnome.desktop.interface gtk-theme > "$XDG_RUNTIME_DIR/during2.gtk"
    stop_kafel KILL
    wait
'
[ "$(cat "$RUN/during2.gtk")" = "'Kafel'" ] && ok "w sesji (2): gtk-theme = Kafel" || bad "w sesji (2): gtk-theme = $(cat "$RUN/during2.gtk")"
check_restored "po awarii Kafla" || true
[ $fail = 1 ] && grep -E "wspólny wygląd|kafel-session" "$HOME/.local/state/kafel/session.log" | tail -8

# --- 3. pozostałość po starej wersji: wygląd Kafla „przeciekł” do Plasmy bez migawki ---
plasma_config
dbus-run-session -- gsettings set org.gnome.desktop.interface gtk-theme Kafel
printf '/* kafel-theme */\n@define-color accent_bg_color #a33a24;\n' > "$C/gtk-4.0/gtk.css"
dbus-run-session -- bash -c '"$XDG_RUNTIME_DIR/kafel-session" & sleep 7; stop_kafel TERM; wait'
[ "$(dbus-run-session -- gsettings get org.gnome.desktop.interface gtk-theme)" = "'Breeze'" ] && ok "stary przeciek: gtk-theme naprawiony na Breeze" || bad "stary przeciek: gtk-theme = $(dbus-run-session -- gsettings get org.gnome.desktop.interface gtk-theme)"
[ ! -e "$C/gtk-4.0/gtk.css" ] && ok "stary przeciek: nakładka gtk.css usunięta" || bad "stary przeciek: gtk.css został"
exit $fail
