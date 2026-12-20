#!/bin/bash
# Host tests for the SENTINEL mesh firmware's portable core (no ESP-IDF needed).
set -euo pipefail
cd "$(dirname "$0")/.."
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
CORE=components/nh_core
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -O1 -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I "$CORE/include" "$CORE"/*.c tests/test_core.c -o "$TMP/test_core"
"$TMP/test_core"
python3 -I tests/test_client.py
python3 -I tests/test_job_client.py
