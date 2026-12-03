# Serious Sam 3DS — Phase 0 Work Log

Project started by Nate Dec 3, 2026. PC Classic ruling (Q1) settled by Nate.
Fork decision D-A settled by Round 2 research: **fgs line, psvita branch**.
Data: Nate's own Steam .gro sets at `~/workspace/user-data/sam-tfe/` and
`~/workspace/user-data/sam-tse/` (byte-verified against his Drive copies).

House rules in force: numbered builds; hardware is the verdict (Nate runs
the tests, ~2 min each); log everything here; attempt-the-fix over caution.

---

## 2026-12-03 (session 1) — Desktop real-data pass + Build 0

- Read: full plan (§0–§2.1, §1.4–1.5), Round 2 synthesis + task1 (desktop
  build), task2 (fork decision), task6 (memory-mode protocol).
- Inventory confirmed on this VM:
  - Round 2 tx desktop build present and runnable:
    `research_notes/serious-sam-deep/round2/tx/SamTFE/Bin/SeriousSam` + libs.
  - Round 2 fgs clone present at `round2/fgs` (repo root is itself a
    runnable game dir; `Sources/` single tree).
  - devkitPro installed at `/opt/devkitpro` (devkitARM present).
- Plan for this session, in task order:
  1. Stage Nate's TFE .gro set beside the Round 2 desktop binary; load real
     levels; measure RSS (level 1 + Dunes), load times; encounter census
     from the retail .wld/spawner data; mixer profile if the run allows.
  2. Build 0: project skeleton from fgs (psvita branch), devkitARM,
     GAT_NONE null backend, 178 MB profile, SD logging (build number on
     line 1). Deliverable: CIA in `builds/` + test card.

- Staging finding: TFE's levels are NOT in `1_00c.gro` (2,267 entries, zero
  .wld) — in Nate's Steam install they are loose files in `Levels/`.
  Downloaded from his Drive `ROMS/Serious Sam Classic The First
  Encounter/Levels/`: `01_Hatshepsut.wld` (2,925,991 B), `07_Dunes.wld`
  (1,714,447 B), `15_TheGreatPyramid.wld` (2,957,293 B), `Intro.wld`
  (4,122,270 B) — all byte-size-exact vs Drive records. Saved to
  `~/workspace/user-data/sam-tfe/Levels/` and staged. (Remaining TFE levels
  still only on Drive; pull per-need.) TSE's SP levels are inside
  `SE1_00_Levels.gro` under `Levels/LevelsMP/` — TSE data already complete.
- Desktop stage assembled at `phase0/desktop-stage/`: Round 2 tx game dir
  (binary + free scaffolding + HUD shim) + Nate's 5 TFE .gro files + the
  4 .wld files above.

### 2026-12-03 (later) — Build 0 CIAs built; engine ARM probe results so far
- makerom built from Project_CTR source (pacman repo sync is broken on this VM — cert error; bannertool not obtainable — CIAs ship without a banner animation, installs fine via FBI).
- Build 0 app written (repo/build0/): libctru probe implementing task6 §5.3 logging (APPMEMALLOC, heap overrides 16/8 MiB, linear free, malloc probe, NDSP init, .gro data-dir scan of sdmc:/sam3ds/data/, READY/START markers). Both CIAs built: builds/sam3ds-BUILD0-178.cia and builds/sam3ds-MEMPROBE-A-124.cia (140,224 B each; title IDs 0x00040000053A0000 / ...0100 verified in-file).
- Engine ARM cross-probe (fgs psvita tree, hand-rolled toolchain repo/platform3ds/): configure wall #1 = no SDL2 for 3DS in devkitPro pkgs (only SDL 1.2) — bypassed for probing with bundled SDL2 headers (USE_SYSTEM_SDL2=OFF); wall #2 = ECC must point at host ecc (Round 2's tx ecc reused) — with both, CONFIGURE SUCCEEDS and `make ssam` compiles the Engine with zero errors past 40%. Remaining known gap: SDL2 functions have no ARM library (link wall, expected) — real fix is building upstream SDL2 (has an n3ds backend) for ARM11.
- Test card + SD layout written: phase0/test-card-build0.md, phase0/sd-layout-and-install.md.

### 2026-12-03 (later) — engine ARM probe walls, mixer probe
- ARM probe continued: after the -march=native patch (vendored tree, first upstream patch), build reaches 42% and fails in a cascade rooted at platform selection: fgs CMake has no 3DS platform branch, so no PLATFORM_* define set is chosen; MSVC-ism `__int64` (Engine/Base/Timer.h) is never mapped, generated BaseEvents.h then fails ("two or more data types in declaration of 'ClearToDefault'", Entity.h:55), CTimerValue loses tv_llValue. Precise wall: add a PLATFORM_3DS branch (define set + Types mapping) — first real port patch series, plan item 0.2 scope. Behind it waits the known link wall: no ARM SDL2 library (upstream SDL2 has an n3ds backend; building it is the preceding step). Logs: runs/engine-arm-configure{,2,3}.log, runs/engine-arm-build{,2}.log.
- Mixer probe: per-thread /proc accounting, Dunes idle-at-spawn: whole process ~11-12% of one desktop core (llvmpipe ~8.7). Horde mix not stageable without scripted input — documented as bounded gap in desktop-real-data.md §3; Round 2 model stands.
- Census build (tx + CENSUS patch in CWorld::Read_t): building clean, was at 56% at last check. Runs follow.

### 2026-12-03 (evening) — census build saga + SIGILL
- Census build (tx + CENSUS patch) completed and installed after three environment fights, all logged in runs/census-build*.log: (1) first attempt died at WorldIO.cpp — CPrintF needed <Engine/Base/Console.h> (fixed); (2) resumed build was killed mid-write by a runtime reaping, leaving four 0-byte .o files that later surfaced as phantom undefined references to _pGame/sam_bWideScreen (deleted the zero-byte objects; rebuilt clean); (3) SoundDecoder.cpp needed ogg/config_types.h — Round 2's env had libogg-dev system-wide, this VM doesn't; hand-wrote the standard generated header into the census copy only.
- First census run: SIGILL. The build used -march=native on an AMD znver4 host; a runtime restart moved this cell to an Intel Xeon (has AVX2/AVX-512, lacks AMD SHA/clzero-class instructions the native build emitted). Rebuilding the census tree with -march=x86-64-v3 (portable). The earlier desktop RSS numbers were measured pre-restart with Round 2's binary and stand.
- Build 0 CIAs verified present post-restart: builds/sam3ds-BUILD0-178.cia, builds/sam3ds-MEMPROBE-A-124.cia.

### 2026-12-03 (night) — census DONE; Phase 0 deliverables complete
- Portable (-march=x86-64-v3) census rebuild finished clean; census runs for Hatshepsut/Dunes/Great Pyramid all produced full CENSUS dumps (runs/census-*.game.log). One patch iteration needed: property lookup by field name fails (tables store display names) — switched to packed type+ID lookup (class 0x0130: group=(9,0x13008+17)... IDs as coded in WorldIO.cpp census block).
- Census headline: worst single spawner = 30 simultaneous (Pyramid Werebull/Boneman SIMPLE, Dunes Woman); biggest total 60 is a 5-at-a-time respawner. Design numbers (~50 sustained / 100 ceiling) confirmed from retail data. Written up in desktop-real-data.md §2.
- Phase 0 state: desktop measurements DONE (RSS, load shape, census, mixer bounded); Build 0 CIAs DONE (178 + 124 control) with test card + SD layout; engine ARM probe reached configure-success + 42% compile with walls precisely identified (PLATFORM_3DS define branch + ARM SDL2 build are the next two steps, in that order).
