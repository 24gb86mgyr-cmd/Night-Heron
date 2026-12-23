#!/bin/bash
# Compiles MeshCore's companion engine, unmodified, for this computer. Prints the folder with the library.
# Sources come from GitHub at pinned commits, or from MESHCORE_SRC / CRYPTO_SRC / BASE64_SRC.
set -euo pipefail
cd "$(dirname "$0")/.."
CACHE=${PAGER_CACHE:-/tmp/nh-pager-engine};mkdir -p "$CACHE/obj"
get(){ # variable, folder, repository, commit
 local v=${!1:-};if [ -n "$v" ];then echo "$v";return;fi
 if [ ! -d "$CACHE/$2/.git" ];then git init -q "$CACHE/$2";git -C "$CACHE/$2" fetch -q --depth 1 "https://github.com/$3" "$4";git -C "$CACHE/$2" checkout -q FETCH_HEAD;fi;echo "$CACHE/$2"
}
MC=$(get MESHCORE_SRC meshcore meshcore-dev/MeshCore a2921870ce519bc05db29e1a8aa6d717ba19624c)
CR=$(get CRYPTO_SRC crypto rweather/arduinolibs 37a76b8f7516568e1c575b6dc9268da1ccaac6b6)/libraries/Crypto
B64=$(get BASE64_SRC base64 Densaugeo/base64_arduino 574949c67f25d500c204ffc12ab80d576d5bd6f2)/src
FLAGS="-std=gnu++17 -g1 -O1 -w -DNDEBUG -DESP32 -DESP32_PLATFORM -DARDUINO=10819 -DLORA_FREQ=910.525 -DLORA_BW=62.5 -DLORA_SF=7 -DLORA_CR=5 -DLORA_TX_POWER=2 -DMAX_LORA_TX_POWER=2 -DMAX_CONTACTS=100 -DMAX_GROUP_CHANNELS=16 -DOFFLINE_QUEUE_SIZE=32 -DFIRMWARE_VERSION=\"nh-pager-test\" -DFIRMWARE_BUILD_DATE=\"test\""
INC="-I tests/board -I ../R03.0/tests/screens/board -I src -I ../R03.0/src -I $MC/src -I $MC/examples/companion_radio -I $MC/lib/ed25519 -I $CR -I $B64"
if [ "${1:-}" = flags ];then echo "$FLAGS $INC";exit;fi
O="$CACHE/obj";CXX=${CXX:-g++}
build(){ local o="$O/$(basename "$1").o";if [ ! -f "$o" ]||[ "$1" -nt "$o" ]||[ -n "$(find tests/board src/target.h src/PagerRadio.h -newer "$o" -type f|head -1)" ];then case "$1" in *.c)gcc -g1 -O1 -w -I "$MC/lib/ed25519" -c "$1" -o "$o";;*/Utils.cpp|*/Crypto/*)$CXX ${FLAGS/-DESP32 /} $INC -fsanitize=address,undefined -fno-sanitize=vptr -fno-sanitize-recover=undefined -c "$1" -o "$o";; # the plain AES, not the chip's
 *)$CXX $FLAGS $INC -fsanitize=address,undefined -fno-sanitize=vptr -fno-sanitize-recover=undefined -c "$1" -o "$o";;esac;fi;echo "$o"; }
OBJ=();for f in "$MC"/lib/ed25519/*.c "$MC"/src/{Mesh,Dispatcher,Packet,Identity,Utils}.cpp "$MC"/src/helpers/{BaseChatMesh,StaticPoolPacketManager,IdentityStore,TransportKeyStore,TxtDataHelpers,AdvertDataHelpers,ConfigSerializer,DynamicConfigSerializer,CommonRadioPrefs,CommonGpsPrefs}.cpp "$MC"/examples/companion_radio/{MyMesh,DataStore}.cpp tests/board/rng.cpp "$CR"/{AES128,AESCommon,SHA256,SHA512,Hash,BlockCipher,Crypto,Ed25519,Curve25519,BigNumberUtil}.cpp;do OBJ+=("$(build "$f")");done
rm -f "$O/engine.a";ar rcs "$O/engine.a" "${OBJ[@]}";echo "$O/engine.a"
