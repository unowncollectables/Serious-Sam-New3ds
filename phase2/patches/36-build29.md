# Patch 36 — Build 29: the progress lane — first gameplay multicore offload

Scope: Build 28 carried whole, plus ONE new thing: a persistent
gameplay worker on core 2 that prepares texture first-bind data
ahead of the walk, so the main thread's first bind of a level
texture consumes prepared bytes instead of computing them inline.
The flood (class 78) build freeze HOLDS: no traversal code is
touched (no Rend*.cpp, no DrawPort_RenderScene.cpp RS* internals,
no Render.cpp scan). The changes live in the texture/submission
layer (Gfx_wrapper_CTR.cpp), one enqueue hook in Texture.cpp's
Read_t tail, one spawn hook at WorldIO's game-on mark, one
quiesce hook at the ParallelPreload driver entry, and one PREP
receipt line beside PHASE in Gfx_CTR.cpp.

Frozen identity: title 0x00040000053A1300 / CTR-P-SAM19, CIA
version 1.29.0 (makerom -ver 1488, derived from
SAM3DS_BUILD_NUMBER=29 by the packaging script).

## 1. Step A — priced design (written before implementation)

### 1.1 What the walk costs, from the B28 gate evidence

Deep TFE in-world gate run (`phase2/build28/gate-load/run1-build28.log`,
20,097 engine frames, PHASE totals summed over all 67 lines):

| phase | total ms | note |
|---|---|---|
| WALK | 42,453 | the whole RenderScene body |
| TICK | 14,458 | |
| SWAP | 6,516 | |
| VIEW | 2,060 | |
| SCENE | 70 | |
| SHADOW | 20 | |
| MIRROR | 0 | |

Worst single window: wineng=298, winms=42,452, **walk=32,312**
(the first-view window after the intro teleport). Steady in-world
windows run meaneng≈33 ms with walk≈1,335 ms per 300-frame window.
B27 hardware showed the same family as a recovering 7,149 ms
first-view hitch (verdict build27 §3).

The walk itself is serial GL submission over shared renderer
state; the host flood reproduction (phase2/flood-reproduction.md)
acquitted its internals across 13,119 frames. It is not split.

### 1.2 The leading candidate, priced — and refuted as the dominant share

Candidate: texture first-bind preparation. Under GAT_CTR, a first
bind reaches `CTextureData::SetAsCurrent` with td_ulObject==NONE,
which calls `gfxUploadTexture` → `UploadTexture_CTR`
(Gfx_wrapper_CTR.cpp). That function does, per mip level, on the
main thread, inside the walk: allocate a padded linear buffer,
per-texel edge-clamped A/B/G/R byte-swap conversion, allocate a
staging buffer, Morton-swizzle it (`CTR_SwizzleLevel`), canary
check, then `C3D_TexLoadImage` (a CPU memcpy into linear texture
memory). The conversion+swizzle is a pure function of the source
mip chain — the only walk-feeding computation that is.

Its measured share, from the same gate log:

- `UPLOADTIMER` at state-done (the whole load): **409 uploads,
  454 levels, 643,584 padded texels, 754 ms total** — ≈1.17 ms
  per 1,000 padded texels, ≈1.8 ms per upload, on the emulator's
  tick clock.
- The worst window's first binds are visible as its 7 DEEPCHK
  lines (names 481, 527, 652, 698, 700, 755, 905; 64x64–128x128,
  4–5 levels): ≈92,608 staged texels in total. At the load-phase
  rate that prices at **≈108 ms — 0.34% of that window's
  32,312 ms walk**.

**Verdict on the share: REFUTED as the walk's dominant cost.**
The worst window's walk is overwhelmingly draw staging/submission
(the same window logs 832 ring rewinds), which is exactly the
shared-state serial work that cannot be split and must not be
touched under the freeze. Anyone claiming B29 "fixes the walk"
from these numbers is lying; B29 does not.

### 1.3 Why texture prep is still the right first offload

Alternatives priced/examined:

- **Vertex/index staging in ctr_DrawElements** — inside the walk,
  over shared CTR staging state, flood-adjacent. Excluded by the
  freeze and by construction (not a feed computation).
- **File decode + MakeMipmaps (CTextureData::Read_t)** — already
  parallel during load windows (ParallelPreload, cores 1+2); in
  gameplay it runs on the TICK-side load path, not as a walk feed,
  and its objects are stock-locked. Not available to move.
- **SHADOW/MIRROR** — 20 ms / 0 ms priced. Nothing to move.

Texture first-bind prep is the largest computation that (a)
feeds the walk, (b) is a pure function of immutable source bytes
(static textures' frames are resident and unmutated from Read_t
until upload), and (c) can be made byte-identical by construction
(§2). Its emulator-priced share is small; on hardware the same
per-texel work runs on a 268 MHz-class ARM core inside the
first-view hitch family (B27: 7,149 ms recovering stall at first
view, DEEPCHK first-binds flowing in the flood tail), so the
hardware slice is expected to be larger than the emulator's
0.34% — but B29 claims only what its PREP receipts measure:
prepared count/bytes and hit-vs-inline counts on the card's
free-play minute. This is the first gameplay offload, sized as a
first step, not as the walk's cure.

### 1.4 Which textures, in which order

The not-yet-resident set is exact from source: a texture whose
Read_t completed with TEX_STATIC set, td_ctFrames==1, no effect
texture, and frames resident (td_pulFrames!=NULL) is NOT uploaded
at read time (Read_t's tail uploads only non-static textures);
its upload is deferred to its first SetAsCurrent in the walk —
precisely the DEEPCHK first-bind population. B29 enqueues exactly
that set at Read_t's tail. Priority order is enqueue order =
load/dictionary order, which is the readahead's own prediction
order (the dictionary is built from the world's references in
load sequence — the closest player-proximity proxy the engine
already computes; no new predictor is invented).

## 2. Step B — the offload's shape

Implemented in `Gfx_wrapper_CTR.cpp` (new header
`Engine/Graphics/TexPrep_CTR.h` for the cross-TU hooks):

- **Enqueue (main thread, Texture.cpp Read_t tail):** for the
  §1.4 set only, record {source frame pointer, pixW, pixH,
  td_slFrameSize (the full per-frame mip-chain byte count),
  single-mipmap flag as SetAsCurrent will compute it}. Cheap
  bookkeeping only; no bytes are copied at enqueue.
- **Worker (core 2; core 1 fallback if 2 is refused — affinity
  proven via the existing Sam3DSParCoreGranted probes):** one
  persistent thread, spawned at the game-on mark in WorldIO
  (state-done), joined/quiesced at the entry of
  Sam3DSParPreload_t — so it never holds core 2 against a load
  window's ParallelPreload pair, by construction: the load
  window's driver stops it before creating its own workers, and
  it is (re)spawned only at the next game-on. Per queue item, in
  FIFO order, the worker: snapshots the source chain (memcpy of
  td_slFrameSize bytes), computes the FNV-1a checksum of level 0
  (the same function the upload path uses), then for each level
  runs the upload path's OWN conversion code — the per-texel
  edge-clamped byte-swap into a padded linear buffer and
  CTR_SwizzleLevel into a staging buffer sized exactly as the
  inline path sizes it — and publishes the staged level buffers
  in a slot keyed by {source pointer, dims, checksum}. Caps:
  256 slots, 16 MB of prepared bytes; past the caps the worker
  idles (the inline path covers the rest).
- **Consume (main thread, UploadTexture_CTR):** after the
  existing validation and level-count computation, the upload
  looks up a ready slot by {pulTexture pointer, pixWidth,
  pixHeight} and verifies it: slot checksum == the FNV the upload
  path itself computes over the live source level 0, slot
  single-mipmap/level count == the upload's own, slot level
  sizes == the upload's expected sizes. On any mismatch the slot
  is discarded and the EXACT inline path runs. On a hit, the
  per-level loop uses the prepared staged buffer where the
  inline path would have used its own freshly swizzled buffer —
  every other step (allocation of the C3D texture, texel
  captures, ORIENT probe, canary semantics, DEEPCHK capture from
  the staged buffer, C3D_TexLoadImage, maxLevel/arm handling,
  C3D_TexFlush) is the unchanged inline code operating on
  byte-identical input.
- **Identical output, by construction:** the prepared bytes are
  produced by the same conversion+swizzle code from a snapshot
  whose level-0 checksum must match the live source at consume
  time; mip levels below level 0 in this engine are generated
  from level 0 by MakeMipmaps at Read_t and are never mutated
  afterwards for static textures (the only post-read mutators —
  saturation/filter/dither/colorize — all run inside Read_t,
  before enqueue). If that invariant were ever violated, the
  result would be a checksum-identical level 0 with stale mips —
  the DEEPCHK readback (§3 gate) samples the DEEPEST level, so
  the gate exercises exactly that risk. Rendered output is
  identical on hit and on fallback; only timing differs.
- **Receipts:** PREP line on the heartbeat cadence beside PHASE
  (printed from CTR_EndFrame in Gfx_CTR.cpp):
  `SAM3DS B29 PREP core=%d prepared=%d bytes=%d hits=%d inline=%d
  queued=%d discarded=%d active=%d` — worker core, cumulative
  prepared count/bytes, first-bind hits vs inline fallbacks,
  queue depth, checksum/shape discards, worker-active flag.
  PHASE lines are unchanged.

## 3. Packaging and gate evidence

Shipped: `builds/sam3ds-BUILD29-178.cia`, 4,044,736 B,
md5 `34b5f6a0ab4082506f0a77cf7f417a4c`. The packaging script
read `SAM3DS_BUILD_NUMBER` from Sam3DSBuild.h and derived
`-ver` = 1024 + 16·29 = **1488** itself. **TMD parse-back on
the shipped CIA** (parser calibrated on B28's CIA, which
returns raw 1472): title `0x00040000053A1300`, **version raw
1488 = 1.29.0**. POST_BUILD dtors gate in the engine build:
`sam3ds-check-dtors: OK` (class 77 held). ELF string table
carries `Serious Sam 3DS Build 29`, the PREP start/stop/receipt
formats, and the standalone `build29` log name.

Azahar gates (build29/azahar-gate.sh, display :97; the first
TFE attempt used a relative --out path, which broke the
evidence redirect before Azahar ever launched — re-run clean
with an absolute path, as in B28):

- **TFE load** (`gate-load/evidence-20261206-083844`):
  "LOAD state done / game on" after ~195 s of polling. Engine
  log line 1 = `Serious Sam 3DS Build 29`. PARLOAD 77/77 +
  186/186, failed=0; readahead peakbuffers=48,
  peakbytes=12,264,200 (byte-identical to the B25–B28 gates).
  **`SAM3DS B29 PREP start core=2 prio=0x30 queued=11`** — the
  gameplay worker spawned on core 2 at game-on, with 11 static
  textures enqueued from the load. Zero WDSTALL lines (no
  stall over threshold in the emulator, as in B28).
- **TFE deep leg** (`azahar-gate-deep.sh`,
  `gate-deep/evidence-20261206-084511`): game-on, then 780 s
  unattended (intro cinematic + first view, no skip press).
  59 PHASE lines (walk total 208,179 ms over the
  cinematic-heavy run — emulator-relative). PREP receipts on
  cadence throughout: **core=2, active=1, prepared rose
  11 → 12 (ready bytes 6,336 → 312,320 — a 256-class texture
  enqueued during the cinematic was prepared mid-run),
  inline climbed to 691, discarded=0, hits=0.** DEEPCHK
  **20/20 readback == stageddeep**, 10 of them after game-on —
  the inline path is unregressed and the prepared-path
  verification machinery (checksum/dims/level sizes) rejected
  nothing, because no claim was ever attempted.
- **Prepared-hit outcome — stated plainly: the gate scene did
  NOT produce a prepared-path hit.** The worker prepared
  everything enqueued (queue drained to 0 within the first
  heartbeat), but none of the 12 prepared textures was
  first-bound during 780 s of unattended cinematic/first-view
  play: the enqueued static set for Hatshepsut's opening is
  small (11 from the load + 1 mid-cinematic) and its binds lie
  past the gate's window, while the in-window first binds
  (the 10 post-game-on DEEPCHK lines) belong to textures
  outside the static enqueue set and took the inline path.
  The identical-output proof for the prepared path therefore
  rests on (a) construction (§2: same code, checksum-verified
  snapshot, DEEPCHK samples the deepest level of any prepared
  upload that does occur) and (b) the inline path's 20/20
  DEEPCHK in this gate. **What the hardware card must show:**
  during Test 1's free-play minute, PREP lines with
  **hits > 0** and the DEEPCHK lines continuing to read
  readback == stageddeep — a hit whose DEEPCHK triple matches
  is the prepared path's identical-output receipt on hardware.
  If hardware free play also shows hits=0 across both games,
  the enqueue set is wrong-sized for real play and that is the
  next lane's first fix (widen beyond TEX_STATIC), not a
  silent pass.
- **TSE new game** (`gate-tsenew/evidence-20261206-090526`,
  first attempt clean): "S5 first-tick" after ~225 s of
  polling. LIBRES routed `Entities->EntitiesMP`,
  `Game->GameMP` under flavour=tse; zero CLASS77 lines;
  PARLOAD 53/53 + 109/109, failed=0; readahead peakbuffers=48,
  peakbytes=13,172,914 (B28's TSE profile, byte-identical);
  18 PHASE lines; **`PREP start core=2 queued=22`** under TSE;
  engine log line 1 stamped Build 29.

Freeze compliance, verified by tree diff: every traversal
file (Rendering/RendClip.cpp, RendASER.cpp, RenCache.cpp,
RenderAdding.cpp, Render.cpp, Graphics/DrawPort_RenderScene.cpp)
is byte-identical between the B28 and B29 trees. The
non-generated source delta is exactly the §4 list; the
Entities/EntitiesMP/Classes diffs are ecc `#line` path churn
only (build27→build29 source paths, the same artefact B28's
doc notes).

Narration validation: as in B28, no stall occurred in the
emulator, so WDSTALL stayed silent and PREP is the build's
exercised instrument. The quiesce discipline was exercised
structurally: every PARLOAD window in both gates opened with
the prep worker not yet started (first world) — the
stop-at-load-entry path with a live worker is exercised on
hardware the first time a second world/save load follows
gameplay; the PREP stop line is its receipt to check.

## 4. Carried whole from B28

Everything: WDSTALL repeating stall narration, the Sam3DSBuild.h
single stamp (bumped to 29; packaging derives -ver 1488), PHASE
phase pricing, class-79 guard, HB2/WDTRACE, PAA dispatch logging,
queue-drain fence, depth-48 readahead, class-76/77 fixes.
Source delta vs B28 is exactly: Sam3DSBuild.h (29),
TexPrep_CTR.h (new), Gfx_wrapper_CTR.cpp (prep machinery +
consume), Texture.cpp (enqueue hook), WorldIO.cpp (spawn hook),
ParallelPreload.cpp (quiesce hook), Gfx_CTR.cpp (PREP line).
