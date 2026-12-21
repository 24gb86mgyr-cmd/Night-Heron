#!/bin/bash
# 4CAST gateway on NEXUS: one on-demand NWS gateway for the Cardputer ADV's 4CAST card.
# From the nexus tree:
#   sudo bash tools/install-fourcast.sh <NEXUS LAN IPv4> <ADV IPv4> <NWS contact> <ZCTA gazetteer file>
#   sudo bash tools/install-fourcast.sh --uninstall
# <NEXUS LAN IPv4>  private address of this machine the gateway binds to (e.g. 10.0.0.67)
# <ADV IPv4>        the Cardputer's address; the only LAN client allowed (no encryption or
#                   authentication beyond this address check; use a trusted LAN)
# <NWS contact>     email or URL sent to api.weather.gov in the User-Agent, as NWS asks
# <ZCTA file>       Census ZIP Code Tabulation Areas national Gazetteer file (unzipped .txt,
#                   tab- or pipe-delimited); ZIPs are placed from it locally, never geocoded online
# Self-contained: its own unit, nh_nexus copy and /etc/nh-fourcast; night-heron-nexus and
# /etc/night-heron (ARGUS) are not touched.
set -euo pipefail
base=$(cd "$(dirname "$0")/.." && pwd)
unit=nh-fourcast.service
target=/etc/systemd/system/$unit
lib=/usr/local/lib/nh-fourcast
conf=/etc/nh-fourcast/fourcast.toml
zcta=/etc/nh-fourcast/zcta.txt
[[ $EUID == 0 ]] || { echo "Run with sudo."; exit 2; }

if [[ ${1:-} == --uninstall ]]; then
    systemctl disable --now "$unit" 2>/dev/null || true
    rm -f "$target"; rm -rf "$lib"; systemctl daemon-reload
    echo "Removed $unit and $lib. Kept $conf and $zcta (delete them by hand if wanted)."
    exit 0
fi
[[ $# == 4 ]] || { sed -n '3,13p' "$0"; exit 2; }
bind=$1 adv=$2 contact=$3 source_zcta=$4
command -v ss >/dev/null || { echo "iproute2 (ss) is required for listener ownership checks."; exit 2; }

/usr/bin/python3 -IB - "$bind" "$adv" "$contact" "$source_zcta" "$base" "$conf" "$zcta" <<'PY'
import ipaddress, socket, sys
from pathlib import Path
bind, adv, contact, zcta, base, conf, installed_zcta = sys.argv[1:]
if sys.version_info < (3, 11): sys.exit("4CAST needs Python 3.11+ (tomllib)")
import tomllib
for name, value in (("NEXUS", bind), ("ADV", adv)):
    ip = ipaddress.IPv4Address(value)
    if not any(ip in ipaddress.IPv4Network(net) for net in ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16")):
        sys.exit(f"{name} address must be a private LAN IPv4: {value}")
try:  # binding succeeds only for an address assigned to this machine
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s: s.bind((bind, 0))
except OSError: sys.exit(f"{bind} is not an address of this machine")
try:  # refuse an existing/wildcard listener before making any filesystem changes
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s: s.bind((bind, 8788))
except OSError as e: sys.exit(f"Cannot bind {bind}:8788: {e}; inspect the existing listener first")
if bind == adv: sys.exit("NEXUS and ADV addresses must differ")
if not contact.strip() or len(contact) > 160 or any(ord(c) < 32 or ord(c) > 126 for c in contact) or any(c in contact for c in '"\\\n\r'): sys.exit("Give a plain email or URL as the NWS contact")
if Path(conf).exists():
    try:
        retained = tomllib.loads(Path(conf).read_text())
    except (OSError, ValueError) as e:
        sys.exit(f"Cannot read retained {conf}: {e}")
    expected = {"fourcast": {"bind": bind, "port": 8788, "contact": contact,
                             "zcta_file": installed_zcta, "allowed_clients": [adv]}}
    if retained != expected:
        sys.exit(f"Retained {conf} differs from requested config; inspect/edit it explicitly before retrying")
sys.path.insert(0, base)
from nh_nexus.fourcast import load_zcta
table = load_zcta(zcta)
if len(table) < 30000: sys.exit(f"{zcta}: only {len(table)} ZCTAs; expected the national file (~33,000)")
print(f"ZCTA table: {len(table)} ZIPs")
compile(Path(base, "nh_nexus/fourcast.py").read_text(), "fourcast.py", "exec")
PY

for item in "$target" "$lib"; do
    if [[ -e "$item" || -L "$item" ]]; then echo "Already installed: $item (run --uninstall first)"; exit 1; fi
done
if [[ -e $conf ]]; then echo "Keeping validated existing $conf."; fi
if [[ -e $zcta ]] && ! cmp -s "$source_zcta" "$zcta"; then
    echo "Retained $zcta differs from the supplied file; inspect or replace it explicitly before retrying."
    exit 1
fi
systemd-analyze verify "$base/systemd/$unit"

rollback() {
    trap - ERR
    systemctl disable --now "$unit" 2>/dev/null || true
    rm -f "$target"; rm -rf "$lib"; systemctl daemon-reload
    [[ -z ${new_conf:-} ]] || rm -f "$conf"
    [[ -z ${new_zcta:-} ]] || rm -f "$zcta"
    echo "Rolled back $unit." >&2
}
trap rollback ERR
install -d -m 755 "$lib" /etc/nh-fourcast
cp -r "$base/nh_nexus" "$lib/"
find "$lib" -name __pycache__ -prune -exec rm -rf {} +
install -m 644 "$base/tools/nh-fourcast.py" "$lib/nh-fourcast.py"
chmod -R a+rX,go-w "$lib"
if [[ ! -e $zcta ]]; then
    new_zcta=1
    install -m 644 "$source_zcta" "$zcta"
fi
if [[ ! -e $conf ]]; then
    new_conf=1
    umask 022
    cat > "$conf" <<EOF
# 4CAST gateway (nh-fourcast.service). Written by tools/install-fourcast.sh.
[fourcast]
bind = "$bind"
port = 8788
contact = "$contact"
zcta_file = "$zcta"
allowed_clients = ["$adv"]
EOF
fi
install -m 644 "$base/systemd/$unit" "$target"
systemctl daemon-reload
systemctl enable --now "$unit"

# Smoke check from this machine: our own address is not the enrolled ADV, so 403 here means the
# gateway is up and enforcing its allowlist. No forecast is requested and NWS is not contacted.
for attempt in {1..15}; do
    pid=$(systemctl show "$unit" --property=MainPID --value 2>/dev/null || true)
    code=0
    if [[ $pid =~ ^[1-9][0-9]*$ ]] && systemctl is-active --quiet "$unit" &&
       ss -H -ltnp 'sport = :8788' | grep -F "pid=$pid," >/dev/null; then
        code=$(/usr/bin/python3 -IB - "$bind" <<'PY' || true
import http.client, sys
bind = sys.argv[1]
# Direct request, explicitly from the non-enrolled NEXUS address (no proxy).
conn = http.client.HTTPConnection(bind, 8788, timeout=2, source_address=(bind, 0))
try:
    conn.request("GET", "/v1/4cast?zip=02129")
    print(conn.getresponse().status)
except (OSError, http.client.HTTPException):
    print(0)
finally:
    conn.close()
PY
)
    fi
    if [[ $code == 403 ]] && systemctl is-active --quiet "$unit" &&
       [[ $(systemctl show "$unit" --property=MainPID --value) == "$pid" ]] &&
       ss -H -ltnp 'sport = :8788' | grep -F "pid=$pid," >/dev/null; then
        trap - ERR
        echo "4CAST gateway running on $bind:8788 (local check: HTTP $code). Allowed client: $adv"
        echo "On the ADV 4CAST card: HOST $bind, then ZIP <5 digits>, UNITS C or F."
        exit 0
    fi
    sleep 1
done
echo "Gateway ownership/allowlist smoke check failed on $bind:8788:" >&2
journalctl -u "$unit" -n 20 --no-pager >&2 || true
rollback
exit 1
