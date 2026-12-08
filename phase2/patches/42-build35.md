# Patch 42 — Build 35: the race fix + the video sender build

Base: Build 34 whole. Version **v1.35.0** (`SAM3DS_BUILD_NUMBER 35`
in `Sam3DSBuild.h`, the single source; CIA `-ver 1584`, TMD
parse-back verified: title `0x00040000053A1300`, version_raw 1584).
Deliverables: `builds/sam3ds-BUILD35-178.cia` (4,061,120 B) +
`.3dsx`, `builds/test-card-build35.md`, this doc. Push paths staged
(`~/workspace/repo-push/sam-build35.paths`), not pushed.

Verdict order: (1) the PARLOAD race fix + the same-shape audit,
(2) the discovery probe (console receipt + app beacon errors),
(3) the screenshot colour probe, (4) SAMPLERCHK, (5) the vblank
falsifier stamps, (6) the in-tick falsifier stamps, (7) the W2VID
console video sender.

Two spec defects, recorded rather than silently routed around:

- **`phase2/w2vid-sender-spec.md` does not exist.** Item (7) was
  implemented exactly per `LIVE-VIEW-DESIGN.md` §5 (budgets B1–B5)
  and `witness-protocol.md` §7, which are the operative W2VID spec
  in the tree.
- **`phase2/vblank-falsifier-spec.md` is truncated mid-§3** — a
  literal "…[truncated 5016 chars]" is baked into the file and its
  §4 prediction table is missing. §§1–3 are complete and were
  implemented faithfully; the missing table was a reading aid, not
  an implementation input.

---

## 1. The crash fix: serialise `PrepareModelForRendering`

### 1.1 What B34's Luma dump convicted

Two PARLOAD workers inside `CModelData::Read_t` →
`PrepareModelForRendering` concurrently, through the one
file-static strip-scratch pair (`_atri` / `_atriDone`,
RenderModel_View.cpp). One worker's `Clear()` left
`_atriDone.sa_Array == NULL` while the other was mid-strip-walk;
the faulting read hit the NULL array. Load items 201 and 202 were
in flight simultaneously; 201 never printed `load end`. B33
survived the identical code only because its 201 finished before
its 202 began. The Live tap was acquitted byte-for-byte (verdict
§2); it stays acquitted.

### 1.2 The choice: one mutex around the whole prepare — argued

The verdict offered two shapes: serialise the prepare, or make
the strip scratch per-worker. **Build 35 serialises**, one
zero-initialised `LightLock` (`_lockSam3DSPrepareModel`) taken by
an RAII guard at `PrepareModelForRendering` entry, for three
reasons, each of which per-worker scratch cannot answer:

1. **The profile timers are inside the prepare.** The verdict
   requires the fix to cover the `StartTimer`/`StopTimer` calls
   on `_pfModelProfile` / `_pfWorldEditingProfile` (audit R3).
   Those profile objects are single globals with mutable
   accumulator state; per-worker strip scratch does nothing for
   them. A lock around the whole prepare covers scratch and
   timers with one mechanism. (As built, `TIMER_PROFILING` is a
   literal `0` in ProfilingEnabled.h, so the timer calls are
   no-ops today — the lock covers them regardless, so the fix
   does not silently expire if profiling is ever switched on.
   Audit U3 is thereby moot; B35 does not flip the flag.)
2. **The prepared-flag check is itself racy.** Two workers
   preparing *the same* `CModelData` would both pass the
   `md_bPreparedForRendering` early-return check and then corrupt
   the per-model `mmi` arrays (strip indices, vertex counts) that
   the prepare writes. That state is per-model, not file-static,
   so no amount of per-worker scratch fixes it; only mutual
   exclusion (or an atomic claim per model) does. The mutex is
   the simpler of the two and covers both hazards.
3. **The cost is bounded and off the render path.** Prepares are
   load-time only; the render path never re-prepares a prepared
   model. Serialising loses parallelism on model items only —
   textures, brushes and sounds stay parallel, and inflate (the
   measured 400 s of the B33 load) is untouched. The workers
   still overlap everything except the prepare itself.

Zero-initialised LightLock safety: libctru's `LightLock_Lock`
treats value 0 as unlocked (0→1), so a static zero-initialised
lock needs no init call — the same pattern the port's other
static locks rely on.

### 1.3 The same-shape audit — dispositions

Full audit: `phase2/build35-parload-scratch-audit.md` (42
site-groups: 14 RACY, 23 ACQUITTED, 5 UNDECIDED; dictionary kinds
are only `.tex`/`.mdl` — sound/brush/ska loading is provably not
worker-reachable because workers are joined at
ParallelPreload.cpp:1062 before those run serially on main).

**RACY — fixed in B35:**

| Site | Fix |
|---|---|
| R1 `_atri`/`_atriDone` strip scratch (RenderModel_View.cpp) | The prepare mutex (§1.2). The convicted crash. |
| R2 strip counters (same file) | Same mutex — same workspace, same critical section. |
| R3 profile forms `_pfModelProfile`/`_pfWorldEditingProfile` | Same mutex (covers the calls; see §1.2 point 1). |
| R4 `_bHasAlpha` global (Model.cpp) | **Own fix, outside the mutex** (the race is in `Read_t`, not in prepare): the global is deleted. `CModelData::Read_t` now derives `md_bHasAlpha` per-model at the old copy site by scanning the kept mips' mapping surfaces for a non-opaque `ms_sttTranslucencyType`. Two argued divergences, both benign: (a) surfaces of *rejected* mips (the block-scoped dummy) no longer contribute — they are the same model's same surfaces at lower detail, and a surface's translucency type does not change between mips of one model; (b) old-format models whose surfaces never enter the read branch now read `STT_INVALID` → FALSE, exactly what the old code produced (the global was only ever set inside that branch). |
| R5 `CTString::VPrintF` static buffer | Per-call storage: 1024-byte stack fast path; the over-long path sizes exactly via a `va_copy` walk of the C99 zero-size `_vsnprintf` pattern and formats into an `AllocMemory` buffer owned by the call. No shared state remains. This mattered beyond models: every `CPrintF` formats through VPrintF *before* the console lock. |
| R6 `CTFileName::convertFromWin32`/`convertToWin32` statics (source comment: "This is NOT thread safe, fyi") | Per-thread conversion buffers on 3DS: an 8-slot table claimed once per thread under a lock (conversion itself lock-free). Sound because every in-tree caller copies the result into a `CTString` in the same expression — no cross-call holding, no same-thread nesting. The `dirsep`/`seplen` lazy-init gained a `seplen==0` recheck closing the observed-init window (same-value race; in practice the first conversion runs on the main thread at engine init). Non-3DS builds keep the original statics (single-threaded desktop/editor; PARLOAD does not exist there). |
| R7 FilterBitmap scratch (`aulRows[2048]`, `mm*` globals, `iLastFilter`) | Serialised outright: an RAII `LightLock` guard at `FilterBitmap` entry covers `GenerateConvolutionMatrix` too (its only caller). Reached from texture load only when `tex_iFiltering != 0` — a *persistent* shell variable, so a saved config can switch it on; audit U4 (the field config cannot be proven to keep it 0) is mooted by fixing, not acquitting. When filtering is off the call never happens and the lock costs nothing. |
| R8 Memory big-alloc ring (unlocked) | Now written under the registry's existing try-lock (`Sam3DSRegTryLock`): contention *skips* the note rather than blocking inside the allocator path, preserving the no-block invariant that keeps CPrintF→AllocMemory deadlock-free. The OOM report's read side stays unlocked best-effort forensics on a dying process. |
| R9 `sam3ds_ullIOBytesTotal` unlocked `+=` | `__sync_fetch_and_add`. (Zip-path callers were incidentally serialised by `zip_csLock`; the loose-file call in `CTFileStream::Read_t` was not.) |
| R10 Stream STREAMTIMER counters + `_ulVirtuallyAllocatedSpace` | Atomic adds/sub (`__sync_fetch_and_add/sub`) at all mutation sites in Open_t/Close. |
| R11 FreeMemory-guard read-context globals | `Sam3DSNoteFileNameRead` early-returns while a PARLOAD window is open (`Sam3DSParActive()`): during a window, filename reads are dictionary loads, not entity property reads, and the context keeps the last entity reading instead of a random worker's filename — closing the patch-22 misattribution class through the parallel door. |
| R12 PARLOAD's own `_slRAFillMs` / `_ctRABracketSkips` | `__sync_fetch_and_add` (the tree's `_iParNext` precedent). Telemetry, but free to make exact. |
| R13 `SParItem::iRAState`/`iRAToken` publication | **Acquitted in writing:** racy-but-bounded. A filler can publish after the consumer's drop check; the consequence ceiling is a published RA buffer reclaimed only at `Sam3DSRAWindowEnd` (a bounded, window-lifetime leak), and a double-fill is caught by the RA table's duplicate check under `_lockRA`. No correctness or lifetime hazard; not worth a lock convoy on the fill path. |
| R14 FREEGUARD counters + sub-timer accumulators outside the registry try-lock | **Acquitted in writing:** telemetry only. Guard *verdicts* come from the locked registry plus header checks, never from these counters; a lost increment understates a diagnostic total and changes no decision. |

**ACQUITTED — per site, with conditions** (full reasoning in the
audit file; the conditions are part of the acquittal):

- A1 render statics in RenderModel_View.cpp — not in the prepare
  call range; main-thread render only.
- A2 qsort comparator is pure; newlib qsort is reentrant;
  per-object arrays have exactly one loader each.
- A3 ParallelPreload core state — claim is
  `__sync_fetch_and_add`; tables under LightLocks; publish
  barrier present.
- A4 stock tables — all under the recursive `_lockStockAll`,
  never held across a `Load_t`.
- A5 NameTable `_bExpanding` — serialised by `_lockStockAll`
  during windows. **Condition:** any future un-locked `Add`
  re-opens it.
- A6 console body — `PutString` takes `CTSingleLock`; only its
  *formatting* was racy, and that was R5.
- A7 3DS throw buffers — already per-throw `new char[]`.
- A8 zip handles/inflate — `Sam3DSZipGuard` + global
  `zip_csLock`; RA cache all under `_lockRA`; published buffers
  immutable and refcount-pinned.
- A9 Memory registry / TEXHIT — `Sam3DSRegGuard` try-lock by
  design.
- A10 opened-streams list — already under
  `_lockSam3DSOpenedStreams`.
- A11 Texture.cpp `_bExport` — same-value FALSE writes only,
  during loads.
- A12 config/shell globals + constant tables — read-only during
  windows.
- A13 **the entire CTR upload backend**, including the
  DEEPCHK/ORIENT/staging-ring statics — main-thread-only during a
  window because workers defer uploads (Texture.cpp:1145-1151)
  and the main-thread consumer uploads via
  `Sam3DSUploadIfWanted`. **Condition (tripwire added, U5):**
  `Sam3DSParRecordDeferred`'s no-current-item fallback uploads
  *immediately*; if it ever fired on a worker, A13 would be void.
  B35 adds a rate-limited `CPrintF` tripwire at that fallback
  naming `worker=1/0`, so a violation is discoverable from the
  log instead of by re-audit.
- A14 TEXPREP lane — compiled out (`SAM3DS_TEXPREP=0`; PREP
  stays closed in B35). **Condition:** re-audit required if the
  lane is ever re-opened.
- A15 TextureEffects scratch — `Animate`/`Render` are never
  called from `Read_t`.
- A16 sound — not reachable; dictionary kinds are `.tex`/`.mdl`
  only.
- A17 brush — read after `DictionaryPreload_t` returns, workers
  already joined.
- A18 ska — not reachable. Its same-shape statics are flagged in
  the audit for the record: first in line if ska ever enters a
  preload dictionary.
- A19 ProgressHook — main-thread only.
- A20 `CTR_gLoadCounts` — single writer during windows; the
  sampler's lock-free reads are by design.
- A21 per-object/per-call state, incl.
  `md_bPreparedForRendering` — each dictionary object is claimed
  by exactly one thread via the state 0→1 claim under
  `_lockParClaim`. (The same-model double-prepare hazard of
  §1.2 point 2 is about two *different* entry paths reaching one
  model, which the claim does not cover and the mutex now does.)
- A22 `Sam3DSHeapBase` lazy init — same-value.
- A23 path/config globals in `ExpandFilePath_read` — init-time
  only.

**UNDECIDED — dispositions:**

- U1 `_azhHandles` vs `CStaticArray::Expand` — **acquitted with
  the bound stated:** safe iff the 256-slot preallocation is
  never exceeded inside a window; concurrent open handles are
  bounded by thread count (≤6 in the shipped census), two orders
  under the preallocation. No in-tree proof exists that no other
  subsystem opens a zip handle during a window; the bound makes
  that question moot unless the handle census changes by ~40×.
- U2 newlib errno/strerror thread-safety — not decidable from
  the engine tree; impact ceiling is garbled error text when two
  loads fail simultaneously. No action.
- U3 R3 goes live if `TIMER_PROFILING` is flipped — B35 does
  not flip it, and the mutex covers the calls regardless (§1.2).
- U4 field config could set `tex_iFiltering != 0` — mooted by
  fixing R7 outright.
- U5 the RecordDeferred fallback proof — tripwire added (A13).

**New bug class proposed for the registry:** shared static
scratch in a load-time prepare path raced by parallel load
workers (the B34 conviction's shape; R5/R6 are the same class in
the string/filename layer).

---

## 2. Discovery probe (load-bearing)

Adoption failure was unobservable from the console side in B34
(`disc=0` in all 738 samples, stream stayed broadcast, no way to
tell *nothing arrived* from *arrived and was ignored*). B35 makes
receipt itself the evidence:

- **Console:** `Sam3DSWitnessDiscPoll` now counts **every**
  received datagram (`Sam3DS_ulDiscRx`), and a small tag registry
  (8 slots) announces the first datagram of each distinct leading
  tag on a `W31DISC rx tag=<tag> len=<n> from=<ip>:<port>
  total=<count>` line — the first datagram ever always announces.
  `discrx=<total>` rides the periodic W31 line, so a zero reads
  as a number, not an absence. The drain was restructured:
  short datagrams (<8 B) are counted/tagged instead of breaking
  the drain, and the buffer is NUL-terminated at the received
  length for the ACK/MODE parsing in §7.
- **App** (`~/workspace/the-witness/app/`): `send_beacon` no
  longer swallows send errors. Failures are counted
  (`beacon_failures`, streak counter, `beacon_last_error`) and
  surfaced on the events queue — first failure immediately, then
  at most one report per 30 s with suppressed failures summarised
  — plus a `beacon_recovered` event on the first success after a
  reported streak; the header status line shows/clears a
  "Beacon: …" note. Wire format, cadence and destination are
  untouched. App selftest **107/107 PASS** (was 104/104), verified
  again from a fresh extraction of the rebuilt zip:
  `the-witness-app.zip`, 126,168 B (was 124,456), same 26
  entries. (Noted for the record, out of scope: `send_back()` and
  the listener thread have the same silent-swallow shape; only
  the beacon path was in the verdict's order.)

## 3. Screenshot colour probe

B34's frames were the real menu, geometrically correct, drowned
in dark green — R and B zero across ~94% of pixels, and the green
proven to be in the console's transfer output (app decode is
textbook; byte-swap is worse). The probe captures the **same
static menu three ways**, back-to-back on the shot thread, each
leaving as a normal W2SHOT frame (`reason=colourA/B/C`) and each
read by channel census on-console:

- **A (control):** current flags — PPF, `RAW_COPY(0)`,
  IN RGBA8 → OUT RGB565. The convicted configuration.
- **B:** `RAW_COPY(1)` + OUT RGBA8 + CPU convert.
- **C:** PPF (`RAW_COPY(0)`) + OUT RGBA8 + CPU convert.

A vs C isolates the RGB565 out-stage; B vs C isolates RAW_COPY;
all three green convicts the source surface. The census runs over
the half-res frame plus, for B/C, a per-byte-position nonzero
census over the raw RGBA8 staging (bytes 0..3, no interpretation
imposed). The probe arms at the sampler's first periodic-still
moment and is **not** suppressed by `mode=off` — it is a
diagnostic, not user frame traffic. Its 384,000 B RGBA8 staging
is shared with the SAMPLERCHK readback (both are shot-thread
serial, one-shot, kept).

## 4. SAMPLERCHK — exactly per `phase2/samplerchk-spec.md`

Four synthetic 256×256 RGBA8 textures, 6 levels, built **only**
through the production path (`ctr_GenerateTexture`,
`CTR_SetTexture` with `tpLocal` from `_tpGlobal[0]`,
`tp_bSingleMipmap=FALSE`, unit 0; `UploadTexture_CTR(...,
CTR_TF_RGBA8, FALSE)`): level 0 an 8×8-texel c1/c2 checkerboard,
levels 1–5 by the `(sum+2)/4` box cascade, then the deepest
level's central 4×4 texels overwritten with the authored Dᵢ.
Arming is lazy at the DEEPCHK first-bind site in `CTR_EmitState`
(first bind with ≥3 levels after game-on — the game-on edge is
`CTR_bWorldClipArmed`, set at the first `RenderScene`; menu binds
precede it and cannot arm). Execution happens at the next
`CTR_EndFrame` at the `CTR_OrientProbe` seam: build, verify the
staged deepest centre through the DEEPCHK readback mechanism
(≠ Dᵢ ⇒ that texture's verdict is VOID), draw four 4×4 quads
under ORIENT Q2's menu ortho with full [0,1]² UVs, and restore
the unit-0 bind on every exit (the B19 stale-bind fix). Readback
is request/execute-split: EndFrame only requests; the shot
thread executes only while no frame is open, with the B33
bounded 2 s wait; expiry reads NOREAD. Verdict tokens are the
spec's exact-match chain (DEEP / FOREIGN / FOREIGNAVG / AVG /
NONE / NOREAD / VOID); the ±2 near-miss clause is a
verdict-reader instruction and stays out of the build.

**Host-computed level-0 CRC32s** (standard IEEE CRC32, the
`CTR_OrientCRC32` algorithm; recorded here, not in code — the
gate checks the console's build lines against these):

| tex | crc |
|---|---|
| 0 | `5d0e23bf` |
| 1 | `18134b39` |
| 2 | `59aa0bff` |
| 3 | `91b31c6f` |

TEXARM stays `arm=0`; the synthetics keep natural maxLevel=5.

**Gate-caught defect in this code, fixed before shipping:** the
first Azahar deep-gate run read `staged_deep` = the cascade
average on all four synthetics (verdict VOID ×4), and DEEPCHK's
independent upload-time capture agreed — the authored overwrite
had never landed. Cause: the cascade loop ran one step too many
(`iSize>1` instead of `iSize>8`), writing a sixth 4×4 level 64 B
past the chain buffer and advancing the level-5 offset pointer
past the buffer with it, so the overwrite went into the heap
redzone. Fixed (loop stops at `iSize==16`, five steps exactly);
the re-run reads `staged_deep == expect_deep` on all four. The
shipped CIA is the fixed binary. The episode is also the
design working as intended: the staged verification exists
precisely to void a probe whose authored content did not reach
texture memory.

## 5. Vblank falsifier stamps — per `phase2/vblank-falsifier-spec.md` §§1–3

Appended to W31LIVE (append-only, both channels, every sample):

- `vbt=` / `vbb=` — `C3D_FrameCounter(0)` / `(1)`, read **live
  in the sampler** (the spec's hard prohibition: the sampler may
  call only `C3D_FrameCounter`; both counters verified against
  the toolchain sources — `renderqueue.c` returns
  `frameCounter[id]`, VBlank0 = top ⇒ id 0 is top, id 1 bottom).
- `gxpend=<n>/<max>` — pending GX commands from `gxCmdQueue_s`
  at `__C3D_Context`: pending = `numEntries − lastEntry`
  (u16 wrap-safe; field semantics verified in the toolchain's
  `gx.h`/`gxqueue.c` — `lastEntry` is "number of commands
  completed by GX"), max = `maxEntries`.
- `lsub=` — the last GPU-submit class, from a new cell field
  stamped inside `CTR_GxSubmit`, which gains a class argument:
  `disp` (CTR_EndFrame's submit), `upl` (UploadTexture_CTR's
  per-mip submit, the patch-38 WP_UPLOAD site), `draw` (all
  other sites), `-` initially.

## 6. In-tick falsifier stamps — per `phase2/intick-falsifier-spec.md`

Waypoints **23–30** (`TK_ENT` 23, `TK_EXIT` 24, `TK_NET` 25,
`TK_PAA` 26, `TK_UPLOAD` 27, `TK_READ` 28, `TK_WORLD` 29,
`TK_SND` 30) join the witness stamp namespace. Like
LOADING_HOOK they update the any-layer newest stamp and the ring
but never touch `iEngWaypoint`/`tmEngMs`. `TK_PAA`, `TK_UPLOAD`
and `TK_READ` stamp on **entry** (the spec's deliberate
deviation: an over-long step is named while it is happening).

Sites: TK_ENT/TK_EXIT bracket the `GameMainLoop()` call inside
DoGame's `GM_NONE` branch (the call, not the interior — interior
early returns are covered by construction); TK_NET in
`CNetworkLibrary::MainLoop` after the session block, before
`Server_Update`; TK_WORLD immediately before MainLoop's last
`ses_tmLastUpdated` store; TK_PAA at `CPlayer::DoAutoActions`
entry in **both** Player.cpp trees (both compile into the
combined build — the flavour selects data, not code); TK_UPLOAD
at `UploadTexture_CTR` entry for a texture's first completed
upload (new `bTkFirstCounted` bit on the CTR texture object,
zeroed at creation); TK_READ via an RAII scope timer over the
whole `CTFileStream::Read_t` body (every exit path; the spec's
grain — the call body is what is priced); first-think counting
at the actual dispatch point, `CSessionState::HandleTimers`
popping a due timer and sending `ETimer`, gated by a new
`en_bSam3dsFirstThink` bit on `CRationalEntity` (initialised in
the constructor; copies copy it; save/load re-counts, the honest
reading for a fresh session); TK_SND one-shot at GameMP
Game.cpp's `_pSound->UpdateSounds()`, armed when the load
bracket closes. (The spec's alternate SeriousSam.cpp site was
acquitted during implementation: that UpdateSounds call is
inside RenderQuitScreen's loop — quit screen only.)

The ledger folds into the witness cell at TK_EXIT
(`tkwp/tkms/upb/upby/upms/rdb/rdm/ent/tkmax` join W31LIVE;
`tkms` is the cumulative `ulTkMs`, same meaning as W31TK's), and
any tick ≥2000 ms emits the **W31TK release line** at TK_EXIT,
before the TK_EXIT stamp, so the line precedes the sampler's
next W31 in both channels. All accumulation is gated on the one
volatile in-tick flag; outside a tick the instruments cost one
volatile read. Everything compiles out under
`SAM3DS_WITNESS=0` via the house empty-definition pattern.

**Placement deviation, recorded:** spec §3.2 puts the working
registers beside DoGame in SeriousSam.cpp; they live
witness-owned in Gfx_CTR.cpp instead, because the funnels
(upload, read, think, auto-actions) sit in four other TUs that
cannot see SeriousSam.cpp statics. The registers are still
written only on the main thread; the SeriousSam.cpp call sites
pass the chain indices in as parameters, read via the existing
`Sam3DSChainState`.

## 7. W2VID console video sender — per LIVE-VIEW-DESIGN §5 + protocol §7

(Spec defect noted at the top: `w2vid-sender-spec.md` does not
exist; §5's budgets are the operative spec and were treated as a
hard gate.)

- **B1 (memory):** exactly two one-time `linearAlloc`s of
  48,000 B — the retained ACKed base and the last-sent picture —
  never freed, never grown; ≤256 B of state. The delta gather
  reuses the stills sender's pre-existing frame buffer: **video
  adds exactly 96,000 B.** Zero per-frame allocation.
- **B2 (frame loop):** zero work in the frame loop. Capture,
  downscale, diff, encode and send all run on the shot thread
  under the existing request discipline. Per-capture cost is
  measured (`vidms=` joins SHOTSTAT, emitted every 12 video
  frames and on keyframes); the rate ladder is enforced from the
  rolling average: >3 ms ⇒ 5→2 Hz, then 1 Hz, then stills-only;
  10 Hz only while the average is ≤1.5 ms. A capture request
  finding a frame open drops.
- **B3:** drop-don't-block everywhere; a park still pre-empts
  video; no locks are shared with the frame loop. Park episodes
  suspend video; it resumes on the next keyframe after the
  episode.
- **B5 (transport):** the novelty is exactly the one bound
  socket, one non-blocking `recvfrom` per sampler wake, one
  `sockaddr_in`, one timestamp.
- **Wire:** fixed 200×120 RGB565; 120 tiles of 20×10 px
  (400 B/tile, row-major). `W2VID` header via the normal Emit
  (both channels); `W2VCHUNK` payloads socket-only, ≤1372 B,
  in-order. Keyframe = all 120 tiles at live entry, on base
  mismatch, and at least every 2 s. Deltas are an exact
  per-tile `memcmp` against the **retained ACKed base**, with
  the 120-bit tile map as 30 hex chars — so a refused or lost
  tile re-enters the next delta by construction.
- **ACK discipline** (matched to the receiver's actual
  semantics in `app/wvideo.py` — only complete frames advance
  its base): an ACK naming the last-sent frame pointer-swaps
  the two 48 KB buffers so it becomes the base; an ACK naming
  the current base is a no-op; an ACK naming anything else
  means the picture is not held and forces a keyframe next
  (bounded, self-healing).
- **Control:** DiscPoll additionally parses (tag-checked against
  our own tag) `W2ACK frame=<id> [key=1]` and `W2MODE
  mode=<stills|live|off> [rate=<hz>]`. The mode is a hint:
  gates, beacon and the ladder outrank it. Video runs only
  while mode=live **and** a unicast target is adopted; while
  broadcast, stills mode with 4 ms pacing regardless of the ask.
  Default cadence 5 Hz. `mode=off` suppresses periodic stills
  and video; park stills still go (the money shot outranks the
  hint).

---

## Gate results (Azahar, as far as it goes — hardware is the receipt)

- **Load gate (`--mode load`): PASS.** Full TFE Hatshepsut load
  completed: PARLOAD items **201 and 202 both print `load end`**
  (the item-1 receipt the gate can give), 263 `load end` lines
  total, `LOAD state done / game on` after ~225 s of polling.
- **Deep gate (`--mode load`, deep variant, fixed binary):**
  WORLDCLIP armed in-world; SAMPLERCHK built all four
  synthetics with CRCs **exactly matching the host-computed
  values in §4**, `armed … build=OK`, `staged_deep ==
  expect_deep` on all four, verdict **NOREAD ×4** — the
  readback's bounded 2 s wait expired because Azahar's frames
  run ~12 s there, so the shot thread never sees a closed
  frame inside the budget. That is the designed emulator
  outcome; the sampler's answer itself is hardware's to give.
  (The first deep run, on the pre-fix binary, caught the §4
  cascade defect — VOID ×4 — and is retained in
  `phase2/build35/gate-deep/`.)
- **In-tick falsifier, first firing (load gate):** `W31TK
  dur=11622 last=29 chain=0->0 paa=0 upb=3 upby=768 upm=6
  rdb=4207940 rdm=2014 rdmax=2/679520 ent=0 tkms=11624` — an
  11.6 s tick whose last interior waypoint was TK_WORLD, with
  2,014 ms of the tick spent inside file reads (4.2 MB). The
  ledger works end-to-end.
- **Vblank stamps live (load gate):** `vbt=`/`vbb=` advancing
  in step, `gxpend=6/32`-style values, `lsub=draw` — format and
  plumbing verified.
- **Colour probe (load gate):** all three variants captured and
  sent (`reason=colourA/B/C`) with their `W31COLOUR` census
  lines — but the census is all-zero in Azahar, including the
  raw RGBA8 byte-position census (the alpha byte position too),
  i.e. the emulator's transfer returned a zero-filled staging.
  Mechanism verified; the colour reading itself is hardware's.
- **Discovery probe (load gate):** `discrx=0` throughout —
  correct in the emulator (no Witness app exists on its
  network), and it reads as a number, as designed.
- **TSE gate (`--mode tsenew`): PASS.** `S5 first-tick` reached
  after ~135 s of polling (t=161031 ms), the B24 FILTER lines
  present, and **zero CLASS77 lines** in the TSE log — the
  class-77 gate holds on the combined build.
