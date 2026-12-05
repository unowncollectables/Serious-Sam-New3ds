#!/bin/bash
# Serious Sam 3DS — Build 23 packaging (the combined title).
#
# Takes the Build 23 engine ELF (phase2/build23/engine-build, CMake
# target `ssam`, output name `ssam-tfe`) and produces, in
# ~/workspace/sam-3ds-port/builds/:
#   sam3ds-BUILD23-178.cia   — installable CIA (178 MB profile)
#   sam3ds-BUILD23-178.3dsx  — Homebrew Launcher variant
# No sdcard zip this build: no data-root file changes (B20's zip
# already delivered the corrected Controls0.ctl to both roots);
# per Nate's rule a standalone CIA is delivered as-is.
#
# FROZEN IDENTITY (phase2/build19/packaging-directive.md): title ID
# 0x00040000053A1300 + product code CTR-P-SAM19, permanently. The build
# number advances ONLY in the CIA version field: -ver 1392 packs
# (major=1, minor=23, micro=0) -> 1.23.0, so this CIA installs OVER
# Build 20 as an update. MAKEROM must be the macro-renamed build at
# phase2/build19/makerom-b19/bin/makerom (the stock vendored makerom
# always emits x.0.0 -- its src/version.h VER_MAJOR/VER_MINOR macros
# collide with the title-version enum indices in user_settings.c).
#
# ICON: the Sam collection SMDH delivered by the icon crew
# (~/workspace/programme-support/icons/smdh/sam.icn) is passed to
# makerom directly -- no smdhtool step. It is verified by extraction
# from the shipped CIA after packing.
#
# NO game data is ever packaged in the CIA.
#
# Usage:
#   ./build-cia-build23.sh [path-to-ssam-tfe-elf]
set -euo pipefail

PACKDIR="$(cd "$(dirname "$0")" && pwd)"
SAMROOT="$HOME/workspace/sam-3ds-port"
B23DIR="$SAMROOT/phase2/build23"
RSF="$PACKDIR/sam3ds-build23-178.rsf"
ICON_ICN="$HOME/workspace/programme-support/icons/smdh/sam.icn"
DIST="$PACKDIR/dist"
OUT="$SAMROOT/builds"

export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export DEVKITARM=$DEVKITPRO/devkitARM
export PATH=$DEVKITARM/bin:$DEVKITPRO/tools/bin:$PATH
MAKEROM=${MAKEROM:-$SAMROOT/phase2/build19/makerom-b19/bin/makerom}
DSXTOOL="$DEVKITPRO/tools/bin/3dsxtool"

# --- resolve the ELF -------------------------------------------------------
ELF="${1:-}"
if [ -z "$ELF" ]; then
  ELF="$(find "$B23DIR/engine-build" -name 'ssam-tfe' -type f 2>/dev/null | head -n 1 || true)"
fi
if [ -z "$ELF" ] || [ ! -f "$ELF" ]; then
  echo "ERROR: engine ELF not found under $B23DIR/engine-build." >&2
  echo "  Pass its path explicitly:  $0 /path/to/ssam-tfe" >&2
  exit 1
fi
if ! file "$ELF" | grep -q 'ELF .*ARM'; then
  echo "ERROR: $ELF does not look like an ARM ELF:" >&2
  file "$ELF" >&2
  exit 1
fi

# --- resolve the tools/inputs ----------------------------------------------
for tool in "$MAKEROM" "$DSXTOOL"; do
  if [ ! -x "$tool" ]; then
    echo "ERROR: required tool missing or not executable: $tool" >&2
    exit 1
  fi
done
for f in "$RSF" "$ICON_ICN"; do
  if [ ! -f "$f" ]; then
    echo "ERROR: required input missing: $f" >&2
    exit 1
  fi
done

mkdir -p "$DIST" "$OUT"

echo "=== Serious Sam 3DS Build 23 packaging ==="
echo "ELF : $ELF"
echo "RSF : $RSF (178MB profile, UniqueId 0x53A13, CTR-P-SAM19)"
echo "ICON: $ICON_ICN"

# --- .3dsx (Homebrew Launcher variant) -------------------------------------
"$DSXTOOL" "$ELF" "$OUT/sam3ds-BUILD23-178.3dsx"
echo "built: $OUT/sam3ds-BUILD23-178.3dsx"

# --- CIA -------------------------------------------------------------------
"$MAKEROM" -f cia -o "$OUT/sam3ds-BUILD23-178.cia" \
  -elf "$ELF" -rsf "$RSF" -icon "$ICON_ICN" \
  -target t -ver 1392
echo "built: $OUT/sam3ds-BUILD23-178.cia"

ls -la "$OUT"/sam3ds-BUILD23-178.*
