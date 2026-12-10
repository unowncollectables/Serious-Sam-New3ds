# Serious Sam for New 3DS

A native New Nintendo 3DS port of **Serious Sam Classic: The First Encounter**
(PC Classic), with **The Second Encounter** planned to follow later as a data
pack on the same build.

## BYO data — no game data in this repo, ever

This repository contains **code and documents only**. No game data is
committed, shipped, or distributed here — no `.gro` archives, no levels, no
assets, nothing from the game itself.

To play, you supply the `.gro` files from **your own legally obtained copy**
of Serious Sam Classic: The First Encounter (Steam, GOG, or the original PC
CD). Xbox discs cannot be used — the Xbox version's data differs and its code
was never released; the PC Classic release is the definitive version and the
only one a port can be built from.

## Status: Phase 0 (started Dec 3, 2026)

Phase 0 exists to answer the foundational questions on real hardware before
any "port" is attempted. Where it stands:

- **Memory target settled on hardware (Dec 3, 2026).** Build 0 — a small
  libctru probe packaged as two CIAs (a 178 MB build and a 124 MB control) —
  ran on a real New 3DS. The 178 MB profile took exactly as configured
  (APPMEMALLOC limit 186,646,528 bytes), the data folder mounted, the HOME
  suspend/resume cycle survived, and both builds exited clean. The port
  targets the **178 MB** profile; no 124 MB fallback is needed. Full record:
  `../../phase0/hardware-verdict-build0.md`.
- **Encounter census measured from retail data.** An instrumented desktop
  build dumped every spawner in Hatshepsut, Dunes, and The Great Pyramid.
  Worst single spawner: 30 enemies at once; the largest total (60) is a
  respawner that keeps only 5 alive at a time. The crowd planning numbers in
  the plan now rest on data, not folklore: `../../phase0/desktop-real-data.md`.
- **Engine ARM probe under way.** The chosen engine line configures for
  ARM11 and compiles to ~42% before two precisely identified walls (a
  PLATFORM_3DS define branch, and an ARM build of SDL2, which has an n3ds
  backend upstream). Logs in `../../phase0/runs/`.

## Status: Phase 1 (Dec 3, 2026) — the engine builds and links

Both Phase 0 walls are down. The PLATFORM_3DS branch is implemented in the
engine's CMake plumbing, and upstream SDL2 (release-2.32.10, n3ds backend)
is built for ARM11 (`../../phase1/sdl2-build-recipe.md`). The full engine —
Engine + EntitiesMP + GameMP + the game executable — **cross-compiles and
links for the New 3DS**: a 4.83 MB ARM image on the 178 MB profile.

- **Build 1** packages that engine with the startup-glue patch set
  (game root on the SD data folder, null/GAT_NONE graphics backend, menu
  input mapping, engine log at `sdmc:/sam3ds/build1.log`) and awaits its
  hardware verdict: does it reach the main menu on a real New 3DS?
  Record: `../../phase1/work-log.md`; test card: `../../phase1/build1/packaging/`.
- All changes to the upstream engine tree are preserved as patches
  (`../../phase1/fgs-working-tree.patch`, plus the six startup patches in
  `../../phase1/patches/`) — the tree itself is not vendored, per the rule above.
- Known compromises are logged, not hidden: the compile journal
  (`../../phase1/lane1-compile-journal.md`) lists every fix and the one TLS
  fallback; the startup analysis (`../../phase1/startup-glue.md`) maps the boot
  path with file:line evidence.

## Status: Build 2 (Dec 3, 2026) — Build 1's crash found and fixed

Build 1 crashed on real hardware before writing any log. The crash dumps
were symbolicated against the engine binary
(`../../phase1/symbolication-build1.md`): the engine died on the first line of
`main()` — `argv0 = argv[0]` — because a CIA launch hands the process
argc==0, argv==NULL, which the stock code dereferences unconditionally.
Build 2 (patches 07+08 in `../../phase1/patches/`) guards argv, adds startup
boot markers (`sdmc:/sam3ds/boot.log`) bracketing every startup segment,
splits the SDL subsystem inits, and compiles in
`sam_bAutoPlayDemos = FALSE` so a safe boot never depends on a
user-placed ini. It packages as CTR-P-SAM3 on the same 178 MB profile
and awaits its hardware verdict: `../../phase1/build2/packaging/`.

## What's here

- `../../docs/full-plan.md` — the full implementation plan.
- `../../docs/audit.md` — the foundation audit (what was verified, and where).
- `../../research/` — two rounds of deep-research dossiers (source deep-dives,
  performance evidence, fork decision, graphics-seam checklist, entity cost
  model, audio mixer note, memory-mode protocol).
- `../../phase0/` — the Phase 0 work log, desktop measurements, run logs, the
  Build 0 probe source (`../../phase0/build0/`), the 3DS toolchain file
  (`../../phase0/platform3ds/`), the Build 0 test card, and the SD-card layout /
  install notes.

## Upstream

The engine is not vendored in this repo. The port builds on the maintained
community line of Croteam's GPL-2.0 source release:

- Engine base: [fgsfdsfgs/Serious-Engine](https://github.com/fgsfdsfgs/Serious-Engine)
  (`psvita` branch — the single-tree line; see `../../research/round2/task2-fork-decision.md`)
- Original source release: [Croteam-official/Serious-Engine](https://github.com/Croteam-official/Serious-Engine)
- Reference line: [tx00100xt/SeriousSamClassic](https://github.com/tx00100xt/SeriousSamClassic)

CIA packaging during Phase 0 used Project_CTR's makerom (built from source,
not included here).

## Build / install (Build 0 probe)

Build 0 is a hardware probe, not the game. Its source is in `../../phase0/build0/`
(devkitARM + libctru; `build-cia.sh` packages the CIAs with makerom).
Install and test instructions: `../../phase0/sd-layout-and-install.md` and
`../../phase0/test-card-build0.md`. In short: install the CIA with FBI, create
`sdmc:/sam3ds/data/` on the SD card root, and copy your data files there.

## Licence

GPL-2.0, inherited from the upstream Serious Engine source release this port
derives from. See `LICENSE`. The GPL covers code — it grants no rights to
Serious Sam game data, which remains Croteam's and is never distributed here.
