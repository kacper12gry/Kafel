#!/bin/bash
# Usuwa Kafla i jego programy zainstalowane przez scripts/install.sh. Twoje pliki, ustawienia (~/.config/kafel) i pakiety systemu zostają.
# Użycie: scripts/uninstall.sh [--keep-apps]   (--keep-apps: zostaw Pliki, Zdjęcia, Edytor tekstu i Terminal)
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
[ -f ../Kafel-Ui/scripts/install-lib.sh ] || { echo "Brak ../Kafel-Ui / Missing ../Kafel-Ui"; exit 1; }
. ../Kafel-Ui/scripts/install-lib.sh
found=0
uninstall_files kafel build-host && found=1
if [ "${1:-}" != --keep-apps ]; then uninstall_files kafel-pliki ../Kafel-Pliki/build-host && found=1; fi
[ $found = 1 ] || die "Kafel nie jest zainstalowany" "Kafel is not installed"
refresh_menus
say "Usunięto. Ustawienia zostały w ~/.config/kafel." "Removed. Your settings are still in ~/.config/kafel."
