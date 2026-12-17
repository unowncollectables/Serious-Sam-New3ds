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
- **New menu: Options > DETAIL AND SPEED.** The game's own detail
  settings as pad choices. Up/down picks a row, left/right changes it, B
  goes back. Each change takes effect at once and is saved to
  `Scripts/Sam3DSDetail.ini`, so it stays after a reboot. The defaults
  below apply only until you change something.

  | Row | Choices | Default | What it does |
  |---|---|---|---|
  | WATER AND FIRE | Low / Medium / High | Medium | Size of animated water, fire, lava (`tex_iEffectSize` 5/6/7). Lower is faster near them. |
  | FIRE SMOOTHING | Off / On | Off | Blur pass on fire and lava (`tex_iEffectFiltering` 0/4). |
  | WALL LIGHTING | Low / Medium / High | Medium | Lighting detail on walls (`shd_iStaticSize` 6/7/8). Lower cuts the hitch turning into a new room. |
  | DISTANT DETAIL | Low / Normal | Low | Fine texture on far walls (`wld_iDetailRemovingBias` 5/3). |
  | DYNAMIC SHADOWS | Off / On | Off | Shadows from gunfire and explosions (`shd_iAllowDynamic`). On is much slower. |
  | MODEL SHINE | Off / On | Off | Shine and reflections on weapons and enemies. |
  | ENEMY DETAIL | Full / Reduced | Full | Reduced switches far enemies to simpler models sooner (`mdl_fLODMul` 2.0). |

  The menu shows what is in effect now, including anything typed in the
  console. High/On on everything is the PC look; the defaults are the
  1.54.0 look plus the four lighter settings.
- **Kept from 1.54.0:** R applies in the option menus, NETRICSA D-pad
  left/right and L/R, network sockets start when you open NETWORK.

## Azahar check before Nathan tests (Ghost or Dot)

1. Build with the 1.55.0 steps; the CIA must be
   `Serious-Sam-Dot-QA-1.55.0.cia`.
2. Boot to the menu, change one Advanced option with the D-pad, press R.
3. The log should show `SAM3DS B55 PERF tex_iEffectSize=6 ...` and then
   `SAM3DS B55 DETAIL defaults ...` at boot (first run, no saved file).
4. Options > DETAIL AND SPEED: walk every row with up/down (it wraps from
   the last row to the first), change each with left/right, back out with
   B. Set WATER AND FIRE to High, quit, boot again, reopen the menu: it
   must still say High, and the log must say `SAM3DS B55 DETAIL saved
   fx=7 ...`. Set it back to Medium.
5. Start Hatshepsut and play a minute. The log should show
   `SAM3DS B50 BRUSHLOAD done` and no `B53` lines at all. Look at water
   and fire: they should still animate, just a little softer. Change
   WATER AND FIRE from the pause menu's Options and check water changes
   right away.
6. Double-tap X for NETRICSA: D-pad left/right, L/R, B to leave.

## Optional, before installing 1.55.0

With the 1.54.0 CIA still installed, put an empty file
`sdmc:/sam3ds/synclog.txt` on the card and start Hatshepsut. If it loads,
the background log writer was the cause. Delete the file afterwards.

## What to try on the console

1. Back up `sdmc:/sam3ds/data/SaveGame/` and install over 1.54.0.
2. Start Hatshepsut. It should load in about the time 1.52.0 took.
3. Play a few minutes, open NETRICSA once, and note any slow spots,
   especially near water or fire and when entering new rooms.
4. Try Options > DETAIL AND SPEED: put WATER AND FIRE and WALL LIGHTING on
   Low somewhere slow and see if it is smoother. Your choices stay after
   a reboot. To start over, delete `Sam3DSDetail.ini` (it sits next to
   `PersistentSymbols.ini`, normally `sdmc:/sam3ds/data/Scripts/`).
5. Send back `build55-dotqa0.log`.

## Reading the log

- `SAM3DS B50 BRUSHLOAD done brushes=449 ...`: the level's brushes all
  loaded. `ms=` is the total; compare with 1.54.0's crawl.
- `SAM3DS B50 BRUSHLOAD slow`: any one brush over 0.5 s. A few early ones
  are normal; a steady climb is the 1.54.0 bug.

See [the patch record](../phase2/patches/61-build55.md).
