#!/bin/bash
# Instaluje Kafel do /usr/local i dodaje sesję „Kafel” w menedżerze logowania (SDDM/GDM).
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
[ -x build-host/kafel ] || scripts/build-host.sh
scripts/check-session.sh || { echo; echo "Napraw pozycje BRAK i uruchom instalację ponownie."; exit 1; }
echo
sudo cmake --install build-host
for f in /usr/local/bin/kafel /usr/local/bin/kafel-session /usr/local/share/wayland-sessions/kafel.desktop; do
    [ -e "$f" ] || { echo "BŁĄD: po instalacji brak $f"; exit 1; }
done
cat <<MSG

Zainstalowano. Jak uruchomić:
  * menedżer logowania: wyloguj się i wybierz sesję „Kafel”,
  * albo z konsoli tekstowej (Ctrl+Alt+F3, zaloguj się):  kafel-session
Wyjście z Kafla: Ustawienia → Wyloguj (wraca do ekranu logowania).
Gdyby sesja nie wstała, ekran logowania wróci sam; przyczynę zobaczysz w logu (poniżej) albo na TTY (Ctrl+Alt+F3).
Test bez wylogowania (izolowany, nie rusza działającego pulpitu): scripts/test-session.sh
Log sesji: ~/.local/state/kafel/session.log
Odinstalowanie: scripts/uninstall.sh
MSG
