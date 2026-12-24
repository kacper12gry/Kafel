#!/bin/bash
# Instaluje Kafel do /usr/local i dodaje sesję „Kafel” w menedżerze logowania (SDDM/GDM).
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
[ -x build-host/kafel ] || scripts/build-host.sh
scripts/check-session.sh || { echo; echo "Napraw pozycje BRAK i uruchom instalację ponownie."; exit 1; }
echo
sudo cmake --install build-host
# kafel-host (host sesji na wlroots) został zastąpiony trybem programowym Kafla – usuń go z dawnej instalacji
[ -e /usr/local/bin/kafel-host ] && sudo rm -fv /usr/local/bin/kafel-host
for f in /usr/local/bin/kafel /usr/local/bin/kafel-guard /usr/local/bin/kafel-session /usr/local/share/wayland-sessions/kafel.desktop; do
    [ -s "$f" ] || { echo "BŁĄD: po instalacji brak $f albo plik jest pusty"; exit 1; }
done
cat <<MSG

Zainstalowano. Styl Qt „Kafel” jest w katalogu wtyczek Qt systemu, więc wybierzesz go także w ustawieniach KDE
(Wygląd → Styl aplikacji → Kafel); pod KDE styl bierze kolory ze schematu KDE. Po aktualizacji Qt do nowszej wersji
uruchom scripts/build-host.sh i scripts/install.sh ponownie (wtyczka musi pasować do wersji Qt).
Jak uruchomić:
  * menedżer logowania: wyloguj się i wybierz sesję „Kafel”,
  * albo z konsoli tekstowej (Ctrl+Alt+F3, zaloguj się):  kafel-session
Wyjście z Kafla: Start → przycisk zasilania → Wyloguj, Ctrl+Alt+Backspace albo „kafel --quit” z innego terminala.
Gdyby sesja nie wstała, ekran logowania wróci sam; przyczynę zobaczysz w logu (poniżej) albo na TTY (Ctrl+Alt+F3).
Test bez wylogowania (izolowany, nie rusza działającego pulpitu): scripts/test-session.sh
Log sesji: ~/.local/state/kafel/session.log
Odinstalowanie: scripts/uninstall.sh
MSG
