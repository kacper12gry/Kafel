#!/bin/bash
# Portal Background: programy z Flatpaka bez okna (src/portal/backgroundportal.*). Prawdziwy xdg-desktop-portal i Kafel bez ekranu,
# osobny runtime, HOME i D-Bus; „program” to atrapa: opis działającej instancji w .flatpak i sleep, okna daje kafel-proto-test
# z gniazda piaskownicy. Scenariusze: tests/background.py (python3-gobject). Ok. 30 s. Użycie: scripts/test-background.sh
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
[ -x build-host/kafel ] && [ -x build-host/kafel-proto-test ] || { echo "uruchom scripts/build-host.sh"; exit 1; }
export XDP="$(ls /usr/libexec/xdg-desktop-portal /usr/lib/xdg-desktop-portal /usr/lib/*/libexec/xdg-desktop-portal 2>/dev/null | head -1)"
[ -n "$XDP" ] || { echo "brak xdg-desktop-portal – test pominięty"; exit 0; }
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kbg.XXXXXX")" || exit 1; mkdir -p "$RUN/home/.config/kafel" "$RUN/portals"; chmod 700 "$RUN"
ours() { for p in $(pgrep -u "$(id -u)"); do
             { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -q "^XDG_RUNTIME_DIR=$RUN$" && echo "$p"; done; }
trap 'kill $(ours) 2>/dev/null; sleep 1; kill -9 $(ours) 2>/dev/null; mountpoint -q "$RUN/doc" && fusermount3 -uz "$RUN/doc"; rm -rf --one-file-system "$RUN"' EXIT
cp data/kafel.portal data/kafel-portals.conf "$RUN/portals/"
# xdg-desktop-portal włącza Background tylko obok portalu Access (w sesji z KDE albo GTK) – tu nazwę zajmuje tests/background.py
printf '[portal]\nDBusName=org.example.Dostep\nInterfaces=org.freedesktop.impl.portal.Access;\nUseIn=Kafel\n' > "$RUN/portals/atrapa.portal"
echo 'org.freedesktop.impl.portal.Access=atrapa;' >> "$RUN/portals/kafel-portals.conf"
export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_HOME="$RUN/home/.config" XDG_DATA_HOME="$RUN/home/.local/share" XDG_CONFIG_DIRS=/nonexistent
export XDG_CURRENT_DESKTOP=Kafel XDG_DESKTOP_PORTAL_DIR="$RUN/portals" KAFEL_TEST_BACKGROUND_MS=1500
export KAFEL_SESSION=1 KAFEL_SAFE_POWER=1 KAFEL_SKIP_AGENT=1 QT_FORCE_STDERR_LOGGING=1 KAFEL_WM_STATE="$RUN/state.json"
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS
dbus-run-session -- bash -c '
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software "$PWD/build-host/kafel" > "$XDG_RUNTIME_DIR/kafel.log" 2>&1 &
    for _ in $(seq 50); do [ -s "$KAFEL_WM_STATE" ] && break; sleep 0.2; done
    [ -s "$KAFEL_WM_STATE" ] || { echo "BŁĄD  Kafel nie wystartował"; tail "$XDG_RUNTIME_DIR/kafel.log"; exit 1; }
    export WAYLAND_DISPLAY=$(ls "$XDG_RUNTIME_DIR" | grep -m1 "^kafel-[0-9]*$")
    timeout 75 python3 tests/background.py "$KAFEL_WM_STATE" "$PWD/build-host"; rc=$?
    if grep -E "TypeError|ReferenceError|Cannot assign|Unable to assign" "$XDG_RUNTIME_DIR/kafel.log"; then echo "BŁĄD  błędy QML w logu"; rc=1; fi
    [ $rc = 0 ] || { echo "--- portal:"; tail -15 "$XDG_RUNTIME_DIR/xdp.log"; echo "--- Kafel:"; tail -15 "$XDG_RUNTIME_DIR/kafel.log"; }
    exit $rc
' 2>/dev/null
