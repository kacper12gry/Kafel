#!/bin/bash
# Programy Qt uruchamiane przez Kafla otwierają okna przy każdym wyborze stylu (src/qtstyle/kafeltheme.cpp, SystemConfig::applyQtEnvironment):
# Qt Widgets, Qt Quick z QApplication i bez niej, a z zainstalowanych Spectacle i Okular dla telefonów. Kafel bez ekranu, osobny HOME,
# runtime i D-Bus; style po kolei: kafel (domyślny), Fusion, kde – równolegle, ok. 20 s.
# Użycie: scripts/test-qt-programs.sh [katalog-zrzutów]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
B="$PWD/build-host"
[ -x "$B/kafel" ] && [ -x "$B/kafel-style-demo" ] || { echo "uruchom scripts/build-host.sh"; exit 1; }
QML="$(command -v qml6 || command -v qml-qt6 || ls /usr/lib64/qt6/bin/qml /usr/lib/qt6/bin/qml 2>/dev/null | head -1)"
if [ "${1:-}" != --one ]; then
    OUT="$(readlink -f "${1:-${XDG_CACHE_HOME:-$HOME/.cache}/kafel-qt-programs}")"; mkdir -p "$OUT"; rm -f "$OUT"/*.png "$OUT"/*.txt
    for s in kafel Fusion kde; do "$0" --one $s "$OUT" > "$OUT/$s.txt" 2>&1 & done; wait
    for s in kafel Fusion kde; do echo "== styl $s"; cat "$OUT/$s.txt"; done
    echo "zrzuty: $OUT"
    ! grep -q '^BŁĄD' "$OUT"/*.txt && [ "$(grep -l '^OK' "$OUT"/*.txt | wc -l)" = 3 ]; exit
fi
STYLE="$2" OUT="$3"
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kq.XXXXXX")" || exit 1; chmod 700 "$RUN"; mkdir -p "$RUN/home/.config/kafel" "$RUN/portals"
ours() { for p in $(pgrep -u "$(id -u)"); do
             { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -q "^XDG_RUNTIME_DIR=$RUN$" && echo "$p"; done; }
trap 'kill $(ours) 2>/dev/null; sleep 1; kill -9 $(ours) 2>/dev/null; rm -rf "$RUN"' EXIT
export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_HOME="$RUN/home/.config" XDG_CONFIG_DIRS=/nonexistent
export KAFEL_SESSION=1 KAFEL_SAFE_POWER=1 KAFEL_SKIP_AGENT=1 KAFEL_XWAYLAND=0 QT_FORCE_STDERR_LOGGING=1 KAFEL_WM_STATE="$RUN/state.json"
export KAFEL_APP_QT_PLATFORMTHEME=kde KAFEL_GRAB="$OUT/$STYLE.png:14"
cp data/kafel.portal data/kafel-portals.conf "$RUN/portals/"; export XDG_DESKTOP_PORTAL_DIR="$RUN/portals"      # portal KDE na magistrali bez ekranu pada w kółko
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS QT_STYLE_OVERRIDE QT_QPA_PLATFORMTHEME QT_PLUGIN_PATH QT_QUICK_CONTROLS_STYLE
printf '{"appearance":{"qtStyle":"%s","scheme":"dark","accent":"#1f7a5c"}}\n' "$STYLE" > "$HOME/.config/kafel/system.json"
cp data/color-schemes/KafelDark.colors "$HOME/.config/kdeglobals"      # w sesji zapisuje to SystemConfig::applyAppearance
# program → fragment tytułu okna; każdy z dziennikiem błędów
steps=(); want=(); n=0
add() { n=$((n + 1)); printf '#!/bin/sh\nexport QT_QUICK_BACKEND=software\nexec %s > "%s/%d.log" 2>&1\n' "$2" "$RUN" $n > "$RUN/p$n.sh"; chmod +x "$RUN/p$n.sh"
        steps+=("run:$RUN/p$n.sh@$((500 + n * 700))"); want+=("$1"); }
add "stylu Qt" "$B/kafel-style-demo"
[ -n "$QML" ] && { add "Kontrolki-widget" "$QML --apptype widget $PWD/tests/quick-controls.qml -- Kontrolki-widget"
                   add "Kontrolki-gui" "$QML --apptype gui $PWD/tests/quick-controls.qml -- Kontrolki-gui"; }
command -v okularkirigami >/dev/null && add "Okular" okularkirigami
command -v spectacle >/dev/null && add "Spectacle" "spectacle -f"
export KAFEL_SELFTEST="$(IFS=';'; echo "${steps[*]}")"
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software KAFEL_LOG="$RUN/kafel.log" dbus-run-session -- bash -c '"$0" > "$XDG_RUNTIME_DIR/kafel.log" 2>&1' "$B/kafel" 2>/dev/null &
# aż będą wszystkie okna (obciążony komputer: do 40 s), najwcześniej po zrzucie z KAFEL_GRAB
for ((s = 0; s < 80; s++)); do
    titles="$(python3 -c "import json;print('\n'.join(w['title'] for w in json.load(open('$RUN/state.json'))['windows'] if w['mapped']))" 2>/dev/null)"
    all=1; for w in "${want[@]}"; do grep -q "$w" <<< "$titles" || all=0; done
    [ $all = 1 ] && [ $s -ge 32 ] && break
    sleep 0.5
done
for i in "${!want[@]}"; do
    if grep -q "${want[$i]}" <<< "$titles"; then echo "OK    okno: ${want[$i]}"
    else echo "BŁĄD  brak okna: ${want[$i]}"; grep -aE 'not installed|not found|rror|Aborted' "$RUN/$((i + 1)).log" | head -3 | cut -c1-200; fi
done
