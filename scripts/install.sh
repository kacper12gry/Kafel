#!/bin/bash
# Instaluje cały pulpit Kafel do /usr/local: zależności, Kafel-Ui i Kafel-Pliki (pobiera je do katalogu obok), budowanie, sesję
# „Kafel” na ekranie logowania. Ponowne uruchomienie jest bezpieczne.
# Użycie: scripts/install.sh [--update] [--no-apps] [--no-deps] [-y]
#   --update   najpierw pobierz nowe wersje (git pull)     --no-apps  bez Plików, Zdjęć, Edytora tekstu i Terminala
#   --no-deps  bez instalowania pakietów                   -y         pakiety bez pytania
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
UPDATE=0 APPS=1 DEPS=1 YES=0
for a in "$@"; do case "$a" in --update) UPDATE=1 ;; --no-apps) APPS=0 ;; --no-deps) DEPS=0 ;; -y) YES=1 ;;
    *) sed -n '2,6s/^# \?//p' "$0"; [ "$a" = --help ]; exit ;; esac; done
[ "$(id -u)" != 0 ] || { echo "Uruchom bez sudo / Run without sudo"; exit 1; }
GIT="${KAFEL_GIT:-https://github.com/kacper12gry}"
command -v git >/dev/null || { echo "Zainstaluj git / Install git"; exit 1; }
[ -d ../Kafel-Ui ] || git clone "$GIT/Kafel-Ui.git" ../Kafel-Ui
[ $UPDATE = 0 ] || [ ! -d ../Kafel-Ui/.git ] || git -C ../Kafel-Ui pull --ff-only -q || true         # instalator bierze listy z nowej wersji
[ -f ../Kafel-Ui/scripts/install-lib.sh ] || { echo "Stare ../Kafel-Ui / Outdated ../Kafel-Ui: git -C ../Kafel-Ui pull"; exit 1; }
. ../Kafel-Ui/scripts/install-lib.sh
[ $APPS = 0 ] || [ -d ../Kafel-Pliki ] || git clone "$GIT/Kafel-Pliki.git" ../Kafel-Pliki

if [ $UPDATE = 1 ]; then
    step "Nowe wersje" "New versions"
    update_repo "$PWD/../Kafel-Ui"; update_repo "$PWD"; [ $APPS = 0 ] || update_repo "$PWD/../Kafel-Pliki"
    # dalej już nowym skryptem
    args=(); [ $APPS = 1 ] || args+=(--no-apps); [ $DEPS = 1 ] || args+=(--no-deps); [ $YES = 0 ] || args+=(-y)
    exec scripts/install.sh "${args[@]}"
fi
if [ $DEPS = 1 ]; then
    step "Zależności" "Dependencies"; install_packages kafel $YES
    [ $APPS = 0 ] || install_packages pliki $YES
fi
check_qt
step "Budowanie Kafla (kilka do kilkunastu minut)" "Building Kafel (several minutes or more)"
scripts/build-host.sh
if ! report="$(scripts/check-session.sh)"; then
    grep '^BRAK' <<< "$report" || true
    die "czegoś brakuje, żeby sesja mogła działać; nic nie zainstalowano" "something the session needs is missing (above, in Polish); nothing was installed"
fi
step "Instalacja" "Installing"
install_build build-host kafel
[ ! -e /usr/local/bin/kafel-host ] || sudo rm -fv /usr/local/bin/kafel-host        # z dawnych wersji
[ $APPS = 0 ] || ../Kafel-Pliki/scripts/install.sh --no-deps
refresh_menus

step "Gotowe: Kafel $(sed -n 's/^project(kafel VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)" "Done: Kafel $(sed -n 's/^project(kafel VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)"
if [ "$KAFEL_PL" = 1 ]; then
    scripts/check-session.sh | grep '^UWAGA' | grep -v StatusNotifier || true          # czego nie ma, a się przydaje
    cat <<'M'

Uruchomienie:  wyloguj się i na ekranie logowania wybierz sesję „Kafel”
               albo na próbę: Ctrl+Alt+F3, zaloguj się i wpisz kafel-session
Wyjście:       Start → przycisk zasilania → Wyloguj; awaryjnie Ctrl+Alt+Backspace
Dziennik:      ~/.local/state/kafel/session.log
Aktualizacja:  scripts/install.sh --update   (też po aktualizacji Qt)
Usunięcie:     scripts/uninstall.sh
M
else cat <<'M'
Start:      log out and pick the "Kafel" session, or to try it: Ctrl+Alt+F3, log in and type kafel-session
Leave:      Start → power button → log out; in an emergency Ctrl+Alt+Backspace
Log:        ~/.local/state/kafel/session.log
Update:     scripts/install.sh --update   (also after a Qt update)
Uninstall:  scripts/uninstall.sh
M
fi
