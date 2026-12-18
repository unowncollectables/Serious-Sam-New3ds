# Serious Sam: The First Encounter · New 3DS preview 1.56.0 (Build 56)

**Not built yet.** Source only. Build it with
[the 1.56.0 build steps](../phase2/build56/BUILDING.md), from a fresh
engine checkout. A compile error log is just as useful to send back.

| Identity | Value |
|---|---|
| In-game log banner | Serious Sam 3DS Build 56 Dot QA0 |
| Main log | `sdmc:/sam3ds/build56-dotqa0.log` (TSE: `sdmc:/sam3ds-tse/build56-dotqa0.log`) |
| Title ID | `00040000053A1300` (same app, installs over 1.55.0) |
| Raw title version | `1920` |

## What changed since 1.55.0

- **Sand Canyon (level 2) should load again.** 1.55.0 loaded and played
  Hatshepsut on the New 3DS, then ran out of memory loading Sand Canyon.
  The 1.55.0 log shows why: that CIA was compiled from an engine tree that
  still had the old Build 51 files, not the 1.52.0 ones Dot made. So the
  1.52.0 level-change memory handling was simply not in the binary:
  - no read-ahead switch-off during a level change (1.55.0 filled 10 MB
    of read-ahead buffers while level 1 was still in memory),
  - no trim of level 1 textures before the level 2 textures load,
  - no spill of big texture frames into the 3DS's linear memory,
  - and 1.52.0's safer save writing and faster archive lookups were
    missing too.
  1.54.0 had the same problem. Build 56 carries every port file, newest
  copy, in one overlay, so even an old engine tree gets the 1.52.0 code.
- Nothing else changed: the Options menus, presets and saving from 1.55.0,
  and the R apply, NETRICSA pad and network sockets from 1.54.0, are all
  kept as they were.

## Before packaging (Ghost or Dot)

Run the ELF check in BUILDING.md. All four lines must say ok:
`SAM3DS ZIPINDEX entries=`, `readahead=off reason=level-transition`,
`LEVELTEX brush trim` and `SAM3DS SAVE fsync`. The packaging script stops
on a stale ELF. If you package another way, run the check yourself.

## Azahar check before Nathan tests (Ghost or Dot)

1. The CIA must be `Serious-Sam-Dot-QA-1.56.0.cia` (raw version 1920).
2. Boot to the menu. Near the top of the log, right after the group
   files list: `SAM3DS ZIPINDEX entries=2515`. If that line is missing,
   the build is stale again: stop and rebuild from a fresh checkout.
3. Start Hatshepsut, play to the end (or load a save near the end),
   leave the stats screen and let Sand Canyon load. During that load the
   log must show `SAM3DS PARLOAD readahead=off reason=level-transition`,
   and usually `SAM3DS LEVELTEX brush trim` too. It must not show
   `PARLOAD readahead bracket` between `LOAD begin
   world=Levels/02_SandCanyon.wld` and `BRUSHLOAD done`.
4. Play a minute of Sand Canyon. Quick save once: the log should show
   `SAM3DS SAVE fsync` (once per run).
5. Quick check of 1.55.0's menus: Video Options PREFERENCES apply still
   logs `SAM3DS B55 PRESET ... applied` and `SAM3DS B55 SETTINGS saved`.

## What to try on the console

1. Back up `sdmc:/sam3ds/data/SaveGame/` and install over 1.55.0.
2. Play Hatshepsut to the end, or load a save near the end, and go on
   into Sand Canyon. It should load and play.
3. If it gets that far, try going on to the next level too.
4. Send back `build56-dotqa0.log`, and the `-oom.log` if one appears.

## Reading the log

- `SAM3DS ZIPINDEX entries=`: the binary has the 1.52.0 files.
- `SAM3DS PARLOAD readahead=off reason=level-transition`: the level
  change is using 1.52.0's low-memory path.
- `SAM3DS LEVELTEX brush trim linearkb=A->B`: level 1 textures freed
  before the new ones load; B should be bigger than A.
- `SAM3DS TEXSPILL`: a big texture frame went to linear memory instead
  of the heap. A few are normal on a level change.
- `SAM3DS ALLOCFAIL stop`: still out of memory. Send the logs.

See [the patch record](../phase2/patches/62-build56.md).
