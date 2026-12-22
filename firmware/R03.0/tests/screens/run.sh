#!/bin/bash
# Runs the real firmware UI on a simulated Cardputer: see phosphor.cpp.
#   bash tests/screens/run.sh              check every screen, every key and the draft, idle and wake rules
#   bash tests/screens/run.sh DIRECTORY    also write every screen there as a .ppm picture
set -euo pipefail
OUT=${1:+$(mkdir -p "$1" && cd "$1" && pwd)}
cd "$(dirname "$0")/../.."
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
# main.cpp as it ships, with the MeshCore radio library replaced by a stand-in.
mkdir "$TMP/src"
cp src/*.h src/main.cpp "$TMP/src/"
cp tests/screens/MeshCoreInstrument.h "$TMP/src/"
"${CXX:-c++}" -std=gnu++17 -g1 -O1 -w -fsanitize=address,undefined -fno-sanitize-recover=undefined \
  -I tests/screens/board -I "$TMP/src" -DFIRMWARE="\"$TMP/src/main.cpp\"" tests/screens/phosphor.cpp -o "$TMP/phosphor"
ASAN_OPTIONS=detect_leaks=0 "$TMP/phosphor" ${OUT:+"$OUT"}
