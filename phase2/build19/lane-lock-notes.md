# Build 19 — lane LOCK notes (staging-ring hard-lock fix)

Scope honoured: ONLY `Sources/Engine/Graphics/Gfx_wrapper_CTR.cpp` was
edited. Pristine copy snapshotted BEFORE editing at
`phase2/build19/pristine/lock/Gfx_wrapper_CTR.cpp`
(md5 78f732b3a236d7f275d080c70d5955cb, matches pre-edit file).
No build-number strings changed (all new lines keep the `B18` prefix;
banner/patch renumbering is convergence's job).

## What changed (all in Gfx_wrapper_CTR.cpp)

1. **New bounded-sync block, lines ~540–642** (inserted directly after
   the ring-state declarations, before `CTR_STAGE_BYTES`):
   - State: `CTR_ctStageSyncs`, `CTR_ctStageSyncTimeouts`,
     `CTR_ulStageSyncLastMs`, `CTR_bStageSyncInFlight`,
     `CTR_ullStageSyncEnterTick`; deadline macro
     `CTR_RING_SYNC_TIMEOUT_MS 500`.
   - `CTR_StageSyncBounded()` — the replacement sync (see mechanism).
   - Ring-state accessors for the heartbeat (item 3 below).
2. **`CTR_StageAlloc` rewind site (~line 674):** `C3D_FrameSync()` →
   `CTR_StageSyncBounded()`. Everything else identical (note, then
   `CTR_slStageOff = 0`, then oversize check).
3. **`CTR_StageEnsure` rewind site (~line 712):** same replacement.
   Everything else identical.

Non-timeout path behaviour is unchanged: same order (sync → note →
rewind), same rewind telemetry string, and the bounded sync waits on
exactly the same completion condition the old call waited on (below).
Only difference: return can lag the event by up to the 1 ms poll
interval, and a sync that would have hung now returns at 500 ms.

## The bounded-wait mechanism chosen, and why

Investigated what this tree's citro3d actually does by disassembling
`/opt/devkitpro/libctru/lib/libcitro3d.a` (`renderqueue.o`):

- `C3D_FrameSync()` snapshots citro3d's private `frameCounter[0..1]`
  and loops on `gspWaitForAnyEvent()` until either counter changes.
  The counters are incremented by citro3d's `onVBlank0`/`onVBlank1`
  GSP event callbacks (registered in `C3Di_RenderQueueInit`), which
  are dispatched on libctru's GSP event thread — independent of the
  main thread. FrameSync does NOT wait on the GX queue directly.
- The counters are readable via the **public** `C3D_FrameCounter(int
  id)` (`c3d/renderqueue.h:29`, returns `frameCounter[id]`).

So a true same-thread bounded wait exists, no watchdog thread and no
fake timeout needed: `CTR_StageSyncBounded()` snapshots
`C3D_FrameCounter(0/1)`, then polls them with
`svcSleepThread(1 ms)` between polls until either changes (success —
the identical condition FrameSync blocks on) or
`svcGetSystemTick()` shows 500 ms elapsed (timeout). No blocking call
is ever entered, so the timeout genuinely fires. Polling was chosen
over `svcWaitSynchronization` on `*gspGetSessionHandle()`: that handle
is already waited on by libctru's GSP event thread, and a second
waiter could race its event dispatch. The tick→ms conversion
(`tick*1000ULL/SYSCLOCK_ARM11`, `3ds/os.h`) is the same idiom the
Build 19 load-timer lane already uses in `Engine/Base/Memory.cpp`.

Deadline rationale: a healthy FrameSync returns at the next vblank
(≤ ~17 ms). 500 ms ≈ 30 missed vblanks — unambiguous stall, still a
sub-second hitch after recovery.

## Telemetry added

- **Pre-sync entry marker** (throttled exactly like the rewind note:
  first 8 + every 64th):
  `SAM3DS B18 RINGSYNC #<seq> enter off=<CTR_slStageOff> total=<CTR_slStageTotal> rewinds=<CTR_ctStageRewinds> cmdbuf=<off>/<size>`
  printed BEFORE the wait. A frozen tail now shows the entered sync
  with no rewind line after it.
- **cmdbuf fill** is read directly as `CTR_GxBudgetCheck`
  (Gfx_CTR.cpp) reads it: the libctru public globals
  `gpuCmdBufOffset`/`gpuCmdBufSize` (`3ds/gpu/gpu.h`, pulled in via
  Gfx_CTR.h's `<3ds.h>`) — accessible from the wrapper, no new extern
  needed. `-1/-1` when `gpuCmdBufSize==0` (no buffer bound).
- **Timeout line** (unthrottled, once per timeout):
  `SAM3DS B18 RINGSYNC TIMEOUT #<seq> after <ms>ms off=… total=… rewinds=… cmdbuf=… timeouts=<n> -- forcing frame cycle`

## Recovery on timeout

Mirrors `CTR_GxBudgetCheck`'s force-cycle pattern (Gfx_CTR.cpp):
`C3D_FrameEnd(0); CTR_bInFrame = FALSE; CTR_BeginFrame();`, guarded
by `CTR_bInFrame` (no frame open → nothing to cycle, just proceed
with the rewind). Deviations convergence should know about:

- `CTR_OpenFrame` is static to Gfx_CTR.cpp, so the Begin half uses
  the public `CTR_BeginFrame()`. Same `CTR_OpenFrame` underneath,
  but with `bClear=TRUE` (repaint clear) where the budget cycle's
  private Begin passes FALSE. Accepted: recovery is once per stall;
  a clear is cosmetic, a hang is not. If convergence wants the
  no-clear variant, add a public no-clear rebegin helper in
  Gfx_CTR.cpp and swap the call.
- After a timeout recovery, `CTR_OpenFrame` has already run
  `CTR_ResetStaging()`, so the following `CTR_StageNoteRewind()`
  prints `staged=0` on that one line (non-timeout lines unchanged).
- No recursion: neither `C3D_FrameEnd` nor `CTR_BeginFrame` /
  `CTR_ResetStaging` allocates from the ring.

## What convergence must wire

1. **Header declarations** — add to `Gfx_CTR.h` (this lane's file
   domain forbade touching it; the definitions are already in
   Gfx_wrapper_CTR.cpp at ~lines 634–641):

   ```c
   /* Build 19: staging-ring / ring-sync state for the heartbeat
    * (defined in Gfx_wrapper_CTR.cpp). */
   INDEX  CTR_StageRewindCount(void);
   size_t CTR_StageOffsetNow(void);
   size_t CTR_StageTotalStaged(void);
   INDEX  CTR_StageSyncCount(void);
   INDEX  CTR_StageSyncTimeoutCount(void);
   ULONG  CTR_StageSyncLastMs(void);
   BOOL   CTR_StageSyncInFlight(void);
   u64    CTR_StageSyncEnterTick(void);
   ```

2. **Heartbeat** (in `CTR_EndFrame`, Gfx_CTR.cpp — the `SAM3DS HB`
   line): append ring fields per verdict Build 19 item 1(ii), e.g.
   `ringoff=%d ringtotal=%d rewinds=%d syncs=%d synclastms=%d synctimeouts=%d`,
   from the getters above. `CTR_StageSyncInFlight()` +
   `CTR_StageSyncEnterTick()` let a heartbeat (or a future watchdog
   lane) detect "currently parked in sync #N for X ms" live.

## Residual risks / not touched

- **Recovery's own wait:** `CTR_BeginFrame()` → `CTR_OpenFrame` uses
  `C3D_FrameBegin(C3D_FRAME_SYNCDRAW)`, whose SYNCDRAW branch waits
  on the same vblank counters (unbounded, inside citro3d). If the
  GPU stall also stops vblank counter advance (e.g. GSP event thread
  dead), the recovery could park inside FrameBegin instead of the
  rewind sync. It would still be an improvement in evidence (last
  line = RINGSYNC TIMEOUT, waiter moved), and FrameBegin is the
  cycle the codebase already trusted 46,077 times in Build 18 — but
  if Build 19 hardware shows a lock with a TIMEOUT line as the tail,
  the next step is a NONBLOCK begin helper in Gfx_CTR.cpp
  (`C3D_FrameBegin(C3D_FRAME_NONBLOCK)` + `C3D_FrameDrawOn`), which
  is convergence/Gfx_CTR.cpp territory, not this lane's.
- **Why the GPU stopped in Build 18 remains unconvicted** (verdict
  Q4 hypotheses a/b/c all still live). This lane bounds the wait and
  preserves the evidence; the timeout line's cmdbuf fill + ring state
  is the discriminator for the next verdict.
- **Other unbounded `C3D_FrameSync()` sites deliberately NOT
  touched** (outside the rewind path, outside this lane's mandate):
  `ctr_Finish()` (~line 510 pre-edit), the patch-10/F2 first-frame
  syncs in the draw path (~891) and upload path (~1598). They are
  one-shot/first-frame only, but they are the same defect class —
  convergence may want them routed through a bounded variant later.
- Not compile-verified against the full engine TU in this lane (no
  build dir present); the new block was stub-compiled clean
  (`g++ -fsyntax-only`) and every external symbol it uses
  (`C3D_FrameCounter`, `svcGetSystemTick`, `svcSleepThread`,
  `SYSCLOCK_ARM11`, `gpuCmdBufOffset/Size`, `CTR_BeginFrame`,
  `CTR_bInFrame`) is declared through Gfx_CTR.h's existing
  `<3ds.h>`/`<citro3d.h>` includes. Convergence's build is the check.
