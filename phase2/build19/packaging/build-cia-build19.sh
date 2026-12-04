#!/bin/bash
# Serious Sam 3DS — Build 19 packaging.
#
# Takes the Phase 1 engine ELF (CMake target `ssam`, output name `ssam-tfe`,
# linked with -specs=3dsx.specs) and produces, in ~/workspace/sam-3ds-port/builds/:
#   sam3ds-BUILD19-178.cia   — installable CIA (178 MB RSF profile, FBI)
#   sam3ds-BUILD19-178.3dsx  — Homebrew Launcher variant for early crashy
#                             iterations (no install, runs from SD)
#
# Same makerom flow as repo/build0/build-cia.sh: smdhtool makes the .icn from
# our own icon.png, makerom (built from Project_CTR source) packs ELF + RSF +
# icon into the CIA. No banner (bannertool is unavailable in this
# environment; Build 0 shipped the same way and installed fine via FBI).
#
# NO game data is ever packaged: the .gro files are supplied loose next to
# the CIA and copied by hand to sdmc:/sam3ds/data/ (see sd-layout-build1.md).
#
# Title identity (see PACKAGING-STATUS.md for the rationale):
#   Build 0 178 MB probe : UniqueId 0x53A00, CTR-P-SAM0, title 0x00040000053A0000
#   Build 0 124 MB probe : UniqueId 0x53A01, CTR-P-SAM1, title 0x00040000053A0100
#   Build 1                : UniqueId 0x53A02, CTR-P-SAM2, title 0x00040000053A0200
#   Build 3                : UniqueId 0x53A04, CTR-P-SAM4, title 0x00040000053A0400
#   Build 6                : UniqueId 0x53A07, CTR-P-SAM7, title 0x00040000053A0700
#   Build 7                : UniqueId 0x53A08, CTR-P-SAM8, title 0x00040000053A0800
#   Build 15               : UniqueId 0x53A10, CTR-P-SAM16, title 0x00040000053A1000
#   Build 17               : UniqueId 0x53A12, CTR-P-SAM18, title 0x00040000053A1200
#   Build 19 (this)       : UniqueId 0x53A13, CTR-P-SAM19, title 0x00040000053A1300
# Build 19 gets its own title ID so it installs ALONGSIDE Builds 0-10 instead
# of overwriting them — Nate keeps the known-good builds on his HOME menu.
#
# Usage:
#   ./build-cia-build19.sh [path-to-ssam-tfe-elf]
# With no argument, the script looks for the ELF in the Phase 1 engine build
# tree (phase1/build2/engine-build/ -- the Phase 2 engine was compiled
# incrementally in that same configured tree) and fails with instructions
# if it is not there yet.
set -euo pipefail

PACKDIR="$(cd "$(dirname "$0")" && pwd)"
SAMROOT="$HOME/workspace/sam-3ds-port"
RSF="$PACKDIR/sam3ds-build19-178.rsf"
ICON_PNG="$SAMROOT/repo/build0/icon.png"
DIST="$PACKDIR/dist"
OUT="$SAMROOT/builds"

export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export DEVKITARM=$DEVKITPRO/devkitARM
export PATH=$DEVKITARM/bin:$DEVKITPRO/tools/bin:$PATH
MAKEROM=${MAKEROM:-$SAMROOT/tools/project_ctr/makerom/bin/makerom}
SMDHTOOL="$DEVKITPRO/tools/bin/smdhtool"
DSXTOOL="$DEVKITPRO/tools/bin/3dsxtool"

# --- resolve the ELF -------------------------------------------------------
ELF="${1:-}"
if [ -z "$ELF" ]; then
  ELF="$(find "$SAMROOT/phase1/build2/engine-build" -name 'ssam-tfe' -type f 2>/dev/null | head -n 1 || true)"
fi
if [ -z "$ELF" ] || [ ! -f "$ELF" ]; then
  echo "ERROR: engine ELF not found." >&2
  echo "  Lane 1's build produces target 'ssam' (output name 'ssam-tfe') under:" >&2
  echo "    $SAMROOT/phase1/build2/engine-build/" >&2
  echo "  Pass its path explicitly:  $0 /path/to/ssam-tfe" >&2
  exit 1
fi
# Sanity: refuse to package something that is not an ARM ELF.
if ! file "$ELF" | grep -q 'ELF .*ARM'; then
  echo "ERROR: $ELF does not look like an ARM ELF:" >&2
  file "$ELF" >&2
  exit 1
fi

# --- resolve the tools -----------------------------------------------------
for tool in "$MAKEROM" "$SMDHTOOL" "$DSXTOOL"; do
  if [ ! -x "$tool" ]; then
    echo "ERROR: required tool missing or not executable: $tool" >&2
    exit 1
  fi
done
for f in "$RSF" "$ICON_PNG"; do
  if [ ! -f "$f" ]; then
    echo "ERROR: required input missing: $f" >&2
    exit 1
  fi
done

mkdir -p "$DIST" "$OUT"

echo "=== Serious Sam 3DS Build 19 packaging ==="
echo "ELF : $ELF"
echo "RSF : $RSF (178MB profile, UniqueId 0x53A13, CTR-P-SAM19)"

# --- icon (.icn / SMDH) ----------------------------------------------------
# Same smdhtool invocation shape as Build 0. Short/long descriptions show on
# the HOME menu / Homebrew Launcher.
"$SMDHTOOL" --create "Serious Sam 3DS" "Build 19 - convergence: bounded ring sync + mip clamp + load timers + bottom bar" "Ghost" \
  "$ICON_PNG" "$DIST/sam3ds-BUILD19-178.icn"

# --- .3dsx (Homebrew Launcher variant) -------------------------------------
# Cheap to emit and the fastest loop for crashy early iterations: copy to
# sdmc:/3ds/ and run from the Homebrew Launcher, no FBI install each time.
"$DSXTOOL" "$ELF" "$OUT/sam3ds-BUILD19-178.3dsx"
echo "built: $OUT/sam3ds-BUILD19-178.3dsx"

# --- CIA -------------------------------------------------------------------
# banner: Build 1 ships without a HOME-menu banner animation, exactly like
# Build 0 (bannertool not available); makerom accepts the NCCH without
# -banner and the CIA installs fine via FBI.
# FROZEN IDENTITY (phase2/build19/packaging-directive.md): title ID
# 0x00040000053A1300 + CTR-P-SAM19 are Build 18's, permanently; the
# build number advances ONLY in the CIA version field. -ver 1328
# packs (major=1, minor=19, micro=0) -> version reads 1.19.0, so
# this CIA installs OVER Build 18 as an update.
# TOOL BUG (found at Build 19 packaging): the vendored makerom's
# src/version.h defines VER_MAJOR/VER_MINOR as ITS OWN app-version
# macros (0/19), which collide with the title-version enum indices
# in user_settings.c -- the minor write lands at titleVersion[19]
# (out of bounds) and every stock-makerom CIA comes out x.0.0.
# Build 19's CIA was packed with a macro-renamed makerom build
# (APP_VER_* in version.h, one usage in user_settings.c); the
# patched tree is kept at phase2/build19/makerom-b19/ -- pass
# MAKEROM=$SAMROOT/phase2/build19/makerom-b19/bin/makerom when
# repacking. Verified in-file: TMD title 0x00040000053A1300,
# version raw 1328 = 1.19.0.
"$MAKEROM" -f cia -o "$OUT/sam3ds-BUILD19-178.cia" \
  -elf "$ELF" -rsf "$RSF" -icon "$DIST/sam3ds-BUILD19-178.icn" \
  -target t -ver 1328
echo "built: $OUT/sam3ds-BUILD19-178.cia"

ls -la "$OUT"/sam3ds-BUILD19-178.*
echo "Reminder: NO .gro data is in these packages. The TFE .gro set is supplied"
echo "loose alongside and goes to sdmc:/sam3ds/data/ (see sd-layout-build1.md)."
