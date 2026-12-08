# Patch 43 — Serious Sam Build 36 (v1.36.0)

Built exactly to `phase2/b36-brief.md`. The brief's §1 spend list and §2
HELD register govern; every spend below either landed (with its receipt
site) or is named in §3 in the brief's own terms. Gates in §4. Evidence:
`phase2/build36/gate-evidence/` (load-gate TFE engine log, TSE-gate TSE
engine + witness logs).

## 1. Spends landed

**M1 — the M2 decisive test kit.** In `Gfx_CTR.cpp`'s sampler park path:
(a) on park classification (engine dwell ≥ 2 s, once per episode) the
sampler submits ONE minimal counted-class GX command (a 32-byte DMA
entry built by hand — `GX_RequestDma` routes through the immediate
submitter, so the entry is constructed manually) via `gxCmdQueueAdd` +
`gxCmdQueueRun` on the raw queue; (b) the stuck slot's 32 bytes
(`entries[lastEntry]`: type byte + args) are dumped in the same line;
(c) the shot thread's wait-site word + transfer count ride the line;
(d) `cur/num/last` are read with a consistency flag. Output:
`W31PARK probe=kick pend=%d->%d slotidx=%d type=%d args=… cur=%d num=%d
last=%d ok=%d shotsite=%d shotxfers=%d outcome=%s`.

**M2 — the watchdog re-kick.** The M1 probe doubles as the recovery:
one probe per park episode, never a loop. Follow-up lines classify the
episode (`outcome=healed` on the next live edge; `paid-but-parked` /
`no-complete` if still parked 1 s later). The channel-specific
permanent fix is designed on B36's own reading, per the brief — not
pre-built.

**M3 — frontend pre-upload.** After `InitializeMenus()` in
SeriousSam.cpp Init: the three engine logos via
`CTextureData::SetAsCurrent(0, TRUE)`, plus `Sam3DSMenuPreUpload()`
(Menu.cpp: 4 font textures via `fd_ptdTextureData`, pointer, 2 menu
logo halves — gate line `n=7`) and `Sam3DSLcdPreUpload()` (Game.cpp:
Background6, pointer, grid — `n=3` in TFE; the 5 TSE-only objects are
`#ifndef FIRST_ENCOUNTER`-guarded). All inside the menu stage, before
the first presented menu frame.

**M4 — uploads stop booking the GX budget.** The per-level
`CTR_GxSubmit(1, CTR_GXSUB_UPL)` in `UploadTexture_CTR` is removed:
`C3D_TexLoadImage` into linear memory submits zero GX entries (the
fact the function's own Build 8 comment already recorded), yet the
booking manufactured the menu burst's force-cycles. Receipt: zero
`gx-budget reset` lines across all three gate loads.

**M5 — per-frame first-bind backstop.** In-game (world clip armed),
a texture's first full upload is budgeted: one texture or 512 KB of
chain per frame (`C3D_FrameCounter` key); overflow uploads level 0
only and defers the rest of the chain to `CTR_ProcessDeferredUploads()`
at `CTR_EndFrame`. Deferral list full ⇒ upload runs in full — the
backstop shapes bursts, never loses a texture. Frontend uploads are
exempt (M3 owns that population).

**M6 — burst pricing.** `UPLOADTIMER` printed at the menu mark;
`waitms=` (force-cycle wait) and `draws=`/`staged=` since-begin added
to the gx-budget reset line; flushed CPrintF lines per window counted
at the Console.cpp funnel and printed as PHASE2 `loglines=`. (§8.5
print-sampling not spent as policy — per-line flush is the logs'
crash-safety property.)

**C0 — D0 desk test (child lane, before any capture code).** Verdict,
quoted from `phase2/build36/c0-desk-test.md`: **G1 is SEATED in its
field-cycle form and KILLED in its literal word-rotation form.** The
winning transform is the 5/6/5 field cycle `(R′,G′,B′) = (stored G>>1,
(stored B<<1)|(stored B>>4), stored R)` — decoded stored (R,G,B) ≈ true
(B,R,G) — restoring a legible menu from B34 frame 8's own bytes (dark
red background (2,0,0)₅₆₅ on 74.3% of pixels, white text exact, logo
band R-strongest on 98.1%). Literal ROTL-5 fails (green speckle on
20.0% of pixels). The recovered word stream was verified exact:
re-expansion reproduces the packet PNG pixel-for-pixel (0 mismatches
of 24,000). B34's quoted dominant G values were a ×4 scale artefact.

**C1 — colour probe redesigned.** (a) No shot-thread transfer into a
distressed queue: SAMPLERCHK and the colour arms now require
`Sam3DSShotQueueSettled()` (gxpend == 0 on two polls 50 ms apart
inside budget) in addition to the frame-closed wait; the safe
transfer's unbounded pre-drain is never entered against a
non-drained queue. (b) Funnel stamps: every shot-thread transfer
prints `W31XF class=%s pend=%d->%d xfers=%d`. (c) SHOTSTAT restored
at park time (`W31SHOTSTAT park … shotsite=… shotxfers=…`).
(d) The RAW_COPY arm is REMOVED, not retried.

**C2 — replacement arms.** B′: present-identical flags capture
(PPF, IN RGBA8 → OUT RGBA8) with per-byte-position census
(`bytenz=`) + CPU conversion. B″: known-answer raw copy — arm B's
exact call shape vs `C3D_SyncTextureCopy` with explicit size, one-shot
(`W31COLOURK rawcopy_match=… texcopy_match=…`); nothing depends on
it. B‴: authored colour bars (pure R/G/B, white, gold (255,180,0),
dark warm (128,8,8)) drawn through the production target via the
wrapper (`CTR_ColourBarsArm/Probe/Drawn/Release`, SAMPLERCHK
pattern), captured under arm-A flags and B′ flags back-to-back,
censused per patch (`W31COLOURB arm=%s patch=%d mean=(…) expect=(…)`)
against the research's prediction table — the table is also what
separates C0's field-cycle winner from its swap-RG runner-up (the
gold patch).

**C3 — sender end-state.** Stills and W2VID now share one capture
primitive (`Sam3DSWitnessCaptureTopRGBA8`): capture PPF RGBA8→RGBA8
with present-identical flags, convert to RGB565 on the CPU on the
shot thread (`Sam3DSConvertCapture565`). The RGB565-out PPF stage is
never used by the witness path again. Video budget unchanged (≤96,000
B, no new buffers).

**L1 — STREAMTIMER at every LOADTIMER mark.** `Sam3DSLoadMark` now
also prints the stream stats and the inflate split at every mark.

**L2 — obtain split.** New TU `Engine/Base/ObtainSplit.{h,cpp}`
(PLATFORM_3DS only), exactly per `load-obtain-split-spec.md`: RAII
guard on every `CStock_TYPE::Obtain_t` exit incl. exception unwind;
routes hit / create / ensure-claim / ensure-wait / ensure-cycle /
ensure-ensure-create via the branch taken; ensure sub-classification
via a measure-only side channel in `Sam3DSParEnsureLoaded`
({claim, wait, cycle, gone} + asleep ticks); kind via overload
resolution on the stock TU's TYPE (nine serial kinds + other);
file attribution to the innermost frame only via the four hooks
(`Open_t`, UNZIPReadBlock's thread-keyed inflate/read split,
loose `Read_t` ≥ 4 KB, `Sam3DSUploadTicks()` beside
Sam3DSPrintUploadStats). Output: `sub=pass2-obtain` lines after the
`pass2-read` line + `L2DECIDE` figures + summary flags.
**Platform correction recorded:** devkitARM/newlib has no TLS
runtime (the engine's THREADLOCAL is a plain global), so the guard
stack, the unzip split counters and the ensure channel are keyed by
libctru thread handle in fixed tables — a shared stack would have
corrupted under the three load threads. Gate readings (two Azahar
loads): complete=1, foreign=0, overflow=0, clock_reads 9,846 /
25,202 (the >300,000 invalidation line is far away);
`L2DECIDE D_ms=13563/13020 F_ms=13595/13081 CW_ms=0 S_child_ms=0
branch=0`. **Anomaly, named:** the summary's `failed=` count (203 in
load 1; 3,834 in load 3) equals events destroyed while an exception
was in flight through the window — concentrated in texture-create
events nested inside model/class loads whose throws the
preload/entity machinery handles. Failed events still credit their
cells; reconciliation holds. The count is reported, not hidden.

**L3 — preload claim-share cuts.** (a) Dependency-first claim order:
pending items are stable-partitioned textures-before-models after
phase-1 registration (alias indices remapped), so a model claimed
early no longer stalls its loader on textures not yet loaded.
(b) Drain-while-waiting: both wait loops in `Sam3DSParEnsureLoaded`
run a readahead fill (`ParRATryAdvance`) before sleeping. Gate
PARLOAD split: byworkers=94 / bymain=92 (window 1) — recorded as the
baseline the hardware run re-reads.

**L4 — precache fix, branch selected by the gate delta: O3a.**
Evidence: the obtain split proves pass 2 already creates the asset
population (root creates 13.6 s of the window), so O3b's premise
(the dictionary lacks the precache set) is not what the numbers
show; the precache segment still cost dt=16,011 ms (Azahar) walking
every entity. `CWorld::PrecacheEntities_t` is now memoized per
entity class: first entity of each class precaches, repeats skip.
Gate receipt: `L4 precache memo classes=42 skipped=1543
entities=1585`. (Azahar's precache dt did not drop proportionally —
16.0 s → 18.7 s across runs — because the per-entity progress-hook
render dominates in the emulator; the memo's receipt is the skip
count, and the hardware ladder is the arbiter.)

**L5 — O2 delegation: NOT built — the condition did not fire.**
L2DECIDE branch=0 on both gate loads (D ≈ 13.0–13.6 s < 25 s;
S_child = 0). Per the brief, L5 is HELD to B37 and re-evaluated on
the hardware figures (the rule reads the lower of Azahar/hardware;
Azahar's D is already below the line, so hardware cannot fire it
either unless its CW structure differs — the B37 brief re-reads
this from B36's hardware log).

**I1 — inflate hygiene + counter split.** BUF_SIZE 1,024 → 128 KB
(single definition, CZipHandle); both inflate calls in
UNZIPReadBlock_t now Z_NO_FLUSH with progress-aware Z_BUF_ERROR
normalisation; counter split (decode / refill / lock-wait) printed
by `Sam3DSPrintInflateSplit` at every LOADTIMER mark (gate:
decode 8,936 / refill 38,084 / lockwait 1 ms at state-done —
refill, the compressed-input fread, is the larger half under
Azahar's SD emulation; the hardware split is the one that steers
B37). Dummy-seek census attached to the audit: all 4 callers pass
slStart=0; the discard loop is unreachable from current callers
and costs nothing on the hot path.

**I2 — modern zlib.** Vendored 1.1.3 replaced file-for-file by
pristine **1.3.1** (official madler/zlib GitHub release, SHA-256
9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23);
infblock/infcodes/infutil deleted, crc32.c added, `gzguts.h` carried
as header only (Z_SOLO not defined in this tree; no gz*.c compiled).
**Gate: full-corpus host byte-identity — PASS** (TFE 1_00c.gro 2,146
+ 8 TSE archives 4,173 = 6,319 deflated members, 872,133,860 bytes,
old vs in-tree decoder byte-identical, every CRC matching its
archive). Harness: `phase2/build36/zlib-gate/`.

**I3 — zip_csLock removal.** The written audit
(`phase2/build36/i3-race-audit.md`) enumerates all 11 sites:
Clear / UNZIPOpen_t / UNZIPReadBlock_t verdicted PER-HANDLE,
Compression Pack/Unpack PER-CALL (stack-local streams), **zero
UNVERDICTED**. Implementation: per-handle `LightLock zh_lockSelf`
(handle constructor), RAII guard in ReadBlock, both Compression
acquisitions deleted. The lock object/externs remain defined but
are acquired nowhere on a zip read or compression path. The B21
handle-table guard (a different lock) is untouched; readahead
published-buffer refcounts verified in scope (immutable after
publish, refcount under _lockRA for lookup/retain only).

**G79 — MAPOBTAIN class-79 closure: LANDED, with a root fix the
first gate run forced.** One-shot `ObtainMapData()` on the first
`LoadingHook_t` call of a load, before the REFRESHTIME throttle
return (bracket `SAM3DS B36 MAPOBTAIN site=hook root=<tfe|tse>`,
once per session). Gate run 1 returned ok=0 with zero MAPICON
lines: the stock `ObtainMapData` loads BOTH encounters' sets in
one try, and the SE set's first `SetData_t` (Book.tex — ships only
in TSE's SE1_00.gro) throws at Open_t on a TFE root, aborting the
FE set too. (B27's "dataless, no exception" finding holds for
files that resolve late; a file absent from every mounted archive
throws.) Fix in Map.cpp: per-set try isolation, then — when run 2
showed the set-level try still swallowed the census — **per-icon
isolation** (`Sam3DSSetIconData`, CTFILENAME reproduced exactly via
the EFNM constructor). Final gate receipts: **TFE: ok=1 + exactly
18 MAPICON missing lines** (Book + Level00–11 + PathDot + 4
backgrounds); **TSE: ok=1 + exactly 19** (the FE set). RenderMap's
draw half is untouched and not folded in. Registry: class 79's
closure wording is this receipt.

**P1 — frame pricing.** PHASE2 line on the heartbeat cadence:
begin-wait total/count (WAIT timer bracketed at the first-Lock
C3D_FrameBegin), true GX submits (CTR_GxSubmit is the only booking
funnel after M4), staged bytes, `C3D_GetDrawingTime()` /
`GetProcessingTime()`, frame-time histogram p50/p95/p99, heap
high-water, mixer-ms (prints the written finding `mixer=unmeasured`
— the mixer carries no ms accumulator in this tree), TouchKB cycle
timing rides the existing fbtimo path, credit-on-push in
CTR_TracePush, RS sub-counters (PTI_RS_*) windowed via
`Sam3DSGetRSProfileMs`. Per-core busy prints no invented number
(written finding in the code: libctru exposes no per-core tick
counter; trace states + sampler core reads serve it).
**Correction from gate run 1:** the histogram sampler originally
lived inside the 300-frame heartbeat block and printed −1
percentiles; it now samples every EndFrame from a file-scope ring
(gate-verified: hist=9/14/18 in TSE play, t = ms since first
sample).

**P2 — fence M4 stamps.** The gx-budget reset line now carries
draws-since-begin and staged-since-begin (snapshots taken at frame
begin).

**F1 — walk cheap wins.** Colour staging in ctr_DrawElements:
divides by 255.0f → multiplies by (1.0f/255.0f) on all four
channels. Pre-walk fusion: RSRemoveDummyPolygons +
RSCheckLayersUpToDate are one pass (each kept polygon gets its
layer check in the linking iteration; the fused pass bills
PTI_RS_REMOVEDUMMY). RSBinToGroups is NOT fused — it relinks the
list into groups and can remove polygons via the mip-factor path;
the patch names this rather than pretending a three-way fusion.

**F4 — async-begin A/B.** `CTR_OpenFrame` alternates arms every
900 engine begins: arm 0 SYNCDRAW (control), arm 1 NONBLOCK —
**paired with the lifetime condition**: before a NONBLOCK open, a
bounded gxCmdQueueWait (250 ms) fence drains the queue so the
single-buffered staging ring is never rewound under in-flight
work; if the NONBLOCK open is refused it falls through to
SYNCDRAW. `F4AB` lines log each switch; M1/M2 falsifier stamps
live in both arms. NOT default-on: the A/B is the build's
experiment, read from PHASE2 `f4arm=`/`f4wait=` totals. Gate:
arm 0 readings collected (beginwait 517 ms / 300 in the TFE menu
window; f4wait arm0 2,737 ms cumulative in the long TFE session);
arm 1 never engaged inside the gate sessions' length — the
hardware session is the A/B's first full reading.

**S1 — save/config atomicity.** `CTFileStream::Create_t` on
PLATFORM_3DS now writes `<target>.tmp`; `Close()` fflushes,
fsyncs (the return is logged once — `SAM3DS B36 S1 fsync rc=…` —
the stub finding is recorded from the run, not assumed), then
rotates generations: target → `.bak`, tmp → target, with restore
on failure. `Open_t` falls back to `.bak` when the target won't
open. This one funnel covers saves, the settings cluster,
PersistentSymbols and player/control files. lastgame.ini gets
the same dance open-coded in GameSelect3DS.cpp (raw stdio site),
reader falls back to `.bak`. **The save-at-load call is deleted**:
`LoadPlayersAndControls` no longer calls
`SavePlayersAndControls()` (16 truncate-at-open writes on a pure
read path). Registry: class 58's cell updates when the hardware
run exercises a save cycle.

**U1 — bottom UI rebuilt as a bottom-ui-kit instantiation.**
CTR_DrawBottomLoading rebuilt to the kit contract: gold wordmark
+ build tag (from SAM3DS_BUILD_NUMBER) header, accent rule,
headline = stage description, counts row at fixed slots (FILES/
ENTITIES honest `—` when invalid, TEX from the upload counter,
TIME), bar x16..272 y128 h10 with right-aligned percent, black
status strip y216..240 as the only always-on element with the
witness-liveness dot (G4) + status line; redraw-on-change with
100 ms coalescing. Gate screenshot confirms the layout in-menu.
**Grep gate:** the UI added zero C3D_FrameBegin/FrameEnd/
FrameSync/gxCmdQueueWait sites. The build's one new wait site is
F4's fence, inside the frame-open path itself — a brief-mandated
F4 element, not a UI site; recorded here so the gate's arithmetic
is auditable (Gfx_CTR.cpp site lines 15 → 19 across B35→B36 =
2 comment lines + the F4 fence + 1 PHASE2 comment; wrapper
unchanged at 11).

**R1 — class 75 fix.** Three parts, all in SeriousSam.cpp:
(1) keyboard-path swallow — a raw Escape keydown arriving with
the NETRICSA-exit swallow marker armed and fresh (≤ 2 s) is
consumed and disarms the marker (B23 covered the JoyMenuEvent
path only); (2) the DoMenu throw catch now also calls
StopMenus(FALSE) and clears bMenuActive — the throw used to
leave the latch set with rendering off, which is the B22 green
photo held permanently; (3) a latch watchdog in the view branch:
bMenuActive && !bMenuRendering for 120 consecutive frames
in-game with the computer off clears the latch and logs.

**R2 — class 47 fix.** Verified by grep at build time: the only
socInit/socExit in the tree are the witness client's pair in
Gfx_CTR.cpp. The boot log now says so out loud (`SAM3DS B36 R2
soc: witness client is the port's single socInit/socExit owner`
+ `socInit rc=… owned=…`).

**W1 — pacer clamp + GAT note.** LimitFrameRate's sleep is
clamped to [0, 100] ms (one line). `ctr_Finish` carries the
GAT-refactor comment: a full GPU completion wait whose callers
genuinely need the completed frame; no park has ever been
charged to it; do not change it without a falsifier reading.

**T1 — TSE parity regression watch.** The `Witness_CTR.h`
doc comment now names both cfg paths (the B34 code fix's other
half). Gate tell: the TSE session wrote its engine log and
witness log under `sdmc:/sam3ds-tse/` and its witness cfg was
read from that root — Defect-1 tell negative.

## 2. Version

SAM3DS_BUILD_NUMBER 36 in Sam3DSBuild.h (single source) →
makerom −ver 1600. **TMD parse-back from the shipped CIA: title
0x00040000053A1300, version 1.36.0, 1 content.** dtors check OK.

## 3. Not landed — named in the brief's own terms

- **F2 — texture units on: NOT LANDED.** Enabling units > 0
  changes the vertex format (a second texcoord set in CTRVtx)
  and the shader attribute layout, and its gate is a
  per-blend-class visual A/B against single-texture output.
  Landing it unproven would have put the build's M2/colour
  receipts at risk for a walk-cost item; the honest sequence is
  F2 as B37's headline with its A/B earned on the bench first.
  `gl_ctTextureUnits` still reports 1.
- **F3 — persistent static-brush geometry: NOT LANDED.** Its
  invalidation surface (per-polygon/sector cached blocks vs
  dynamic brush state) needs the same bench-first treatment,
  and the HELD register's own logic ties the geometry work
  behind F2's numbers. Named for B37 behind F2.
- **L5 — O2 delegation: HELD by its own gate** (see §1, L5).
- Everything in the brief's §2 HELD register stayed held: O5;
  O6 cache + D1 staging (Nate's sign-off); mix-rate trial + I-4
  (#42); sys_iRAMPhys truthful-stub fix; SAMPLERCHK follow-through
  (carries unchanged + the C1 settle gate; token still owed);
  in-tick fix (falsifier carries unchanged; no W31TK pair yet);
  W2 phase 2; W5; W7; C-stick treatment; B2/B3 decoders;
  discovery console side (durable fix is app-side); W2VID
  broadcast degraded mode; Witness app frame-content census;
  class 44; class 27 / class 80 readings; the 24-class UNKNOWN
  desk-audit queue.

## 4. Gates (brief §3)

1. **I2 corpus byte-diff: PASS** (6,319 members, byte-identical).
2. **I3 race audit: PASS** (zero UNVERDICTED rows).
3. **Load gate: PASS** — full TFE load in Azahar, the B34 pair
   (items 173/174 in this dictionary — the brief's 201/202 were
   B34's numbering of the same two models) both `load end`;
   L2 validation reconciliation holds; L4 branch chosen from
   the gate delta and recorded (O3a); L5's condition did not
   fire (branch=0), recorded.
4. **Menu gate: PASS with the brief's own caveat** — menu
   reached, soaked past the engframes≈25 window, zero
   gx-budget reset lines, frontend population pre-uploaded
   inside the menu bracket (M3 lines precede the menu mark);
   the gate could not reproduce B35's park, so the pass is
   necessary, not sufficient — the park's answer ships in the
   build (M1/M2).
5. **U1 grep gate: PASS** for the UI (see §1 U1 for the full
   arithmetic).
6. **F2 blend A/B: NOT RUN** — F2 did not land (§3).
7. **TSE gate: PASS** — first tick, zero CLASS77, Defect-1
   tell negative, MAPOBTAIN 19-line receipt. (Gate-driving
   note: the stock script's D-down tap missed the selector
   twice under Azahar; the passing run used a variant script
   with the highlight supplied by a pre-seeded lastgame.ini —
   a gate-harness workaround, no port change.)
8. **SAMPLERCHK gate: NOT ARMED in Azahar** — no app on the
   receiver port in gate runs; the designed NOREAD-equivalent
   (settle-gate skip with a named line) is the build's
   behaviour. Anything else would have been a finding; there
   was nothing else. The token remains a hardware receipt.
9. **Version stamp: PASS** — single source, TMD parse-back
   v1.36.0 verified (§2).

## 5. Registry hygiene

- Class 79: closure wording = the G79 receipt above (both
  flavours, exact counts).
- Class 77's stale scoreboard cell: the TSE gate cell should
  read "zero CLASS77 in B36 gate; first tick reached" — the
  registry file itself is updated by the programme-support
  lane, not by this patch.
- Class 58: S1 landed (§1); its cell updates when a hardware
  save cycle exercises the rotation.
- Class 75 / 47: fixes landed (R1/R2); verdicts ride B36's
  hardware run.
- Class 85 (shared static scratch): the M5 backstop's
  deferred-upload table and the obtain-split's thread-keyed
  contexts were both written against it (no shared mutable
  scratch in a parallel path without a lock or a key).
