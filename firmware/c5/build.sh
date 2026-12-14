#!/bin/bash
# Builds one or all SENTINEL mesh profiles into build/<profile> and records a
# release manifest (sizes, SHA-256, flash offsets from flasher_args.json,
# toolchain and SDK commits). Never flashes anything.
#
#   ./build.sh            # all profiles
#   ./build.sh zigbee     # one profile
set -euo pipefail
cd "$(dirname "$0")"
: "${IDF_PATH:?source tools/env.sh first (see README.md)}"
: "${ESP_ZIGBEE_SDK_PATH:?source tools/env.sh first (see README.md)}"
PROFILES=("$@")
[[ ${#PROFILES[@]} -gt 0 ]] || PROFILES=(wexp zigbee thread)
for p in "${PROFILES[@]}"; do
  case "$p" in wexp|zigbee|thread) ;; *) echo "unknown profile $p"; exit 2;; esac
  B="build/$p"
  echo "=== profile $p -> $B"
  idf.py -B "$B" -D SDKCONFIG="$B/sdkconfig" \
    -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;profiles/$p.defaults" \
    set-target esp32c5 >/dev/null
  idf.py -B "$B" -D SDKCONFIG="$B/sdkconfig" \
    -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;profiles/$p.defaults" build
  python3 tools/make-manifest.py "$p" "$B" release
done
python3 tools/make-manifest.py --index release
