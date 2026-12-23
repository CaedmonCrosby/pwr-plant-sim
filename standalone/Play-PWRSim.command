#!/usr/bin/env bash
set -euo pipefail
DIR="$(cd "$(dirname "$0")" && pwd)"
UPDATER="${DIR}/Update-PWRSim.sh"

if [ ! -f "${UPDATER}" ]; then
  echo "Downloading macOS updater..."
  curl -fsSL "https://raw.githubusercontent.com/CaedmonCrosby/pwr-plant-sim/main/standalone/Update-PWRSim.sh" -o "${UPDATER}"
  chmod +x "${UPDATER}"
fi

exec "${UPDATER}" "$@"
