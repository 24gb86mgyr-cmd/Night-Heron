#!/bin/bash
# Fetches the exact ESP-IDF and ESP Zigbee SDK commits named in sdk.lock into
# $NH_SDK_ROOT (default ~/nh-sdk) and installs the ESP32-C5 toolchain there.
# Refuses to continue if a checkout is not at the locked commit.
#
#   tools/fetch-sdk.sh
#   . tools/env.sh
#   ./build.sh
#
# On a network that cannot reach dl.espressif.com, export
#   IDF_PIP_WHEELS_URL=https://pypi.org/simple IDF_PYTHON_CHECK_CONSTRAINTS=no
# before running; the toolchain itself downloads from GitHub releases.
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
ROOT="${NH_SDK_ROOT:-$HOME/nh-sdk}"
read -r IDF_REPO IDF_TAG IDF_COMMIT ZB_REPO ZB_COMMIT < <(python3 - "$here/sdk.lock" <<'EOF'
import json, sys
l = json.load(open(sys.argv[1]))
i, z = l["esp_idf"], l["esp_zigbee_sdk"]
print(i["repo"], i["tag"], i["commit"], z["repo"], z["commit"])
EOF
)
mkdir -p "$ROOT"

if [[ ! -d "$ROOT/esp-idf/.git" ]]; then
  git clone --depth 1 --branch "$IDF_TAG" --recurse-submodules --shallow-submodules \
    "$IDF_REPO" "$ROOT/esp-idf"
fi
got="$(git -C "$ROOT/esp-idf" rev-parse HEAD)"
[[ "$got" == "$IDF_COMMIT" ]] || { echo "esp-idf is at $got, sdk.lock wants $IDF_COMMIT" >&2; exit 1; }

if [[ ! -d "$ROOT/esp-zigbee-sdk/.git" ]]; then
  git init -q "$ROOT/esp-zigbee-sdk"
  git -C "$ROOT/esp-zigbee-sdk" remote add origin "$ZB_REPO"
  git -C "$ROOT/esp-zigbee-sdk" fetch -q --depth 1 origin "$ZB_COMMIT"
  git -C "$ROOT/esp-zigbee-sdk" checkout -q FETCH_HEAD
fi
got="$(git -C "$ROOT/esp-zigbee-sdk" rev-parse HEAD)"
[[ "$got" == "$ZB_COMMIT" ]] || { echo "esp-zigbee-sdk is at $got, sdk.lock wants $ZB_COMMIT" >&2; exit 1; }

export IDF_TOOLS_PATH="$ROOT/.espressif"
"$ROOT/esp-idf/install.sh" esp32c5
echo "SDK ready in $ROOT (esp-idf $IDF_TAG, esp-zigbee-sdk ${ZB_COMMIT:0:12}). Next: . tools/env.sh && ./build.sh"
