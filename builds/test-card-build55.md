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
- **The game's own Options menus now work and save.** No new menus.
  - Video Options > PREFERENCES (Speed / Normal / Quality) now changes
    the picture. Before, it did nothing on the 3DS, because the PC
    presets are for PC graphics cards and none matched the 3DS.
    - **Normal** (the default) is what 1.54.0 used, plus smaller
      water, fire and lava, and lighter wall lighting.
    - **Speed** goes lower again on water/fire, wall lighting and far
      wall detail.
    - **Quality** is the PC look: dynamic shadows, model shine, full
      water and fire, full wall lighting.
  - RENDERING OPTIONS and ADVANCED OPTIONS changes are no longer undone
    at the next boot. Earlier builds forced their own values at every
    start.
  - Settings now save as soon as you press APPLY (or R), apply Video
    Options, or leave the AUDIO page. Before, they were only saved when
    the game was quit from its own menu, so closing with HOME lost them.
- **Kept from 1.54.0:** R applies in the option menus, NETRICSA D-pad
  left/right and L/R, network sockets start when you open NETWORK.

## Azahar check before Nathan tests (Ghost or Dot)

1. Build with the 1.55.0 steps; the CIA must be
   `Serious-Sam-Dot-QA-1.55.0.cia`.
2. Boot to the menu, change one Advanced option with the D-pad, press R.
   The log should show `SAM3DS B55 SETTINGS saved (options-apply)`.
3. First boot of 1.55.0: the log should show `SAM3DS B55 PRESET normal
   applied`. Later boots: `SAM3DS B55 PRESET normal kept`.
4. Video Options: set PREFERENCES to Quality, apply. The log should show
   `SAM3DS B55 PRESET quality applied` and `SETTINGS saved`. Close the
   game from the HOME menu, boot again: Video Options must still say
   Quality and the log must say `PRESET quality kept`. Set it back to
   Normal. Do the same with one RENDERING OPTIONS value and one AUDIO
   volume: both must survive a HOME close and reboot.
5. Start Hatshepsut and play a minute. The log should show
   `SAM3DS B50 BRUSHLOAD done` and no `B53` lines at all. Look at water
   and fire: they should still animate, just a little softer. From the
   pause menu, switch PREFERENCES between Speed and Quality and check
   water and fire change.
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
4. Try Video Options > PREFERENCES: Speed somewhere slow, to see if it
   is smoother, and Quality to see the PC look. RENDERING OPTIONS and
   ADVANCED OPTIONS changes now stay after a reboot too.
5. Send back `build55-dotqa0.log`.

## Reading the log

- `SAM3DS B50 BRUSHLOAD done brushes=449 ...`: the level's brushes all
  loaded. `ms=` is the total; compare with 1.54.0's crawl.
- `SAM3DS B50 BRUSHLOAD slow`: any one brush over 0.5 s. A few early ones
  are normal; a steady climb is the 1.54.0 bug.

See [the patch record](../phase2/patches/61-build55.md).
