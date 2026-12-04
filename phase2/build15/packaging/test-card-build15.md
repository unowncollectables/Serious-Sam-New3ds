# Sam Build 15 — test card

**Build 15 = TEXHIT range-tagging + FREEGUARD v4 neighbour guard
+ read context** (patch 21; analysis:
phase2/crash-analysis-build14.md, phase2/build15/
sprayer-source-audit.md).
CIA: `sam3ds-BUILD15-178.cia` — CTR-P-SAM16, title
0x00040000053A1000. Installs ALONGSIDE Build 14; data folder
unchanged (`sdmc:/sam3ds/data/`, including the `Levels`
folder). No data changes for this build.

## What this build is for

Build 14's guard and registry both did their jobs and the load
still died — at entity #401, a ModelHolder2, on a free whose own
header was completely legal. The insanity was in the *next*
chunk: a fake free chunk whose fd was a C++ vtable pointer and
whose bk was the integer 5, and the allocator died unlinking it.
Build 15 attacks that shape three ways:

1. **FREEGUARD v4 neighbour sanity** — before a free (or
   realloc) is allowed through, the next chunk is examined
   exactly along the path the allocator will walk, fully
   bounds-checked. If forward consolidation would engage and
   the next chunk's fd/bk are not plausible heap pointers, the
   free is skipped and logged as `FREEGUARD NEIGHBOUR`.
   Dump 29's fake fails this check — so this build may be the
   first one where the Hatshepsut load *completes*.
2. **TEXHIT** — the audit says the poisoned pointers are
   interior addresses of texture pixel buffers (256-byte tile /
   row geometry). Every texture buffer allocated during the
   load is now range-tagged, and every guard catch prints
   `TEXHIT=<texture>+0x<offset> off%256=<n>` — one run either
   convicts the texture family or kills the theory.
3. **Read context (CTX)** — every guard catch now also prints
   the entity number, class, property name and destination
   field address of the string read in flight, so the next
   catch names its victim exactly instead of a 32-entity
   bracket.

## Retest (~3 min)

1. Install Build 15, launch, let the menu come up.
2. **NEW GAME → Tourist → Hatshepsut.**
3. Photo the spawn view if you get one; turn 180° and photo again.
   Watch for see-through walls, inside-out geometry, spiky garbage.
4. HOME / resume / exit as usual.
5. Send back `sdmc:/sam3ds/build15.log` either way — plus any new
   Luma dump if it still crashes.

**Do NOT open Video options. Do NOT quicksave.**

## What the log should show

- `SAM3DS B15 REGWINDOW open` right after `LOAD begin`, and a
  `REGWINDOW close: … tex=… texoverflow=…` line near the end.
- `LOAD brushes done` → `LOAD state begin entities=1585` →
  entity stamps every 32 up to 512, then every 128 →
  `LOAD state done / game on (freeguard skipped=N)`.
- `FREEGUARD NEIGHBOUR` lines mean the v4 guard skipped a free
  whose neighbour chunk was fake — expected, and the load
  should continue past them.
- Any catch line (`FREEGUARD` / `REGSIZE` / `REGMISS` /
  `NEIGHBOUR`) now carries `TEXHIT=…` and
  `CTX ent=… class=… prop=… dst=…`. A `TEXHIT` that is not
  `none` is the headline diagnostic result of this build.
- Still zero `C3D_TexInit … failed` lines (texpad, Build 12).

## Questions

- (a) Did you reach the spawn view? What does Egypt look like?
- (b) If it crashed: before or after the parchment screen?
- (c) Menu still good (readable, selection moving)?
