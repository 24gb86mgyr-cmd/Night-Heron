#!/usr/bin/env bash
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
UPSTREAM_URL=https://github.com/espressif/esp-dev-kits.git
UPSTREAM_REV=a9e289927c5e8ebdf6fa2a7c729dc743643a28a3
IDF_IMAGE=espressif/idf:v5.5.4
UPSTREAM_DIR=$(mktemp -d)
trap 'rm -rf "$UPSTREAM_DIR"' EXIT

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
else
  echo "Host C++ parser test requires libcjson-dev and pkg-config" >&2
  exit 2
fi

rm -rf "$ROOT/build"

docker run --rm \
  --platform linux/amd64 \
  -v "$ROOT:/project" \
  -w /project \
  "$IDF_IMAGE" \
  bash -lc '
    set -e
    idf.py -B build set-target esp32p4
    idf.py -B build build
  '
