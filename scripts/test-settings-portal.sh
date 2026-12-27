#!/bin/bash
# Portal Settings: jasny/ciemny, akcent, kontrast i mniej animacji dla programów (src/portal/settingsportal.*). Prawdziwy
# xdg-desktop-portal i Kafel bez ekranu, osobny runtime, HOME i D-Bus; portal KDE udaje tests/settings_portal.py. Ok. 10 s.
# Użycie: scripts/test-settings-portal.sh
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
[ -x build-host/kafel ] || { echo "uruchom scripts/build-host.sh"; exit 1; }
export XDP="$(ls /usr/libexec/xdg-desktop-portal /usr/lib/xdg-desktop-portal /usr/lib/*/libexec/xdg-desktop-portal 2>/dev/null | head -1)"
[ -n "$XDP" ] || { echo "brak xdg-desktop-portal – test pominięty"; exit 0; }
RUN="$(mktemp -d "${XDG_CACHE_HOME:-$HOME/.cache}/kset.XXXXXX")" || exit 1; mkdir -p "$RUN/home/.config/kafel" "$RUN/portals"; chmod 700 "$RUN"
ours() { for p in $(pgrep -u "$(id -u)"); do
             { tr "\0" "\n" < /proc/$p/environ; } 2>/dev/null | grep -q "^XDG_RUNTIME_DIR=$RUN$" && echo "$p"; done; }
trap 'kill $(ours) 2>/dev/null; sleep 1; kill -9 $(ours) 2>/dev/null; mountpoint -q "$RUN/doc" && fusermount3 -uz "$RUN/doc"; rm -rf --one-file-system "$RUN"' EXIT
cp data/kafel.portal data/kafel-portals.conf "$RUN/portals/"
printf '[portal]\nDBusName=org.freedesktop.impl.portal.desktop.kde\nInterfaces=org.freedesktop.impl.portal.Settings;\nUseIn=KDE\n' > "$RUN/portals/kde.portal"
echo '{ "appearance": { "scheme": "light", "accent": "#1080ff" } }' > "$RUN/home/.config/kafel/system.json"
export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_HOME="$RUN/home/.config" XDG_DATA_HOME="$RUN/home/.local/share" XDG_CONFIG_DIRS=/nonexistent
export XDG_CURRENT_DESKTOP=Kafel XDG_DESKTOP_PORTAL_DIR="$RUN/portals"
export KAFEL_SESSION=1 KAFEL_SAFE_POWER=1 KAFEL_SKIP_AGENT=1 QT_FORCE_STDERR_LOGGING=1 KAFEL_WM_STATE="$RUN/state.json"
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS
dbus-run-session -- bash -c '
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software "$PWD/build-host/kafel" > "$XDG_RUNTIME_DIR/kafel.log" 2>&1 &
    for _ in $(seq 50); do [ -s "$KAFEL_WM_STATE" ] && break; sleep 0.2; done
    [ -s "$KAFEL_WM_STATE" ] || { echo "BŁĄD  Kafel nie wystartował"; tail "$XDG_RUNTIME_DIR/kafel.log"; exit 1; }
    timeout 75 python3 -B tests/settings_portal.py; rc=$?
    [ $rc = 0 ] || { echo "--- portal:"; tail -15 "$XDG_RUNTIME_DIR/xdp.log"; echo "--- Kafel:"; tail -15 "$XDG_RUNTIME_DIR/kafel.log"; }
    exit $rc
'
