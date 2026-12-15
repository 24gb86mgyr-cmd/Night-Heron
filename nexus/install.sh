#!/bin/bash
# Installs NEXUS on the Orange Pi from this checkout. Run as root:
#   sudo bash nexus/install.sh            # install, migrate, do not start
#   sudo bash nexus/install.sh --start    # also enable and start the service
# Layout: /opt/night-heron/nexus/<version> (root-owned, read-only to the service),
# /opt/night-heron/nexus/{current,previous} symlinks, state in /var/lib/night-heron,
# config in /etc/night-heron. Never overwrites an existing config, a foreign unit
# file, or an installed version directory.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
[[ $EUID -eq 0 ]] || { echo "run as root (sudo)"; exit 1; }
python3 -c 'import sys; sys.exit(0 if sys.version_info >= (3, 11) else "NEXUS needs Python 3.11+ (tomllib)")'
ver="$(cd "$here" && python3 -c 'import nh_nexus; print(nh_nexus.__version__)')"
base=/opt/night-heron/nexus
dest="$base/$ver"
unit=/etc/systemd/system/night-heron-nexus.service
state=/var/lib/night-heron

echo "== Existing services that may overlap (inspect before continuing):"
systemctl list-unit-files --no-legend 2>/dev/null | grep -Ei 'neon|night|nexus|observer|fabric|centinel|receiver|mosquitto' || echo "   none found"
if [[ -e "$unit" ]] && ! grep -q 'NH-NEXUS-UNIT-1' "$unit"; then
  echo "refusing: $unit exists and was not installed by NEXUS"; exit 1
fi
if [[ -e "$dest" ]]; then
  echo "refusing: $dest already exists (bump the version, or remove it deliberately)"; exit 1
fi

id nightheron >/dev/null 2>&1 || useradd --system --home-dir "$state" --no-create-home --shell /usr/sbin/nologin nightheron
install -d -m 0755 /opt/night-heron "$base"
tmp="$(mktemp -d "$base/.staging.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
cp -r "$here/nh_nexus" "$here/requirements.lock" "$here/README.md" "$tmp/"
python3 -m venv "$tmp/venv"
"$tmp/venv/bin/pip" install --quiet --require-hashes --no-deps -r "$tmp/requirements.lock"
(cd "$tmp" && venv/bin/python -s -m nh_nexus --help >/dev/null)
chown -R root:root "$tmp"
chmod -R u=rwX,go=rX "$tmp"   # mktemp -d is 0700; the service account must read, never write
mv "$tmp" "$dest"
trap - EXIT

install -d -m 0750 -o nightheron -g nightheron "$state"
install -d -m 0750 -o root -g nightheron /etc/night-heron
[[ -e /etc/night-heron/nexus.toml ]] || install -m 0640 -o root -g nightheron "$here/config/nexus.example.toml" /etc/night-heron/nexus.toml

if [[ -e "$state/chronicle.sqlite" ]]; then
  snap="$state/chronicle-before-$ver-$(date +%Y%m%d%H%M%S).sqlite"
  (cd "$dest" && runuser -u nightheron -- venv/bin/python -s -m nh_nexus --config /etc/night-heron/nexus.toml backup "$snap")
fi
prev="$(readlink "$base/current" || true)"
[[ -n "$prev" ]] && ln -sfn "$prev" "$base/previous"
ln -sfn "$dest" "$base/current"
install -m 0644 "$here/systemd/night-heron-nexus.service" "$unit"
systemctl daemon-reload
(cd "$dest" && runuser -u nightheron -- venv/bin/python -s -m nh_nexus --config /etc/night-heron/nexus.toml migrate)

echo "== NEXUS $ver installed at $dest (previous: ${prev:-none})"
echo "   Edit /etc/night-heron/nexus.toml, then: systemctl enable --now night-heron-nexus"
if [[ "${1:-}" == "--start" ]]; then
  systemctl enable --now night-heron-nexus
  sleep 3
  systemctl --no-pager status night-heron-nexus || true
  journalctl -u night-heron-nexus -n 20 --no-pager || true
fi
