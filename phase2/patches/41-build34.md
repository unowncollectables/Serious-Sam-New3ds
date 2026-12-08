# Patch 41 — Build 34: the convicted fix (bounded bottom-UI frame-open) + the self-configuring witness

**Base:** Build 33 whole. This build **fixes** — Build 33's
hardware verdict (`hardware-verdict-build33.md`) convicted
TouchKB_Frame's SYNCDRAW frame-open as the terminal park's
mechanism, and the attempt-the-fix directive applies: the game
must never again be able to park inside the bottom UI's
frame-open. Four more items ride, each decided, none carried:

1. **The fix** (§§1–3): the bottom-UI frame-open is bounded —
   a non-blocking poll against an 8 ms budget, skip-on-timeout,
   with witness-visible counters. The cross-port sweep for the
   new class (registry **class 80**) is §2.3: JK audited
   ABSENT-by-structure, Jak ABSENT-by-structure.
2. **Auto-discovery** (§4): the witness client learns the
   app's address from its `W2BEACON` broadcast — the normal
   path now needs **zero configuration**; `witness.cfg`
   survives only as an optional override. Discovery only, per
   the spec update: the W2VID video sender deliberately does
   NOT ride this build (the TouchKB fix gets a clean verdict;
   video rides the next build alone).
3. **The PREP lane is closed** (§5): decided from the four
   hardware runs' data — hits=0 four straight times against a
   deterministic, mostly unpreparable inline population. The
   worker is reclaimed; core 2 belongs to the witness alone.
4. **The chain/PAA heartbeat signal** (§6): the clean half of
   verdict-build33 item 5 — a chain *advance* counts as
   heartbeat movement and rides W31LIVE as `chain=`/`paa=`.
   The tenure-recency half was considered and **rejected**,
   with the counterexample on record.

Version 1.34.0 from the single source (`SAM3DS_BUILD_NUMBER
34`): build34.log, build34-witness.log, SAM/34 witness tag,
CIA -ver 1568 (TMD parse-back: see the verification record at
the end of this doc).

---

## 1. The conviction, restated

B33's terminal park, from the verdict: the transition ring
ends …PUMP_DONE → HK_CURSOR → HK_ADDON → HK_INPUTSTATE →
**HK_MENUGATE — and nothing after**. No BEGINFRAME follows
HK_MENUGATE, ever, while every counter freezes
(engframes=16689, engdwell →277,956 ms and counting when Nate
ended the run by hand). The housekeeping stretch's only
remaining occupant after HK_MENUGATE is `TouchKB_Frame`, and
its draw half opens the bottom UI's frame:

```
TouchKB_Frame → CTR_BottomUIBegin → CTR_BeginFrame
              → C3D_FrameBegin(C3D_FRAME_SYNCDRAW)
```

Patch 40 §4 named this suspect in advance, with its falsifier
("park at HK_MENUGATE convicts; HK_TOUCHKB stamps clear").
B33's run executed the falsifier exactly. LimitFrameRate, the
pump, and the other four housekeeping occupants are formally
cleared; B31's caller-segment question is closed to a single
function.

## 2. The mechanism, from citro3d source

Read at the source for this patch
(`toolchain/src/citro3d/source/renderqueue.c`):

- `C3D_FrameBegin(C3D_FRAME_SYNCDRAW)` = `C3D_FrameSync()`
  **plus** `C3Di_WaitAndClearQueue(-1)`.
  - `C3D_FrameSync()` loops `gspWaitForAnyEvent` until BOTH
    screens' vblank frameCounters have advanced — an
    unbounded event wait.
  - `C3Di_WaitAndClearQueue(-1)` waits on the GPU command
    queue with timeout −1 — infinite.
- `C3D_FrameBegin(C3D_FRAME_NONBLOCK)` =
  `C3Di_WaitAndClearQueue(0)`: one poll; if the queue has not
  drained it returns FALSE with **no side effects** — the
  queue, the render targets and the frame state are all
  untouched. This is the property the fix is built on, and it
  has in-tree precedent: `CTR_ReopenFrameNonBlock` (B19/B21)
  already relies on exactly this poll for ring-sync recovery.

So the B33 park was not a GPU failure. It was a *placement*
failure: an unbounded wait, in port-added UI code, executed
unconditionally on every housekeeping pass, downstream of
exactly the RINGFENCE distress (8 queue rewinds in ~2.5 s)
visible in the engine log's tail. The GPU was distressed;
the wait made the distress terminal.

### 2.1 Why the bottom UI may never wait

The bottom UI is garnish by design (bottom-ui-spec): a status
repaint and a touch surface. A skipped repaint costs one
60 Hz refresh of a status line — nothing. Its touch half runs
*before* the draw in `TouchKB_Frame` and does not depend on
the frame at all. There is no state in which blocking the
game loop for this draw is the right trade.

### 2.2 The sibling sites, audited and deliberately left

Every other SYNCDRAW open in the tree was audited for the
same class (the class is *placement*, not the flag):

- `CTR_DrawBottomLoading`'s cold begin — during a load the
  loading hook holds the frame open via the drawport lock, so
  the bar draws inside an already-open frame; the cold path
  runs at boot/transition checkpoints, not on the frame
  loop's housekeeping stretch. **Left.**
- `CTR_ClearColor` / `CTR_ClearDepth` begins — engine draw
  path; a begin there IS the engine's own frame begin, the
  natural sync seam. **Left.**
- `CTR_BeginFrame` itself (DoGame's begin) — the seam.
  **Left, by definition.**

The class is registered as **class 80** ("unbounded
GPU-completion wait on the frame loop's critical path in
port-added UI code") in
`programme-support/bug-class-registry.md`, with the full
What/Signature/Origin entry.

### 2.3 Cross-port sweep (standing rule)

- **JK — ABSENT-by-structure** (audit of the M5B12 ship tree,
  `gl-layer/` + `m4/`): JK's bottom screen is an HStatus
  status-line surface that never opens a citro3d frame —
  there is no port-added UI frame-open on its frame loop.
  Its only SYNCDRAW begins are the GL backend's own:
  `jkaBackend_BeginFrame` (idempotent, return-tested — class
  13 discipline; the engine's sync seam) and `ringFlush`'s
  FrameEnd + FrameBegin(SYNCDRAW) restart (the M5B4 fence
  that makes ring space reusable — semantically required,
  engine render path), plus `jkaBackend_Finish`'s
  out-of-frame `C3D_FrameSync()` (glFinish semantics). None
  is UI code. Watch item filed in the registry: the class
  applies the moment JK grows a bottom UI that opens its own
  frame — that UI is still owed, and it must be built
  bounded from day one. JK's fix, if a future audit ever
  needs one, is a separate build's scope (per the tasking).
- **Jak — ABSENT-by-structure** in Ghost's tree: no bottom-UI
  frame-open exists (the harness bottom screen is a
  console/status surface). Jak is Grok's since Dec 5, 2026;
  the registry entry carries the re-audit watch for if/when
  the clean bottom-screen UI lands there.

## 3. The fix

`CTR_BottomUIBegin`'s frame-open is now
`CTR_BeginFrameForBottomUI()` (Gfx_CTR.cpp, beside the
bottom-UI primitives):

- If a frame is already open, return immediately (the common
  in-game case — B33's healthy runs open the bottom UI
  mid-frame; zero added latency).
- Otherwise poll `CTR_OpenFrameFlags(TRUE,
  C3D_FRAME_NONBLOCK)` — the same bClear the SYNCDRAW open
  used, so a successful open is behaviour-identical to the
  old one; on failure sleep 0.5 ms and retry, against an
  **8 ms budget**. The budget is priced, not guessed: a
  genuinely busy queue drains within one frame period
  (16.7 ms at 60 fps); 8 ms is half that period — long
  enough to ride a normal in-flight frame's tail, far too
  short to park a run.
- On timeout: return FALSE. `CTR_BottomUIBegin` leaves
  `CTR_bBUIOpen` FALSE, and `CTR_BottomUIQuad` / `Text` /
  `End` already no-op on exactly that state — the skip is
  safe by construction, no caller changes anywhere. The
  frame loop continues to DoGame, whose own begin is the
  natural sync seam: **the wait is not deleted from the loop,
  it is moved back to the one place that may legitimately
  wait**, reachable only with the loop's stamps still
  flowing. The HK stamps around `TouchKB_Frame`
  (HK_MENUGATE before, HK_TOUCHKB after) are unchanged.

Witness visibility: two counters in Gfx_CTR.cpp, read raw by
the sampler, riding **every W31 line** as `fbtimo=%d
fbmaxwait=%d` — `CTR_ctBUIBeginTimeouts` (skipped opens) and
`CTR_iBUIBeginMaxWaitMs` (the longest open that eventually
succeeded; a timeout books the full budget). Timeouts also
print to the engine log, rate-limited to the first 50.

**Expected hardware signatures** (the B34 run reads itself):

- **Fix holds under distress:** a RINGFENCE episode shows
  `fbtimo` climbing while `engframes` keep advancing and
  HK_TOUCHKB keeps stamping. The distress costs some
  bottom-screen repaints and nothing else.
- **Healthy run:** `fbtimo=0`, `fbmaxwait` small (0–2 ms) —
  the poll succeeds on the first or second attempt.
- **Distress deeper than the wait:** the park *relocates* to
  the engine's own begin — last stamps in the
  BEGINFRAME/FRAME_BEGIN family, `fbtimo` frozen at whatever
  it reached. That is a different bug (the flood proper),
  distinguishable from class 80 at a glance, and it is the
  outcome this build is designed to make *legible*, not to
  prevent: no UI fix can cure a GPU that stops retiring
  work, but the game will no longer die inside the garnish
  while the evidence points elsewhere.

One honest trade-off, unchanged from B33 and worth restating
here: the frame TouchKB opens is ended by the next DoGame's
SwapBuffers → CTR_EndFrame. When the UI skips, no frame is
opened early, so nothing about presentation changes — the
bottom screen simply repaints on the next successful open.

## 4. Auto-discovery (discovery only)

Spec: `the-witness/LIVE-VIEW-DESIGN.md` §5 +
`programme-support/witness-protocol.md` §7. The B33 client
sent everything to one configured target (`witness.cfg`'s
`ip=`, else limited broadcast) and never listened. The frame
diagnosis (`the-witness/FRAME-DIAGNOSIS.md`) convicted the
consequences for screenshots: broadcast chunks ride the WLAN
basic rate and drown, and the PC's receive buffer was never
raised. The app side of both fixes shipped Dec 6; this is
the console side of the discovery half.

What B34 adds, all in Gfx_CTR.cpp's witness section:

- **Bind.** `Sam3DSWitnessNetUp` now `bind()`s the witness
  socket to the witness port (INADDR_ANY) after creation. A
  bind failure only disables discovery — the stream continues
  exactly as B33 (target = cfg/broadcast) and the W31NET
  header says so (`disc=off(bind)` vs `disc=listen`).
- **Adopt.** Once per sampler wake (250 ms), the new
  `Sam3DSWitnessDiscPoll` drains ≤4 datagrams (non-blocking
  `recvfrom`, 64-byte fixed buffer). Any datagram headed
  `W2BEACON` refreshes the last-beacon stamp; the first
  beacon from a new source **adopts that source verbatim** —
  IP and port as `recvfrom` delivered them, nothing parsed
  beyond the tag, nothing configured — as `Sam3DS_sinWitness`,
  the single target both emitters (lines and screenshot
  chunks) already send to. Adoption is announced on the
  stream itself: `W31DISC adopted target=<ip>:<port> (app
  beacon)`.
- **Revert.** If beacons fall silent for 10 s, the target
  reverts to the configured base (`Sam3DS_sinBase`: the cfg
  override if one exists, else broadcast), announced as
  `W31DISC reverted …`. `disc=%d` rides every W31 line.
- **Pacing.** The screenshot chunk burst now paces at
  **1 ms when adopted (unicast), 4 ms while still on
  broadcast** — the frame diagnosis's numbers, applied
  conditionally instead of globally.
- **Hints ignored, by design.** `W2ACK` / `W2MODE`
  back-channel datagrams are consumed and ignored: B34 has
  no video sender for them to steer. Per the sequencing
  decision, **the W2VID tile-delta sender does not ride
  B34** — the TouchKB fix gets a clean verdict, and video
  rides the next build alone.

**Nate's rule, satisfied:** the normal path has zero config
steps. With the updated Witness app running (beacon on), the
run self-configures: the stream starts on broadcast, the app
hears it, its beacons reach the console, the console adopts
unicast — and the W31DISC line in the capture is the receipt.
`witness.cfg` remains only as an optional override for
exotic networks; a stale cfg on the card is harmless (it
sets the pre-adoption target, nothing more).

**Tiny-client audit** (the Witness budget — the client must
stay tiny and never get in the port's way): the entire
addition is one `bind()` at stream-up, one non-blocking
`recvfrom` loop per sampler wake (≤4 datagrams, fixed
64-byte stack buffer), one extra `sockaddr_in` of state and
one u64 stamp. No new thread, no new socket, no allocation,
no locks, and **zero cost on any engine path** — the emit
paths are untouched; discovery only ever rewrites the target
they already read. State delta: ~24 bytes.

### 4.1 The TSE parity fix (folded in from the parity audit)

The TSE witness-parity audit (`phase2/tse-witness-parity.md`)
found one real defect in the inherited code, and B34's
discovery made it load-bearing: `Sam3DSWitnessNetUp` read
the optional cfg from a hardcoded `sdmc:/sam3ds/witness.cfg`
— the TFE root — so a TSE session never read TSE's own cfg
at all, and in B34 that TFE-rooted read would also have set
TSE's bind port and its beacon-loss fallback target. Fixed
in this build: the cfg path is formed from the session
flavour exactly as the witness log path already was
(`sdmc:/sam3ds%s/witness.cfg`, `"-tse"` when the selector
chose The Second Encounter — the flavour is set by the
selector before witness init, the same ordering the log
path relies on). Everything else in the audit was
symmetric. With discovery the cfg is an override only, so
the defect's blast radius was small — but a TSE override
that silently reads the other game's file is precisely the
class of surprise the parity audit exists to catch.

## 5. The PREP lane: closed, from the data

**Decision: (b) — close the lane and reclaim the worker.**
Argued from the four hardware runs (B29, B31, B32, B33), not
from frustration with them:

1. **The scoreline.** Four straight runs: prepared
   162–164 textures, **hits=0**, inline=38. Not one prepared
   byte was ever consumed on hardware. The lane's total
   priced upside was 0.34% of the walk (patch 36 §1.2) even
   if it had worked perfectly.
2. **The predicate is already maximal.** B30's widened set
   (non-effect ∧ frames resident ∧ not-yet-uploaded, at
   Read_t tail + Force) is the largest set the source
   census supports. Its 15× widening over B29 (11 → 162
   prepared) bought exactly zero hardware hits. There is no
   wider honest set to re-derive (option (a) dies here):
   the enqueue API carries no texture identity, the hardware
   logs name no inline textures to re-derive *from*, and
   only 3 DEEPCHK hashes appear post-game-on across all
   four runs — identical every time.
3. **The inline population is structurally unpreparable.**
   inline=38 is a deterministic cinematic upload sequence
   (0→3→24→34→38, identical in every run). Of its members,
   at most 3 are provably CTextureData first binds; the rest
   are generated/probe/shadow/fog uploads whose pixels do
   not exist before bind time. You cannot prepare content
   that is created by the act of binding.
4. **The hits live in a phase hardware has never reached.**
   The gate's only hits (9, all `hitsfree`) occurred in
   post-chain free play. Every hardware run's chain stuck at
   3–5/9 and parked inside the cinematic first. The lane was
   built for a session shape that does not exist yet.
5. **cancelled≈192 every run** is the PARLOAD population
   uploading inline during the load — before the worker
   exists (it spawns at the game-on mark). The lane could
   never have served the load window either.

**Honest caveat:** PREP is not proven *incapable* — the gate
hits are real and byte-identical. It is unreachable in every
hardware session shape that exists. If the flood is ever
fixed and free play becomes routine, the gate evidence
prices its revival at ~9 hits per session, and the lane
re-opens unchanged (below).

**Implementation.** `SAM3DS_TEXPREP` (TexPrep_CTR.h,
default **0**; `-DSAM3DS_TEXPREP=1` re-opens):

- Gfx_wrapper_CTR.cpp: the worker, item table, lock,
  counters and claim machinery sit under `#if
  SAM3DS_TEXPREP`; outside the gate only what
  `UploadTexture_CTR`'s claim block names stays visible
  (the item struct, `CTR_bPrepEverStarted` — never set
  while closed, so the claim block never runs — and
  `CTR_ctPrepInline`). The `#else` branch carries no-op
  stubs for every entry point, so all call sites
  (Texture.cpp, WorldIO, ParallelPreload, Gfx_CTR) link
  unchanged.
- Texture.cpp: `Sam3DSPrepMaybeEnqueue`'s body is gated —
  the predicate does not even evaluate while closed.
- Gfx_CTR.cpp: the heartbeat PREP receipt is replaced by a
  single per-run line: `SAM3DS B34 PREP lane closed (patch
  41) -- worker reclaimed, uploads inline by design`.

**Reclaimed:** core 2's sole remaining occupants are the
witness sampler + shot thread (PARLOAD's load-window
workers on cores 1+2 are unaffected — PREP was already
quiesced for loads); ~665 KB of ready bytes, the 512 KB
worker stack, and the 512-entry item table (~90 KB BSS)
return to the process.

## 6. Item (5): the chain signal — clean half only

Verdict-build33 §5 item 5 asked that cinematic WaitForever
tenure stop reading STILL. Implemented: **the clean half.**

- New getter `Sam3DSChainState` (SeriousSam.cpp, beside
  `Sam3DSPrepChainDone`) exposes the PAA chain's dispatch
  index and last dispatched action (`wo_iSam3dsPAAChain`,
  `wo_iSam3dsLastPAA`) as plain reads.
- The sampler reads them every sample (same benign-race
  discipline as its CTR_gLoadCounts reads). A chain
  **advance** — the dispatch index changing between samples
  — joins the heartbeat's movement test: `live=MOVE` may
  now be earned by the chain alone. Both fields ride every
  W31LIVE line as `chain=%d paa=%d`, so a verdict never has
  to take the label on faith, and the app digest can do any
  post-hoc reclassification with the fields in hand.

**Rejected: tenure-recency relabelling** (the other half —
"a sample inside a recently-active WaitForever tenure reads
MOVE"). The counterexample is B31's EP3: a genuine 48.8 s
in-tick freeze sitting *inside* an active WaitForever tenure
with no dispatch. Any recency window wide enough to cover
B33 §2a's 53.8 s legitimate dwell (~60 s) would relabel
EP3-class freezes benign for their first minute and weaken
the STILL signal — the one reading allowed to wear the red
word. B33 §2a's dwells already read MOVE at their dispatch
edges; with `chain=` on the line, the remaining ambiguity is
an app-digest question, not a console-side one. The sampler
stays honest rather than kind.

---

## Verification record

- **Build:** full build from a fresh configure (build34 tree
  = build33's Sources + this patch); POST_BUILD class-77
  destructor check printed OK at the link.
- **Packaging:** `sam3ds-BUILD34-178.cia` + `.3dsx`.
  **TMD parse-back: title 0x00040000053A1300, version_raw
  1568 = 1.34.0** — the frozen identity, the build number
  from the single source (`SAM3DS_BUILD_NUMBER 34`).
- **Gate, TFE (Azahar, `--mode load`):** "LOAD state done /
  game on" reached (~90 s of polling); in-world frames
  followed. Witness file: `W31NET … disc=listen` (the bind
  succeeded — discovery is armed; `disc=0` on the W31 lines
  because Azahar has no beacon source, and its soc:U refuses
  the sends exactly as in every prior gate — net failures
  counted, file channel complete). W31 lines carry
  `fbtimo=0 fbmaxwait=1`; W31LIVE carries `chain=0 paa=-1`;
  the engine log carries the one-time `PREP lane closed`
  line; zero CLASS77 lines.
- **Gate, TSE (Azahar, `--mode tsenew`):** "S5 first-tick"
  reached (~165 s of polling) — one step past game-on, the
  class-77 gate's target; **zero CLASS77 lines** in the TSE
  log. The TSE witness file opened in the TSE root
  (`sdmc:/sam3ds-tse/build34-witness.log`) with the same
  `disc=listen` header and field set — the flavour-root
  discipline §4.1 fixed now covers the cfg read as well.
- **Not gate-provable, by design:** beacon adoption itself
  (Azahar cannot deliver the app's broadcast to the
  console's socket — the same EPERM wall as every send).
  The hardware run is the adoption proof; the card asks for
  the `W31DISC adopted` line by name.
