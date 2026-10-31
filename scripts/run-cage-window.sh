#!/bin/bash
# Próba generalna sesji bez wylogowania: cage (w oknie) + Kafel w trybie sesji, binarka z hosta.
# Zamknięcie: Ustawienia → Wyloguj albo zamknij okno.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
[ -x build-host/kafel ] || scripts/build-host.sh
export KAFEL_SESSION=1 QT_WAYLAND_DISABLE_WINDOWDECORATION=1
export QT_WAYLAND_HARDWARE_INTEGRATION=linux-dmabuf-unstable-v1
# Nie nadpisuj ustawień zasilania prawdziwej sesji: w oknie „Wyłącz” też tylko wyloguje
export KAFEL_SAFE_POWER=1
QT_QPA_PLATFORM=wayland exec cage -d -- ./build-host/kafel "$@"
