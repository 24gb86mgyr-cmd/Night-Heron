#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
# Backup, restore and rollback do not build: they go straight to the installer.
case ${1:-} in --rollback|--backup|--restore) exec bash update-app.sh "$@";; esac
# Rebuild unless the last archived build was made from this exact source. The old check only
# looked for latest-release.txt, so after the first build every later flash re-installed that
# first archive and silently skipped any newer source (e.g. the terminal punctuation fix).
# build-only.sh refuses to build unless SOURCE-SHA256SUMS matches the files, and copies both files
# below into each release, so identical copies mean the archive was built from this source. The
# cached path re-checks the files against SOURCE-SHA256SUMS too, so an edit made after the last
# build (without refreshing the manifest) is never covered by an old archive; build-only.sh then
# stops on the same mismatch. update-app.sh checks the archived binary against its SHA256SUMS.
REL=$(cat latest-release.txt 2>/dev/null || true)
if [[ -n $REL && -d $REL ]] && cmp -s SOURCE-SHA256SUMS "$REL/SOURCE-SHA256SUMS" && cmp -s platformio.ini "$REL/platformio.ini" && shasum -a 256 -c SOURCE-SHA256SUMS >/dev/null 2>&1; then
  printf 'Source unchanged since %s; flashing that build.\n' "$REL"
else
  bash build-only.sh
fi
printf '\nClose Night Heron Web Lab and other serial monitors. Place the Cardputer in G0 ROM download mode.\n'
read -r -p 'Press Enter when ready, or Ctrl-C to stop. ' _ </dev/tty
exec bash update-app.sh "$@"
