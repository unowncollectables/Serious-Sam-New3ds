# Patch 32 — Build 25: class 78 round 2 (watchdog episodes + frame-event ring), the cross-port staging audit (mid-frame rewind fence CONVICTED + fixed), readahead depth

Scope source: `phase2/hardware-verdict-build24.md` §9 items 1–3.
Class 77 is FIXED on hardware (B24 verdict §2); the class-78 flood
is now the port's blocker — it took BOTH B24 runs (TFE after the
skip-drain, TSE in early play with no drain/computer antecedent).
Frozen identity v1.25.0 (makerom `-ver 1424`), title
0x00040000053A1300 / CTR-P-SAM19, 178 MB profile. Log file renamed
build24.log → build25.log (SeriousSam.cpp `_strLogFile`,
BootMark3DS.cpp death-log paths).

## Item 1a — Class 78 instruments: episodes, last-stall, frame-event ring

B24's watchdog caught a different, recovering stall (the ~6.4 s
first-view hitch) in both runs and never narrated either terminal
flood. The B24 code shows why, in two parts (both now fixed):

- **The watched counter was poisonable.** The watchdog watched
  `CTR_ctFramesEnded`, which the GX-budget force-cycle ALSO
  increments (it ends a citro3d frame and books it in the same
  counter). During a flood the budget path keeps resetting —
  each reset advanced the watched counter and re-armed the
  watchdog's clock, while no ENGINE frame (SwapBuffers →
  CTR_EndFrame) ever completed. The stall the watchdog exists to
  name was invisible to it by construction.
- **The latch logged no close.** `bStallReported` re-armed only
  on a counter change between checks, and nothing printed when a
  stall ended, so a recovered stall and a terminal one read
  alike, and whether the terminal stall ever tripped the latch
  was undecidable from the log (verdict §3, readings (a)/(b)).

B25 (`Engine/Graphics/Gfx_CTR.cpp`, seam in `Gfx_CTR.h`):

- **Engine-only counter.** `CTR_ctEngineFramesEnded` increments
  solely in `CTR_EndFrame`. The watchdog watches it; the budget
  path never touches it.
- **Episode OPEN/CLOSE logging.** OPEN (>2 s without an engine
  endframe): the B24 state payload (draws, cmdbuf, GX queue
  depth, ring state, fence counters, frontend describe hook —
  mode/menu/computer/console + PAA trail, drains, invokes),
  followed by the frame-event dump. CLOSE (engine counter next
  advances): duration + the frame counts at resumption.
  `CTR_iWatchdogLastStallMs` records the last closed episode.
- **Heartbeat carries last-stall state** (verdict §9.1(b)):
  `engframes=`, `wdlast=` (last closed episode ms, −1 = none),
  `wdopen=` appended to the SAM3DS HB line.
- **Frame-event ring.** 48 entries × {ms timestamp, kind, a, b},
  noted (never logged) at: engine ENDFRAME (a=engframes,
  b=draws), BUDGETCYCLE (a=gxsub), FRAMESPLIT (a=cmdbuf offset),
  RINGREWIND (a=lifetime staged total), STAGEFENCE (a=1 fenced /
  0 forced, b=wait ms). On episode OPEN the watchdog dumps the
  last 24 as `SAM3DS B25 FEVT age=…` lines, then a summary naming
  the most recent completion event (ENDFRAME or BUDGETCYCLE), its
  age, and the waiting primitive in words: *the wait since is for
  the engine's next SwapBuffers -> CTR_EndFrame*. A flood tail
  now narrates its own run-up even if the process is killed
  before any close line.

## Item 1b — The cross-port staging audit (standing sweep rule)

JK's cheat-sheet audit (`jedi-knight-3ds-port/phase2/
cheatsheet-quake3ds-audit.md`) convicted a geometry-staging
lifetime race in JK's GL layer: ONE vertex buffer + ONE index
buffer **rewritten from offset 0 by every draw**, justified by a
comment claiming citro3d consumes the arrays synchronously at
draw time. citro3d's `C3D_DrawElements` writes only register
commands (the buffer's physical address goes into
GPUREG_INDEXBUFFER_CONFIG); the GPU fetches the bytes when the
command EXECUTES, arbitrarily later. JK's fix: append ring +
fence on wrap. The sweep rule sends that conviction here: audit
Sam's frontend staging (the RINGSYNC ring, Gfx_wrapper_CTR.cpp)
line by line against the same class. Sam's draw path has the
same fetch shape as JK's — `BufInfo_Add(pBuf, pvStage, …)` hands
the GPU the ring's own addresses, so ring bytes are fetched at
list execution, not at submission.

### Audit table

| # | Reuse channel | Who writes / who rewinds | Fence before reuse | Verdict |
|---|---|---|---|---|
| 1 | Per-draw rewrite (JK's door) | Draws stage via `CTR_StageAlloc` (offset-advancing append); a draw's vertex+index pair is reserved combined by `CTR_StageEnsure` (patch 17) so no rewind lands mid-pair | n/a — no per-draw overwrite exists | **ACQUITTED** — Sam appends; JK rewrote from 0 per draw |
| 2 | Frame-begin rewind | `CTR_ResetStaging` (offset=0) runs in `CTR_OpenFrameFlags` after a successful `C3D_FrameBegin` | `C3D_FrameBegin(SYNCDRAW)` = `C3D_FrameSync` (vblank counters) **+ `C3Di_WaitAndClearQueue(-1)`** — `gxCmdQueueWait` until the GX queue drains (citro3d renderqueue.c:158–172): every previously submitted list has EXECUTED | **ACQUITTED** — genuinely fenced; the queue drain, not the vblank, is the load-bearing half |
| 3 | Budget force-cycle rewind | `CTR_GxBudgetCheck` force-cycle: `C3D_FrameEnd` + `CTR_OpenFrame` → same FrameBegin path as #2 | same queue drain as #2 | **ACQUITTED** |
| 4 | **Mid-frame rewind** (`CTR_StageAlloc` full, `CTR_StageEnsure`) | offset=0 **inside an open frame**; the bytes overwritten are referenced by (a) pending cmdbuf commands not yet submitted (they fetch at execution — post-rewind data is what they will read, deterministically wrong) and (b) in-flight lists already submitted by `C3D_FrameSplit` (75% cmdbuf valve) or a budget cycle | `CTR_StageSyncBounded` polled **citro3d's vblank frame counters** for any change (500 ms). The counters are bumped by the VBlank0/VBlank1 GSP callbacks ONLY (renderqueue.c:31–44): a change proves a display refresh ticked. It does not consult the GX queue at all | **CONVICTED** — the JK class (staging memory rewritten while the GPU may still fetch it), entered through the rewind door; the fence is category-wrong |
| 5 | Sync-timeout recovery rewind | On poll timeout: force FrameEnd + NONBLOCK reopen, rewind proceeds **either way** (B19/B24 code) | NONBLOCK begin = `WaitAndClearQueue(0)`: returns FALSE instead of waiting when the queue is busy; on FALSE the frame stays closed and the rewind STILL proceeds | **CONVICTED** (subsumed by #4) — reuse with no fence at all on this arm |
| 6 | Bottom-screen UI buffer (`CTR_pBUIVtx`) | Rewritten per `CTR_DrawBottomLoading`/BUI call inside the shared frame | none | Same shape, **benign semantics, not fixed**: single-purpose status surface; last-writer-wins is the desired behaviour for a progress bar/keyboard, and all draws in the frame are the same surface. Recorded so it isn't rediscovered as the world ring |

### The fix (channel 4/5): a real fence at the rewind

`CTR_StageSyncBounded` keeps its name, call sites, counters and
500 ms budget; what it WAITS ON changes (Gfx_wrapper_CTR.cpp):

1. `C3D_FrameSplit(0)` submits every pending cmdbuf command —
   after this, all lists that can reference the ring are in the
   GX queue (no-op when nothing is pending).
2. `gxCmdQueueWait(&__C3D_Context queue, 500 ms)` — libctru's
   own bounded queue-drain wait (gxqueue.c: `gxCmdQueueWait`
   waits while the queue is running; entries retire on the GPU's
   command-finish interrupts, batched ≤3 in flight). TRUE =
   every submitted list has executed → the rewind is **fenced**
   (counted; FEVT note a=1).
3. Timeout → **forced**: the B24 recovery runs verbatim (force
   FrameEnd + NONBLOCK reopen), the rewind proceeds unfenced as
   every B24 rewind did, counted in `fenceforced=` and logged
   `RINGFENCE TIMEOUT … rewind UNFENCED` (FEVT note a=0). Never
   worse than B24; the log now separates the two populations.

Entry markers are retagged `SAM3DS B25 RINGFENCE #N enter …` and
carry `gxq=`; the heartbeat's `syncs=/synclastms=/synctimeouts=`
fields now describe fence attempts / last wait / timeouts.

### What this does and does not claim about the flood

The conviction is about the staging discipline, proven from
citro3d/libctru source — the same standard as JK's. It does NOT
by itself convict the race as the flood's prime mover: the
verdict's ranked mechanism #1 (a busy-wait render sub-state in
the session-opening phase, waiting on a condition that needs
frame completion) remains the instruments' question, and Item
1a is what answers it. What the fix changes in the flood regime:
mid-frame rewinds are no longer rare accidents but the flood's
steady state (8 MB cycles, tens of MB staged) — each one was
"fenced" by an irrelevant vblank. Now each rewind either waits
for real GPU completion (if the GPU is retiring work, the ring
stops being recycled under it and the split/budget machinery can
drain) or stalls AT the fence with the queue depth printed,
500 ms at a time. Either way the next flood log is decidable:
FEVT + RINGFENCE lines name the wait, and `fenceforced=` says
whether any rewind went unfenced.

## Item 2 — Readahead depth: lookahead 12 → 48

Verdict §5: the B24 bracket fix engaged (32 MB ceiling in all
four windows, oomskips/shrinks 0) and changed nothing material —
residency peaked at 2.0–4.3 MB because the **12-item lookahead**,
not the byte bracket, bounds the working set. Hit rates stayed
in B23's family (23–32%).

- `PAR_RA_LOOKAHEAD` 12 → **48**; `PAR_RA_MAXBUFFERS` 24 → **48**
  (one buffer slot per published entry); `SAM3DS_RA_MAXSLOTS`
  32 → **64** (Unzip.cpp; ~33 KB static) so the slot table never
  binds before the buffer cap.
- **Residency arithmetic** (also in the code comment): B24's
  observed mean inflated entry ≈ 0.36 MB (peakbytes 4,343,418
  over the 12-deep window) → 48 items project to **~17 MB peak
  residency**, inside the 32 MB bracket with ~45% headroom. The
  byte bracket remains the hard bound (`Sam3DSRAHasRoom` /
  publish refusal + the OOM cap-halving), so oversize windows
  degrade to whatever fits — bytes become the binding
  constraint, the shape the verdict asked for.
- Gate measurement (below) re-reads preload-textures against
  B22's 101,186 ms TFE hardware baseline and B24's gate terms.

## Item 3 — Card hygiene only

The TEXARM A/B photo pair of the Hatshepsut vista folds into
the B25 card in passing (both B24 runs flooded before it could
be flipped; DEEPCHK has closed the memory-content leg 38/38, so
the arm flip is class 42's remaining separator). No code change.

## Files touched
- Sources/Engine/Graphics/Gfx_CTR.cpp (engine endframe counter,
  watchdog episodes + frame-event ring + dump, FEVT notes at
  endframe/budget/split, heartbeat wd fields)
- Sources/Engine/Graphics/Gfx_CTR.h (FEVT kinds + note/watchdog/
  fence accessor declarations)
- Sources/Engine/Graphics/Gfx_wrapper_CTR.cpp (queue-drain fence
  replacing the vblank poll; fence/forced counters + accessors;
  RINGFENCE lines; FEVT notes at fence/rewind)
- Sources/Engine/Base/ParallelPreload.cpp (PAR_RA_LOOKAHEAD 48,
  PAR_RA_MAXBUFFERS 48, arithmetic comment)
- Sources/Engine/Base/Unzip.cpp (SAM3DS_RA_MAXSLOTS 64)
- Sources/SeriousSam/SeriousSam.cpp, Sources/SeriousSam/
  BootMark3DS.cpp (log renamed build25.log)
- phase2/build25/azahar-gate.sh (B25 paths/ROM/log name)
- phase2/build25/packaging/{build-cia-build25.sh,
  sam3ds-build25-178.rsf} (version 1424 = 1.25.0)
- builds/test-card-build25.md

## Gate results (Azahar, Dec 5, 2026)

Environment note: the first attempt died on the known
cross-crew window contention pattern (X BadWindow) compounded
by two local setup faults — a relative `--out` (the launcher's
stdout redirect resolves after a `cd`, so Azahar never started
and the gate latched onto a foreign window) and the script's
qt-config seed path (`$HOME/user/...`) not existing on this
host. Rerun clean on display :97 with an absolute `--out` and
the user config pre-seeded from `~/.config/azahar-emu/`.

- **load (TFE)**: selector → menu → New Game → **"LOAD state
  done / game on" reached** (~315 s of polling). Evidence:
  `phase2/build25/gate-load/evidence-20261205-185413/`.
  - preload-textures **dt=13,973 ms** (emulator-relative; the
    hardware yardsticks stand at B22 101,186 ms / B24
    125,039 ms — the card's stopwatch is the decisive
    re-measure; no B24 `load`-mode gate exists to pair this
    against, B24's crew gated tsenew only).
  - **Depth engaged**: the TFE load window's RA stats read
    `peakbuffers=48` (the new cap, reached) with
    **peakbytes=12,264,200** — vs B24 hardware's 4,343,418 B
    peak at depth 12 — fills=76, hits=75. Residency stays
    inside the 32 MB bracket as projected.
  - **Fences live, none forced**: repeated `RINGFENCE #N
    enter` lines during the menu phase (gxq 0–4/32 at entry),
    **zero RINGFENCE TIMEOUTs** in the run; heartbeat shows
    the new fields (`engframes=` tracking `frame=` 2 behind,
    `wdlast=-1 wdopen=0` — no stall episode in gate
    conditions, as expected: the gate never floods).
  - The script's exit code was 1 despite the pass: its tail
    loop returns the `[ -f engine-tse.log ]` test's status in
    a TFE-only mode. Artifact, not a failure.
- **tsenew (TSE)**: **"S5 first-tick" seen** (~195 s) — TSE
  New Game → filter pass → first tick in the B25 binary;
  class 77 holds (build-time dtors check also OK). Zero fence
  timeouts. Evidence:
  `phase2/build25/gate-tsenew/evidence-20261205-190301/`.
- **TMD parse-back** on the shipped CIA: title
  0x00040000053A1300, version raw 1424 → **1.25.0**, issuer
  Root-CA00000003-CP0000000b, 1 content. CIA md5
  32563624ddd18734c4615e4d0d1c3969 (4,036,032 B).
