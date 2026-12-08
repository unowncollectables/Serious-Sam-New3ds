# SERIOUS SAM — Build 29 test card

**Build 29 (combined TFE+TSE, v1.29.0)** — `sam3ds-BUILD29-178.cia`
(frozen title 0x00040000053A1300 / CTR-P-SAM19 — installs over B28).
Log to send back: **`build29.log`** from the game's SD folder
(`sdmc:/sam3ds/` or `sdmc:/sam3ds-tse/`), plus any crash dump
number (or a note that none appeared).

What B29 is: **Build 28, whole** (WDSTALL stall narration, PHASE
pricing, class-79 guard, the fence, depth-48 readahead) plus the
first gameplay multicore offload — the progress lane, not a flood
fix (the flood's traversal layer was acquitted on host evidence;
the freeze on traversal code holds and B29 doesn't touch it).

- **A gameplay worker on core 2.** Your B27 read — "running off
  cpu and 1 core" — was priced in B28: the walk is the biggest
  phase, and inside it, texture first-binds do their conversion
  work (byte-swap + mip swizzle per texel) inline on the main
  thread at the moment a texture is first drawn. B29 moves that
  preparation off the main thread: a persistent worker on core 2
  precomputes the exact same bytes for level textures that
  aren't resident yet, and a first bind consumes the prepared
  buffer when it's ready — or falls back to the exact inline
  path when it isn't. Rendered output is identical either way
  (the prepared bytes are verified against the live texture
  before use); only the timing can differ. The worker spawns at
  game-on and is joined before any later load window opens, so
  it never fights the load-time workers for core 2.
- **The receipts are in the log.** Beside every PHASE line
  there's now a `PREP` line: worker core, how many textures it
  prepared and how many bytes, first-bind **hits** vs **inline**
  fallbacks. Honest sizing, from the B28 gate numbers: this
  preparation is a small slice of the walk's total price on the
  emulator (~0.3% of the worst window) — B29 is the first step
  of the multicore lane, not a walk cure, and the PREP lines are
  how we'll know what it actually buys on hardware.

## Test 1 — TFE free play FIRST (the B29 receipt)

1. Pick **The First Encounter**, New Game → Hatshepsut.
2. **A minute of free play after game-on is the test.** Just
   play — walk around, look at new areas, let the first view
   settle. New areas first-bind new textures; that's what the
   worker prepares ahead of. The log's PREP lines (prepared
   count climbing, hits > 0) are the receipt; the PHASE lines
   price the walk alongside, same as B28.
3. If it floods, the B28 protocol stands: leave it ~15 seconds
   (WDSTALL snapshots repeat every second), close it, note the
   dump number or "none", send `sdmc:/sam3ds/build29.log`.

## Test 2 — TFE intro run (the flood watch, second)

1. Fresh start, let the intro watch start, **skip the camera
   watch**, keep playing a few minutes — the transition that
   has flooded before. Same freeze protocol if it locks.
2. In passing: open NETRICSA yourself once and view the map
   page (the class-79 MAPICON receipt, same as B28's card).

## Test 3 — TSE early play

1. Pick **The Second Encounter**, New Game → "In the last
   episode", play a few minutes. A minute of free play prices
   TSE's PREP/PHASE lines the same way. The prep worker runs
   under TSE exactly as under TFE.
2. Same freeze protocol if it locks; send
   `sdmc:/sam3ds-tse/build29.log`.

**In passing (one line):** the TEXARM vista pair — if you reach
the intro vista or any big flat surfaces, photo the top screen,
then console (bottom-screen KEYS toggle) →
`sam_iTexMaxLevel0=1` → photo the same view again.

That's it — free play first this time: the PREP lines are the
build's receipt, and they only accrue while you play.
