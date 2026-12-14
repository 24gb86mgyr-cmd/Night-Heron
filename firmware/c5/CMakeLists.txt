# Night Heron SENTINEL mesh firmware for ESP32-C5 (ESP-IDF, pinned in sdk.lock).
#
# One source tree, three reproducible images selected by profile defaults:
#   wexp   - credential-free framed TCP/2323 diagnostics, no 802.15.4 stack
#   zigbee - native 802.15.4 Zigbee coordinator (ESP Zigbee SDK v2)
#   thread - native OpenThread FTD node
# Build with ./build.sh <profile>; see README.md.
cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED ENV{ESP_ZIGBEE_SDK_PATH})
    message(FATAL_ERROR "ESP_ZIGBEE_SDK_PATH is not set. Run tools/fetch-sdk.sh and source tools/env.sh (see README.md).")
endif()
# The Zigbee library is consumed from the pinned esp-zigbee-sdk checkout rather
# than the component registry so the build is reproducible from two commits.
list(APPEND EXTRA_COMPONENT_DIRS "$ENV{ESP_ZIGBEE_SDK_PATH}/components/esp-zigbee-lib")

# Fixed version string: the image hash must not depend on git state.
set(PROJECT_VER "8.0.0")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(nh_sentinel_mesh)
