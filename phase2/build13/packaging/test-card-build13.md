# Sam Build 13 — test card

**Build 13 = FREEGUARD break-bounds + state markers/32**
(patch 19; analysis: phase2/crash-analysis-build12.md).
CIA: `sam3ds-BUILD13-178.cia` — CTR-P-SAM14, title
0x00040000053A0E00. Installs ALONGSIDE Build 12; data folder
unchanged (`sdmc:/sam3ds/data/`, including the `Levels` folder
you already copied in). No data changes for this build.

## What this build is for

Build 12 fixed the textures (verified: zero TexInit failures) but
crashed in the same place as Build 11 — its heap guard waved the
poisoned free through because the garbage size field happened to
fall inside both of the guard's absolute ranges. Build 13's guard
checks the chunk against the heap's actual current break instead:
the dump's own numbers say the fake chunk claimed ~49× more heap
than existed past it, so this time the guard should catch it, log
it, skip the free, and let the load finish.

## Retest (~3 min)

1. Install Build 13, launch, let the menu come up.
2. **NEW GAME → Tourist → Hatshepsut.**
3. Photo the spawn view if you get one; turn 180° and photo again.
   Watch for see-through walls, inside-out geometry, spiky garbage.
4. HOME / resume / exit as usual.
5. Send back `sdmc:/sam3ds/build13.log` either way — plus any new
   Luma dump if it still crashes.

**Do NOT open Video options. Do NOT quicksave.**

## What the log should show

- `LOAD brushes done` → `LOAD state begin entities=1585` →
  entity stamps every 32 up to 512, then every 128 →
  `LOAD state done / game on`.
- A `SAM3DS B13 FREEGUARD … mem=… sizefield=… caller=… break=…`
  line followed by `LOAD state done` is the second-best outcome:
  the corruption recurred, got named with the guard's arithmetic,
  and the load survived it.
- Still zero `C3D_TexInit … failed` lines (texpad, Build 12).

## Questions

- (a) Did you reach the spawn view? What does Egypt look like?
- (b) If it crashed: before or after the parchment screen?
- (c) Menu still good (readable, selection moving)?
