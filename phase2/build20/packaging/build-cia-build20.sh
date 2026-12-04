#!/bin/bash
# Serious Sam 3DS — Build 20 packaging (the combined title).
#
# Takes the Build 20 engine ELF (phase2/build20/engine-build, CMake
# target `ssam`, output name `ssam-tfe`) and produces, in
# ~/workspace/sam-3ds-port/builds/:
#   sam3ds-BUILD20-COMBINED-178.cia   — installable CIA (178 MB profile)
#   sam3ds-BUILD20-COMBINED-178.3dsx  — Homebrew Launcher variant
#   sam3ds-BUILD20-sdcard.zip         — CIA + the corrected Controls0.ctl
#                                       for BOTH game roots (one extract)
#
# FROZEN IDENTITY (phase2/build19/packaging-directive.md): title ID
# 0x00040000053A1300 + product code CTR-P-SAM19, permanently. The build
# number advances ONLY in the CIA version field: -ver 1344 packs
# (major=1, minor=20, micro=0) -> 1.20.0, so this CIA installs OVER
# Build 19 as an update. MAKEROM must be the macro-renamed build at
# phase2/build19/makerom-b19/bin/makerom (the stock vendored makerom
# always emits x.0.0 -- its src/version.h VER_MAJOR/VER_MINOR macros
# collide with the title-version enum indices in user_settings.c).
#
# ICON: the Sam collection SMDH delivered by the icon crew
# (~/workspace/programme-support/icons/smdh/sam.icn) is passed to
# makerom directly -- no smdhtool step. It is verified by extraction
# from the shipped CIA after packing.
#
# NO game data is ever packaged in the CIA. The sdcard zip carries
# only the CIA + the port-supplied Controls0.ctl preset (the engine
# loads it from <root>/data/Controls/ and re-saves it in place).
#
# Usage:
#   ./build-cia-build20.sh [path-to-ssam-tfe-elf]
set -euo pipefail

PACKDIR="$(cd "$(dirname "$0")" && pwd)"
SAMROOT="$HOME/workspace/sam-3ds-port"
B20DIR="$SAMROOT/phase2/build20"
RSF="$PACKDIR/sam3ds-build20-178.rsf"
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
  ELF="$(find "$B20DIR/engine-build" -name 'ssam-tfe' -type f 2>/dev/null | head -n 1 || true)"
fi
if [ -z "$ELF" ] || [ ! -f "$ELF" ]; then
  echo "ERROR: engine ELF not found under $B20DIR/engine-build." >&2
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
for f in "$RSF" "$ICON_ICN" "$B20DIR/Controls0.ctl"; do
  if [ ! -f "$f" ]; then
    echo "ERROR: required input missing: $f" >&2
    exit 1
  fi
done

mkdir -p "$DIST" "$OUT"

echo "=== Serious Sam 3DS Build 20 (combined) packaging ==="
echo "ELF : $ELF"
echo "RSF : $RSF (178MB profile, UniqueId 0x53A13, CTR-P-SAM19)"
echo "ICON: $ICON_ICN"

# --- .3dsx (Homebrew Launcher variant) -------------------------------------
"$DSXTOOL" "$ELF" "$OUT/sam3ds-BUILD20-COMBINED-178.3dsx"
echo "built: $OUT/sam3ds-BUILD20-COMBINED-178.3dsx"

# --- CIA -------------------------------------------------------------------
"$MAKEROM" -f cia -o "$OUT/sam3ds-BUILD20-COMBINED-178.cia" \
  -elf "$ELF" -rsf "$RSF" -icon "$ICON_ICN" \
  -target t -ver 1344
echo "built: $OUT/sam3ds-BUILD20-COMBINED-178.cia"

# --- sdcard zip (CIA + corrected Controls0.ctl for both roots) -------------
ZIPROOT="$DIST/sdcard"
rm -rf "$ZIPROOT"
mkdir -p "$ZIPROOT/sam3ds/data/Controls" "$ZIPROOT/sam3ds-tse/data/Controls"
cp "$OUT/sam3ds-BUILD20-COMBINED-178.cia" "$ZIPROOT/"
cp "$B20DIR/Controls0.ctl" "$ZIPROOT/sam3ds/data/Controls/Controls0.ctl"
cp "$B20DIR/Controls0.ctl" "$ZIPROOT/sam3ds-tse/data/Controls/Controls0.ctl"
cat > "$ZIPROOT/README-BUILD20.txt" <<'EOF'
Serious Sam — Build 20 (combined title)

1. Install sam3ds-BUILD20-COMBINED-178.cia with FBI (installs OVER
   Build 19 — same title).
2. The two Controls0.ctl copies fix the unbound Use action (now on
   SELECT). Extract this zip at the SD card root so they land at:
     sam3ds/data/Controls/Controls0.ctl
     sam3ds-tse/data/Controls/Controls0.ctl
   (overwrite the old preset in both roots).
No game data is included or needed — your existing sam3ds/ and
sam3ds-tse/ data folders are used as-is.
EOF
( cd "$ZIPROOT" && zip -r -X "$OUT/sam3ds-BUILD20-sdcard.zip" . >/dev/null )
echo "built: $OUT/sam3ds-BUILD20-sdcard.zip"

ls -la "$OUT"/sam3ds-BUILD20-COMBINED-178.* "$OUT/sam3ds-BUILD20-sdcard.zip"
