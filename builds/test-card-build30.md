# SERIOUS SAM — Build 30 test card

**Build 30 (combined TFE+TSE, v1.30.0)** — `sam3ds-BUILD30-178.cia`
(frozen title 0x00040000053A1300 / CTR-P-SAM19 — installs over B29).
Log to send back: **`build30.log`** from the game's SD folder
(`sdmc:/sam3ds/` or `sdmc:/sam3ds-tse/`), plus any crash dump
number (or a note that none appeared).

What B30 is: **Build 29, whole** (the core-2 texture-prep
worker, WDSTALL stall narration, PHASE pricing, class-79
guard, the fence, depth-48 readahead) with **one fix of aim**:
the prep worker's shopping list. B29 only prepared textures
whose files were marked "static" — 11 textures — and your B29
run showed the opening phase never bound a single one of them
(38 uploads, 0 hits). B30 prepares **every texture that is
sitting in memory not yet uploaded** when the game starts —
the population that actually first-binds during the opening
minutes — and the log's PREP line now keeps score properly:
how many were enqueued, how many were pruned because they
uploaded during the load anyway, and hits split into
**hitsopening** (intro/first-view phase) vs **hitsfree**
(free play after the intro chain completes).

Gate evidence (emulator, same binary): TFE game-on with
**165 textures queued** for the worker (B29: 11), TSE S5
first-tick with 212 queued; in the long unattended TFE leg
the worker prepared all 166 and scored **9 hits** where B29
scored 0 — every hit's deepest-mip readback matched, so the
prepared bytes are the real bytes. Honest bound, same as
B29's card: texture prep is a small slice of the walk's
price; this is the multicore lane's aim being fixed, not a
speed promise. And no flood claims either way — the intro
run below is the flood's standing witness, nothing more.

## Test 1 — TFE free play FIRST (the B30 receipt)

1. Pick **The First Encounter**, New Game → Hatshepsut.
2. **A minute of free play after game-on is the test.** Play —
   walk into new areas, let new textures bind. The log's PREP
   lines are the receipt: **hits > 0** (opening and/or free)
   with DEEPCHK lines still reading readback == stageddeep.
3. If it floods, the standing protocol: leave it ~15 seconds
   (WDSTALL snapshots repeat every second), close it, note
   the dump number or "none", send `sdmc:/sam3ds/build30.log`.

## Test 2 — TFE intro run (the flood watch, second)

1. Fresh start, let the intro play (skip or don't — your
   call), keep playing a few minutes after.
2. In passing: open NETRICSA yourself once and view the map
   page (the class-79 MAPICON receipt, still owed from B28's
   card — the guard has yet to be exercised on hardware).

## Test 3 — TSE early play

1. Pick **The Second Encounter**, New Game → "In the last
   episode", play a few minutes. TSE's PREP lines price the
   same way (212 queued in the gate).
2. Same freeze protocol if it locks; send
   `sdmc:/sam3ds-tse/build30.log`.

**In passing (one line):** the TEXARM vista pair — photo any
big flat surfaces, then console (bottom-screen KEYS toggle) →
`sam_iTexMaxLevel0=1` → photo the same view again.

That's it — free play first: PREP hits are the build's
receipt, and B30 is the first build whose shopping list
matches what the opening phase actually binds.
