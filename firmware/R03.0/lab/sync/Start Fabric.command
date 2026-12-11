#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
for cmd in python3 mosquitto mosquitto_passwd; do
  command -v "$cmd" >/dev/null || { echo "Missing $cmd. Install Mosquitto with brew install mosquitto on macOS."; exit 1; }
done
VENV="$HOME/.night-heron-fabric/venv"
if [[ ! -x "$VENV/bin/python" ]]; then
  python3 -m venv "$VENV"
fi
if ! "$VENV/bin/python" -c 'import importlib.metadata as m; assert m.version("paho-mqtt")=="2.1.0"' 2>/dev/null; then
  "$VENV/bin/python" -m pip install -r requirements-fabric.txt
fi
exec "$VENV/bin/python" mqtt_fabric.py "$@"
