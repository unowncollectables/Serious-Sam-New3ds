# Serious Sam: The First Encounter · New 3DS preview 1.55.0 (Build 55)

**Not built yet.** Source only. Build it with
[the 1.55.0 build steps](../phase2/build55/BUILDING.md); a compile error
log is just as useful to send back.

| Identity | Value |
|---|---|
| In-game log banner | Serious Sam 3DS Build 55 Dot QA0 |
| Main log | `sdmc:/sam3ds/build55-dotqa0.log` (TSE: `sdmc:/sam3ds-tse/build55-dotqa0.log`) |
| Title ID | `00040000053A1300` (same app, installs over 1.54.0) |
| Raw title version | `1904` |

## What changed since 1.54.0

- **Level loading fixed (expected):** 1.54.0 reached the menu on the New 3DS
  but a level load slowed down brush by brush and never finished. 1.55.0
  takes out every Build 53 engine change (the background log writer, the
  SPIKE/FRAME lines, the fx timing and the fxlow.txt and synclog.txt
  switches), so logging works exactly as in 1.52.0.
- **Lighter detail settings** (the game's own, applied at every boot):
  - Water, fire, lava and plasma drawn at 64x64 instead of 128x128
    (`tex_iEffectSize=6`). Expected to help most near water or fire.
  - No blur pass on fire, lava and plasma (`tex_iEffectFiltering=0`).
  - Wall lighting built at most 128x128 (`shd_iStaticSize=7`). Expected to
    cut the hitch when you turn into a new room. Lighting looks slightly
    softer.
  - Fine detail texture on distant walls dropped a little sooner
    (`wld_iDetailRemovingBias=5`).
  - Each can be put back in the console, e.g. `tex_iEffectSize=7`.
- **Kept from 1.54.0:** R applies in the option menus, NETRICSA D-pad
  left/right and L/R, network sockets start when you open NETWORK.

## Azahar check before Nathan tests (Ghost or Dot)

1. Build with the 1.55.0 steps; the CIA must be
   `Serious-Sam-Dot-QA-1.55.0.cia`.
2. Boot to the menu, change one Advanced option with the D-pad, press R.
3. The log should show `SAM3DS B55 PERF tex_iEffectSize=6 ...` at boot.
4. Start Hatshepsut and play a minute. The log should show
   `SAM3DS B50 BRUSHLOAD done` and no `B53` lines at all. Look at water
   and fire: they should still animate, just a little softer.
5. Double-tap X for NETRICSA: D-pad left/right, L/R, B to leave.

## Optional, before installing 1.55.0

With the 1.54.0 CIA still installed, put an empty file
`sdmc:/sam3ds/synclog.txt` on the card and start Hatshepsut. If it loads,
the background log writer was the cause. Delete the file afterwards.

## What to try on the console

1. Back up `sdmc:/sam3ds/data/SaveGame/` and install over 1.54.0.
2. Start Hatshepsut. It should load in about the time 1.52.0 took.
3. Play a few minutes, open NETRICSA once, and note any slow spots,
   especially near water or fire and when entering new rooms.
4. Send back `build55-dotqa0.log`.

## Reading the log

- `SAM3DS B50 BRUSHLOAD done brushes=449 ...`: the level's brushes all
  loaded. `ms=` is the total; compare with 1.54.0's crawl.
- `SAM3DS B50 BRUSHLOAD slow`: any one brush over 0.5 s. A few early ones
  are normal; a steady climb is the 1.54.0 bug.

See [the patch record](../phase2/patches/61-build55.md).
