#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
PY="${NH_PYTHON:-$HOME/.venvs/bitpirate/bin/python}"
[[ -x "$PY" ]] || { echo 'Existing PlatformIO environment not found; set NH_PYTHON to its Python executable.'; exit 1; }
shasum -a 256 -c SOURCE-SHA256SUMS
"$PY" tools/generate-lab-contract.py --check
bash test-native.sh
"$PY" tools/prepare-meshcore.py
"$PY" -m platformio run -e cardputer-adv 2>&1 | tee build.log
APP=.pio/build/cardputer-adv/firmware.bin
[[ $(wc -c < "$APP") -gt 0 && $(wc -c < "$APP") -le 3670016 ]] || { echo 'ERROR: exceeds 3.5 MiB app budget'; exit 1; }
mkdir -p releases
DEST="releases/$(date +%Y%m%d-%H%M%S)"
mkdir "$DEST"
cp "$APP" "$DEST/NightHeron-ADV-Unified-R03.0-Sync.bin"
cp .pio/build/cardputer-adv/{bootloader,partitions}.bin "$DEST/"
cp platformio.ini build.log SOURCE-SHA256SUMS RELEASE-R030.md VALIDATION.txt "$DEST/"
if [[ ${NH_KEEP_ELF:-0} == 1 ]]; then cp .pio/build/cardputer-adv/firmware.elf "$DEST/"; fi
(cd "$DEST"; shasum -a 256 *.bin > SHA256SUMS; cat SHA256SUMS; wc -c *.bin; shasum -a 256 -c <<'CHECKSUMS'
11e0d446204ff66d7fa903f50b3db73d07ac4b504832e2a7435f2d55b6d3d588  bootloader.bin
1b3c270cd085273aa710c0542405906d2908eebee331cb012a1ddf2dc79fac71  partitions.bin
CHECKSUMS
)
# Record what this archive was built from, for the install log and bench reports.
{
  printf 'built: %s\n' "$(date '+%Y-%m-%d %H:%M:%S %z')"
  printf 'commit: %s\n' "$(git rev-parse HEAD 2>/dev/null || echo 'not a git checkout')"
  printf 'branch: %s\n' "$(git rev-parse --abbrev-ref HEAD 2>/dev/null || echo '-')"
  printf 'tracked-changes: %s\n' "$(git status --porcelain --untracked-files=no -- . 2>/dev/null | wc -l | tr -d ' ') file(s) differ from the commit"
  printf 'source-manifest-sha256: %s\n' "$(shasum -a 256 SOURCE-SHA256SUMS | cut -d' ' -f1)"
  printf 'app-sha256: %s\n' "$(shasum -a 256 "$DEST/NightHeron-ADV-Unified-R03.0-Sync.bin" | cut -d' ' -f1)"
} > "$DEST/BUILD-INFO.txt"
cat "$DEST/BUILD-INFO.txt"
printf '%s\n' "$DEST" > latest-release.txt
printf 'Build archived: %s (no upload performed)\n' "$DEST"
