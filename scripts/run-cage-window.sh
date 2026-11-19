#!/bin/bash
# Próba generalna sesji bez wylogowania: Kafel w trybie sesji w oknie cage (narzędzie deweloperskie, sesja
# Kafla cage nie używa), binarka z hosta.
# Zamknięcie: Ustawienia → Wyloguj albo zamknij okno.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
[ -x build-host/kafel ] || scripts/build-host.sh
export KAFEL_SESSION=1 QT_WAYLAND_DISABLE_WINDOWDECORATION=1
# Nie nadpisuj ustawień zasilania prawdziwej sesji: w oknie „Wyłącz” też tylko wyloguje
export KAFEL_SAFE_POWER=1
command -v cage >/dev/null || { echo "potrzebny cage (narzędzie deweloperskie)"; exit 1; }
QT_QPA_PLATFORM=wayland exec cage -d -- ./build-host/kafel "$@"
