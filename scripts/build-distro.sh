#!/bin/bash
# Budowanie i próba uruchomienia Kafla na innych dystrybucjach – w czystym kontenerze (docker/podman).
# Użycie: scripts/build-distro.sh arch|suse|ubuntu|debian|fedora [--no-run]
#   build-<dystrybucja>/      wynik budowania (osobny katalog, nie miesza się z build-host/)
#   build-<dystrybucja>/smoke.png, smoke.log   – Kafel pod Xvfb (ekran Start) z tej dystrybucji
# Obraz z zależnościami (kafel-build-<dystrybucja>) powstaje raz i jest używany ponownie.
# Lista pakietów poniżej to zarazem instrukcja „co zainstalować” na danej dystrybucji.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
DISTRO="${1:-}"; RUN_SMOKE=1; [ "${2:-}" = "--no-run" ] && RUN_SMOKE=0
ENGINE="$(command -v docker || command -v podman || true)"
[ -n "$ENGINE" ] || { echo "potrzebny docker albo podman"; exit 1; }

case "$DISTRO" in
arch) BASE=archlinux:latest
  SETUP='pacman -Syu --noconfirm --needed base-devel cmake pkgconf qt6-base qt6-declarative qt6-wayland qt6-tools \
         wayland wayland-protocols libdrm libinput libxkbcommon mesa wlroots0.20 seatd systemd-libs xorg-server-xvfb imagemagick ttf-dejavu' ;;
suse) BASE=opensuse/tumbleweed:latest
  SETUP='zypper -n refresh && zypper -n install --no-recommends cmake gcc-c++ make pkgconf \
         qt6-base-devel qt6-base-private-devel qt6-core-devel qt6-gui-devel qt6-gui-private-devel qt6-widgets-devel qt6-dbus-devel \
         qt6-opengl-devel qt6-qml-devel qt6-quick-devel qt6-quickcontrols2-devel qt6-waylandcompositor-devel \
         qt6-waylandcompositor-private-devel qt6-waylandclient-devel qt6-wayland \
         wayland-devel wayland-protocols-devel libdrm-devel libinput-devel libxkbcommon-devel Mesa-libEGL-devel wlroots-devel seatd-devel systemd-devel libgbm-devel \
         xvfb-run xorg-x11-server-Xvfb ImageMagick dejavu-fonts qt6-declarative-imports qt6-wayland-imports qt6-wayland-private-devel' ;;
ubuntu|debian) BASE=$([ "$DISTRO" = ubuntu ] && echo ubuntu:latest || echo debian:13)
  SETUP='export DEBIAN_FRONTEND=noninteractive; apt-get update && apt-get install -y --no-install-recommends cmake g++ make pkg-config \
         qt6-base-dev qt6-base-private-dev qt6-declarative-dev qt6-declarative-private-dev qt6-wayland-dev qt6-wayland-private-dev \
         qt6-base-dev-tools qml6-module-qtwayland-compositor qml6-module-qtquick-shapes qml6-module-qtquick-controls \
         qml6-module-qtquick-templates qml6-module-qtquick-window qml6-module-qtqml-workerscript qml6-module-qtquick-layouts \
         libdrm-dev libegl-dev wayland-protocols libwayland-dev libinput-dev libxkbcommon-dev libseat-dev libudev-dev libgbm-dev \
         xvfb imagemagick fonts-dejavu-core ca-certificates && \
         for p in qt6-wayland-dev-tools libwlroots-0.20-dev libwlroots-0.19-dev; do apt-get install -y --no-install-recommends $p || true; done' ;;
fedora) BASE=fedora:latest
  SETUP='dnf -y install cmake gcc-c++ pkgconf qt6-qtbase-devel qt6-qtbase-private-devel qt6-qtdeclarative-devel qt6-qtwayland-devel \
         libdrm-devel wayland-devel wayland-protocols-devel libinput-devel libxkbcommon-devel mesa-libEGL-devel wlroots-devel \
         libseat-devel systemd-devel mesa-libgbm-devel \
         xorg-x11-server-Xvfb ImageMagick dejavu-sans-fonts' ;;
*) echo "Użycie: $0 arch|suse|ubuntu|debian|fedora [--no-run]"; exit 2 ;;
esac

IMAGE="kafel-build-$DISTRO"
if ! "$ENGINE" image inspect "$IMAGE" >/dev/null 2>&1; then
    echo "== obraz $IMAGE (z $BASE) – jednorazowa instalacja zależności"
    printf 'FROM %s\nRUN %s\n' "$BASE" "$SETUP" | "$ENGINE" build -t "$IMAGE" -
fi

OUT="build-$DISTRO"; mkdir -p "$OUT"
echo "== budowanie w $IMAGE -> $OUT/"
"$ENGINE" run --rm --security-opt label=disable -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:$PWD" -w "$PWD" "$IMAGE" bash -c "
    set -e
    . /etc/os-release; echo \"\$PRETTY_NAME, Qt \$(qtpaths6 --qt-version 2>/dev/null || qmake6 -query QT_VERSION 2>/dev/null || echo ?)\"
    cmake -S . -B '$OUT' -DCMAKE_BUILD_TYPE=RelWithDebInfo -Wno-dev > '$OUT/cmake.log' 2>&1 || { tail -30 '$OUT/cmake.log'; exit 1; }
    grep -E 'kafel-host|Gesty|Zmiana rozdz|dmabuf|kafel-dmabuf|tryb KMS' '$OUT/cmake.log' | sed 's/^-- /   /'
    cmake --build '$OUT' -j\$(nproc) > '$OUT/build.log' 2>&1 || { grep -E 'error|Error' '$OUT/build.log' | head -30; exit 1; }
    echo \"   zbudowano: \$(cd '$OUT' && ls kafel kafel-settings kafel-host 2>/dev/null | tr '\n' ' ')\"
"
[ "$RUN_SMOKE" = 1 ] || exit 0

echo "== próba uruchomienia (Xvfb, ekran Start)"
rm -f "$OUT/smoke.png"
"$ENGINE" run --rm --security-opt label=disable -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:$PWD" -w "$PWD" "$IMAGE" bash -c "
    export XDG_RUNTIME_DIR=\$(mktemp -d) LIBGL_ALWAYS_SOFTWARE=1 QT_QPA_PLATFORM=xcb DISPLAY=:91 QT_FORCE_STDERR_LOGGING=1 \
           KAFEL_GRAB=$PWD/$OUT/smoke.png:6
    chmod 700 \$XDG_RUNTIME_DIR
    Xvfb :91 -screen 0 1280x720x24 -nolisten tcp >/dev/null 2>&1 & sleep 1
    timeout 12 ./$OUT/kafel > $OUT/smoke.log 2>&1
    true
"
if grep -qE "TypeError|ReferenceError|is not a type|failed to load|module .* is not installed|Cannot assign" "$OUT/smoke.log"; then
    echo "BŁĄD  QML na $DISTRO:"; grep -E "TypeError|ReferenceError|is not a type|failed to load|not installed|Cannot assign" "$OUT/smoke.log" | head -10; exit 1
fi
[ -s "$OUT/smoke.png" ] && echo "OK    Kafel działa na $DISTRO – zrzut: $OUT/smoke.png" || { echo "BŁĄD  brak zrzutu – log: $OUT/smoke.log"; tail -15 "$OUT/smoke.log"; exit 1; }

# Host sesji (wlroots): kafel-host headless z rendererem programowym (pixman) i Kafel jako jego klient Wayland
[ -x "$OUT/kafel-host" ] || { echo "UWAGA kafel-host niezbudowany (brak wlroots 0.19/0.20) – sesja na $DISTRO użyje cage"; exit 0; }
rm -f "$OUT/host-smoke.png"
"$ENGINE" run --rm --security-opt label=disable -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:$PWD" -w "$PWD" "$IMAGE" bash -c "
    export XDG_RUNTIME_DIR=\$(mktemp -d) WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_HEADLESS_OUTPUTS=1 LIBGL_ALWAYS_SOFTWARE=1 \
           QT_FORCE_STDERR_LOGGING=1 KAFEL_SESSION=1 KAFEL_SAFE_POWER=1 KAFEL_GRAB=$PWD/$OUT/host-smoke.png:6
    chmod 700 \$XDG_RUNTIME_DIR
    QT_QPA_PLATFORM=wayland timeout 12 ./$OUT/kafel-host -d -- ./$OUT/kafel > $OUT/host-smoke.log 2>&1
    true
"
if [ -s "$OUT/host-smoke.png" ] && grep -q "zarządzanie wyjściami hosta dostępne" "$OUT/host-smoke.log"; then
    echo "OK    kafel-host + Kafel na $DISTRO (gesty: $(grep -c 'pointer_gestures' "$OUT/host-smoke.log" | sed 's/^0$/nie/;s/^[1-9].*/tak/')) – zrzut: $OUT/host-smoke.png"
else
    echo "BŁĄD  kafel-host na $DISTRO – log: $OUT/host-smoke.log"; grep -vE "\[(INFO|DEBUG)\]" "$OUT/host-smoke.log" | tail -10; exit 1
fi
