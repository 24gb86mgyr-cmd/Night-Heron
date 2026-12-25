#!/usr/bin/env bash
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
UPSTREAM_URL=https://github.com/espressif/esp-dev-kits.git
UPSTREAM_REV=a9e289927c5e8ebdf6fa2a7c729dc743643a28a3
IDF_IMAGE=espressif/idf:v5.5.4
UPSTREAM_DIR=$(mktemp -d)
TMP_BUILD=$(mktemp -d)
CACHE_DIR="${TMPDIR:-/tmp}/night-heron-p4-idf-ccache"
mkdir -p "$CACHE_DIR"
trap 'rm -rf "$UPSTREAM_DIR" "$TMP_BUILD"' EXIT

git clone --quiet --filter=blob:none --sparse "$UPSTREAM_URL" "$UPSTREAM_DIR/esp-dev-kits"
git -C "$UPSTREAM_DIR/esp-dev-kits" checkout --quiet --detach "$UPSTREAM_REV"
test "$(git -C "$UPSTREAM_DIR/esp-dev-kits" rev-parse HEAD)" = "$UPSTREAM_REV"
git -C "$UPSTREAM_DIR/esp-dev-kits" sparse-checkout set \
  examples/esp32-p4-function-ev-board/examples/esp_brookesia_phone
test -f "$UPSTREAM_DIR/esp-dev-kits/examples/esp32-p4-function-ev-board/examples/esp_brookesia_phone/README.md"

python3 "$ROOT/tests/test_status_contracts.py"

CJSON_CFLAGS=$(pkg-config --cflags libcjson 2>/dev/null || true)
CJSON_LIBS=$(pkg-config --libs libcjson 2>/dev/null || true)
if command -v pkg-config >/dev/null 2>&1 && pkg-config --exists libcjson; then
  c++ -std=c++17 -Wall -Wextra -Werror \
    $CJSON_CFLAGS "$ROOT/main/status_model.cpp" "$ROOT/tests/status_model_test.cpp" \
    $CJSON_LIBS -o /tmp/nh-p4-status-model-test
  /tmp/nh-p4-status-model-test "$ROOT/tests/fixtures"
  c++ -std=c++17 -Wall -Wextra -Werror \
    "$ROOT/main/status_model.cpp" "$ROOT/main/module_model.cpp" \
    "$ROOT/tests/module_model_test.cpp" \
    $CJSON_CFLAGS $CJSON_LIBS -o /tmp/nh-p4-module-model-test
  /tmp/nh-p4-module-model-test
else
  echo "Host C++ parser test requires libcjson-dev and pkg-config" >&2
  exit 2
fi

docker run --rm \
  --platform linux/amd64 \
  -v "$ROOT:/project" \
  -v "$TMP_BUILD:/tmp/p4-build" \
  -v "$CACHE_DIR:/tmp/ccache" \
  -e CCACHE_DIR=/tmp/ccache \
  -w /project \
  "$IDF_IMAGE" \
  bash -lc '
    set -e
    idf.py -B /tmp/p4-build/build -D SDKCONFIG=/tmp/p4-build/sdkconfig set-target esp32p4
    python3 - /project/dependencies.lock /tmp/p4-build/sdkconfig <<'"'"'PY'"'"'
import re
import sys

lock = open(sys.argv[1], encoding="utf-8").read()
sdkconfig = open(sys.argv[2], encoding="utf-8").read().splitlines()
for component, version in (
    ("espressif/esp_hosted", "3.0.2"),
    ("espressif/esp_wifi_remote", "1.6.2"),
    ("espressif/esp_lvgl_port", "2.8.0"),
):
    match = re.search(rf"(?ms)^  {re.escape(component)}:\n(.*?)(?=^  [^ ]|^direct_dependencies:)", lock)
    if not match or not re.search(rf"(?m)^    version: {re.escape(version)}$", match.group(1)):
        raise SystemExit(f"missing required locked dependency: {component} {version}")
required = (
    "CONFIG_IDF_TARGET=\"esp32p4\"",
    "CONFIG_MBEDTLS_CERTIFICATE_BUNDLE=y",
    "CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_DEFAULT_FULL=y",
    "CONFIG_ESP_HOSTED=y",
    "CONFIG_ESP_HOSTED_HOST=y",
    "CONFIG_SLAVE_IDF_TARGET_ESP32C6=y",
    "CONFIG_ESP_HOSTED_CP_TARGET_ESP32C6=y",
    "CONFIG_ESP_HOSTED_P4_DEV_BOARD_FUNC_BOARD=y",
    "CONFIG_ESP_HOSTED_SDIO_RESET_ACTIVE_LOW=y",
    "CONFIG_ESP_HOSTED_HOST_USB_CDC_ACM_MANIFEST=0",
    "CONFIG_ESP_HOSTED_HOST_USB_RNDIS_MANIFEST=0",
    "CONFIG_ESP_HOSTED_HOST_USB_CHERRYUSB_MANIFEST=0",
)
missing = [item for item in required if item not in sdkconfig]
if missing:
    raise SystemExit("required P4 build configuration missing: " + ", ".join(missing))
print("Verified locked dependencies, full TLS root bundle, and P4/C6-host profile")
PY
    idf.py -B /tmp/p4-build/build -D SDKCONFIG=/tmp/p4-build/sdkconfig build
    test -s /tmp/p4-build/build/esp_brookesia_demo.elf
    test -s /tmp/p4-build/build/esp_brookesia_demo.bin
    find /tmp/p4-build/build -maxdepth 1 -type f \( -name "*.elf" -o -name "*.bin" \) -exec stat -c "%n %s bytes" {} \; | sort
  '
