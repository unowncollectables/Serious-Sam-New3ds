# Sam Build 12 — test card

**Build 12 = texpad min-axis + FREEGUARD + state progress markers**
(patch 18; analysis: phase2/crash-analysis-build11.md).
CIA: `sam3ds-BUILD12-178.cia` — CTR-P-SAM13, title
0x00040000053A0D00. Installs ALONGSIDE Build 11; data folder
unchanged (`sdmc:/sam3ds/data/`, with the `Levels` folder you
already copied in).

## What this build is for

Build 11 got the intro parchment up and the world geometry parsed,
then crashed in the entity-state phase — and separately dropped
315 level textures whose axes are smaller than citro3d's 8px
minimum. Build 12 fixes the textures outright (they're padded to
the 8px tile minimum with edge-clamped sampling), and for the
crash it carries a heap guard: if the corruption recurs, the log
names it (FREEGUARD line) and the load continues past it instead
of dying. Either way we learn something decisive.

## Retest (~3 min)

1. Install Build 12, launch, let the menu come up.
2. **NEW GAME → Tourist → Hatshepsut.**
3. Photo the spawn view if you get one; turn 180° and photo again.
   Watch for see-through walls, inside-out geometry, spiky garbage.
4. HOME / resume / exit as usual.
5. Send back `sdmc:/sam3ds/build12.log` either way — plus any new
   Luma dump if it still crashes.

**Do NOT open Video options. Do NOT quicksave.**

## What the log should show

- `texpad … (citro3d min axis 8)` lines where Build 11 spammed
  `C3D_TexInit … failed` — and **zero** TexInit failures.
- `LOAD brushes done` → `LOAD state begin entities=1585` →
  `LOAD state entity …` stamps → `LOAD state done / game on`.
- A `FREEGUARD` line instead of a crash is the second-best
  outcome: it means the corruption recurred, got named, and the
  load survived it.

## Questions

- (a) Did you reach the spawn view? What does Egypt look like?
- (b) If it crashed: before or after the parchment screen?
- (c) Menu still good (readable, selection moving)?
