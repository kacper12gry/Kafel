#!/bin/bash
# Doraźna próba obok działającego pulpitu: osobny katalog sesji, dom i D-Bus, na którym żadna usługa nie wystartuje sama.
# Zmienne muszą być ustawione PRZED magistralą: portal dokumentów uruchomiony z prawdziwym XDG_RUNTIME_DIR odmontowuje
# /run/user/UID/doc i programy z Flatpaka przestają otwierać pliki.
# Użycie: scripts/private-session.sh POLECENIE [argumenty]   (w środku: $XDG_RUNTIME_DIR i $HOME są puste i tymczasowe)
set -uo pipefail
[ $# -gt 0 ] || { sed -n '2,5p' "$0"; exit 2; }
RUN="$(mktemp -d /var/tmp/kafel-proba.XXXXXX)" || exit 1
trap 'rm -rf --one-file-system "$RUN"' EXIT
export XDG_RUNTIME_DIR="$RUN" HOME="$RUN/home" XDG_CONFIG_HOME="$RUN/home/.config" XDG_DATA_HOME="$RUN/home/.local/share" XDG_CACHE_HOME="$RUN/home/.cache"
export KAFEL_SAFE_POWER=1 KAFEL_SKIP_AGENT=1 KAFEL_XWAYLAND=0 QT_FORCE_STDERR_LOGGING=1
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS
mkdir -p "$XDG_CONFIG_HOME" "$XDG_DATA_HOME" "$XDG_CACHE_HOME"
cat > "$RUN/bus.conf" <<X
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><type>session</type><listen>unix:path=$RUN/bus</listen>
<policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/></policy></busconfig>
X
dbus-run-session --config-file="$RUN/bus.conf" -- "$@"
