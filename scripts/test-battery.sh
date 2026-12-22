#!/bin/bash
# Ostrzeżenia o słabej baterii (qml/BatteryWatch.qml) ze sztuczną baterią zamiast /sys/class/power_supply;
# „minuta” odliczania = 3 s. W kontenerze na Xvfb, prywatny D-Bus, atrapy systemctl/loginctl. Komputer nie jest
# usypiany: KAFEL_SAFE_POWER=1 – Kafel zamiast tego zapisuje to w logu i się kończy. Scenariusze: tests/battery.py.
# Użycie: scripts/test-battery.sh [katalog-wyników]
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
OUT="$(readlink -f "${1:-/tmp/kafel-battery-test}")"; mkdir -p "$OUT"
[ -x build/kafel ] || scripts/build.sh >/dev/null
docker exec -u "$(id -u)" -w "$PWD" "${CONTAINER:-debian}" dbus-run-session -- python3 tests/battery.py "$OUT"
