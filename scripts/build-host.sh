#!/bin/bash
# Kompilacja na hoście (do sesji na sprzęcie). Wynik: build-host/kafel
# Fedora:  sudo dnf install qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtwayland-devel cmake gcc-c++
# Debian:  sudo apt install qt6-base-dev qt6-declarative-dev qt6-wayland-dev qml6-module-qtwayland-compositor \
#                           qml6-module-qtquick-shapes cmake g++
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
. scripts/build-jobs.sh
cmake -S . -B build-host -DCMAKE_BUILD_TYPE="${1:-RelWithDebInfo}" -DCMAKE_INSTALL_PREFIX=/usr/local -Wno-dev
cmake --build build-host -j"$JOBS"
echo "Gotowe: build-host/kafel  (instalacja: scripts/install.sh)"
