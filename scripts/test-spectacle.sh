#!/bin/bash
# Zrzuty ekranu prawdziwym Spectacle (KDE) przez interfejs KWin w Kaflu (src/screenshotdbus.*) – na hoście, bez
# dotykania działającego pulpitu: Kafel bez ekranu (offscreen), osobny XDG_RUNTIME_DIR, HOME i prywatny D-Bus.
# Sprawdza: Spectacle -f (wszystkie ekrany), -m (bieżący), -a (aktywne okno), drugi zrzut bez zamykania programu, odmowę dla procesu bez zgody
# (X-KDE-DBUS-Restricted-Interfaces) i obie wersje interfejsu (ScreenShot2 – Spectacle 6.x, ScreenShot3 – nowsze).
# Wymaga: spectacle, gdbus, build-host/ (scripts/build-host.sh). Użycie: scripts/test-spectacle.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
command -v spectacle >/dev/null || { echo "brak spectacle – test pominięty"; exit 0; }
[ -x build-host/kafel ] && [ -x build-host/kafel-proto-test ] || { echo "uruchom scripts/build-host.sh"; exit 1; }
OUT="$(readlink -f "${1:-${XDG_CACHE_HOME:-$HOME/.cache}/kafel-spectacle-test}")"; mkdir -p "$OUT"; rm -f "$OUT"/*.png "$OUT"/*.log
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kafel-spectacle.XXXXXX")" || exit 1; mkdir -p "$RUN/home"; chmod 700 "$RUN"
# procesy tego testu (także usługi uruchomione przez prywatną magistralę: portal KDE, ksecretd…) – po środowisku
ours() { for p in $(pgrep -u "$(id -u)"); do
             { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -q "^XDG_RUNTIME_DIR=$RUN$" && echo "$p"; done; }
trap 'kill $(ours) 2>/dev/null; sleep 1; kill -9 $(ours) 2>/dev/null; rm -rf "$RUN"' EXIT
export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_HOME="$RUN/home/.config" OUT
export KAFEL_SESSION=1 KAFEL_SAFE_POWER=1 KAFEL_WM_STATE="$RUN/state.json" KAFEL_XWAYLAND=0 QT_FORCE_STDERR_LOGGING=1
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS
dbus-run-session -- bash -c '
    fail=0
    ok() { echo "OK    $1"; }
    bad() { echo "BŁĄD  $1"; fail=1; }
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software "$PWD/build-host/kafel" > "$OUT/kafel.log" 2>&1 &
    for _ in $(seq 50); do [ -s "$KAFEL_WM_STATE" ] && break; sleep 0.2; done
    export WAYLAND_DISPLAY=$(ls "$XDG_RUNTIME_DIR" | grep -m1 "^kafel-[0-9]*$")
    "$PWD/build-host/kafel-proto-test" inhibit Okno > /dev/null 2>&1 &
    sleep 1
    size() { python3 -c "import struct,sys; d=open(sys.argv[1],\"rb\").read(24); print(\"%dx%d\" % struct.unpack(\">II\", d[16:24]))" "$1" 2>/dev/null; }
    shoot() {   # $1 = opcja Spectacle, $2 = plik
        QT_QPA_PLATFORM=wayland QT_LOGGING_RULES="org.kde.spectacle*=true" timeout 25 spectacle -b -n "$1" -o "$OUT/$2" \
            >> "$OUT/spectacle.log" 2>&1
        for _ in $(seq 20); do [ -s "$OUT/$2" ] && break; sleep 0.2; done
    }
    for v in 2 3; do
        r=$(gdbus call --session --dest org.kde.KWin.ScreenShot$v --object-path /org/kde/KWin/ScreenShot$v \
                --method org.freedesktop.DBus.Properties.Get org.kde.KWin.ScreenShot$v Version 2>&1)
        [[ "$r" == *uint32* ]] && ok "org.kde.KWin.ScreenShot$v na magistrali ($r)" || bad "ScreenShot$v: $r"
    done
    r=$(gdbus call --session --dest org.kde.KWin.ScreenShot3 --object-path /org/kde/KWin/ScreenShot3 \
            --method org.kde.KWin.ScreenShot3.CaptureActiveScreen "{}" 2>&1)
    [[ "$r" == *NoAuthorized* ]] && ok "proces bez zgody w pliku .desktop (gdbus) nie dostaje zrzutu" || bad "gdbus dostał zrzut: $r"
    shoot -f full.png;    s=$(size "$OUT/full.png");    [ -n "$s" ] && ok "Spectacle -f (wszystkie ekrany): $s" || bad "Spectacle -f: brak pliku"
    shoot -m monitor.png; s=$(size "$OUT/monitor.png"); [ -n "$s" ] && ok "Spectacle -m (bieżący ekran): $s" || bad "Spectacle -m: brak pliku"
    shoot -a window.png;  s=$(size "$OUT/window.png");  [ "$s" = "320x200" ] && ok "Spectacle -a (aktywne okno 320x200): $s" || bad "Spectacle -a: ${s:-brak pliku}"
    # z oknem (wybór obszaru, jak po uruchomieniu z menu): okno musi się pokazać, a program działać dalej
    QT_QPA_PLATFORM=wayland QT_QUICK_BACKEND=software spectacle -n -r > "$OUT/spectacle-gui.log" 2>&1 & gui=$!
    for _ in $(seq 40); do grep -q "okno zmapowane: org.kde.spectacle" "$OUT/kafel.log" && break; kill -0 $gui 2>/dev/null || break; sleep 0.2; done
    sleep 1
    if ! kill -0 $gui 2>/dev/null; then wait $gui; bad "Spectacle -r: program zakończył się (kod $?)"
    elif grep -q "okno zmapowane: org.kde.spectacle" "$OUT/kafel.log"; then ok "Spectacle -r: okno wyboru obszaru działa"
    else bad "Spectacle -r: okno się nie pokazało"; fi
    # drugi zrzut przy działającym programie (uruchomienie z menu przekazuje prośbę pierwszemu): nowe okno, ten sam proces
    maps() { grep -c "okno zmapowane: org.kde.spectacle" "$OUT/kafel.log"; }
    before=$(maps)
    QT_QPA_PLATFORM=wayland QT_QUICK_BACKEND=software timeout 10 spectacle -n -f >> "$OUT/spectacle-gui.log" 2>&1
    for _ in $(seq 25); do [ "$(maps)" -gt "$before" ] && break; sleep 0.2; done
    [ "$(maps)" -gt "$before" ] && kill -0 $gui 2>/dev/null && ok "drugi zrzut bez zamykania programu" || bad "drugi zrzut przy działającym Spectacle: okien $before → $(maps)"
    grep -q "zrzuty ekranu dla Spectacle" "$OUT/kafel.log" || bad "Kafel nie zgłosił interfejsu"
    exit $fail
'
rc=$?
echo "pliki: $OUT"
exit $rc
