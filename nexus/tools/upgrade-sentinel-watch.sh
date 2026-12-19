#!/bin/bash
# In-place upgrade of the unmodified PR 34 monitor. Preserves the unit and address.
set -euo pipefail
dir=/usr/local/lib/nh-sentinel-watch
app=$dir/sentinel_watch.py
backup=$dir/pr34.py
unit=nh-sentinel-watch.service
source_dir=$(cd "$(dirname "$0")" && pwd)
[[ $EUID == 0 && $# == 1 && ( $1 == upgrade || $1 == restore ) ]] || exit 2
original=dea364973dcb8109bc98e2d1fdac2332a3692f1aca988f83b275b03c813a1bdd
check_original() { echo "$original  $1" | sha256sum -c -; }
if [[ $1 == restore ]]; then
    check_original "$backup"
    cmp "$app" "$source_dir/sentinel_watch.py"
    install -m 644 "$backup" "$dir/.next"
    mv -f "$dir/.next" "$app"
    systemctl restart "$unit"
    exit
fi
check_original "$app"
systemctl is-active --quiet "$unit"
if systemctl is-active --quiet night-heron-nexus.service; then
    echo "Check for competing observers first."
    exit 1
fi
if [[ -e $backup ]]; then check_original "$backup"; else install -m 644 "$app" "$backup"; fi
install -m 644 "$source_dir/sentinel_watch.py" "$dir/.next"
rollback() {
    trap - ERR
    install -m 644 "$backup" "$dir/.next"
    mv -f "$dir/.next" "$app"
    systemctl restart "$unit"
    echo "Restored PR 34"
}
trap rollback ERR
mv -f "$dir/.next" "$app"
systemctl restart "$unit"
for attempt in {1..35}; do
    if /usr/bin/python3 -IB "$app" json 2>/dev/null | /usr/bin/python3 -IB -c 'import json,sys; sys.exit(0 if json.load(sys.stdin).get("radio") else 1)' 2>/dev/null; then
        /usr/bin/python3 -IB "$app" status
        trap - ERR
        exit 0
    fi
    sleep 1
done
echo "No successful PING and valid STATUS in 35 seconds."
rollback
exit 1
