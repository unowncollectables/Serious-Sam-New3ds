# Patch 31 — Build 24: class 77 convicted + fixed, class 78 instrumented, readahead bracket, class-42 discriminator

Scope source: `phase2/hardware-verdict-build23.md` §10. Crashes first.
Frozen identity v1.24.0 (makerom `-ver 1408`), title 0x00040000053A1300 /
CTR-P-SAM19, 178 MB profile. Log file renamed build23.log → build24.log
(SeriousSam.cpp `_strLogFile`, BootMark3DS.cpp death-log paths).

## Item 1 — Class 77 (TSE NewGame destroy crash, B23 dump 35): CONVICTED + FIXED

### The crash shape
`CGame::NewGame`'s session-start spawn-flag filter:
`CWorld::FilterEntitiesBySpawnFlags` → `CWorld::DestroyEntities` → null
function pointer at/below `CEntity::Destroy()` (exception type 2, PC 0,
LR 0x002307f4).

Disassembly of `CEntity::Destroy` in the B23 ELF: on refcount zero it
loads the vtable, takes the slot at **vptr+0x44 (index 17 = the deleting
destructor D0)**, compares it to CEntity's own D0, and on mismatch does
`pop {r4,r5,r6,lr}` then **`bx r2`** — a tail jump through the vtable D0
slot with LR already restored to DestroyEntities' return address. A NULL
D0 reproduces dump 35 exactly.

### Census (host, scripts in `phase2/build24/census/`)
- **DLLClass census** (`census.py` vs the B23 ELF): 267 `*_DLLClass`
  symbols; all 35 classes referenced by `1_0_InTheLastEpisode.wld` are
  present in the SAMMP registration with ALL dec_* function pointers
  populated. The CDLLEntityClass layer is NOT the gap. (Level class list:
  BackgroundViewer, BlendController, Bouncer, Camera, CameraMarker,
  CrateBus, Devil, DevilMarker, EffectMarker, EnvironmentParticlesHolder,
  Eruptor, GradientMarker, Light, Lightning, Marker, ModelHolder2,
  MovingBrush, MovingBrushMarker, MusicChanger, MusicHolder, PhotoAlbum,
  PlayerActionMarker, PlayerMarker, PyramidSpaceShip,
  PyramidSpaceShipMarker, SoundHolder, StormController, Switch,
  TextFXHolder, TimeController, TouchField, Trigger, WorldBase,
  WorldLink, WorldSettingsController.)
- **Vtable census** (`vtcensus.py`): 560 vtables. **Every SAMMP C\* entity
  vtable had slots 16 (D1) and 17 (D0) = 0 for every class that also
  exists in TFE**; TFE vtables populated; MP-only classes fine. In the
  B23 ELF there were **366 weak-undefined SAMMP_ symbols — all of them
  D0/D1/D2 destructors (122 classes × 3)**; nothing else.

### Root cause — COMDAT group signature collision in the prefix step
In the merged MP object, each class's destructor sections live in a
COMDAT group whose signature is a destructor symbol (`_ZN…D5Ev` for most
classes; `_ZN…D1Ev` for a few). That symbol is **not a defined global**
(it appears in nm only as type `n`), so the prefix script's rename
harvest (`nm -g --defined-only`) never included it, and
`objcopy --redefine-syms` renamed the destructor *symbols* but never
the group *signatures*. At the final link, the linker kept the FIRST
copy of each COMDAT group (TFE's) and discarded the MP copy; the
discarded group held the only definitions of the SAMMP_ D0/D1/D2 →
weak-undefined → bound to 0 → NULL vtable destructor slots. Vtables and
typeinfo survived because their group signatures (_ZTV…, _ZTI…) ARE
defined symbols, got renamed, and never collided. Sizing: 441 COMDAT
groups in the merged object, 252 with unprefixed signatures, 237 of
them destructor-keyed. The remaining unprefixed signatures are
engine-class groups that MUST stay shared by design (renaming their
typeinfo would break RTTI identity).

### Fix
`Sources/cmake/sam3ds-prefix-combined.sh`: after rename.txt is built,
scan the merged object with `readelf -g`; for each group signature
ending in `D<digit>Ev` whose class has ANY destructor form (D0/D1/D2)
in the rename list P, append `S SAMMP_S` to rename.txt. A post-objcopy
re-scan fails the prefix step if any such signature survives.
- First B24 link: 366 → 2 survivors (`SAMMP__ZN12CCompMessageD1Ev`,
  `SAMMP__ZN15CNetworkSessionD1Ev`) — their merged objects define D1/D2
  but never emit D0, so a D0-only membership test missed them; the rule
  was generalized to any-destructor-form membership. Second link:
  **236 signature renames, zero survivors.**
- Regression gate: `Sources/cmake/sam3ds-check-dtors.py` runs as a
  POST_BUILD step on `ssam` and fails the build if any weak-undefined
  `SAMMP_…D[012]Ev` symbol exists in the ELF. On the shipped B24 ELF:
  **OK — none.** Vtable census on the B24 ELF: **0 vtables with a zero
  D0 slot** (B23: every shared MP entity class).

### Guard + logging (defence in depth)
`Engine/World/World.cpp`:
- `FilterEntitiesBySpawnFlags` logs every entity it selects for
  destruction: `SAM3DS B24 FILTER destroy entity='…' class='…' package='…'`.
- `DestroyEntities` / `DestroyOneEntity` check vtable slots 16/17 before
  calling `Destroy()`; on a null dispatch they print
  `SAM3DS B24 CLASS77 null destroy dispatch at …` naming the class and
  SKIP the destroy (entity left alive — degraded, never a dead process).
  With the registration fixed this should never fire; if it ever does,
  the log names the class.

### Gate change
`azahar-gate.sh` gains `--mode tsenew`: drives the real selector → TSE →
New Game path and polls for **first tick** (`S5 first-tick` stage line),
one step past the game-on line B23's gate stopped at — the step the
crash sat beyond.

## Item 2 — Class 78 (TFE transition flood, B23 dump 34): INSTRUMENTED

B23's shape: after the (proven) skip-drain at the camera-watch →
gameplay transition, frame completion stops; RINGSYNC rewinds ×3,
≥52 MB staged, zero endframes; the GX queue fills against the wedged
GPU and `gxCmdQueueAdd`'s queue-full guard breaks the process. The log
named neither the waiting state nor the queue depth. B24 ships the
instruments; no mechanism was convicted host-side, so no speculative
fix — the card asks for the same intro run.

- **GX queue depth**: `gxCmdQueue_s` read directly off `__C3D_Context`
  (the queue is its first member — measured on the B23 ELF:
  C3D_FrameBegin loads its queue pointer from a literal equal to
  `__C3D_Context`'s address). Heartbeat gains `gxq=num/max`.
- **Frame-completion watchdog** (`Engine/Graphics/Gfx_CTR.cpp`,
  `CTR_WatchdogCheck`, called from `CTR_GxBudgetCheck` — the choke
  point that provably keeps running during a flood): if draws keep
  being submitted but `CTR_ctFramesEnded` has not advanced for
  >2000 ms, print ONE line per stall episode:
  `SAM3DS B24 WATCHDOG stall: …` with frames/draws/gxsub/cmdbuf/gxq,
  ring offset/total/rewinds, sync count/last-ms/timeouts, in-frame
  flag, and a game-state snapshot from the new frontend hook
  `Sam3DSWatchdogDescribe` (SeriousSam.cpp: mode, menu active/rendering,
  game-on, computer state, console state, + the PAA trail below).
- **PAA state channel**: new `CWorld` fields (engine-shared, reached via
  `_pNetwork->ga_World` — avoids the per-flavour duplicated-globals
  trap): `wo_iSam3dsLastPAA`, `wo_tmSam3dsLastPAA`, `wo_iSam3dsDrains`,
  `wo_iSam3dsInvokes`. Both Player.es flavours write them: every marker
  dispatch in `DoAutoActions` records action + real-time tick; both
  drain sites increment the drain count.
- **PAA step logging**: a drain arms a 5 s trace window
  (`sam3ds_tmPAATraceUntil`, per-flavour DECL_DLL like the disarm);
  while open, each marker dispatch logs `SAM3DS B24 PAA step action=%d
  t=%.2f`. Bounded (marker dispatches only).
- **INVOKE audit — RESOLVED**: all five `cmp_ppenPlayer` setter sites in
  BOTH Player.es files are instrumented (generated .cpp counts match
  the .es counts; all five `source=` strings are present in the shipped
  B23 ELF); GameMP/Computer.cpp and GameMP/WEDInterface.cpp only ever
  CLEAR the pointer. **Zero INVOKE lines in B23 was correct for that
  run**: the drain prevented the marker setter from executing at all.
  The real gap was the missing consumption witness. Fix: GameMP/
  Computer.cpp logs `SAM3DS B24 INVOKE pickup by computer initial=%d`
  on the NULL→player edge of `cmp_ppenPlayer` in ComputerRender (once
  per invoke, at its pickup) and increments `wo_iSam3dsInvokes`.
  Minor asymmetry noted: generated EntitiesMP/Player.cpp carries 4
  DISARM strings vs TFE's 5.

## Item 3 — Readahead bracket: grant headroom, not mallinfo

B23's bracket keyed off `mallinfo().fordblks/3` in the not-yet-grown
libc arena: every window on hardware logged `buffers<=24
bytes<=2097152` (the 2 MB floor), and both preloads ran SLOWER than
B22 (preload-textures 101,186 → 120,644 ms).

- Bracket = clamp((GRANT − heapHighWater)/4, 2 MB, 32 MB), GRANT =
  186,646,528 (the 178 MB APPMEMALLOC limit). Heap high-water via the
  new exported `Sam3DSHeapHighWater()` (Memory.cpp; the sampler's peak
  of mallinfo uordblks, ~24–27 MB at these load marks on hardware →
  the bracket lands on the 32 MB ceiling with ~130 MB of grant still
  uncommitted). The bracket line prints grant/highwater/mallinfo so
  the gate log explains itself:
  `SAM3DS B24 PARLOAD readahead bracket buffers<=24 bytes<=… (grant=… highwater=… mallinfo free=…)`.
- **Allocator hazard found while sizing this**: `AllocMemory` FATALS
  on OOM (FatalError after Sam3DSAllocFailReport) — it does not throw,
  so ParRAFillOne's catch(...) never protected a fill. At the bigger
  bracket that is a process-killer. Fix: fills allocate with plain
  `malloc`; on NULL the fill is skipped, the miss counted, and the RA
  window cap halved (floor 2 MB) via the new `Sam3DSRANoteOOM()`
  (Unzip.cpp). Published buffers are malloc-owned end-to-end now
  (`Sam3DSRAFreeLocked` frees with `free()`; ParRAFillOne's cleanup
  paths likewise). The window-end stats line reports
  `oomskips=`/`shrinks=`. PAR_RA_MAXBUFFERS stays 24; the lookahead
  is 12 items, so the resident working set is bounded in practice —
  the bracket is a ceiling, and a fill failure can no longer kill
  the process.
- Acceptance: bracket visibly >2 MB in the gate's preload windows;
  preload-textures at/below B22's 101,186 ms TFE baseline in the
  gate's terms, or the log explains why not. (See gate results.)

## Item 4 — Class 42 discriminator (Sam branch)

TEXCHK discipline unchanged (384/384 clean in B23 = the standing
upload exoneration).

### Host side (decoder: `phase2/build24/census/texavg.py`)
.tex v4 decoded from Nate's `1_00c.gro`. Level-0 averages (RGB):
Floor1 512×512 (182,171,151), centre (216,209,198); TopMap
(161,118,80); SunnyTopMap (178,141,101); Wall01 512×256 (168,158,144);
Brick01 (154,136,113); BaseConcrete (193,181,163); Rocks01
(137,135,133); Frame0001 (background) 512×256 avg (102,118,152),
centre (58,97,177). All architecture textures are warm sandy beiges;
the sky is blue-grey.

Photo wedge medians (B23 photo, top screen): left cyan (143,218,214);
centre near-white (146,228,219) sampled / (213,249,245) on the grid;
right yellow (222,219,1).

**Host conclusion: the wedge colours match NONE of the decoded
averages or centres, under any channel permutation** (no candidate
has a near-zero channel, which the yellow wedge's B≈1 requires; none
has R≪G,B, which the cyan requires). "Deepest level of the correct
texture" is therefore already disfavoured as the whole story — a
deepest level converges to the source average. What remains open:
sampling a level that was never written with THIS texture's data
(neighbour memory / unwritten level), or wrong-texture/wrong-UV
fetch. The in-build instruments separate those.

### In-build
- **DEEPCHK readback** (Gfx_wrapper_CTR.cpp): for the first 48
  textures with ≥3 levels and level-0 dims ≥64, upload captures the
  level-0 source average (computed from the source buffer) and the
  staged deepest level's centre texel (post-swizzle staging buffer,
  Morton addressing). At the texture's first bind in CTR_EmitState,
  the deepest level's centre texel is read back out of texture
  memory and printed:
  `SAM3DS B24 DEEPCHK name=%u dims=%dx%d levels=%d srcavg=(r,g,b) stageddeep=(r,g,b) readback=(r,g,b) chk=%08x`
  (chk pairs the line with the TEXCHK FNV seams). No cache
  maintenance: texture memory here is CPU-written (TexLoadImage is a
  CPU memcpy) and never GPU-written, so a CPU read is coherent; an
  invalidate on a write-back cache could discard the very lines
  being verified.
- **maxLevel=0 A/B arm**: shell variable `sam_iTexMaxLevel0`
  (persistent user INDEX, SeriousSam.cpp). Uploads honour it; on a
  flip, the bind path walks the registry and rewrites every
  allocated texture's `tex.maxLevel` between 0 and its stored
  natural value — sampler state only, no re-upload (the JK clamp
  pattern). Application logs `SAM3DS B24 TEXARM arm=%d applied to %d
  textures`. One hardware intro run with the arm flipped answers
  whether the wedges are deepest-level sampling.

## Gate results (Azahar, Dec 5, 2026)
The tsenew gate was attempted three times; every run's emulator
window died mid-load with an X BadWindow (X_SetInputFocus) — the
host is running several crews' Azahar gates concurrently and the
windows/displays contend (run 2's keys landed on another crew's
emulator; run 3's D-down tap was eaten and it booted TFE). No run
reached the New Game filter pass in emulation. What the partial
runs DID establish, from their engine logs:

- **Run 1 (TSE)**: LIBRES correct (Entities→EntitiesMP,
  Game→GameMP); bracket `bytes<=33554432` (grant=186646528,
  highwater=8044312) — **the 32 MB ceiling engaged**, vs B23's
  2 MB floor everywhere; preload-textures dt=13,868 ms (gate
  terms); window died during the world load, before game-on.
- **Run 3 (TFE, mis-picked)**: bracket 33,554,432 in both windows;
  preload-textures dt=10,048 ms (gate terms); **DEEPCHK: 10 lines,
  readback == stageddeep on all 10** (deepest level in texture
  memory is byte-identical to what was staged — the upload side of
  the deepest level is exonerated in-emulator too; the A/B arm and
  the remaining ~38 DEEPCHK slots answer on hardware); TEXARM
  arm=0 applied cleanly at first bind.
- **Class 77's emulator receipt is therefore the link-level proof**
  (POST_BUILD check OK + vtable census: 0 zero D0 slots in the
  shipped ELF, vs every shared MP class null in B23) — the
  hardware New Game run on the card is the first live verdict,
  which is the programme's standing order anyway (hardware logs
  beat emulator testing).

## Files touched
- Sources/cmake/sam3ds-prefix-combined.sh (class-77 fix + self-check)
- Sources/cmake/sam3ds-check-dtors.py (new; POST_BUILD regression gate)
- Sources/CMakeLists.txt (POST_BUILD hook)
- Sources/Engine/World/World.{cpp,h} (FILTER log, destroy guard, PAA fields)
- Sources/Engine/Graphics/Gfx_CTR.cpp (watchdog, heartbeat gxq)
- Sources/Engine/Graphics/Gfx_wrapper_CTR.cpp (DEEPCHK, TEXARM)
- Sources/Engine/Base/Memory.cpp (Sam3DSHeapHighWater)
- Sources/Engine/Base/ParallelPreload.cpp (bracket, malloc fills, stats)
- Sources/Engine/Base/Unzip.{cpp,h} (Sam3DSRANoteOOM, malloc-owned frees)
- Sources/Entities/Player.es, Sources/EntitiesMP/Player.es (PAA trail, drains, trace window)
- Sources/GameMP/Computer.cpp (INVOKE pickup witness)
- Sources/SeriousSam/SeriousSam.cpp (sam_iTexMaxLevel0, watchdog describe hook, log rename)
- Sources/SeriousSam/BootMark3DS.cpp (log rename)
- phase2/build24/azahar-gate.sh (tsenew mode — first-tick gate)
- phase2/build24/census/{census.py, vtcensus.py, texavg.py} (census record)
- phase2/build24/packaging/{build-cia-build24.sh, sam3ds-build24-178.rsf}
