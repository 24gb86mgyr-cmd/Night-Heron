#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
for f in tests/*.cpp; do
  "${CXX:-c++}" -std=c++17 -Wall -Wextra -I tests/fakes "$f" -o "$TMP/test"
  "$TMP/test"
done
