# Patch 37 — Build 30: PREP enqueue widening (progress lane)

Scope: Build 29 carried whole, plus ONE change of aim: the
texture-prep worker's enqueue set. B29 enqueued only the
textures whose .tex file flags already carried TEX_STATIC at
Read_t; the B29 hardware run proved that set does not intersect
the opening phase's bind population at all (verdict-build29
section 1: worker exactly as built — core=2, 11 prepared, 0
discards — while 38 first binds all went inline). B30 widens
the set to the population the opening phase actually binds.
This is NOT a flood build: no traversal code is touched (the
freeze holds; the tree diff against B29 names every changed
file, and all Rend*/scan files are byte-identical).

Frozen identity: title 0x00040000053A1300 / CTR-P-SAM19, CIA
version 1.30.0 (makerom -ver 1504, derived from
SAM3DS_BUILD_NUMBER=30 by the packaging script).

## 1. Derivation of the widened set (from evidence)

### 1.1 The B29 hardware census

From `build29.log` (hardware, TFE, Hatshepsut):

- `PREP start core=2 prio=0x30 queued=11`; every receipt after:
  `prepared=11 bytes=6336 hits=0 discarded=0`. The whole
  B29 set was 11 textures / 6,336 prepared bytes.
- The inline counter climbed 3 -> 24 -> 34 -> 38 across the
  ~2.5 minutes of intro cinematic before the flood cut the
  run: **38 uploads after game-on, zero of them prepared.**
- discarded=0 throughout: the consume-side verification never
  rejected a slot, because no prepared slot was ever claimed.
  The machinery is not misfiring; the set is wrong-targeted.

### 1.2 What the opening phase's uploads can be (source census)

Every post-game-on call into the upload path (`gfxUploadTexture`
-> `UploadTexture_CTR`), by caller:

| caller | what it uploads | preparable? |
|---|---|---|
| Texture.cpp `SetAsCurrent` | CTextureData first uploads (+ 16x16 probe uploads) | **yes** — frames exist ahead of time |
| ShadowMap.cpp | shadow maps, re-rendered as they change | no — content is generated per render |
| Fog.cpp | fog/haze tables | no — generated at fog setup |
| Benchmark.cpp | benchmark texture | not in gameplay |

So the preparable population is exactly: **CTextureData
textures whose frames are resident while their GL object does
not yet exist.** A texture in that state at game-on will pay
the inline conversion+swizzle at its first bind, in the walk —
the cost PREP exists to move.

### 1.3 Why the TEX_STATIC test missed that population

TEX_STATIC (bit 5) reaches a texture three ways, and B29's
hook saw only the first:

1. **In the .tex file's TDAT flags** — the minority. Of the
   textures read during Hatshepsut's load, 11 satisfied B29's
   full predicate (file-flag static, single-frame, non-effect,
   frames resident).
2. **Force(TEX_STATIC) after first read** — the render paths
   mark textures static at setup: RenderModel_Mask.cpp,
   RMRenderMask.cpp, TerrainLayer.cpp, Font.cpp, and the
   effect-base forces inside Texture.cpp itself. Force() does
   not re-run Read_t, so a Read_t-time flag test never sees
   these — and they are the level's visible surface population
   (model, terrain, brush-adjacent textures).
3. **Never** — non-static textures read while the GL context
   did not yet exist (the 3DS context is created lazily at the
   first viewport lock; patch 13's note) are not uploaded at
   Read_t's tail either; they first-bind later, unprepared.

The PARLOAD set is NOT the opening population: the dictionary
preload (263 items: 182 .tex, 80 .mdl, 1 world) uploads its
textures during the load window itself — 184 deferred uploads
were consumed in B29's log, roughly the .tex population — so
those textures are already resident in GL at game-on and can
never be first binds. Any widening that merely enqueues "the
preload set" would prepare bytes nobody claims.

### 1.4 The widened predicate

Enqueue a texture when **all** of these hold (Texture.cpp's
`Sam3DSPrepMaybeEnqueue`, one helper for both call sites):

- not an effect texture (`td_ptegEffect==NULL`) — effect
  frames are re-rendered per tick; their content does not
  exist ahead of time (unchanged from B29);
- frames resident (`td_pulFrames!=NULL`);
- not yet uploaded (`td_ulObject==NONE` single-frame,
  `td_pulObjects==NULL` multi-frame).

Call sites:

- **Read_t's tail** (replaces B29's flag test): every texture
  that completes a read un-uploaded is enqueued — file-flag
  statics, Force-before-read statics, and no-context reads.
- **Force(TEX_STATIC)**: catches population (2) — textures
  marked static after their read, while still un-uploaded.

Two pruning rules keep the queue equal to the population:

- If Read_t's tail DID upload the texture (non-static +
  context), the predicate sees the GL object and does not
  enqueue.
- The PARLOAD deferred case: a texture read on a preload
  worker is enqueued at its tail (its GL object does not exist
  yet — the upload is deferred), and **SetAsCurrent cancels
  its item when the consume step performs the upload**
  (`Sam3DSTexPrepCancel`, called from the upload block with
  the frames pointer as a key only). Queued/ready items are
  dropped and their prepared bytes reclaimed; an item the
  worker is mid-build on is left to publish and is reclaimed
  by a later cancel or by Stop.

Multi-frame textures are admitted with one frame's chain
(`td_slFrameSize`): the claim key is the exact source pointer,
so only frame 0's upload can claim the item; frames 1+ pass
`base+offset` and take the inline path, counted as before.

One more piece of the set had to be repaired, and the first
B30 gate run caught it: `Sam3DSTexPrepStop` cleared the whole
item table on EVERY preload-window entry. A world load runs
two `DictionaryPreload_t` windows back to back before the
worker ever starts, so window 1's surviving queue (152 items
in the gate) was wiped at window 2's entry and PREP start saw
queued=12 — B29's 11 all over again. The clear is the
load-boundary invalidation (a post-gameplay load may free and
re-read the prepared textures' frames, and ready bytes held
for a dead world would starve the new world's prep), so it
now runs only once a worker exists or has existed
(`bHadWorker || CTR_bPrepEverStarted`): the boundaries that
follow a game-on keep B29's behaviour exactly, and the initial
load's windows accumulate. The join itself — the lifecycle —
is untouched: a running worker is always stopped at
`Sam3DSParPreload_t` entry, before the window's own workers
are created. After the fix the same gate shows the queue
surviving whole: enqueued=357, cancelled=192, **queued=165 at
PREP start** (357 − 192 = 165, exact).

### 1.5 The correctness contract — unchanged, byte for byte

Everything from patch 36 section 2 stands: the worker builds
prepared bytes with the upload path's OWN conversion+swizzle
code from a snapshot; a first bind consumes a prepared slot
only after verifying pointer, dims, level count, per-level
sizes, and the FNV-1a checksum of level 0 against the live
source; any mismatch discards the slot and the exact inline
path runs. Output is identical by construction on hit and on
fallback; only timing differs. The worker's lifecycle is
unchanged (spawn at the game-on mark in WorldIO, join at
Sam3DSParPreload_t entry — it never holds core 2 against a
load window). Caps unchanged (512 items, 16 MB ready bytes,
FIFO = load/dictionary order).

### 1.6 Accounting (new in B30)

The PREP receipt gains the counters the B29 run showed were
needed to name the population:

`SAM3DS B30 PREP core=%d enqueued=%d prepared=%d bytes=%d
hits=%d hitsopening=%d hitsfree=%d inline=%d queued=%d
discarded=%d cancelled=%d active=%d`

- **enqueued** — cumulative items recorded (duplicates by
  pointer are ignored and do not count);
- **cancelled** — items pruned by SetAsCurrent after an inline
  upload (the deferred-consume population self-pruning is the
  derivation's checkable prediction: it should be large —
  on the order of the 184 deferred uploads — after a load);
- **hitsopening / hitsfree** — the hit split by phase. Opening
  = from worker start until the world's PAA chain completes
  (`wo_bSam3dsPAAChainDone`, read via `Sam3DSPrepChainDone` in
  SeriousSam.cpp — the same latched flag the chain-end line
  prints from) or 600 s elapse, whichever first; free = after
  that. The bound covers levels whose intro never runs a
  chain: their early binds are still opening, later binds are
  free play.

The start line gains `enqueued=%d`; the stop line carries the
full counter set.

## 2. What did NOT change

- B29 whole otherwise: WDSTALL narration, Sam3DSBuild.h single
  stamp (bumped to 30), PHASE pricing, class-79 guard,
  HB2/WDTRACE, PAA dispatch logging, queue-drain fence,
  depth-48 readahead, class-76/77 fixes, the PREP worker /
  claim / verification machinery.
- Source delta vs B29 is exactly: Sam3DSBuild.h (30),
  TexPrep_CTR.h (cancel + extended stats), Texture.cpp
  (predicate helper, Read_t tail, Force hook, SetAsCurrent
  cancel), Gfx_wrapper_CTR.cpp (counters, cancel, phase split,
  start/stop lines), Gfx_CTR.cpp (receipt line),
  SeriousSam.cpp (Sam3DSPrepChainDone).
- Flood freeze compliance: verified by tree diff — every
  traversal file (Rendering/RendClip.cpp, RendASER.cpp,
  RenCache.cpp, RenderAdding.cpp, Render.cpp,
  Graphics/DrawPort_RenderScene.cpp) is byte-identical
  between the B29 and B30 trees.

## 3. Packaging and gate evidence

Shipped: `builds/sam3ds-BUILD30-178.cia`, 4,045,760 B,
md5 `4be6b5bc3bb9a565326781ac121241cf`. The packaging script
read `SAM3DS_BUILD_NUMBER` from Sam3DSBuild.h and derived
`-ver` = 1024 + 16·30 = **1504** itself. **TMD parse-back on
the shipped CIA** (parser calibrated on B28's and B29's CIAs,
which return raw 1472 / 1488): title `0x00040000053A1300`,
**version raw 1504 = 1.30.0**. POST_BUILD dtors gate in the
engine build: `sam3ds-check-dtors: OK` (class 77 held). ELF
string table carries `Serious Sam 3DS Build 30`, the B30 PREP
start/stop/receipt formats, and the standalone `build30` log
name (from SAM3DS_BUILD_LOGNAME).

One build note: the first full build was interrupted by a
runtime restart, which left two truncated object files
(0-byte `AnimationHub.cpp.obj`, a partial
`engine_safemath/Entity.cpp.obj`) that the resumed make
treated as current; the link failed on the first
(`in archive is not an object`). Both objects were deleted
and rebuilt; the shipped ELF is from the clean relink. The
gates below all ran on the shipped binary (the packaging
run's .3dsx, same ELF as the CIA).

Azahar gates (build30/azahar-gate.sh + azahar-gate-deep.sh,
absolute --out paths):

- **TFE load, first run** (`gate-load/evidence-b30-tfe`):
  game-on reached — and the run caught the Stop-clear defect
  described in section 1.4 (window 1's queue wiped at window
  2's entry; PREP start queued=12). The widened predicate
  itself was already visibly working: enqueued=355 across the
  load, cancelled=192 by game-on.
- **TFE load, after the Stop fix**
  (`gate-load/evidence-b30-tfe2`): "LOAD state done / game
  on"; PARLOAD 77/77 + 186/186, failed=0; readahead peaks in
  the B25–B29 band. **`SAM3DS B30 PREP start core=2 prio=0x30
  queued=165 enqueued=357`** — the queue now survives the
  whole load: 357 enqueued, 192 cancelled (the deferred-
  consume population self-pruning at almost exactly B29's
  184 deferred uploads — the derivation's checkable
  prediction), 357 − 192 = 165 queued, exact.
- **TFE deep leg** (`azahar-gate-deep.sh`,
  `gate-deep/evidence-b30-deep`): game-on, then 780 s
  unattended (intro cinematic + first view, no skip press).
  The worker prepared the whole queue inside the first
  receipts (prepared=165, 665,600 ready bytes; a 166th item
  enqueued mid-cinematic was prepared too). The PAA chain
  completed in-gate (`PAA chain end after 8 dispatches`).
  Final receipts: **hits=9 (hitsopening=0, hitsfree=9)**,
  inline=682, discarded=0, cancelled=191. **DEEPCHK 20/20
  readback == stageddeep** — the prepared path's uploads
  verify byte-identical on the deepest level, as B29's inline
  path did. Zero WDSTALL lines (no stall over threshold in
  the emulator, as in B28/B29).
  Two honest readings of that tally:
  (a) **The widened set intersects the bind population —
  9 hits in the identical leg where B29 scored 0.** All 9
  landed after the chain completed, so the phase split filed
  them as free play; the split itself is thereby exercised
  end-to-end (the opening arm is armed and simply saw no hit
  before chain end in this leg).
  (b) The inline counter remains a MIXED counter: most of
  its 682 is not CTextureData first uploads at all. During
  the first-view burst (inline 90 -> 559 in ~15 s) the
  cancelled counter never moved — those uploads never passed
  through `CTextureData::SetAsCurrent`, i.e. they are the
  ShadowMap/Fog generated uploads of section 1.2, which no
  enqueue set can ever prepare. B29's hardware "38 first
  binds" should be read with the same caution: the counter
  alone never proved they were texture binds. What B30
  claims is narrower and proven: of the uploads that ARE
  CTextureData first uploads, the prepared path now serves
  a real share, and its bytes verify.
- **TSE new game** (`gate-tsenew/evidence-b30-tse`): "S5
  first-tick" reached; LIBRES routed `Entities->EntitiesMP`,
  `Game->GameMP` under flavour=tse; zero CLASS77 lines;
  PARLOAD 53/53 + 109/109, failed=0; **`PREP start core=2
  queued=212 enqueued=343`** under TSE.

Freeze compliance, verified by tree diff: the B29->B30
source delta is exactly the six files named in section 2,
and every traversal file (RendClip, RendASER, RenCache,
RenderAdding, Render, DrawPort_RenderScene) is byte-
identical between the trees. (The raw diff shows ~265
further files, all ecc-generated entity sources whose only
difference is the tree path embedded in their `#line`
directives; with that path segment normalised, the diff
collapses to exactly the six files.)

**What the hardware card must show:** during Test 1's
free-play minute, PREP lines with **hits > 0** and DEEPCHK
continuing to read readback == stageddeep — the prepared
path's identical-output receipt on hardware, now with the
phase split naming whether the hits arrived in the opening
phase or in free play. If hardware also shows hits=0 across
both games despite the widened queue, the remaining
explanation is that hardware's opening-phase CTextureData
first uploads are ~zero too (the load uploads everything the
opening binds, and the rest of the inline traffic is the
generated-upload family) — that would close the PREP lane's
question from the other side, and the counters shipped here
are sufficient to prove it either way.
