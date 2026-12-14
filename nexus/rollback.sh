#!/bin/bash
# Points NEXUS back at the previously installed version and restarts it.
#   sudo bash nexus/rollback.sh
# CHRONICLE migrations only add tables and columns, so an older NEXUS keeps
# working on the newer database. To return the data to its pre-upgrade state as
# well, stop the service and copy the chronicle-before-<version>-*.sqlite
# snapshot that install.sh took over /var/lib/night-heron/chronicle.sqlite.
set -euo pipefail
[[ $EUID -eq 0 ]] || { echo "run as root (sudo)"; exit 1; }
base=/opt/night-heron/nexus
prev="$(readlink "$base/previous" || true)"
cur="$(readlink "$base/current" || true)"
[[ -n "$prev" && -d "$prev" ]] || { echo "no previous version recorded"; exit 1; }
ln -sfn "$prev" "$base/current"
ln -sfn "$cur" "$base/previous"
systemctl restart night-heron-nexus
echo "NEXUS now runs $prev (was $cur)"
systemctl --no-pager status night-heron-nexus || true
