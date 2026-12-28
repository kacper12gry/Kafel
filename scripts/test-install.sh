#!/bin/bash
# Instalacja oczami nowej osoby: czysty kontener, zwykłe konto z sudo i tylko repozytorium Kafel; resztę ma pobrać scripts/install.sh.
# Sprawdza instalację, start Kafla, aktualizację i to, że po odinstalowaniu nic nie zostaje. Kod: obecne pliki z dysku, także
# niezatwierdzone. Buduje wszystko od zera – kilkanaście minut.
# Użycie: scripts/test-install.sh fedora|arch|suse|debian|ubuntu      logi: build/install-<dystrybucja>.log
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
case "${1:-}" in
    fedora) IMAGE=fedora:44; PRE='dnf -yq install git sudo' ;;
    arch) IMAGE=archlinux:latest; PRE='pacman -Syu --noconfirm git sudo' ;;
    suse) IMAGE=opensuse/tumbleweed; # stały serwer: download.opensuse.org bywa, że kieruje na lustro 30 KB/s; gawk: obraz ma okrojony busybox-gawk, który się z nim gryzie
        PRE='sed -i s,http://download.opensuse.org,https://ftp.gwdg.de/pub/opensuse, /etc/zypp/repos.d/*.repo; zypper -nq install --force-resolution git-core sudo gawk' ;;
    debian) IMAGE=debian:13; PRE='apt-get -qq update; apt-get -yqq install git sudo' ;;
    ubuntu) IMAGE=ubuntu:latest; PRE='apt-get -qq update; apt-get -yqq install git sudo' ;;
    *) sed -n '2,5s/^# \?//p' "$0"; exit 2 ;;
esac
. scripts/build-jobs.sh           # czeka na inne kompilacje i nie dopuszcza nowych; w kontenerze tyle procesów, ile tu wyliczone
SRC="$(mktemp -d)"; trap 'rm -rf "$SRC"' EXIT; LOG="$PWD/build/install-$1.log"; mkdir -p build
for r in Kafel Kafel-Ui Kafel-Pliki; do
    mkdir "$SRC/$r.git"; git -C "../$r" ls-files -co --exclude-standard -z | (cd "../$r"; xargs -0 ls -d 2>/dev/null) | tar -C "../$r" -cf - -T - | tar -C "$SRC/$r.git" -xf -
    git -C "$SRC/$r.git" init -qb main; git -C "$SRC/$r.git" add -A; git -C "$SRC/$r.git" -c user.name=t -c user.email=t@example.invalid commit -qm test
done
chmod -R a+rX "$SRC"
docker run --rm -i --security-opt label=disable --cpus "$JOBS" -v "$SRC:/src:ro" "$IMAGE" bash -s "$PRE" > "$LOG" 2>&1 <<'ROOT'
eval "$1" >/dev/null 2>&1
useradd -m nowy; echo 'nowy ALL=(ALL) NOPASSWD: ALL' > /etc/sudoers.d/nowy
git config --system --add safe.directory '*'
cat > /home/nowy/test.sh <<'USER'
export LANG=pl_PL.UTF-8 KAFEL_GIT=/tmp/src
fail=0; is() { if eval "$2" >/dev/null 2>&1; then echo "WYNIK OK    $1"; else echo "WYNIK BŁĄD  $1"; fail=1; fi; }
cp -r /src /tmp/src; mkdir ~/kod; cd ~/kod; git clone -q /tmp/src/Kafel.git; cd Kafel
left() { find /usr/local /usr/share/xdg-desktop-portal /usr/lib /usr/lib64 -iname '*kafel*' ! -type d 2>/dev/null; }
scripts/install.sh -y </dev/null; is "instalacja jednym poleceniem" "[ $? = 0 ]"
is "programy na miejscu" "ls /usr/local/bin/kafel{,-session,-guard,-settings,-pliki,-zdjecia,-edytor,-terminal}"
is "sesja na ekranie logowania" "grep -q '^Exec=/usr/local/bin/kafel-session' /usr/local/share/wayland-sessions/kafel.desktop"
is "bez danych dla debuggera" "[ $(stat -c %s /usr/local/bin/kafel) -lt 60000000 ]"; ls -la /usr/local/bin
export XDG_RUNTIME_DIR=$(mktemp -d); chmod 700 $XDG_RUNTIME_DIR
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QT_FORCE_STDERR_LOGGING=1 KAFEL_GRAB=/tmp/start.png:6 timeout 15 kafel 2>&1 | tee /tmp/kafel.log
is "Kafel startuje" "[ -s /tmp/start.png ] && ! grep -E 'is not a type|not installed|failed to load|TypeError|ReferenceError' /tmp/kafel.log"
for p in settings pliki zdjecia edytor terminal; do
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QT_FORCE_STDERR_LOGGING=1 timeout 4 kafel-$p > /tmp/$p.log 2>&1; r=$?; cat /tmp/$p.log
    is "kafel-$p startuje" "[ $r = 124 ] && ! grep -E 'is not a type|not installed|failed to load|TypeError|ReferenceError' /tmp/$p.log"
done
sudo touch /usr/local/bin/kafel-dawny; echo /usr/local/bin/kafel-dawny | sudo tee -a /usr/local/share/kafel/kafel.files
echo nowe > /tmp/src/Kafel.git/NOWE; git -C /tmp/src/Kafel.git add NOWE; git -C /tmp/src/Kafel.git -c user.name=t -c user.email=t@example.invalid commit -qm "nowa wersja"
scripts/install.sh --update -y </dev/null; is "aktualizacja" "[ $? = 0 ] && [ -f NOWE ]"
is "plik z dawnej wersji znika" "[ ! -e /usr/local/bin/kafel-dawny ]"
rm -rf build-host ../Kafel-Pliki/build-host
scripts/uninstall.sh; is "odinstalowanie bez katalogu budowania" "[ $? = 0 ]"
left; is "nic nie zostało" "[ -z \"\$(left)\" ]"
exit $fail
USER
su - nowy -c 'bash ~/test.sh'
ROOT
rc=$?
grep '^WYNIK' "$LOG" | sed 's/^WYNIK //'; grep -q '^WYNIK' "$LOG" || tail -5 "$LOG"
[ $rc = 0 ] && echo "$1: dobrze" || echo "$1: źle, log: $LOG"
exit $rc
