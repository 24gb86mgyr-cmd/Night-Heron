#!/bin/bash
set -euo pipefail
umask 077
cd "$(dirname "$0")"
ROOT="$PWD"
NAME=NightHeron-ADV-Unified-R03.0-Sync
ZIP="${NH_ARCHIVE:-$ROOT/../$NAME.zip}"
[[ -f "$ZIP" ]] || { echo "Original $NAME.zip required next to extracted folder"; exit 1; }
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
unzip -tq "$ZIP"
unzip -q "$ZIP" -d "$TMP/source"
SRC="$TMP/source/$NAME"
(cd "$SRC"; shasum -a 256 -c SOURCE-SHA256SUMS)
if command -v gh >/dev/null && gh auth status -h github.com >/dev/null 2>&1; then gh auth setup-git -h github.com; fi
git clone --branch main --single-branch https://github.com/24gb86mgyr-cmd/Night-Heron.git "$TMP/repo"
cd "$TMP/repo"
TARGET=firmware/R03.0
REL=releases/R03.0
mkdir -p "$TARGET" "$REL"
# Stage the archive and clean source only, never copy the local worktree, .pio or recovery dumps.
if [[ -f "$REL/$NAME.zip" ]] && ! cmp -s "$ZIP" "$REL/$NAME.zip"; then echo 'Refusing to replace differing release archive'; exit 1; fi
while IFS= read -r -d '' FILE; do
  FILE=${FILE#"$SRC/"}
  if [[ -e "$TARGET/$FILE" ]] && ! cmp -s "$SRC/$FILE" "$TARGET/$FILE"; then echo "Conflict: $TARGET/$FILE"; exit 1; fi
  mkdir -p "$(dirname "$TARGET/$FILE")"; cp "$SRC/$FILE" "$TARGET/$FILE"
done < <(find "$SRC" -type f -print0)
cp "$ZIP" "$REL/$NAME.zip"
(cd "$REL"; shasum -a 256 "$NAME.zip" > ARCHIVE-SHA256SUMS)
# Optional compiled binaries, never raw device flash dumps. Require exact layout and manifest.
if [[ -f "$ROOT/latest-release.txt" ]]; then
  BUILD=$(cat "$ROOT/latest-release.txt")
  [[ "$BUILD" =~ ^releases/[0-9]{8}-[0-9]{6}$ ]] || { echo 'Invalid build path'; exit 1; }
  B="$ROOT/$BUILD"
  (cd "$B"; shasum -a 256 -c SHA256SUMS; shasum -a 256 -c <<'CHECKSUMS'
11e0d446204ff66d7fa903f50b3db73d07ac4b504832e2a7435f2d55b6d3d588  bootloader.bin
1b3c270cd085273aa710c0542405906d2908eebee331cb012a1ddf2dc79fac71  partitions.bin
CHECKSUMS
  )
  grep -Eq '^[0-9a-fA-F]{64}  NightHeron-ADV-Unified-R03.0-Sync\.bin$' "$B/SHA256SUMS"
  [[ $(wc -c < "$B/$NAME.bin") -le 3670016 ]]
  OUT="$REL/$(basename "$BUILD")"; mkdir -p "$OUT"
  for file in "$NAME.bin" bootloader.bin partitions.bin SHA256SUMS; do
    if [[ -f "$OUT/$file" ]] && ! cmp -s "$OUT/$file" "$B/$file"; then echo "Conflict: $OUT/$file"; exit 1; fi
    cp "$B/$file" "$OUT/$file"
  done
fi
git add -- "$TARGET" "$REL"
if git diff --cached --quiet; then echo 'Already published, no changes'; exit 0; fi
git diff --cached --stat
read -r -p 'Type PUSH to publish to PUBLIC Night-Heron/main: ' answer </dev/tty
[[ "$answer" == PUSH ]] || { echo 'Cancelled'; exit 1; }
git commit -m 'Archive Night Heron R03.0 Sync candidate source and verified build artifacts'
git push origin HEAD:main
printf 'Published commit: '; git rev-parse HEAD
