#!/bin/bash
# From the nexus tree: sudo bash tools/install-sentinel-watch.sh <C5 IPv4>
set -euo pipefail
base=$(cd "$(dirname "$0")/.." && pwd)
unit=nh-sentinel-watch.service
target=/etc/systemd/system/$unit
conf=/etc/nh-sentinel-watch.conf
lib=/usr/local/lib/nh-sentinel-watch
[[ $EUID == 0 && $# == 1 ]] || { echo "Use sudo and supply one C5 IPv4 address"; exit 2; }
/usr/bin/python3 -IB - "$1" "$base/tools/sentinel_watch.py" <<'PY'
from ipaddress import IPv4Address
import sys
from pathlib import Path
ip = IPv4Address(sys.argv[1])
if not ip.is_private or ip.is_loopback or ip.is_unspecified or ip.is_reserved or ip.is_link_local:
    sys.exit("Expected a private LAN address")
compile(Path(sys.argv[2]).read_text(), sys.argv[2], "exec")
PY
for item in "$target" "$conf" "$lib" /run/nh-sentinel-watch; do
    if [[ -e "$item" || -L "$item" ]]; then echo "Already exists: $item"; exit 1; fi
done
if systemctl cat "$unit" >/dev/null 2>&1 || systemctl is-active --quiet night-heron-nexus.service; then
    echo "Existing monitor or NEXUS service detected. Check polling ownership first."
    exit 1
fi
systemd-analyze verify "$base/systemd/$unit"
rollback() {
    systemctl disable --now "$unit" 2>/dev/null || true
    rm -f "$target" "$conf" "$lib/sentinel_watch.py"
    rmdir "$lib" || true
    systemctl daemon-reload
}
trap rollback ERR
install -d -m 755 "$lib"
install -m 644 "$base/tools/sentinel_watch.py" "$lib/"
printf 'SENTINEL_IPV4=%s\n' "$1" > "$conf"
install -m 644 "$base/systemd/$unit" "$target"
systemctl daemon-reload
systemctl enable --now "$unit"
for attempt in {1..15}; do
    if [[ -r /run/nh-sentinel-watch/status.json ]]; then
        /usr/bin/python3 -IB "$lib/sentinel_watch.py" status
        trap - ERR
        exit 0
    fi
    sleep 1
done
echo "No snapshot within 15 seconds. Rolling back." >&2
rollback
exit 1
