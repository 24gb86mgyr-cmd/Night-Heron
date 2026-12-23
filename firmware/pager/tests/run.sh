#!/bin/bash
# The whole pager on a simulated Cardputer, radio and phone.   bash tests/run.sh [folder for pictures of every screen]
set -euo pipefail
OUT=${1:+$(mkdir -p "$1" && cd "$1" && pwd)}
cd "$(dirname "$0")/.."
ENGINE=$(bash tests/engine.sh);BIN=$(mktemp -d);trap 'rm -rf "$BIN"' EXIT
eval "${CXX:-g++} $(bash tests/engine.sh flags) -fsanitize=address,undefined -fno-sanitize=vptr -fno-sanitize-recover=undefined tests/pager.cpp $ENGINE -o $BIN/pager"
ASAN_OPTIONS=detect_leaks=0 "$BIN/pager" ${OUT:+"$OUT"}
