#!/bin/bash
# Klawiatura ekranowa bez ekranu i bez dotykania działającego pulpitu (Kafel headless, prywatny D-Bus, czysty
# HOME): kiedy pokazuje się sama (pole tekstowe w trybie tabletu), kiedy nie (poza nim), kiedy znika. Pole
# tekstowe: kafel-clipboard-test target … tekst (zwp_text_input_v3). Scenariusze: tests/osk.py.
# Pisanie klawiszami ekranowymi (kliknięcia, przytrzymanie „a” → „ą”, Backspace): scripts/test-headless.sh na Xvfb –
# robi to druga część tego skryptu, gdy działa kontener debian (build/ z scripts/build.sh).
# Użycie: scripts/test-osk.sh
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
[ -x build-host/kafel ] && [ -x build-host/kafel-clipboard-test ] || { echo "uruchom scripts/build-host.sh"; exit 1; }
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kafel-night-test.XXXXXX")" || exit 1; mkdir -p "$RUN/home/.config/kafel"; chmod 700 "$RUN"
ours() { for p in $(pgrep -u "$(id -u)"); do
             { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -q "^XDG_RUNTIME_DIR=$RUN$" && echo "$p"; done; }
trap 'kill $(ours) 2>/dev/null; sleep 1; kill -9 $(ours) 2>/dev/null; rm -rf "$RUN"' EXIT
export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_HOME="$RUN/home/.config" XDG_CONFIG_DIRS=/nonexistent
export KAFEL_SESSION=1 KAFEL_SAFE_POWER=1 QT_FORCE_STDERR_LOGGING=1 KAFEL_WM_STATE="$RUN/state.json" KAFEL_XWAYLAND=0
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS
run_phase() {
dbus-run-session -- bash -c '
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software "$PWD/build-host/kafel" > "$XDG_RUNTIME_DIR/kafel.log" 2>&1 &
    K=$!
    for _ in $(seq 50); do [ -s "$KAFEL_WM_STATE" ] && break; sleep 0.2; done
    [ -s "$KAFEL_WM_STATE" ] || { echo "BŁĄD  Kafel nie wystartował"; tail "$XDG_RUNTIME_DIR/kafel.log"; exit 1; }
    # gniazdo tego Kafla, nie pierwsze z katalogu (po poprzedniej fazie mogło zostać martwe)
    for _ in $(seq 25); do
        export WAYLAND_DISPLAY=$(grep -om1 "gniazdo Wayland kafel-[0-9]*" "$XDG_RUNTIME_DIR/kafel.log" | cut -d" " -f3)
        [ -n "$WAYLAND_DISPLAY" ] && break; sleep 0.2
    done
    python3 tests/osk.py "$KAFEL_WM_STATE" "$PWD/build-host" "$XDG_RUNTIME_DIR" "${OSK_PHASE:-desk}"; rc=$?
    if grep -E "TypeError|ReferenceError|Cannot assign" "$XDG_RUNTIME_DIR/kafel.log"; then echo "BŁĄD  błędy QML w logu"; rc=1; fi
    kill $K; wait $K; end=$?
    if [ $end = 0 ]; then echo "OK    [${OSK_PHASE:-desk}] Kafel zamknął się bez awarii"
    else echo "BŁĄD  [${OSK_PHASE:-desk}] Kafel przy zamykaniu: kod $end"; rc=1; fi
    exit $rc
'
}
OSK_PHASE=desk run_phase; rc=$?
rm -f "$KAFEL_WM_STATE"
export KAFEL_TEST_TABLET=1
OSK_PHASE=tablet run_phase || rc=1

# Pisanie klawiszami ekranowymi na Xvfb (kontener debian, build/): kliknięcia k, o, t, przytrzymanie „a” → „ą”,
# Shift + l → „L”, przytrzymanie „l” → „ł”, Backspace, Enter – pole tekstowe (text-input-v3) zapisuje, co dostało
if docker ps --format '{{.Names}}' 2>/dev/null | grep -qx "${CONTAINER:-debian}" && [ -x build/kafel-clipboard-test ]; then
    OUT="$(mktemp -d /tmp/kafel-osk-keys.XXXXXX)" || exit 1; chmod 777 "$OUT"
    sed "s#OUTFILE#$OUT/wpisane.txt#" tests/osk-steps.txt | KAFEL_TEST_TABLET=1 scripts/test-headless.sh "$OUT" >/dev/null 2>&1
    got=$(grep -E "^(tekst|klawisz): " "$OUT/wpisane.txt" 2>/dev/null | tr '\n' '|')
    want="tekst: k|tekst: o|tekst: t|tekst: ą|tekst: L|tekst: ł|klawisz: 14|klawisz: 28|"
    if [ "$got" = "$want" ]; then echo "OK    Xvfb: k o t, ą (przytrzymanie), L (Shift), ł, Backspace, Enter dotarły do pola"
    else echo "BŁĄD  Xvfb: pole dostało: $got (oczekiwano: $want)"; rc=1; fi
    echo "      zrzuty: $OUT"

    # Klawiaturę ma powłoka (Uruchom, ekran Start), a program z polem tekstowym stoi z tyłu: nie może dostać ani znaku,
    # ani Ctrl+V, ani Tab. Na Starcie pisanie szuka, a Enter uruchamia pierwszy wynik.
    OUT="$(mktemp -d /tmp/kafel-osk-shell.XXXXXX)" || exit 1; chmod 777 "$OUT"; mkdir "$OUT/programy"
    printf '[Desktop Entry]\nType=Application\nName=Kotek\nExec=touch %s/kotek\n' "$OUT" > "$OUT/programy/kotek.desktop"
    sed "s#OUTDIR#$OUT#g" tests/osk-shell-steps.txt | KAFEL_TEST_TABLET=1 KAFEL_TEST_APPS="$OUT/programy" KAFEL_WM_STATE="$OUT/stan.json" \
        scripts/test-headless.sh "$OUT" >/dev/null 2>&1
    got=$(grep -vE "^(start: |klawisz: 125$)" "$OUT/program.txt" 2>/dev/null | tr '\n' '|')       # 125 = Super z prawdziwej klawiatury
    [ -s "$OUT/program.txt" ] && [ -z "$got" ] && echo "OK    Xvfb: program z tyłu nie dostaje niczego, co pisze się w Uruchom i na Starcie" \
        || { echo "BŁĄD  Xvfb: program z tyłu dostał: ${got:-(nie wystartował)}"; rc=1; }
    got=$(python3 -c 'import json, sys; print(json.load(open(sys.argv[1]))["search"])' "$OUT/szukaj.json" 2>/dev/null)
    [ "$got" = kot ] && echo "OK    Xvfb: pisanie na ekranie Start szuka" || { echo "BŁĄD  Xvfb: na ekranie Start szukane „$got”"; rc=1; }
    [ -e "$OUT/kotek" ] && echo "OK    Xvfb: Enter uruchamia pierwszy wynik" || { echo "BŁĄD  Xvfb: Enter w wyszukiwaniu niczego nie uruchomił"; rc=1; }
    echo "      zrzuty: $OUT"
else
    echo "POMINIĘTO: pisanie klawiszami ekranowymi (brak kontenera ${CONTAINER:-debian} albo build/ – scripts/build.sh)"
fi
exit $rc
