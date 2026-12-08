# SERIOUS SAM — B41 SOURCE AUDIT: THE B40 SELECTOR PARK

**Lane:** B41 prep (patch 48). **Input:** phase2/hardware-verdict-build40.md
+ the B40 tree as shipped (phase2/build40/Sources) + citro3d/libctru
source (~/workspace/toolchain/src/). **Question:** what wedged B40 on
hardware between the TSFIX receipt and the first presented frame?

---

## 1. The span, mapped line by line

The TSFIX receipt is the last statement of `CGfxLibrary::InitDriver_CTR`
(Gfx_CTR.cpp). From there to the first presented frame, execution runs:

1. `SetCurrentViewport_CTR` (Gfx_CTR.cpp:5040): `CTR_BeginFrame()` →
   `CTR_OpenFrame(TRUE)` → arm 0 (CTR_iF4Arm initialises 0) →
   `CTR_OpenFrameFlags(SYNCDRAW)` → `C3D_FrameBegin(C3D_FRAME_SYNCDRAW)`.
2. Back up through StartNewMode into `Init()` (SeriousSam.cpp:1047).
3. The B37 M3 block: 3× logo `SetAsCurrent(0,TRUE)`, the
   "M3 logos pre-uploaded" print, `Sam3DSMenuPreUpload()`,
   `Sam3DSLcdPreUpload()`.
4. HideSplashScreen → StartNextDemo → the "SAM3DS F1 init-return" print.
5. SubMain's loop: pump → PUMP_DONE stamp → housekeeping stamps →
   `TouchKB_Frame()` (first call prints "SAM3DS TOUCHKB init") →
   DoGame → first frame.

**Log evidence (build40.log, 727 lines):** the TSFIX receipt is line
727. NONE of the downstream prints exist — no "M3 logos pre-uploaded",
no "F1 init-return", no "TOUCHKB init", no "menus started"; the
TOUCHKB grep count for the whole log is **0**. Sampler: wp frozen at
UPLOAD (the TSFIX reload's last upload stamp), seq frozen at 435,
engframes=0, gxpend pinned 1/32, vblanks advancing ~60/s, 444.8 s.

## 2. The KEYS-pill arbitration — ACQUITTED as the park seat

The verdict ranked the arbitration prime suspect on a disjunction:
"it either never ran or ran and wedged without printing." The code
resolves the disjunction:

- `TouchKB_Frame` has exactly **one call site** (SeriousSam.cpp:2175,
  inside SubMain's loop). Its first entry executes an unconditional
  `CPrintF("SAM3DS TOUCHKB init: ...")`. Zero TOUCHKB lines in the
  log ⇒ **TouchKB_Frame was never entered** ⇒ the arbitration block
  (`hidScanInput`/`hidKeysDown`/`strcmp`/`TouchKB_SetActive`) never
  executed. Code that never ran cannot wedge the process. The main
  loop itself was never reached (no PUMP_DONE/HK stamps ever fired;
  seq froze inside init).
- Read on its own terms, the block also contains no wedge mechanism:
  no loop, no wait, no blocking call; `hidScanInput`/`hidKeysDown`
  are non-blocking shared-state reads (the GameSelect3DS /
  NetricsaHID3DS pattern). `TouchKB_HitTestToggle` is now a constant
  FALSE and `TK_TouchDown`'s removed tab branch is a pure predicate —
  both reachable only from TouchKB_Frame anyway.
- One real, non-wedge concern is recorded for a future input audit:
  TouchKB's per-frame `hidScanInput()` consumes the SELECT edge
  before SDL's own pump scan (hidKeysDown is edge-since-last-scan),
  so once the loop IS running, SELECT's edge is visible to this
  block and potentially invisible downstream. Behavioural, not a
  park; not touched in B41 (the brief: arbitration path otherwise
  untouched).

**Verdict's prime suspect: acquitted by non-execution.** The B40
instrumentation gap is real but located one span earlier than the
verdict could see: the un-stamped span is init's tail, not the loop.

## 3. The wait census of the span — exactly one unbounded wait

Every wait reachable between the TSFIX print and the first frame:

| Wait | Bound | Evidence |
|---|---|---|
| Staging-ring fence `CTR_StageSyncBounded` | 500 ms, prints RINGFENCE TIMEOUT on expiry | no RINGFENCE lines in log — not the seat |
| F4 arm-1 fence in `CTR_OpenFrame` | 250 ms | not taken at begin #1 (arm initialises 0) |
| `UploadTexture_CTR` (M3 logos / pre-uploads) | none — `C3D_TexLoadImage` is a CPU memcpy, zero GX entries; budget force-cycles ride the begin/end machinery | — |
| DRAIN A/B queue wait (wrapper) | 500 ms, marker-gated | marker absent on Nate's card — never ran |
| `C3D_FrameSync()` inside the first begin | waits for both screens' vblank counters | **acquitted by the sampler**: vbt/vbb advanced ~60/s for the whole park |
| **`C3Di_WaitAndClearQueue(-1)` inside the first `C3D_FrameBegin(SYNCDRAW)`** | **UNBOUNDED** | **the seat (below)** |

### The mechanism, source-verified end to end

- citro3d `C3D_FrameBegin` (renderqueue.c:163): SYNCDRAW →
  `C3D_FrameSync()`, then `C3Di_WaitAndClearQueue(-1)` →
  `gxCmdQueueWait(queue, -1)`.
- libctru `gxCmdQueueWait` (gxqueue.c): `while (isRunning)
  gspWaitForAnyEvent();` — no timeout at -1. `isRunning` clears
  only in `gxCmdQueueInterrupt`, when `lastEntry` reaches
  `numEntries`; **each non-filtered GSP completion event increments
  `lastEntry` by exactly 1**. (This is the M2 mechanism of
  phase2/m2-mechanism-research.md, re-verified here against the
  pinned sources.)
- Lose ONE completion event (M2 channel L1: an event lost in/at the
  52-slot shared GSP event ring under burst pressure) and
  `lastEntry` stops at `numEntries − 1` **forever**: nothing further
  is in flight, no further event can arrive for this queue run, and
  the counter has no other writer. The wait loop keeps consuming
  vblank events (which are filtered out of the accounting) — so
  vblank counters advance, the process looks alive, and the wait
  never returns.
- **Sampler fit is exact:** gxpend = numEntries − lastEntry pinned
  at **1/32** for 444.8 s (one entry uncompleted, forever); wp=UPLOAD
  (the BEGINFRAME stamp is written only after a successful begin);
  no "beginframe-false" recovery print (that print fires only on a
  FALSE return from C3D_FrameBegin — this call never returned);
  engframes=0.
- **Why this begin, this build:** it is the session's first queue
  wait, standing behind the largest pre-frame submission burst the
  port has ever queued: the frontend census binds, the 77-texture
  TSFIX reload (new in B38 — B36, which passed this begin on
  hardware, had no reload), and the witness colour probe's two
  `C3D_SyncDisplayTransfer` queue entries at gfx-init (the
  display-transfer class the B35 research already named as M2
  poison). Per-event loss is stochastic; burst size is the exposure.
  B37–B39 never ran on hardware, so B40 was the first build to roll
  these dice on the console. Azahar's GSP emulation delivers every
  event — this class is invisible to the gate by construction
  (emulator-divergence.md: event-delivery/race spans are never gate
  claims).
- **The port's own defect** is configurational, not citro3d's: the
  session's most burst-exposed begin is the one begin set up as an
  unbounded SYNCDRAW wait (F4 arm starts at 0; the bounded
  fence+NONBLOCK path exists in the same function and is not used
  until ~begin 900).

**CONVICTION: the B40 park is M2 (GX queue completion-count loss)
at the session's first `C3D_FrameBegin(SYNCDRAW)`, inside
`gxCmdQueueWait(-1)`, one completion short (gxpend 1/32) behind the
init burst.** The logo SetAsCurrent sub-span after the begin is
acquitted as the seat by the wait census (it contains no unbounded
wait; had the begin returned, the "M3 logos" print follows three
small uploads later).

## 4. The B41 fix (landed with this audit)

In `CTR_OpenFrame` (Gfx_CTR.cpp), while no funnel begin has yet
succeeded (`CTR_ctF4FunnelBegins==0`) and the begin is a clearing
begin:

1. **Bounded settle poll** of `CTR_GxQueuePending` (≤250 ms, two
   consecutive zero reads — the tree's own C1a semantics, ungated:
   a game fix, not an instrument).
2. Settled → the normal path. The SYNCDRAW wait inside is then over
   a provably empty queue and returns immediately; the convicted
   configuration (unbounded wait over a burst-loaded queue) no
   longer exists at this seat.
3. Not settled → a named print (pend/max) and the begin opens via
   `CTR_OpenFrameFlags(NONBLOCK)`: `WaitAndClearQueue(0)` succeeds
   if arriving completions have healed the accounting, else returns
   FALSE and the frame stays closed — the B19 contract already
   documented in CTR_OpenFrameFlags. `CTR_BeginFrame` returns
   **without entering the unbounded wait**; every subsequent begin
   re-takes this gate while the funnel count is 0, so the unbounded
   wait is unreachable until a begin has succeeded on a settled
   queue.
4. No queue surgery: calling `gxCmdQueueStop`/`gxCmdQueueClear`
   from engine code was considered and rejected —
   `gxCmdQueueClear` svcBreaks if the queue is still marked
   running, and Stop's teardown itself completes only on a future
   completion event, the very thing that was lost.

Arm scheduling after the first successful begin is untouched (the
F4 experiment and B35's in-menu park class are unchanged subjects).
Residual risk, stated plainly: if the accounting never heals, B41
runs alive-but-frameless on the top screen (bottom UI, logs and the
HOME exit path intact) instead of parking silently — and its prints
name the pend count in the first second. Either way the next
verdict reads the outcome from the stream; the 444-second silent
park cannot recur at this seat.

## 4b. Addendum — the B39 split verdict (landed mid-lane)

phase2/hardware-verdict-build39-split.md: **B39 parked identically
on hardware** — engine log 727 lines ending on the same TSFIX
receipt, sampler frozen at stamp 435, frames=0 draws=0 across 88
samples, ~435 s dwell, gxpend pinned 1/32. B39 carries TSFIX, the
registry raise, the frontend census and the colour probe, but
**not** B40's KEYS arbitration and **not** the SHDCHK gating fix.
Consequences, all consistent with §2–§3 above:

- The arbitration and the SHDCHK gating are **acquitted as a
  set** by direct experiment (not only by the non-execution proof
  of §2, which stands independently).
- The seat is convicted to **carried code** in the post-TSFIX
  span — the span this audit mapped. Two builds, two bursts, the
  same frozen stamp (435), the same pinned gxpend (1/32): the
  M2-at-first-begin conviction in §3 is the only mechanism in the
  span that fits both runs, and B39's run removes the last
  alternative suspect class (B40's own delta).

## 5. Instrumentation landed (the B40 gap must not repeat)

New witness waypoints (Witness_CTR.h; cell+ring layer by design —
the init span has no engine session to narrate, and ARB subdivides
HK_MENUGATE→HK_TOUCHKB without disturbing the engine layer):

- **34 BEGINFRAME_IN** — entry of `CTR_OpenFrameFlags`, every begin
  (BEGINFRAME/6 remains the completion stamp; a park inside a begin
  now reads wp=BEGINFRAME_IN instead of a stale UPLOAD).
- **35 INIT_VIEWPORT** — `SetCurrentViewport_CTR`'s init branch,
  after InitDriver_CTR returns, before the first `CTR_BeginFrame`.
- **36 INIT_POSTMODE** — `Init()`, immediately after StartNewMode
  returns.
- **37 INIT_M3DONE** — after `Sam3DSMenuPreUpload` +
  `Sam3DSLcdPreUpload`.
- **38/39 ARB_IN / ARB_OUT** — bracketing the TouchKB arbitration
  block itself (the B40 change that left zero trace now stamps its
  own span every frame).

CPrintF brackets (console fflushes per line): INITSPAN prints at
the viewport begin call/return (with inframe=), at Init() post-mode,
at the M3 block's entry / after menu pre-upload / after LCD
pre-upload, and at SubMain loop entry. A repeat park anywhere in
the span names its exact line from the log + the Witness stream
alone.
