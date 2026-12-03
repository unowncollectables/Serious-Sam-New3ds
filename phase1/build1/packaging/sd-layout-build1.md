# Serious Sam 3DS — Build 1 SD card layout (for Nate)

## The folder

Build 1 uses **the same `sdmc:/sam3ds/` folder as Build 0** — but Build 1
is the first build that actually *loads* game data (Build 0 only listed
the folder), so the data folder needs your real game files this time
(see "The data files" below).

## SD card layout

```
sdmc:/
  sam3ds/
    build1.log          <- NEW: Build 1 writes its log here (build number first line)
    build0.log          <- Build 0's log, still there, untouched
    data/               <- the engine's game root
      1_00c.gro           \
      1_00_music.gro       |
      1_04_patch.gro       |  your TFE .gro set (from your own Steam install)
      1_00c_scripts.gro    |
      1_00c_Logo.gro      /
      Scripts/
        PersistentSymbols.ini   <- Ghost's config file (supplied; turns off
                                   demo autoplay, pins the null renderer)
      SE1_10b.gro       <- may still be there from Build 0; harmless either way
  cia/
    sam3ds-BUILD1-178.cia   <- install this one (FBI)
  3ds/
    sam3ds-BUILD1-178.3dsx  <- OPTIONAL: Homebrew Launcher variant, see below
```

## The data files

- **Your TFE `.gro` set is the Build 1 data set.** Lane 2's startup
  analysis proved the Build 0 scaffolding pack (`SE1_10b.gro`) alone
  cannot boot the engine — it contains only textures, no fonts or entity
  classes, and the engine fatals early without them. Your retail
  `1_00c.gro` was listing-verified to contain everything the menu boot
  hard-requires (Classes/Player.ecl, the Fonts, menu sounds).
- The `.gro` files are **your files, supplied loose alongside the CIA** —
  never inside the CIA, never in the repo. Ghost supplies a ready-made
  copy of the folder (from the set you already provided) so it's one copy
  step; copying them from your own Steam install of Serious Sam Classic:
  The First Encounter works identically.
- `Scripts/PersistentSymbols.ini` is **Ghost's own config file** (a few
  lines of settings, no game data): it disables the stock demo autoplay
  (which would otherwise boot into the intro flythrough instead of the
  menu) and pins the display settings this build expects.

## What Build 1 writes, and where

| What | Where | Notes |
|---|---|---|
| Run log | `sdmc:/sam3ds/build1.log` | The file Ghost needs back. Flushed per segment, so a crash mid-boot still leaves a usable log (see the test card). |
| Settings | `sdmc:/sam3ds/` (the engine's user dir) | The engine's game root is `sdmc:/sam3ds/data/`; its user files (settings, saves) resolve to `sdmc:/sam3ds/` — nothing is written elsewhere on the card. |
| Save games | `sdmc:/sam3ds/` subfolder (engine's own save folder, created on first save) | Build 1's test stops at the menu, so no save is expected yet; if a folder appears, that's the engine working as designed. Leave it in place. |
| Temp/cache | `sdmc:/sam3ds/` subfolder, if the engine creates one during boot | Harmless either way; don't delete anything between runs — Ghost may want it with the log if boot misbehaves. |

No CTR NAND savedata is used (the RSF keeps `SaveDataSize: 0KB`, same as
Build 0) — everything the port writes lives in the one `sam3ds/` folder,
which keeps the card tidy and makes "send me the folder's log" a one-file ask.

## Install notes

- **CIA (the main route):** install `sam3ds-BUILD1-178.cia` with FBI. Build 1
  has its **own title ID** (0x00040000053A0200, next in sequence after Build
  0's pair), so it installs *alongside* Build 0 — your known-good 178 MB
  probe stays on the HOME menu untouched. New icon: "Serious Sam 3DS",
  description "Build 1".
- **.3dsx (optional fast loop):** `sam3ds-BUILD1-178.3dsx` goes in
  `sdmc:/3ds/` and runs from the Homebrew Launcher without an install.
  Same binary, same SD folders, same log. Handy if a build is crashy and
  we're iterating — the test card uses the CIA, but either route produces
  the same `build1.log`.
- Like Build 0, the CIA ships **without a banner animation** (no bannertool
  in the build environment). It installs and launches fine; the HOME menu
  just shows the static icon.
