# Source this file: sets up the pinned ESP-IDF and ESP Zigbee SDK checkouts
# fetched by tools/fetch-sdk.sh (default location: ~/nh-sdk).
NH_SDK_ROOT="${NH_SDK_ROOT:-$HOME/nh-sdk}"
export IDF_PATH="${IDF_PATH:-$NH_SDK_ROOT/esp-idf}"
export IDF_TOOLS_PATH="${IDF_TOOLS_PATH:-$NH_SDK_ROOT/.espressif}"
export ESP_ZIGBEE_SDK_PATH="${ESP_ZIGBEE_SDK_PATH:-$NH_SDK_ROOT/esp-zigbee-sdk}"
. "$IDF_PATH/export.sh"
