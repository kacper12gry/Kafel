#!/bin/bash
# Kompilacja w kontenerze Debiana. Użycie: scripts/build.sh [Debug|Release]
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
. scripts/build-jobs.sh
CONTAINER="${CONTAINER:-debian}"
TYPE="${1:-RelWithDebInfo}"
docker exec -u "$(id -u)" -e LANG=C.UTF-8 -w "$PWD" "$CONTAINER" bash -c "
  cmake -S . -B build -G 'Unix Makefiles' -DCMAKE_BUILD_TYPE=$TYPE -Wno-dev >/dev/null 2>&1 &&
  cmake --build build -j$JOBS"
