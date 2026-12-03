#!/bin/bash
# Builds both Build 0 CIA variants (178MB probe + 124MB control) from source.
# Toolchain: devkitARM (ELF/3DSX) + makerom built from Project_CTR source.
set -e
cd "$(dirname "$0")"
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export DEVKITARM=$DEVKITPRO/devkitARM
export PATH=$DEVKITARM/bin:$DEVKITPRO/tools/bin:$PATH
MAKEROM=${MAKEROM:-$HOME/workspace/sam-3ds-port/tools/project_ctr/makerom/bin/makerom}
OUT=$HOME/workspace/sam-3ds-port/builds
mkdir -p "$OUT" dist

build_variant() {
  local tag="$1" rsfmode="$2" rsf="$3" prod="$4"
  echo "=== variant $tag (SystemModeExt $rsfmode) ==="
  make clean >/dev/null 2>&1 || true
  make BUILD=build-$tag MEMMODE_DEFS="-DMEMMODE_TAG=\\\"$tag\\\" -DMEMMODE_RSF=\\\"$rsfmode\\\"" -j2
  cp sam3ds_build0.elf dist/$tag.elf
  "$DEVKITPRO/tools/bin/smdhtool" --create "Serious Sam 3DS" "Build 0 $tag" "Ghost" icon.png dist/$tag.icn
  # banner: Build 0 ships without a HOME-menu banner animation (bannertool
  # not available in this environment); makerom accepts the NCCH without
  # -banner for a CIA installable by FBI.
  "$MAKEROM" -f cia -o "$OUT/sam3ds-$tag.cia" -elf dist/$tag.elf -rsf "$rsf" -icon dist/$tag.icn -target t -ver 0
  echo "built: $OUT/sam3ds-$tag.cia"
}

build_variant BUILD0-178 178MB sam3ds-178.rsf CTR-P-SAM0
build_variant MEMPROBE-A-124 124MB sam3ds-124.rsf CTR-P-SAM1
ls -la "$OUT"
