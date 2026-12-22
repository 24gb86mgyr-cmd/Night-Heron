#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
for f in tests/*.cpp; do
  "${CXX:-c++}" -std=c++17 -Wall -Wextra -I tests/fakes "$f" -o "$TMP/test"
  "$TMP/test"
done
# Every screen, every key and the draft / idle / wake rules on a simulated Cardputer. CI enforces it.
if [ "$(uname)" = Linux ]; then bash tests/screens/run.sh; else echo "SKIP tests/screens here (CI runs it): bash tests/screens/run.sh"; fi
