#!/bin/bash
# SAM3DS Build 20 (patch 27): the combined title's symbol-prefix step.
#
# Merges the two MP-flavoured archives (EntitiesMP + GameMP) into one
# archive whose symbols are renamed SAMMP_<name>, except the symbols
# the shared code (engine + executable + Shaders + safemath) defines
# itself -- those stay unprefixed so the MP set binds to the one shared
# copy (P = M - E; design: phase2/advance/combined/combined-design.md
# section 1; spike-proven in phase2/advance/combined/spike/prefix.sh).
#
# Args: <binutils-dir> <ssamobj-objdir> <libShaders> <libengine_safemath>
#       <libEntitiesMP> <libGameMP> <out libsammp.a>
set -euo pipefail

BIN="$1"; OBJDIR="$2"; SHADERS="$3"; SAFEMATH="$4"; EMP="$5"; GMP="$6"; OUT="$7"
# Absolutize: the merge step cds into scratch dirs to extract members.
OBJDIR="$(cd "$OBJDIR" && pwd)"
SHADERS="$(readlink -f "$SHADERS")"; SAFEMATH="$(readlink -f "$SAFEMATH")"
EMP="$(readlink -f "$EMP")"; GMP="$(readlink -f "$GMP")"
mkdir -p "$(dirname "$OUT")"; OUT="$(readlink -f "$OUT")"
NM="$BIN/arm-none-eabi-nm"
LD="$BIN/arm-none-eabi-ld"
OBJCOPY="$BIN/arm-none-eabi-objcopy"
AR="$BIN/arm-none-eabi-ar"

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

# --- E: symbols defined by the shared code -----------------------------
{
  find "$OBJDIR" \( -name '*.obj' -o -name '*.o' \) -print0 |
    xargs -0 "$NM" -g --defined-only 2>/dev/null || true
  "$NM" -g --defined-only "$SHADERS"  "$SAFEMATH" 2>/dev/null || true
} | awk 'NF>=3 {print $3} NF==2 {print $2}' | sort -u > "$WORK/E.txt"

# --- M: symbols defined by the MP set ----------------------------------
"$NM" -g --defined-only "$EMP" "$GMP" | awk 'NF>=3 {print $3} NF==2 {print $2}' \
  | sort -u > "$WORK/M.txt"

# --- P = M - E: the rename list ----------------------------------------
comm -23 "$WORK/M.txt" "$WORK/E.txt" > "$WORK/P.txt"
while read -r s; do echo "$s SAMMP_$s"; done < "$WORK/P.txt" > "$WORK/rename.txt"
echo "sam3ds-prefix: E=$(wc -l < "$WORK/E.txt") M=$(wc -l < "$WORK/M.txt") renamed=$(wc -l < "$WORK/P.txt")"

# --- merge + rename -----------------------------------------------------
# Extract each archive's members first (member-name safety, as in the
# spike): feeding the .a files straight to ld -r pulls nothing,
# because a relocatable link has no undefined symbols to resolve.
mkdir -p "$WORK/ent" "$WORK/game"
( cd "$WORK/ent"  && "$AR" x "$EMP"  && "$LD" -r -o "$WORK/ent.o"  $(ls *.o *.obj 2>/dev/null) )
( cd "$WORK/game" && "$AR" x "$GMP"  && "$LD" -r -o "$WORK/game.o" $(ls *.o *.obj 2>/dev/null) )
"$LD" -r -o "$WORK/mp-merged.o" "$WORK/ent.o" "$WORK/game.o"

# SAM3DS B24 (patch 31, registry class 77): COMDAT group signatures.
# A class's destructor group is keyed by a destructor symbol
# (_ZN...D5Ev for most classes, D1Ev for a few -- CCompMessage and
# CNetworkSession keyed theirs by D1, the only two survivors of the
# first B24 build's link check), which is NOT a defined global --
# it never appears in
# the nm harvest above, so it was never renamed. The MP copy of every
# shared class's destructor group therefore carried the SAME signature
# as the TFE copy's group, and the final link's COMDAT dedup kept the
# first copy and discarded the MP one -- leaving all 366 SAMMP_
# D0/D1/D2 symbols weak-undefined (bound to 0) in the shipped ELF and
# every shared MP entity class's vtable deleting-destructor slots
# NULL. First exercised by TSE session start in B23 (dump 35):
# CEntity::Destroy's inlined RemReference tail-jumps through vtable
# D0. Fix: for every group signature in the merged object that ends
# in D5Ev and whose D0 form is in the rename list P, rename the
# signature too, for any D<digit>Ev key. (Signatures whose D0 is
# shared/engine-owned are not in P and stay shared, by the
# section-1 design.)
READELF="$BIN/arm-none-eabi-readelf"
"$READELF" -g "$WORK/mp-merged.o" 2>/dev/null \
  | grep -oP "COMDAT group section \[\s*[0-9]+\] \`.group' \[\K[^\]]+" \
  | sort -u > "$WORK/groupsigs.txt" || true
ctSigRenamed=0
while read -r sig; do
  case "$sig" in
    *D[0-9]Ev)
      # MP-owned if ANY of the class's destructor forms was
      # renamed. (Checking D0 alone missed CCompMessage and
      # CNetworkSession: their merged objects define D1/D2 but
      # never emit D0, so D0 was not in P -- yet their D5-keyed
      # groups still collided and their SAMMP_ D1s bound to 0.)
      stem="${sig%[0-9]Ev}"
      if grep -qx "${stem}0Ev" "$WORK/P.txt" \
         || grep -qx "${stem}1Ev" "$WORK/P.txt" \
         || grep -qx "${stem}2Ev" "$WORK/P.txt"; then
        echo "$sig SAMMP_$sig" >> "$WORK/rename.txt"
        ctSigRenamed=$((ctSigRenamed+1))
      fi
      ;;
  esac
done < "$WORK/groupsigs.txt"
echo "sam3ds-prefix: B24 group-signature renames: $ctSigRenamed"

"$OBJCOPY" --redefine-syms="$WORK/rename.txt" "$WORK/mp-merged.o" "$WORK/mp-prefixed.o"

# B24 verification: no destructor group in the prefixed object may
# still carry an unprefixed signature whose D0 was renamed -- that is
# exactly the class-77 defect, caught here instead of on hardware.
"$READELF" -g "$WORK/mp-prefixed.o" 2>/dev/null \
  | grep -oP "COMDAT group section \[\s*[0-9]+\] \`.group' \[\K[^\]]+" \
  | sort -u > "$WORK/groupsigs-out.txt" || true
fail=0
while read -r sig; do
  case "$sig" in
    *D[0-9]Ev)
      stem="${sig%[0-9]Ev}"
      if grep -qx "${stem}0Ev" "$WORK/P.txt" \
         || grep -qx "${stem}1Ev" "$WORK/P.txt" \
         || grep -qx "${stem}2Ev" "$WORK/P.txt"; then
        echo "sam3ds-prefix: FATAL: B24: destructor group signature '$sig' still unprefixed (a destructor of its class was renamed)" >&2
        fail=1
      fi
      ;;
  esac
done < "$WORK/groupsigs-out.txt"
[ "$fail" = 0 ] || exit 1

"$AR" rcs "$OUT" "$WORK/mp-prefixed.o"

# --- sanity -------------------------------------------------------------
# (nm output is captured to a file first: grep -q in a pipe under
# pipefail dies of SIGPIPE on large symbol tables.)
"$NM" -g --defined-only "$OUT" > "$WORK/out-nm.txt"
# GAME_Create must exist ONLY in its prefixed form in the MP set.
if grep -q ' SAMMP_GAME_Create$' "$WORK/out-nm.txt"; then :; else
  echo "sam3ds-prefix: FATAL: SAMMP_GAME_Create missing from $OUT" >&2; exit 1
fi
if grep -q ' GAME_Create$' "$WORK/out-nm.txt"; then
  echo "sam3ds-prefix: FATAL: unprefixed GAME_Create present in $OUT" >&2; exit 1
fi
# Any symbol still defined by BOTH the prefixed archive and the shared
# set must be weak/vague-linkage (the 17 engine-class symbols by
# design); a strong leftover would be a silent wrong binding.
awk 'NF>=3 {print $2, $3} NF==2 {print "?", $1}' "$WORK/out-nm.txt" > "$WORK/outsyms.txt"
awk '{print $2}' "$WORK/outsyms.txt" | sort -u > "$WORK/outnames.txt"
comm -12 "$WORK/outnames.txt" "$WORK/E.txt" > "$WORK/leftover.txt"
fail=0
while read -r s; do
  t="$(awk -v s="$s" '$2==s {print $1; exit}' "$WORK/outsyms.txt")"
  case "$t" in
    W|V|v) : ;;
    *) echo "sam3ds-prefix: FATAL: strong symbol '$s' (type $t) defined in both MP set and shared code" >&2; fail=1 ;;
  esac
done < "$WORK/leftover.txt"
[ "$fail" = 0 ] || exit 1
echo "sam3ds-prefix: leftover shared symbols (weak, by design): $(wc -l < "$WORK/leftover.txt")"
echo "sam3ds-prefix: wrote $OUT"
