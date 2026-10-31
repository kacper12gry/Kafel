#!/bin/bash
# Usuwa pliki zainstalowane przez scripts/install.sh
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
M=build-host/install_manifest.txt
[ -f "$M" ] || { echo "Brak $M – nic do usunięcia"; exit 1; }
cat "$M"; echo
sudo xargs -d '\n' rm -fv < "$M"
