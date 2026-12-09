#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
if [[ ${1:-} == --rollback ]]; then exec bash update-app.sh "$@"; fi
if [[ ! -f latest-release.txt ]]; then bash build-only.sh; fi
printf '\nClose Night Heron Web Lab and other serial monitors. Place the Cardputer in G0 ROM download mode.\n'
read -r -p 'Press Enter when ready, or Ctrl-C to stop. ' _ </dev/tty
exec bash update-app.sh "$@"
