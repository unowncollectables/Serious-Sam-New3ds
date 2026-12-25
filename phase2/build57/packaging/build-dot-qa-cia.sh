#!/usr/bin/env bash
# Package the supplied clean ARM ELF, with no retail game data.
# Usage: MAKEROM=/path/to/makerom ./build-dot-qa-cia.sh ELF ICON OUT_DIR
set -euo pipefail
if [[ $# != 3 ]]; then
  printf 'Usage: MAKEROM=/path/to/makerom %s ELF ICON OUT_DIR\n' "$0" >&2
  exit 2
fi
ELF=$1; ICON=$2; OUT=$3
DIR=$(cd "$(dirname "$0")" && pwd)
HDR="$DIR/../Sources/Engine/Base/Sam3DSBuild.h"
BUILD=$(awk '$1=="#define" && $2=="SAM3DS_BUILD_NUMBER" {print $3}' "$HDR")
REV=$(awk '$1=="#define" && $2=="SAM3DS_BUILD_REVISION" {print $3}' "$HDR")
[[ $BUILD =~ ^[0-9]+$ && $REV =~ ^[0-9]+$ && $BUILD -lt 64 && $REV -lt 16 ]]
VERSION="1.$BUILD.$REV"
# Fail closed if a diagnostic-only build or an older ELF was supplied.
STAMPS=$(strings "$ELF")
[[ $STAMPS == *"Serious Sam 3DS Build $BUILD Dot QA$REV"* ]]
[[ $STAMPS != *"DOT_QA requesting"* && $STAMPS != *"reason=qa-all-loads"* ]]
[[ $STAMPS != *"FRAME-LAB"* && $STAMPS != *"dot_qa_"* ]]
# Build 56: the Build 54 and 55 CIAs were compiled from an engine tree
# that still held the pre-1.52.0 Build 51 files (no archive index, no
# level-transition memory paths), and Sand Canyon ran out of memory.
# Refuse an ELF that lacks the 1.52.0 load-path code.
for stamp in "SAM3DS ZIPINDEX entries=" \
             "SAM3DS PARLOAD readahead=off reason=level-transition" \
             "SAM3DS PARLOAD serial-low-headroom" \
             "SAM3DS LEVELTEX brush trim" \
             "SAM3DS TEXSPILL size=" \
             "SAM3DS SAVE fsync" \
             "SAM3DS B57 LODBIAS" \
             "SAM3DS B57 SLOW ms="; do
  if [[ $STAMPS != *"$stamp"* ]]; then
    printf 'ELF is missing "%s": it was not built from the full overlay set.\n' "$stamp" >&2
    printf 'Rebuild from a fresh engine checkout as phase2/build56/BUILDING.md says.\n' >&2
    exit 1
  fi
done
mkdir -p "$OUT"
RSF=$(mktemp)
trap 'rm -f "$RSF"' EXIT
sed -E 's/(EnableCompress[[:space:]]*:[[:space:]]*)true/\1false/' "$DIR/sam3ds-build51-178.rsf" > "$RSF"
"${MAKEROM:-makerom}" -f cia -target t -ver "$((1024 + 16*BUILD + REV))" \
  -elf "$ELF" -rsf "$RSF" -icon "$ICON" -o "$OUT/Serious-Sam-Dot-QA-$VERSION.cia"
