# Sam Build 14 — test card

**Build 14 = FREEGUARD v3 + allocation registry + REGROW**
(patch 20; analysis: phase2/crash-analysis-build13.md).
CIA: `sam3ds-BUILD14-178.cia` — CTR-P-SAM15, title
0x00040000053A0F00. Installs ALONGSIDE Build 13; data folder
unchanged (`sdmc:/sam3ds/data/`, including the `Levels`
folder). No data changes for this build.

## What this build is for

Build 13's guard caught 25 poisoned frees and the load got
past the entity that killed Build 12 — then died at entity
#1145 on a header that *looked* legal to the guard but not to
the allocator (the guard rounded the size one way, the
allocator reads it another; a flag bit nobody tested was
set; and the neighbouring header word that actually killed
it was never examined). Build 14's guard judges the header
exactly as the allocator will. On top of that, a registry
now tags **every allocation made during the load**, so if a
block's header changes between allocation and free, the log
names the block, both header values, and who allocated it —
the first instrumentation aimed at the corrupting write
itself rather than its victims. The grow/resize path (which
trusted headers the same way, unguarded) is covered too.

## Retest (~3 min)

1. Install Build 14, launch, let the menu come up.
2. **NEW GAME → Tourist → Hatshepsut.**
3. Photo the spawn view if you get one; turn 180° and photo again.
   Watch for see-through walls, inside-out geometry, spiky garbage.
4. HOME / resume / exit as usual.
5. Send back `sdmc:/sam3ds/build14.log` either way — plus any new
   Luma dump if it still crashes.

**Do NOT open Video options. Do NOT quicksave.**

## What the log should show

- `SAM3DS B14 REGWINDOW open` right after `LOAD begin`, and a
  `REGWINDOW close: live=… peak=… hit=… miss=… mismatch=…` line
  near the end.
- `LOAD brushes done` → `LOAD state begin entities=1585` →
  entity stamps every 32 up to 512, then every 128 →
  `LOAD state done / game on (freeguard skipped=N)`.
- `FREEGUARD` lines (now with `prevsize=`) mean poisoned frees
  were skipped — fine, as long as the load finishes.
- `REGSIZE` / `REGROW` lines are the interesting ones: they
  name a block whose header was overwritten after allocation.
  If they appear **and** the load finishes, that's the best
  diagnostic outcome yet.
- Still zero `C3D_TexInit … failed` lines (texpad, Build 12).

## Questions

- (a) Did you reach the spawn view? What does Egypt look like?
- (b) If it crashed: before or after the parchment screen?
- (c) Menu still good (readable, selection moving)?
