#!/bin/sh
# I2 corpus gate -- Serious Sam (Build 36 prep, host only).
#
# Decompresses every deflated member of the corpus TWICE -- once with
# the OLD decoder built from OLD_ZLIB_DIR, once with the NEW decoder
# built from NEW_ZLIB_DIR -- and diffs every output byte (cmp on the
# two concatenated dumps; a differing offset is mapped back to its
# member via the TSV index).
#
# Re-runnable / parameterised:
#   OLD_ZLIB_DIR=... NEW_ZLIB_DIR=... ./run_gate.sh
# Defaults:
#   OLD = build35 tree's vendored zlib (stock 1.1.3)
#   NEW = the pristine modern tree in ./zlib-modern (1.3.1)
# After the file-for-file swap lands in the build36 tree, re-run with
#   NEW_ZLIB_DIR=$HOME/workspace/sam-3ds-port/phase2/build36/Sources/Engine/zlib
# to gate the actual in-tree sources B36 will ship.
#
# Corpus: TFE 1_00c.gro + every TSE *.gro (override with GRO_LIST).
set -u
cd "$(dirname "$0")"
GATE_DIR=$(pwd)
OLD_ZLIB_DIR=${OLD_ZLIB_DIR:-$HOME/workspace/sam-3ds-port/phase2/build35/Sources/Engine/zlib}
NEW_ZLIB_DIR=${NEW_ZLIB_DIR:-$GATE_DIR/zlib-modern}
WORK=${WORK:-$GATE_DIR/work}
mkdir -p "$WORK"

if [ -z "${GRO_LIST:-}" ]; then
  GRO_LIST="$HOME/workspace/user-data/sam-tfe/1_00c.gro"
  for g in "$HOME"/workspace/user-data/sam-tse/*.gro; do GRO_LIST="$GRO_LIST $g"; done
fi

echo "OLD_ZLIB_DIR=$OLD_ZLIB_DIR"
echo "NEW_ZLIB_DIR=$NEW_ZLIB_DIR"
grep -m1 'define ZLIB_VERSION' "$OLD_ZLIB_DIR/zlib.h" || true
grep -m1 'define ZLIB_VERSION' "$NEW_ZLIB_DIR/zlib.h" || true
echo "corpus: $GRO_LIST"

# Build one inflate tool per decoder. All .c in each vendored dir are
# compiled in (both trees are flat); gz*.c is excluded -- the gate is
# inflate-only and the vendored engine tree ships no gz files.
build_one() {
  name=$1; dir=$2
  srcs=""
  for c in "$dir"/*.c; do
    case "$c" in */gz*.c) continue;; esac
    srcs="$srcs $c"
  done
  # shellcheck disable=SC2086
  gcc -O2 -w -I"$dir" -o "$WORK/gate_$name" "$GATE_DIR/gate_inflate.c" $srcs || {
    echo "BUILD FAILED for $name from $dir"; exit 1; }
  echo "built gate_$name from $dir"
}
build_one old "$OLD_ZLIB_DIR"
build_one new "$NEW_ZLIB_DIR"

# shellcheck disable=SC2086
"$WORK/gate_old" "$WORK/old.dump" "$WORK/old.index" $GRO_LIST 2> "$WORK/old.log"
old_rc=$?
# shellcheck disable=SC2086
"$WORK/gate_new" "$WORK/new.dump" "$WORK/new.index" $GRO_LIST 2> "$WORK/new.log"
new_rc=$?
echo "decoder exit codes: old=$old_rc new=$new_rc"
grep "decoder zlib" "$WORK/old.log" "$WORK/new.log" || true
grep "^FAIL" "$WORK/old.log" "$WORK/new.log" || true

members=$(wc -l < "$WORK/old.index")
bytes=$(wc -c < "$WORK/old.dump")
echo "members (old index): $members"
echo "total decompressed bytes: $bytes"

fail=0
[ "$old_rc" -ne 0 ] && fail=1
[ "$new_rc" -ne 0 ] && fail=1
if ! cmp -s "$WORK/old.index" "$WORK/new.index"; then
  echo "INDEX DIFF (member/size/crc/offset mismatch):"
  diff "$WORK/old.index" "$WORK/new.index" | head -n 50
  fail=1
fi
if cmp -s "$WORK/old.dump" "$WORK/new.dump"; then
  echo "BYTE CMP: dumps identical"
else
  echo "BYTE CMP: DUMPS DIFFER"
  cmp "$WORK/old.dump" "$WORK/new.dump" || true
  # Map first differing byte (1-based, from cmp) to its member.
  off=$(cmp "$WORK/old.dump" "$WORK/new.dump" 2>/dev/null | sed -n 's/.*byte \([0-9]*\).*/\1/p' | head -1)
  if [ -n "$off" ]; then
    awk -F '\t' -v o="$off" 'BEGIN{target=o-1} {if ($5 <= target) m=$1" :: "$2" (member offset "target-$5")"; else {print "first differing member: " m; exit}} END{print "first differing member: " m}' "$WORK/old.index"
  fi
  fail=1
fi

if [ "$fail" -eq 0 ]; then
  echo "RESULT: PASS -- $members deflated members, $bytes bytes, byte-identical"
else
  echo "RESULT: FAIL (see above; logs in $WORK)"
fi
exit $fail
