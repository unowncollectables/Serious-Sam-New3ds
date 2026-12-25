# Patch 61 — Serious Sam Build 55 (v1.55.0): level load fix, 1.52.0 logging back, lighter detail settings

Status: **source only, not compiled, not run in Azahar.** Every engine
file in this overlay is a byte-for-byte copy of the file 1.52.0 shipped
(builds 51/52), except Gfx_CTR.cpp, which is the 1.52.0 copy plus the
Build 54 network-socket function unchanged (that function compiled on
its own with devkitARM, -Wall clean, Dec 16). Build and test it with
builds/test-card-build55.md.

Base: claude/project-thread-n4d5lf at cefc823 (the commit Ghost compiled
as 1.54.0).

## The bug

Build 54 boots and reaches the menu on Nate's New 3DS, then the level load
never finishes (build54-dotqa0.log, Dec 17, 1,988 lines). Preload-textures
finishes at t=34.6 s. Brush 0/449 takes 9.5 s. From brush 317 on, each brush
takes longer than the last, ending at brush 357/449 taking 11.3 s for a
2 KB brush, where the log stops. No error, no OOM: pool fallback, bad,
double and cut are all 0. Ghost's Azahar gate loaded the same level fine,
so it shows up only on hardware. Nate: it was fine in 1.52.0.

## What changed since 1.52.0, checked one by one

| Change | Build | Runs during the load? | Verdict |
|---|---|---|---|
| The five files Ghost added to build52 to link (Gfx_CTR.h, TouchKB3DS.cpp, PairedIndicesPass5.h, RenderAdding.pass4.cpp, BottomSmoothAtlas.h) | 52 | — | Byte-identical to the build51 copies 1.52.0 used. Not a change. |
| Packaging (script, RSF) | 53/54 | — | Identical to build52. |
| Async SD log writer thread (Console.cpp) | 53 | Yes, from the first menu frame on, on core 2 at the game's priority (log: `B53 LOG async core=2 prio=0x30`) | **Suspect.** The only change that adds a thread, a lock and SD writes running alongside the load. |
| SPIKE and FRAME lines, log-writer start hook (Gfx_CTR.cpp) | 53 | Only at frame end, outside the brush timer | Cheap; backed out to match 1.52.0. |
| Effect-texture timing and fxlow.txt switch (Texture.cpp) | 53 | Only when effect textures render | Cheap; backed out to match 1.52.0. |
| Wait for the log writer in the out-of-memory stop (Memory.cpp) | 53 | Only on a fatal OOM, which never happened | Backed out with the writer it waits for. |
| R applies in option menus (Menu.cpp) | 54 | No (menu input only) | Kept. |
| NETRICSA D-pad and L/R (Computer.cpp) | 54 | No (in-game input only) | Kept. |
| Network sockets start on NETWORK (Gfx_CTR.cpp, Menu.cpp) | 54 | No: no `B54 NET socInit` line in the log, so it never ran | Kept. |

The log can't prove which line costs the time: the BRUSHLOAD timer
covers only the brush read, and nothing inside it touches the B53 code
except log calls. So this build doesn't guess further. It removes every
Build 53 engine change and runs the logging exactly as 1.52.0 did.

## What this build does

- `Engine/Base/Console.cpp`: the build51 copy (1.52.0). Each log line is
  written and flushed by the thread that prints it, as before. No writer
  thread, no ring, no synclog.txt marker (it's no longer needed).
- `Engine/Base/Memory.cpp`: the build51 copy (1.52.0).
- `Engine/Graphics/Texture.cpp`: the build51 copy (1.52.0). No fx timing,
  no fxlow.txt marker.
- `Engine/Graphics/Gfx_CTR.cpp`: the build52 copy (1.52.0) plus the
  Build 54 `Sam3DSNetEnsureSockets` block. No SPIKE or FRAME lines.
- `Engine/Base/Sam3DSBuild.h`: build 55 (CIA raw version 1904, log
  `build55-dotqa0.log`).
- `SeriousSam/SeriousSam.cpp`: the build52 copy plus one block of
  lighter detail settings (below).
- Menu.cpp and Computer.cpp ride unchanged from build54.

## Lighter detail settings (Nate, Dec 17: use the game's own settings)

Serious Engine already has console variables for how much detail it
draws. The port set some in B46/B47 (no dynamic shadows, no specular,
reflection or detail model passes, cheaper model vertex path, no shadow
blur). Build 55 adds four more in the same startup block in
SeriousSam.cpp, run after the persistent symbols load. They are
now the Normal preset of Video Options > PREFERENCES (see below), not
forced at every boot. Each stays a console variable. None of them is read while
a level loads (the lightmap size is read in CShadowMap::Prepare when a
wall is first drawn; shd_bCacheAll stays off), so the 1.52.0 load path
is untouched. The stock values are the upstream defaults as published in
Croteam's source; the pinned engine file (GfxLibrary.cpp) is outside
this session's repository access, so they weren't read from it.

| Setting | Stock | 3DS | What it saves | Expected effect |
|---|---|---|---|---|
| `tex_iEffectSize` | 7 (128x128) | 6 (64x64) | Water, fire, lava and plasma are redrawn on the CPU every game tick while on screen, then re-uploaded. A quarter of the work. | **Biggest**, in spots with water or fire. |
| `tex_iEffectFiltering` | 4 | 0 | The CPU blur pass on fire, lava and plasma after each redraw (water is never blurred). | Medium, same spots. Fire looks a little crisper. |
| `shd_iStaticSize` | 8 (256x256) | 7 (128x128) | Each wall's lightmap is built and uploaded the first time it comes into view. A quarter of the CPU per new room. | **Second biggest**, for the hitch when turning into a new area. Lighting slightly softer. |
| `wld_iDetailRemovingBias` | 3 | 5 | The extra fine-detail texture layer on walls is dropped two mip levels sooner, one CPU pass less per distant surface. | Small to medium in big outdoor levels. |

Left alone on purpose:
- Mirrors (`wld_bRenderMirrors=0` paints mirrors solid gray in this
  engine, which breaks the look).
- Texture sizes (`tex_iNormalSize`, `sam_iTexMaxLevel0`): read while a
  level loads, and the port already caps them.
- Sound: already mixing at 11 kHz (log `AUDIOLIFE freq=11025`).
- Lens flares: the 3DS renderer doesn't read the depth buffer for them,
  so they cost almost nothing.
- Weather particles (`gfx_fEnvParticlesDensity`): declared by the player
  entity class, which may not exist yet at startup, so setting it there
  could silently do nothing.
- Model detail (`mdl_fLODMul`): B49 measured all model rendering at
  ~1.6 ms a frame, and Nate wanted enemies at full detail.

The log line `SAM3DS B55 PERF ...` confirms they were applied.

## The original Options menus now work (Nate, Dec 17)

Nate: "i asked for the original menu to work not some next one added" and
"just make sure they work". A short-lived DETAIL AND SPEED page (commit
8b7c272) is gone again; Menu.cpp is the 1.54.0 copy plus save calls.

What was broken, and the fix:

1. **Video Options > PREFERENCES did nothing.** Stock `ApplyGLSettings()`
   runs a `Scripts/GLSettings` preset matched to the PC card's renderer
   name. Nothing matches citro3d (B45 log: no matching preferences,
   adjustment disabled), so Speed/Normal/Quality changed nothing.
   `Sam3DSApplyVideoPreset()` in SeriousSam.cpp is the 3DS stand-in. It
   runs right after every `ApplyGLSettings()` (boot mode-set, Video
   Options apply, the `ApplyRenderingPreferences()` shell call) with the
   stock rule: apply when the preset is new or forced, otherwise keep
   (so RENDERING / ADVANCED OPTIONS tweaks stay). Custom touches nothing.
   The last applied preset is the persistent `sam3ds_iVideoPreset`.

   | Variable | Speed | Normal | Quality (PC) |
   |---|---|---|---|
   | `shd_iAllowDynamic` | 0 | 0 | 1 |
   | `mdl_bRenderSpecular`, `mdl_bRenderReflection`, `mdl_bRenderDetail` | 0 | 0 | 1 |
   | `mdl_bFineQuality` | 0 | 0 | 1 |
   | `shd_iFiltering` | 0 | 0 | 3 |
   | `mdl_fLODMul` | 1.0 | 1.0 | 1.0 |
   | `tex_iEffectSize` | 5 | 6 | 7 |
   | `tex_iEffectFiltering` | 0 | 0 | 4 |
   | `shd_iStaticSize` | 6 | 7 | 8 |
   | `wld_iDetailRemovingBias` | 7 | 5 | 3 |

   Normal is exactly what B46-B55 forced at boot. Quality's values are the
   upstream PC defaults as published; they were not read from the pinned
   engine file.
2. **Options changes were undone at boot.** B46/B47/B49/B55 forced their
   values after the persistent symbols loaded, every boot. That block is
   now one `Sam3DSApplyVideoPreset(FALSE)`: Normal on the first 1.55.0
   boot (`sam3ds_iVideoPreset` starts at -1), kept after that.
3. **Settings were saved only on a clean quit.** `CGame::EndInternal`
   stores `Scripts/PersistentSymbols.ini`; closing from HOME skips it.
   `Sam3DSStoreSettings()` stores it after var-menu APPLY/R (RENDERING,
   ADVANCED and GAME OPTIONS), Video Options apply or revert, Audio
   apply, leaving the AUDIO page (sliders have no APPLY), and after a
   preset. Log: `SAM3DS B55 SETTINGS saved (<why>)`.

Not changed: B on a var page still cancels unapplied changes (the button
reads CANCEL, as on PC); level-load code untouched. Not compiled against
the engine; the new SeriousSam.cpp code was syntax-checked with g++
against stand-in declarations.

## A quicker check, no rebuild

The 1.54.0 CIA Ghost already built can test the main suspect by itself:
put an empty file `sdmc:/sam3ds/synclog.txt` on the card and start
Hatshepsut. With it, Build 54 never starts the writer thread (log:
`SAM3DS B53 LOG sync (synclog.txt marker)`). If the level then loads, the
writer thread is the cause. If it still crawls, the cause is somewhere
1.55.0 also removes, or outside the code (card, install), and 1.55.0
shows which.

## Cost

The odd stutter B53 aimed at (a burst of log lines flushed to the card
every ~10 s mid-frame) is back to how it was in 1.52.0. A safer fix for it
comes after the load is proven on hardware.
