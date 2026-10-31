#!/bin/bash
# Instaluje Kafel do /usr/local i dodaje sesję „Kafel” w menedżerze logowania (SDDM/GDM).
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
[ -x build-host/kafel ] || scripts/build-host.sh
sudo cmake --install build-host
command -v cage >/dev/null || echo "UWAGA: brak „cage” – sesja użyje trybu eglfs, który wymaga grup video i input."
cat <<MSG

Zainstalowano. Jak uruchomić:
  * menedżer logowania: wyloguj się i wybierz sesję „Kafel”,
  * albo z konsoli tekstowej (Ctrl+Alt+F3, zaloguj się):  kafel-session
Wyjście z Kafla: Ustawienia → Wyloguj (wraca do ekranu logowania).
Log sesji: ~/.local/state/kafel/session.log
Odinstalowanie: scripts/uninstall.sh
MSG
