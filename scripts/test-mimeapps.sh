#!/bin/bash
# Domyślne programy w sesji Kafel (data/kafel-mimeapps.list): izolowane katalogi z atrapami programów, pyta GLib (gio).
# Nic nie uruchamia i nie czyta ustawień użytkownika.
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
for c in gio update-desktop-database; do command -v $c >/dev/null || { echo "POMINIĘTO: brak $c"; exit 77; }; done
T=$(mktemp -d) || exit 1; trap 'rm -rf "$T"' EXIT
mkdir -p "$T"/{sys/applications,local/applications,home,config}
app() { printf '[Desktop Entry]\nType=Application\nName=%s\nExec=true %%f\nMimeType=%s\n' "$1" "$2" > "$T/sys/applications/$1.desktop"; }
app aaa.obcy "text/plain;text/markdown;application/json;application/x-shellscript;image/png;video/mp4;application/pdf;application/zip;"
app org.kde.kate "text/plain;"
app org.gnome.Loupe "image/png;"
app org.kde.haruna "video/mp4;"
app org.kde.ark "application/zip;"
update-desktop-database "$T/sys/applications"
bad=0
ask() { env HOME="$T/home" XDG_CONFIG_HOME="$T/config" XDG_CONFIG_DIRS="$T/none" XDG_DATA_HOME="$T/home/share" \
        XDG_DATA_DIRS="$T/local:$T/sys" XDG_CURRENT_DESKTOP=Kafel LC_ALL=C gio mime "$1" | sed -n '1s/.*: //p'; }
want() { local g; g=$(ask "$1"); [ "$g" = "$2.desktop" ] && echo "OK    ${3:-}$1 → $g" || { echo "BŁĄD  ${3:-}$1 → ${g:-nic} (miało być $2)"; bad=1; }; }
want text/plain aaa.obcy "bez listy: "
cp data/kafel-mimeapps.list "$T/local/applications/"
for m in text/plain text/markdown application/json application/x-shellscript; do want $m org.kde.kate; done
want image/png org.gnome.Loupe "zamiennik: "
want video/mp4 org.kde.haruna
want application/zip org.kde.ark
want application/pdf aaa.obcy "brak programu z listy: "
printf '[Default Applications]\ntext/plain=aaa.obcy.desktop\n' > "$T/config/mimeapps.list"
want text/plain aaa.obcy "wybór użytkownika: "
exit $bad
