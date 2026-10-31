#!/bin/bash
# Uruchamia Kafel w oknie, wewnątrz bieżącej sesji graficznej (przez distrobox – kontener widzi ekran hosta).
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
exec distrobox enter "${CONTAINER:-debian}" -- env XKB_DEFAULT_LAYOUT="${XKB_DEFAULT_LAYOUT:-pl}" ./build/kafel "$@"
