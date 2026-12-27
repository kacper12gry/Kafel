#!/bin/bash
# Czytnik ekranu: nazwy, role i fokus kontrolek Ustawień przez AT-SPI (tests/accessibility.py) w kontenerze: Xvfb, prywatny D-Bus.
# Użycie: scripts/test-accessibility.sh [strona,strona…]      (w kontenerze: at-spi2-core, python3-gi, gir1.2-atspi-2.0)
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
[ -x build/kafel-settings ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" dbus-run-session -- python3 tests/accessibility.py "$@"
