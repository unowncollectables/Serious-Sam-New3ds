# SERIOUS SAM — GX queue-accounting recovery: design (Build 42)

**Input:** Build 41 hardware logs (`build41.log` 3,537 lines, `build41-witness.log` 1,485 lines), the B41 source audit, `m2-mechanism-research.md`, and the verbatim citro3d/libctru sources (`gxqueue.c`, `gx.c`, `renderqueue.c`; `gspgpu.c` and citro3d `texture.c`/`framebuffer.c` read from upstream master for the two call paths the package did not include).
**Status:** designed and implemented in `build42/Sources` (patch 49). **Not compiled, not Azahar-gated, not run on hardware** from this lane (no devkitARM here).

## 1. Chosen route: (a) recovery — pay the missing count

**What B41 settled.** The first-begin gate caught `pend=1/32` after 250 ms, init completed, and the count never moved again (2,176 refusals, `gxpend=1/32` in every sample, `engframes=0`). Nothing in a frameless menu generates a GSP event, so nothing ever pays the shortfall. Refusing to wait is not recovery.

**Why not (b) prevention.** The B41 evidence does not name the lost event's submitter. The witness colour probe reads `pend=0->0` after *both* transfers (`W31XF class=colourA/colourB`), i.e. both probe transfers retired and counted; the next sample, 4.7 s later, is already `gxq=1/32`. The only queue-adjacent work in that window is the TSFIX reload, and `C3D_TexLoadImage` on a linear (non-VRAM) texture is a `memcpy` (citro3d `texture.c`: `if (!addrIsVRAM(out)) memcpy(...) else C3D_SyncTextureCopy(...)`), with textures created `onVram=false`. So (b) would remove a suspect without proving it was the culprit, and "make the loss less likely" is exactly what B41 already showed is not a fix. (b)'s cheap half (retire the second submitter during init) is **deliberately not in this build**, so that B42's result stays attributable to the recovery alone.

## 2. Mechanism, against the library source

1. `gxCmdQueueInterrupt` (gxqueue.c) is the **only writer** of `lastEntry` besides `gxCmdQueueClear`. For any event not in {PSC1, VBlank0, VBlank1} *while `isRunning`* it does `lastEntry++`; at `lastEntry == numEntries` it sets `isRunning=false` and fires the finish callback. If `!isRunning` the event is **dropped, not banked** (first line).
2. The stuck state is `numEntries=1, lastEntry=0, curEntry=1, isRunning=true` (cur==num follows from pend=1 and the 3-wide dispatch window; the entry was submitted, its count never arrived).
3. **Why the obvious fix is dead:** `gxCmdQueueAdd` only dispatches (`gxCmdQueueDoCommands`) when `queue==curQueue && isActive && !isRunning`; with `isRunning` true it just does `numEntries++`. `gxCmdQueueRun` begins `if (isRunning) return;`. Dispatch otherwise happens only from `Interrupt` — which is the missing event. So an extra entry *added through the queue* is never submitted. This is a **defect in the B35 park-probe kick** (`Sam3DSWitnessParkProbe`: `gxCmdQueueAdd` + `gxCmdQueueRun`): even if armed it could never have paid the count. (It never armed in B41: `engdwell` peaked at 1,606 ms < its 2,000 ms trigger; the log has no `W31PARK`.)
4. **The fix:** submit one genuine counted-class command **around the queue**, via `gspSubmitGxCommand` (gspgpu.c) — the same lock-free ldrex/strex multi-producer submit that `DoCommands` itself calls. A 32-byte type-0 DMA completes with a DMA event; the GSP event thread (`gspEventThreadMain`) pops it and calls `gxCmdQueueInterrupt` *before* signalling waiters, so `lastEntry` becomes 1 == `numEntries`, `isRunning=false`, `onQueueFinish` runs (`inFrame` false → no Stop/Clear; `needSwap*` false at init → no swap), and the next `C3D_FrameBegin`'s `WaitAndClearQueue` returns immediately.
5. **No queue surgery.** This addresses both audit rejections without overruling them: (i) `gxCmdQueueClear` svcBreak-on-running is never called by us; (ii) Stop's teardown needing a future completion is exactly the event we now *cause*. We never touch libctru's statics — we feed the accounting the one input it is waiting for.

## 3. Safety argument

- **In-flight GPU work cannot be corrupted:** the heal runs only while **no frame has ever opened** (`CTR_ctF4FunnelBegins==0`, gated in `CTR_OpenFrame`), only when `pend==1 && cur==num`, and only after the triple `(cur,num,last)` read is identical across 750 ms. The DMA copies 32 B of private linear scratch to other private scratch; it touches no framebuffer, texture, or command-list memory.
- **Late original event:** if the "lost" event was merely very late, it can only arrive (a) before the heal — then pend would not be stable at 1, heal aborts; or (b) after — `isRunning` already false → dropped. The residual hazard is a late event landing *inside the next run* (counted against a new entry → premature drain → `FrameBegin` clears under a running GPU). Probability is negligible after ≥1 s of proven silence (B41 saw 9 minutes without it) and it has a named falsifier (§4, F3).
- **Deadlock:** no lock is taken; the poll loops are bounded (3×250 ms stability, ≤250 ms result, ≤3 attempts, ≥1 s apart). If the heal fails the path degrades to exactly B41's behaviour (NONBLOCK, frame closed, bottom UI alive, HOME works).
- **Relocating the park:** the gate remains the only place an unbounded wait could be reached before the first successful begin; after heal the SYNCDRAW wait runs over a provably empty queue. Later parks (B35 class, in-menu) are **not** claimed fixed; the heal is first-begin only.
- **Cause-agnostic:** it pays the count whether the stuck command's event was lost in the ring, filtered (PSC1-only fill), or the submit was dropped (`gspSubmitGxCommand` returns -2 at ≥15 module slots, which `DoCommands` ignores).

## 4. Named falsifiers (all read from `build42.log`)

- **F1 — design wrong:** `SAM3DS B42 HEAL result ... pend=1->1 ... (no-event)` after a 250 ms wait — a counted DMA event did not reach `gxCmdQueueInterrupt`; the loss is not in the counter (module/ring hang, or event thread not running). Falsifies "the accounting is the whole disease."
- **F2 — heals but frames still never present:** `HEAL ... pend=1->0 (healed)` followed by `FIRSTBEGIN ... not settled` again or `engframes=0` in the sampler: the first begin was not the only blocker.
- **F3 — overshoot:** `pend` reads a huge value (u16 wrap, `65535`) or `HEAL result ... (other)`: the original event was late and double-counted. Stop; the design needs the GSP-register idle check (3dbrew PSC0/PPF/P3D busy bits) before paying.
- **F4 — recurrence:** a later `gxpend=1/32` with `engframes>0` frozen: loss recurs per-burst; the heal must move into the general begin gate.
- **Free diagnostic riding along:** `HEAL attempt` prints the stuck entry's `type` (0 DMA, 1 cmdlist, 2 fill, 3 display transfer, 4 texcopy) and args — it names which command lost its completion, the one fact the B41 evidence could not give.

## 5. Change list (one build) — knowledge-spend form

**Spends:** B41 hardware verdict (pend=1 permanent, init completes), source audit §3 (seat) and §4 (rejection reasons, honoured), `m2-mechanism-research.md` (count-not-completion accounting), gxqueue.c/gspgpu.c reading above, `emulator-divergence.md` (Azahar delivers every event: gate can prove only the boot span, never the heal).

**Changes (2 files):**
1. `Gfx_CTR.cpp`: `CTR_GxPayLostCount()` + one condition in the `CTR_OpenFrame` first-begin gate (`!settled && !(heal && settled)`).
2. `Sam3DSBuild.h`: build number 42 (packaging copied/renamed).

**Deliberately not touched:** colour-probe resequencing (keeps attribution clean), the B35 park-probe's broken kick (documented, left off), F2/F3/E1 held register, the world "fetch-span" question, arm scheduling after the first begin, any instrumentation beyond the two `B42 HEAL` prints.

**Gate honesty:** Azahar delivers all GSP events, so the heal path will print nothing there (queue settles on its own). The gate verifies only that B42 still boots as B40/B41 did; the heal's first true exercise is Nate's console.

