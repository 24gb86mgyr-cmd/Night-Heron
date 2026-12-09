#!/bin/bash
set -eu
cd "$(dirname "$0")"
command -v python3 >/dev/null || { echo 'Python 3 is required.'; exit 1; }
URL='http://127.0.0.1:8765/'
echo "Night Heron Lab R03.0 — $URL"
echo 'Use Chrome or Edge. Press Ctrl-C here to stop the local server.'
python3 -m http.server 8765 --bind 127.0.0.1 &
PID=$!
trap 'kill "$PID" 2>/dev/null || true' EXIT INT TERM
sleep 0.5
if ! kill -0 "$PID" 2>/dev/null; then echo 'Server could not start; check whether port 8765 is occupied.'; exit 1; fi
if command -v open >/dev/null; then open -a 'Google Chrome' "$URL" 2>/dev/null || open "$URL"; fi
wait "$PID"
