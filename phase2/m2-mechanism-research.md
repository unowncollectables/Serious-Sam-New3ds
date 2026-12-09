# Sam — M2 mechanism research: what a display transfer waits on, and what can make it never retire

**Date:** Dec 7, 2026. **Kind:** RESEARCH only — toolchain
source, Sam source, and the B35 run's own logs; no code
changed, no build. **Brief:** the B35 verdict convicted
the menu park's *shape* — M2, a poisoned tail entry: both
vblank counters advancing at full rate, `gxpend` pinned
at 1/32, `lsub=disp` — and named the final `C3D_FrameEnd`
display transfer as the prime suspect, with the mechanism
left open. This report reads the actual citro3d/libctru
source and finds the mechanism the shape was pointing at.

**Headline (source-verified): the GX queue does not track
per-command completion at all. `lastEntry` is a bare
counter of GSP events** — `gxCmdQueueInterrupt` adds
exactly 1 for every non-filtered event the GSP event
thread pops while the queue is running, with no check of
which command, if any, the event belongs to
(libctru `gxqueue.c`, read verbatim below). The queue
drains when the *count* catches up, not when the work is
known done. **The B35 park is that counter ending exactly
one short after the final FrameEnd batch**: the hardware
sequence is independent of the accounting, so every
command can physically complete while the count stays
one behind — `isRunning` never clears, and every later
queue wait (the fatal SYNCDRAW begin, the shot thread's
safe-transfer pre-drain) parks on a flag that only a
counted event can clear, in a menu that generates no
more events. M2's "poisoned entry" is real but should be
re-read: **the poison is a missing completion count, not
a bad entry.**

**Grounding.** Read at the source this session:
`~/workspace/toolchain/src/citro3d/source/renderqueue.c`
and `framebuffer.c`; `~/workspace/toolchain/src/libctru/
libctru/source/gpu/gxqueue.c` and `.../services/
gspgpu.c`; installed headers `3ds/gpu/gx.h`,
`3ds/services/gspgpu.h`. Sam's present path from
`phase2/build35/.../Gfx_CTR.cpp`; the run's timeline from
Nate's uploaded `build35.log` / `build35-witness.log`.

---

## 1. The shape to explain (B35's own record)

- Frame `engframes=25` completed; the next frame stamped
 FRAME_BEGIN, never RENDER_START. The engine parked in
 the begin's queue leg (verdict §7.1).
- 56 s of park: `vbt` 792→4182, `vbb` 793→4183, lockstep
 ~59.8/s; `gxpend` **1/32, never moving**; `lsub=disp`.
- The stuck state predates the fatal begin: in the
 housekeeping stretch before it, the bottom UI's NONBLOCK
 poll already found the queue undrained and timed out at
 exactly 8 ms (`fbtimo=1`).
- The queue was distressed before the cliff, same run,
 same menu: two GX-budget resets during first-bind
 uploads of menu textures took `engstall=209ms` and
 `engstall=546ms` — drains during upload bursts already
 cost hundreds of ms, and recovered.
- Transfer-class work was retiring seconds before the
 cliff: the shot thread's two colour-probe captures
 (arms A/B, each a full synchronous display transfer)
 completed back-to-back in the same sampler interval as
 the final frames (witness log lines 7–10).
- After arm B the shot thread printed **nothing for
 ~57 s** — arm C never ran — while the sampler streamed
 all 211 samples with zero packet loss.

## 2. The machinery, from source

### 2.1 What FrameEnd submits

`C3D_FrameEnd` (renderqueue.c): `C3D_FrameSplit` submits
the accumulated command list (`GX_ProcessCommandList` —
one queue entry), then for **each used target**,
`C3D_FrameBufTransfer` issues one `GX_DisplayTransfer`
of the target's colour buffer into
`gfxGetFramebuffer(screen, side)` (framebuffer.c). Sam
draws on top *and* bottom targets, so a frame whose
bottom bar drew submits **list + two transfers = three
queue entries** (CTR_EndFrame's booking of "2" undercounts
exactly the frames the bottom UI participates in). All
GX calls from all threads land in the one context queue
(`GX_BindQueue` at render-queue init).

### 2.2 How entries are dispatched

`gxCmdQueueDoCommands` (gxqueue.c) keeps at most
**MAX_PARALLEL_CMDS = 3** commands in flight:
`batchSize = lastEntry + 3 − curEntry`; it copies entries
to the GSP module (`gspSubmitGxCommand`, into the
module's shared-memory command buffer) and advances
`curEntry`. Dispatch is therefore *gated by the
completion count*: the window only opens as `lastEntry`
advances.

Arithmetic that matters for B35: `gxpend =
numEntries − lastEntry = 1` forces `curEntry =
numEntries` (curEntry cannot exceed numEntries, and the
3-wide window cannot be shut with only one entry
outstanding). **The stuck entry was submitted to the
GSP module. The failure is entirely on the completion
side** — no dispatch-side candidate survives.

### 2.3 How completion is counted — the whole mechanism

The GSP module posts interrupt events into a shared-
memory ring (52 slots; header {cur, count, err} +
event bytes at +0xC). libctru's GSP event thread
(gspgpu.c `gspEventThreadMain`) wakes on the event
handle, pops events one at a time (`popInterrupt`), and
for each: calls **`gxCmdQueueInterrupt(evt)`**, then
the registered callback (citro3d's vblank counters are
bumped here — which is why they kept perfect time
through the park), then signals waiters.

`gxCmdQueueInterrupt` (gxqueue.c, verbatim logic):

```c
if (!isRunning || irq==PSC1 || irq==VBlank0 || irq==VBlank1)
    return;
curQueue->lastEntry++;
if (lastEntry < numEntries) gxCmdQueueDoCommands();
else { isRunning = false; fire onQueueFinish callback; }
```

Read what this is: **one popped event of any counted
class (PSC0, PPF, P3D, DMA) retires exactly one queue
entry — whichever it was.** There is no per-command
matching, no completion status read from the hardware,
no timeout. The correspondence "events received while
running == commands submitted" is an assumption the
code makes, and the park is what its failure looks like:

- An event that arrives while `isRunning` is false is
 **dropped, not banked** (the early return).
- A **PSC1 event never counts** (filtered
 unconditionally — §3, L3).
- An event lost between the module and the ring, or in
 the ring, is lost silently — nothing anywhere recounts.

`gxCmdQueueWait(queue, timeout)` ignores its queue
argument and spins on the global: `while (isRunning)
gspWaitForAnyEvent();`. Vblanks wake it 60×/s; it
rechecks the flag and sleeps again. With the count one
short and no counted events being generated (a settled
menu submits nothing), the wait is **permanent by
construction** — and it is the same wait inside the
fatal begin's `C3Di_WaitAndClearQueue(-1)`, the fence's
bounded variant, and the shot thread's safe-transfer
pre-drain (§2.4). On success, `WaitAndClearQueue` stops
and **clears** the queue (all counters zeroed) — so a
shortfall can never accumulate across frames: **the
missing count is always incurred in the batch
immediately before the park.** For B35 that batch is
frame 27's FrameEnd (list + top transfer + bottom
transfer) possibly interleaved with the shot thread's
arm-B transfer.

The queue-finish callback (`onQueueFinish`) is also
where `gfxScreenSwapBuffers` happens: a lost count
withholds the *swap* as well as the drain, so the
parked console's glass shows the **previous presented
frame** even though the final frame's transfer
physically landed in the back buffer. (This re-scopes
the glass test — §5.)

### 2.4 The shot thread's silence, explained by source

`C3D_SyncDisplayTransfer` out-of-frame (renderqueue.c)
calls `C3Di_SafeDisplayTransfer`, whose **first act is
`C3Di_WaitAndClearQueue(-1)`** — an infinite queue wait
*before* its own transfer is added. Parked on the same
one-short queue, the shot thread waits there without
adding an entry — `gxpend` stays exactly 1 — and never
reaches arm C or any later capture. B35's shot-thread
silence is therefore not an ambiguity: it is a **second
thread independently parked on the same stuck flag**,
corroborating that the queue state, not any one waiter's
logic, is the failure. (Its post-transfer wait,
`gspWaitForPPF`, is a separate softer hazard — the
single-slot `gspLastEvent` publish is consumed by
exactly one waiter, so wakeups can be stolen between
threads; theft delays waits but cannot strand the
queue, whose accounting never passes through it.)

### 2.5 The precursor, re-read

The 209/546 ms upload-burst drains are the same path
under load: bursts generate dense counted-class events
(texture copies → DMA/PPF, lists → P3D, transfers →
PPF), the single event thread pops them one by one, and
any count lost mid-burst is **paid off by the next
event that arrives** — bursts self-heal precisely
because they are event-rich. Drains stretch (the thread
is behind; shortfalls wait for later events to cover
them) but complete. The cliff is a loss in the burst's
*tail*, after which the scene goes quiet: nothing left
to pay with. The menu at frame ~27 — upload burst just
ended, two extra shot transfers in the final second,
then a settled screen — is the first-quiet-moment shape
in its purest form, and it retro-fits the flood tails
(B29/B32/B33: stalls inside event-rich cinematic
streaming always recovered; the terminal parks came
when the stream's character changed). The fence's
perfect record has the same explanation: it only ever
waited in event-rich moments.

## 3. The loss channels, ranked

The count can end one short by exactly these routes:

### L1 — A completion event lost between the GSP module and the ring, or in it — RANKED FIRST

The ring holds 52 events; the module writes, the event
thread pops. The final seconds of B35 were the densest
event traffic of the run (upload copies, three-entry
frame batches, two shot transfers). If the module drops
or overwrites on a full/slow ring, the loss is silent,
exactly-one-shaped, and burst-correlated — matching the
precursor, the cliff, and the settle timing.

- *Against / unverified link:* the module-side ring-full
 behaviour is in the GSP sysmodule, not in any source
 on disk. The claim "an event can be lost here" is an
 inference from the ring's finiteness plus the
 accounting's fragility, not a read. This is the one
 link in the chain that remains unverified, and §5's
 first test is designed to convict the accounting
 family without needing it resolved.
- *Falsifier:* the one-more-event test (§5.1) — if a
 fresh counted event during a park moves `lastEntry`
 and unblocks the begin, the hardware and the event
 path both work and the shortfall was a lost count,
 full stop.

### L2 — The concurrent-add race corrupts one entry, whose completion never generates an event — RANKED SECOND

`gxCmdQueueAdd` (gxqueue.c) does
`memcpy(&entries[numEntries], entry)` **before** taking
`queueLock`; only the `numEntries++` is inside. Two
threads adding concurrently can both write the same
slot, then both increment: one real command is
overwritten, the count grows by 2, and the second slot
holds stale bytes that `DoCommands` will submit to the
module as a command — a garbled command whose completion
event may never exist. B35 is the first build with a
second submitter active in the menu (the shot thread;
its pre-drain narrows but does not close the window —
after its drain returns, the engine's FrameEnd adds can
interleave its own add freely). Arms A/B completing
does not acquit the race; it needs one specific
interleave, once.

- *For:* B35-specific (earliest ignition ever, first
 menu with shot traffic); leaves forensic evidence
 (§5.2); explains exactly-one with no module behaviour
 assumed.
- *Against:* the window is narrow (one memcpy), and the
 older stall clusters predate the shot thread — L2 can
 be B35's cliff but not the programme's whole story;
 §2.5's degradation still needs L1's family (or plain
 event-thread lag) beneath it.
- *Falsifier:* the stuck slot's bytes (§5.2): a garbled
 entry or an entry inconsistent with the batch convicts
 L2; a clean, well-formed entry acquits it.

### L3 — PSC1 filtering: a command whose only completion signal is the filtered event — STRUCTURAL, NOT CONVICTED HERE

`gxCmdQueueInterrupt` discards PSC1 unconditionally.
Memory fills signal per-buffer (PSC0/PSC1), and
citro3d's framebuffer code does issue `GX_MemoryFill`
(framebuffer.c:82–90). A queued fill whose completion
arrives only as PSC1 would strand the queue
deterministically, every time — which is also why it
is almost certainly *not* B35's trigger (the run
completed 27 frames of identical composition first,
and Sam's per-frame clears are in-list GPU commands,
not GX fills). Filed because the filter is a standing
landmine for any future path that queues a lone fill —
and because it proves the counting assumption was
known-fragile by design, not by accident.

### L4 — A genuine hardware non-completion (the transfer unit hangs) — DEMOTED BY THE SOURCE

The demotion is §2.2's arithmetic plus §2.3's model:
with the count as the only gate, a hardware hang and a
lost count are indistinguishable from `gxpend` — but a
hang requires the PDC to fail on the Nth identical copy
while two same-source transfers completed in the final
second, and it predicts the §5.1 test fails (a fresh
command's event also never lands, or the fresh transfer
hangs too). It survives only as the branch the test
can still convict.

### Acquitted by the source, for the record

- **Dispatch-side stalls** ("the entry was never
 issued"): impossible at gxpend=1 (§2.2).
- **Waiter wakeup loss** stranding the queue: the wait
 reads `isRunning`, which vblank wakeups re-examine
 60×/s; the flag, not the wakeup, is stuck.
- **Vblank-leg starvation (M1) and scanout contention:**
 the counters are bumped by the same event thread that
 failed to advance the count — the thread was alive;
 scanout never gates transfers. Both stay acquitted,
 now from source rather than from stamps.
- **Event theft** (`gspLastEvent` single-slot):
 real, and a live hazard for `gspWaitForPPF`-style
 waits, but it cannot touch `lastEntry`. Not the park.

## 4. What the count model predicts (checkable against the filed record)

1. The missing count always belongs to the batch
 immediately before the park (Clear-on-success zeroes
 the slate at every successful begin). B35: frame
 27's batch ± arm B. B33: the housekeeping-era batch —
 consistent with its ring (ENDFRAME stamped, then the
 park at the next begin).
2. Parks ignite at **quiet moments after bursts**, never
 mid-burst (bursts pay their own losses). B35's menu
 park and the flood tails' settle-points both fit;
 no filed park contradicts it.
3. The bottom UI **doubled the exposure**: every frame
 it draws adds a second PPF-class entry to the batch
 — two chances to lose the count per frame instead of
 one, in the port-added pipeline, exactly where the
 fence research left its suspicion (§3 of that report)
 but now with the mechanism attached.
4. A park is **stable but not destructive**: all work
 completed; only the count and the withheld swap are
 wrong. Any single counted event arriving later would
 have healed it on the spot — nothing in a settled
 menu generates one. (This is also why Nate's parks
 never self-recover no matter how long they sit.)

## 5. The cheapest discriminating evidence, re-ranked by the source

1. **The one-more-event test — decisive, and it can
 only be run during a park.** Have a thread that is
 not parked (the sampler is awake for every park)
 submit **one minimal counted-class GX command
 directly through the raw queue** (`gxCmdQueueAdd` +
 `gxCmdQueueRun` on the context queue — *not* via
 `C3D_SyncDisplayTransfer`, whose safe path pre-drains
 and would park the diagnostic too). Read `lastEntry`
 before and after: **it moves by 1 and the parked
 begin returns** → the shortfall was a lost count;
 hardware, PDC, and event path all acquitted in one
 motion (L1/L2 family convicted, L4 dead). **It moves
 and the begin still waits** (the shortfall rolled
 onto the new entry — pend stays 1 but lastEntry
 advanced) → accounting loss proven in the act, same
 conviction, second form. **It does not move** → the
 event path or the hardware is dead below accounting:
 L4 revives and takes the ranking. One command, three
 outcomes, every one a verdict. (Note the diagnostic
 add itself passes through L2's unlocked memcpy —
 acceptable for a one-shot park-time probe, and worth
 saying out loud in its spec.)
2. **The first uncounted slot's 32 bytes, dumped once
 on park classification.** `entries[lastEntry]` — its
 type byte names the command whose event is missing
 (list / display transfer / texture copy / fill),
 settling the identity question the verdict had to
 leave probable; garbled or batch-inconsistent bytes
 convict L2 on the spot. Plain memory read, zero
 engine cost — the sampler already reads this struct.
3. **Shot-thread wait-site stamps (two cell words):**
 entering the safe-transfer pre-drain vs past-submit
 awaiting PPF. Splits "parked on the queue" (the
 accounting family) from "parked on a stolen PPF
 wakeup" (theft — a different, smaller bug) the next
 time the shot thread goes silent.
4. **`curEntry` as a consistency check** (demoted — the
 §2.2 arithmetic already proves submission at
 pend=1): worth the one u16 only because
 `curEntry ≠ numEntries` during a pend=1 park would
 itself be L2-grade corruption evidence.
5. **The glass, re-scoped to a consistency check.**
 Under the count model the swap is withheld with the
 drain, so accounting parks show the *previous* frame
 — the same glass as a hardware hang. It no longer
 discriminates; ask it anyway (a *final*-frame glass
 would contradict gxpend and indict the stamps
 themselves — cheap insurance on the instrument).

Items 1+2 together close the question: the test splits
accounting from hardware, the bytes split L1 from L2,
and L3 is excluded or convicted by the type byte.

## 6. Bottom line

M2 survives the source read with its shape intact and
its mechanism replaced: there is no poisoned entry —
there is a **poisoned count**. libctru's GX queue
retires entries by counting GSP events under a strict
1:1 assumption, with a filtered event class, a dropped-
not-banked early return, and an unlocked add path; Sam's
port stresses every one of those seams (three-entry
batches, a second display pipeline doubling the
transfer class, a second submitting thread, upload
bursts generating the densest event traffic in the
programme). The B35 menu park is the first time a lost
count landed in a quiet moment with nothing behind it
to pay it off. Per the standing research-first order,
no fix gets aimed until §5's test convicts a channel —
but the candidate fix shapes are now visible enough to
name what the test is choosing between: accounting-side
hardening (a watchdog that re-kicks or reconciles the
count) if L1, submitter serialisation if L2, and a
very different conversation if L4.

## Sources

- Toolchain source (read this session):
 `~/workspace/toolchain/src/libctru/libctru/source/
 gpu/gxqueue.c` (dispatch window, the interrupt
 counter, the wait, the unlocked add),
 `~/workspace/toolchain/src/libctru/libctru/source/
 services/gspgpu.c` (the event ring, `popInterrupt`,
 the event thread's dispatch order),
 `~/workspace/toolchain/src/citro3d/source/
 renderqueue.c` (`C3D_FrameEnd`'s submissions,
 `C3Di_SafeDisplayTransfer`'s pre-drain,
 `onQueueFinish`'s swap, FrameSync),
 `~/workspace/toolchain/src/citro3d/source/
 framebuffer.c` (`C3D_FrameBufTransfer`; the
 `GX_MemoryFill` sites).
- Headers: `/opt/devkitpro/libctru/include/3ds/gpu/
 gx.h` (queue struct semantics), `3ds/services/
 gspgpu.h` (event taxonomy: PSC0/1, VBlank0/1, PPF,
 P3D, DMA).
- Verdict and record: `phase2/hardware-verdict-
 build35.md`; `~/workspace/user/files/build35.log`,
 `build35-witness.log`.
- Sam present path: `phase2/build35/Sources/Engine/
 Graphics/Gfx_CTR.cpp` (transfer flags line 68, the
 2-submission booking in `CTR_EndFrame`, the shot
 sender's discipline comments, target setup).
- Prior research: `phase2/fence-distress-research.md`
 (the M1/M2 frame this report extends; the fence's
 record; the bottom pipeline's standing suspicion),
 `phase2/vblank-falsifier-spec.md` (the stamp set
 whose first reading this mechanism explains).
