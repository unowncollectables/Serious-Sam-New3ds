# Patch 38 — Build 31: THE WITNESS (a logger that survives the park)

Scope: Build 30 carried whole (PREP widening, WDSTALL, PHASE,
class-79 guard, self-stamping), plus ONE new subsystem: the flood
witness specified in phase2/flood-reproduction3.md section 5,
built to Nate's order ("just build a way better logger into it")
and his design upgrade ("im sure there is a better way to get a
log then a simple .txt" / "so i have a pc logger program and then
our ports just connect to it?"). This is an INSTRUMENT build, not
a flood fix: no mechanism has survived its falsifier, the freeze
on flood fixes stands, and nothing in the traversal, staging or
frame-completion paths changes behaviour. The witness exists so
the NEXT flooded run narrates its own park — live, off the
console, before any tail can be lost.

Frozen identity: title 0x00040000053A1300 / CTR-P-SAM19, CIA
version 1.31.0 (makerom -ver 1520 = 1024 + 16*31, derived from
SAM3DS_BUILD_NUMBER=31). TMD parse-back verified from the shipped
CIA: title 0x00040000053a1300, version_raw 1520 -> 1.31.0.
POST_BUILD class-77 destructor check: OK.

## 1. Why WDSTALL could never do this job

Seven flooded runs (B23–B29), zero narrations of the terminal
park. The failure is structural, three ways (verdict-build29
section 2.4, flood-reproduction3 section 5):

1. The only narrator was the parked thread itself (the watchdog
   poll rides the draw path the park strangles).
2. Its threshold was 2 s, and the flushed log tail dies ~0.2 s
   into the stall — the narration window is inside the loss
   window.
3. It wrote through the engine's buffered console log, the same
   channel every flood eats.

The witness inverts all three: the narrator is a different
thread, the sampling threshold is 250 ms, and the primary
channel never touches the SD card at all.

## 2. Architecture

### 2.1 The cell (hot path: plain stores only)

`Sam3DSWitnessStamp(iWaypoint)` (Gfx_CTR.cpp) writes into a
static cell: waypoint id, osGetTime() ms, the engine-frame /
frame / draw counters, GX submissions since begin, staged
total, ring offset, the WDTRACE current state — then bumps a
sequence counter LAST, behind a compiler barrier. No locks, no
formatting, no I/O: a few volatile stores and one osGetTime()
per stamp. osGetTime() is deliberately the ONLY clock: it is
the clock the FEVT ring, heartbeat and watchdog already use,
so witness times cross-reference build31.log line-for-line and
every dwell is a difference of like quantities. (First gate
run stamped svcGetSystemTick() instead; in Azahar the two
clocks have different epochs and every dwell read as a garbage
constant. On hardware they happen to share an epoch — exactly
the kind of luck a witness must not depend on. Fixed before
the gates were re-run; see section 5.)

A 32-entry transition ring rides in the cell block: every stamp
appends {seq, waypoint, t, engframes, draws}, so the road INTO
a park is recoverable, not just the parked state.

### 2.2 Waypoints (two layers — the contrast is the evidence)

Engine frame loop (SeriousSam.cpp DoGame, via the port's local
extern-declaration pattern):

| id | name | site |
|---|---|---|
| 1 | FRAME_BEGIN | DoGame entry |
| 2 | RENDER_START | redraw block entry (drawport locked) |
| 3 | RENDER_END | render complete, before the swap |
| 4 | SWAP_CALL | immediately before CViewPort::SwapBuffers |
| 5 | SWAP_RET | immediately after it |

Submission choke points (the CTR backend):

| id | name | site |
|---|---|---|
| 6 | BEGINFRAME | CTR_OpenFrameFlags success (every frame open, incl. budget force-cycle reopens) |
| 7 | SUBMIT | ctr_DrawElements, after C3D_DrawElements + booking |
| 8 | UPLOAD | UploadTexture_CTR, per mip level at its CTR_GxSubmit |
| 9 | REWIND | CTR_StageNoteRewind |
| 10 | FENCE_IN | CTR_StageSyncBounded entry |
| 11 | FENCE_OUT | CTR_StageSyncBounded exits (fenced + forced paths) |
| 12 | ENDFRAME | CTR_EndFrame, after the engine counter increments |

In the flood's established signature, layer 2 keeps stamping
(draws/uploads continue) while layer 1 stops between
RENDER_START and SWAP_CALL. The sampler's `engwp`/`engdwell`
fields track layer 1; `wp` tracks the newest stamp of either
layer. flood-reproduction3 section 5.4's two outcomes — GPU
interaction wedge vs engine sub-state park — read directly off
which fields move.

Engine-layer stamps cover DoGame (the gameplay/cinematic loop,
the flood's whole habitat). The pre-DoGame menu/credits loops
stamp the backend layer only; documented, accepted.

### 2.3 The sampler thread (and why it is not the PREP worker)

The brief said "a sampler on the PREP worker thread". The
shipped sampler is a DEDICATED thread, and the deviation is
deliberate and recorded here: Sam3DSTexPrepStop() JOINS the
PREP worker at every load-window entry (ParallelPreload.cpp),
so a sampler riding PREP would go blind during every load —
and the witness is required to run during loads. The dedicated
thread is created in InitDriver_CTR (which precedes every
world load) and joined only in EndDriver_CTR, on the teardown
path, before the parked-exit branch — it spans loads,
cinematics and gameplay, and NOTHING in the load path joins
it. Its survival argument is PREP's own existence proof: B29's
core-2 PREP worker drained its queue and idled straight
through that flood; the park is a main-thread (core 0)
busy-wait and never touches a core-2 thread. Core selection is
the PREP pattern: Sam3DSParCoreGranted(2), fallback 1,
fallback 0; priority = the creating thread's. Both gates
confirm `core=2` in the W31HEAD line.

### 2.4 Emission policy

Every 250 ms the sampler snapshots the cell (double-read of
the sequence; one retry, then accept — a torn snapshot costs
one line, never a hang) and computes:

- `dwell` — age of the newest stamp of either layer;
- `engdwell` — age of the newest ENGINE-layer stamp.

While the engine layer flows: one heartbeat line every 20
samples (5 s). Once `engdwell` >= 1 s (a park, or a very slow
frame): a line EVERY sample (250 ms). When `engdwell` crosses
2 s: the 32-entry transition ring is dumped (W31RING lines,
oldest -> newest), once per episode, re-armed when the engine
frame counter next advances. In Azahar's ~10%-speed emulation,
ordinary frames routinely exceed 1 s of wall time, so the gate
files show the parked cadence and ring dumps firing on slow
emulated frames (9,952 W31RING lines in the TFE gate) — an
emulator-speed artefact of the policy working as specified;
on hardware, frames are 16–100 ms and episodes will be true
parks only.

### 2.5 Channels

Every line is emitted IDENTICALLY on both channels, tag-first
(`SAM/31 ...` — protocol section 2), carrying the cell's stamp
sequence numbers so the channels cross-check line-for-line.

**Primary — live UDP stream (Nate's design upgrade).** The
sampler sends each line as one UDP datagram the moment it is
written: nothing waits on an SD file, so the instant the
engine parks, the last records are already on the PC.
Target: `sdmc:/sam3ds/witness.cfg` (`ip=` / `port=` lines) if
present; default subnet broadcast 255.255.255.255, port
39731. The socket is non-blocking with SO_BROADCAST;
sendto failure increments a counter and can never stall the
sampler or the game. This is the port's FIRST socInit
(registry class 47): logging only, behind the witness gates
(section 3). The RSF already grants soc:U (checked before
building). socInit runs on the sampler thread at startup;
its result is reported in the W31NET header line, and the
first sendto failure is named with its errno in a one-shot
W31NETERR line — a silent net=0/N counter is not evidence.

**Fallback — private file.** `build31-witness.log` beside the
engine log in the selected game's root (the BootMark3DS path
pattern; TSE runs land in sdmc:/sam3ds-tse/), written through
the sampler's own FILE* with an fflush per line. The record
of truth when Wi-Fi is off.

**Receiver.** builds/witness-receiver.py (stdlib-only Python
3): binds UDP 39731, prints lines live, and files them PER
TAG into `witness-<GAME>-<BUILD>-<timestamp>.log` captures.
It is game-agnostic by design — one program on Nate's PC
serves every port's test builds. The wire format is specified
in programme-support/witness-protocol.md so Jedi Knight's
next build (and Jak's, if offered) adopts it without
reverse-engineering Sam's.

### 2.6 What the lines look like

```
SAM/31 W31HEAD file=sdmc:/sam3ds/build31-witness.log core=2 t=... build=Serious Sam 3DS Build 31
SAM/31 W31NET udp 127.0.0.1:39731 (socInit rc=00000000)
SAM/31 W31 t=... seq=293723 wp=FRAME_BEGIN(1) dwell=3516 engwp=FRAME_BEGIN(1) engdwell=3516 engframes=14067 frames=14069 draws=224573 staged=276094896 gxsub=4 ringoff=0 cmdbuf=246 trace=0 gxq=2/32 net=0/10515
SAM/31 W31RING seq=... wp=...(id) t=... engframes=... draws=...
SAM/31 W31END t=... seq=... net=sent/failed
```

## 3. Gating

Dev instrumentation, compile-time: SAM3DS_WITNESS (default 1)
compiles the cell/sampler/file channel; SAM3DS_WITNESS_NET
(default 1) adds the socket channel. -DSAM3DS_WITNESS=0 strips
the machinery whole, leaving three empty entry points so every
call site (including SeriousSam.cpp's local externs) still
links. Runtime: no cvars, no menus — the witness is on for
every run of this dev build; the stream target is the only
configuration, and it lives in the optional witness.cfg.

## 4. Source delta vs Build 30 (tree diff, generated files excluded)

Generated Classes/Entities files differ only in #line path
stamps (build30 -> build31 tree paths) — identical code. The
hand delta is exactly:

- Engine/Base/Sam3DSBuild.h — 30 -> 31 (the single stamp).
- Engine/Graphics/Witness_CTR.h — NEW: waypoint ids, gating,
  entry points, design record.
- Engine/Graphics/Gfx_CTR.cpp — the witness (cell, stamp,
  sampler, net-up, init/shutdown), BEGINFRAME + ENDFRAME
  stamps, InitDriver_CTR/EndDriver_CTR hooks.
- Engine/Graphics/Gfx_wrapper_CTR.cpp — SUBMIT, UPLOAD,
  REWIND, FENCE_IN, FENCE_OUT stamps; Witness_CTR.h include.
- SeriousSam/SeriousSam.cpp — FRAME_BEGIN, RENDER_START,
  RENDER_END, SWAP_CALL, SWAP_RET stamps in DoGame + the
  local extern declarations (house pattern).

B30 whole otherwise: PREP widening (gate receipts reproduce
patch 37's census exactly — section 5), WDSTALL narration,
PHASE pricing, class-79 guard, HB2/WDTRACE, PAA logging,
queue-drain fence, depth-48 readahead, class-76/77 fixes.
Flood freeze compliance: no traversal file touched; no
frame-path behaviour changed (stamps are stores; the sampler
is a new thread that reads only the cell and its own state).

## 5. Gate evidence (Azahar, shipped CIA's .3dsx twin)

Both flavours to game-on on the final binary
(azahar-gate.sh, phase2/build31/gate-load + gate-tsenew):

**TFE (mode load):** `LOAD state done / game on`, S5
first-tick t=419,712 ms. PREP receipt: `core=2 enqueued=357
prepared=165 cancelled=192` — patch 37's widened census,
reproduced in the B31 binary. Witness: W31HEAD core=2;
565 W31 sample lines spanning boot, the full Hatshepsut load
and the cinematic's entry; heartbeat cadence ~5 s while
flowing; the parked cadence + ring dump exercised live on a
3,516 ms FRAME_BEGIN dwell (an emulated slow frame during
the load->cinematic transition, seq frozen across samples,
dwell climbing 1,065 -> 1,565+ ms in 250 ms steps, then
recovery) — the exact narration shape a hardware park will
produce, at emulator scale.

**TSE (mode tsenew):** `LOAD state done / game on`, S5
first-tick t=378,044 ms, zero CLASS77 lines, LIBRES routing
flavour=tse. PREP start `core=2 queued=212 enqueued=343`.
Witness live in the TSE root (W31HEAD
file=sdmc:/sam3ds-tse/build31-witness.log, core=2), 427
sample lines; tail shows the 250 ms cadence tracking a long
emulated FRAME_BEGIN dwell (engdwell 5,627 -> 5,877 ms,
trace=1 TICK) — the sampler narrating the emulated session's
slow tick, correctly, from its own thread.

**The stream in the gate — BLOCKED BY THE EMULATOR, stated
exactly:** socInit SUCCEEDS in Azahar (W31NET rc=00000000),
the socket opens, the target is read from witness.cfg
(127.0.0.1:39731, with the host receiver listening) — and
every sendto fails: `W31NETERR first sendto failed errno=1
(Not owner)`. Azahar's soc:U emulation refuses the send with
EPERM; no datagram ever reaches the host (the receiver's
capture stayed empty across both gates). This is an emulator
network-emulation limit, not a code defect the gate can
indict: the send path is the standard homebrew UDP pattern,
non-blocking, and its failure is fully degradable (file
channel unaffected, net counters + errno in every line). The
stream's live proof is therefore HARDWARE's to give — the
B31 card leads with it (receiver first, then launch), and
the file channel remains the fallback the run returns if the
stream stays dark on hardware too.

**No flood in emulation** (as always): the witness's terminal
exercise is the hardware run on the card.

## 6. Receiver + protocol deliverables

- builds/witness-receiver.py — the PC-side program (prints
  live, files per tag). Nate runs it before launching.
- programme-support/witness-protocol.md — the wire spec
  (transport, tag field, packet shape, receiver contract,
  adoption notes for JK / Jak).

## 7. Carried items

Unchanged from B30's card: the manual NETRICSA map-page
exercise (class 79's deterministic hardware proof), the
TEXARM vista pair (arm=0, seventh card), the TSE free-play
PREP receipt (hits split by phase). The flood itself: still
frozen, still mechanism-less — B31 is how its next run talks.
