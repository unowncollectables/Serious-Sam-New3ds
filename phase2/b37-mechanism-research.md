# Sam — B37 mechanism research: E0 (log vs screen), E1 (in-tick stall), E2 (queue wedge), E3 (F4)

**Date:** Dec 7, 2026. **Kind:** RESEARCH only — B36's
returned logs, Nate's photo and verdict, the B36 patch doc,
and the full citro3d/libctru source at
`~/workspace/toolchain/src/`. No code changed, no build.
**Standing rule honoured throughout:** no build
recommendation without a named mechanism and its falsifier
(the flood rule). Where the desk cannot convict, it names
the discriminating pair and the exact instrument the next
build carries.

**Correction of record.** Nate's verdict on B36 — *no
gameplay reached, not once; the menu has lost its text;
the same frame explosion killed the DS again* — is the
headline, and the first hardware verdict's contrary reading
is retracted in that doc's correction header. His eyes
outrank the log. E0 is the reconciliation: read at the
right layer, the log agrees with him almost everywhere.
The verdict doc's surviving claims are only the ones that
never depended on the picture (load timing, the crash
pair's `load end` lines, the probe's episode split, the
TouchKB receipt).

---

## E0 — Log vs screen: what the engine was actually doing

### E0.1 The state trail, from the run's own books

The engine's state machine genuinely advanced — and then
stopped one step into the game:

- Engine log: `Starting session:
  'Levels\01_Hatshepsut.wld'`, the 145.1 s load, `LOAD
  state done / game on`, `STAGE S3 session-started`,
  `STAGE S4 startsession-done`.
- The PAA chain's whole run is **three dispatches**:
  #1 StartIntroScroll and #2 WaitForever (both at engine
  t=201.51, the game-on moment), then #3 — a second
  WaitForever — at t=347.24. Nothing after. The chain
  never left the intro cinematic's wait tenure.
- The Witness heartbeat's own census agrees: `live=MOVE`
  appears **zero times in 1,223 samples**; the post-load
  window is overwhelmingly `live=STILL` (FLOW 66 lines,
  LOAD 1,012, STILL 1,368 across the run's line types).
- The sampler's load cell **never closed the session
  bracket**: at the final sample it still reads
  `loaddesc=starting_session loaddone=1584
  loadtotal=1585` — one step short, the whole park long.
- The "in-game dense view" PHASE2 reading
  (hist=30/34/35, gpu_proc≈21.9–24.6) prices the **intro
  wait's** frames — a static cinematic view re-rendered
  at ~30 ms — not gameplay. The 12,675 engine frames and
  322,375 draws are frame cycles of a session parked in
  its intro wait, presenting a broken picture.

**Reconciliation:** Nate started a game (blind — see
E0.2), the load completed, the session started, the
intro chain began — and never progressed past its wait,
while everything the engine *presented* was corrupted.
"Game-on" was a state-machine fact and a picture falsehood
at the same time. The first verdict read the counters and
called it play; the counters were never measuring play.

### E0.2 The photo: the menu's textures are dead, the port's own UI is not

Nate's photo of the run (top screen): the Sam main menu's
layout is present — panel bars, item bars, corner squares,
a bottom bar — rendered as **solid white rectangles at
exactly the positions and sizes of the menu's text and
panel elements**, and the menu's central emblem present
as a **chunky silhouette in flat, blown-out green**. The
background gradient renders. Bottom screen: the port's
own bottom UI — its wordmark and the `IN MENU` line
render **correctly** (the bottom UI draws with its own
font path, not the engine's textures).

Read precisely: the menu's *quads* all draw, in the right
places, with the right shapes where alpha shapes them
(the emblem's silhouette) — what is missing is the
textures' *content*: glyphs read as solid bars (the font
texture contributes no glyph shapes), the emblem reads
as one flat colour (its texture contributes no detail).
This is a texture-content failure localised to the
engine's texture path. The bottom UI's survival acquits
the display, the targets, and the present path in one
stroke: the same console, in the same minute, presented
the port's own text perfectly on the other screen.

### E0.3 Why the instruments never saw it

Nothing in B36 prices texture *content* on the top
screen. PHASE2 prices time (hist, gpu_draw, gpu_proc) —
a white-bar glyph quad costs exactly what a real glyph
quad costs, so the menu's hist=8/8/11 is fully consistent
with a textless menu. DEEPCHK censuses only its own
staged probe textures. SAMPLERCHK — the one instrument
that could have read back a real texture — returned
NOREAD by design on a distressed queue (verdict receipt
6). The Azahar menu gate verified M3's log lines and
frame timing; it never inspected a menu frame's pixels.
The run's only working content eye on the top screen was
Nate. That is an instrument-coverage finding, and the
brief (§5) closes it with a gate rule, not just a stamp.

### E0.4 The menu text: the discriminating pair

What changed in B36 that touches the font/logo textures
at all: **M3** — the frontend pre-upload. Its receipts
printed on hardware (`M3 logos pre-uploaded`, `M3 menu
population pre-uploaded n=7`, `M3 lcd population
pre-uploaded n=3`), and the menu window then bound
almost nothing new (`UPLOADTIMER tag=menu uploads=1`,
against B35's nine-texture first-bind burst). So if the
pre-upload's content was defective, the defect would
persist untouched for the whole run — exactly what the
photo shows. The pair:

- **(E0-α) M3's Init-time upload is itself defective.**
  It runs inside `Init()`, after `InitializeMenus()` but
  before `InitGLSettings()`, calling
  `SetAsCurrent(0, TRUE)` on the four font textures, the
  pointer, and the logo halves. If the CTR upload path
  at that point in startup no-ops, half-builds, or
  uploads from not-yet-staged data — while the engine
  layer still marks each texture *current* — the real
  first-bind never re-uploads any of them, and the menu
  draws from empty/default texture content all run. The
  emblem's flat green is the same failure on a texture
  whose modulation colour survives.
- **(E0-β) M3 is innocent; the upload path corrupts
  these textures whenever they upload.** M4 removed
  `CTR_GxSubmit(1, CTR_GXSUB_UPL)` from
  `UploadTexture_CTR` on the argument that
  `C3D_TexLoadImage` submits zero GX entries — true for
  the memcpy sub-path, but if any frontend texture class
  uploads through a sub-path where that submit was
  load-bearing, B36 dropped its data movement while
  the books showed success. B35 survived because its
  first-binds ran through the pre-M4 path. M5's
  level-0-only deferral is the in-game member of this
  family (its population is world textures, not the
  menu's — it cannot explain the photo, and is not
  charged with it).

**Falsifier (one run, three readings, all cheap):**
(1) the M3 lines gain the wrapper's state at pre-upload
time (`c3dinit=` + the upload call's own success word)
and a **staged-content census** of the seven frontend
textures at pre-upload (srcavg vs stagedavg, DEEPCHK
machinery — it already exists and already prints exactly
this shape for its probes); (2) a **marker-file A/B**:
`sdmc:/sam3ds/nom3` disables the pre-upload for one
boot (pure B35 first-bind behaviour, everything else
identical); (3) a SAMPLERCHK-pattern readback of one
font texture in the settled post-boot menu.
Outcomes: census flat/white at Init + text returns with
the marker → **α convicted** (fix shape: gate/move the
pre-upload behind gfx-init and census-verify it, or drop
M3 — its 42 ms menu upload saving was never the point;
the burst it removed is priced separately by M5/M6).
Census correct at Init + text still lost with the
marker → **β convicted**, M3 acquitted (fix shape: audit
the upload sub-paths against the removed submit). Census
correct + text returns with the marker → α's timing
sub-case (the upload raced data staging), named by the
census's own timestamp.

### E0.5 The "frame explosion": same glass, different animal — and a shared-root hypothesis, labelled

In log terms B36's terminal episode is **not** the
classic flood tail (Shape A of flood-m2-reread.md).
Shape A's signature — one engine frame open forever,
draws staging inside it, queue draining at the fences —
is absent: B36's frames *completed* at ~30 ms cadence
until frame 12,675's tick completed, draws advanced
frame-by-frame, and the death is a begin-park (Shape C,
E2 below). What Nate's eyes call the frame explosion is
the **visible** half of the flood's signature — *textures
explode, then the DS locks* (his B29 description) — and
B36's preserved glass matches it: the packet's saved
frames (the parked buffer, re-captured at 16:26:47–57)
are a washed pink/cream field with dark dashed banding,
a world view whose texture content has disintegrated.

The honest filing: **the explosion is a content death,
the park is a queue death; B36 had both, and no filed
evidence yet says they share a root.** One hypothesis is
now legitimately on the table, labelled as such: B36's
content corruption is present from the menu — before
any flood habitat exists — so if the flood's texture
explosion and B36's menu/world content death ever meet,
they meet in the **upload path**, which the flood runs
reached from inside a frame and B36 reached from Init.
The E0.4 falsifier is also this hypothesis's first test:
its census prices the upload path's content directly.

### E0.6 What E0 does to the rest of the verdict

The load's 145.1 s and the crash pair's homecoming stand
(they are log facts about the load, and Nate's account
doesn't contradict them — he watched a long load happen).
Everything the first verdict built on the post-load
window — "played in-game for minutes," the dense-view
pricing as gameplay pricing, Episodes 1–2 as *in-game*
episodes — is re-scoped: they are episodes of a session
stuck in its intro wait with a corrupted picture. E1/E2
below inherit that scope; their mechanics are unaffected
(the tick and the queue do not care what the picture
looked like), but no B37 claim may call any of it
gameplay until a run's chain passes the intro wait and
its frames are *seen* to be a game.

---

## E1 — The 51.09 s in-tick stall: two candidates killed, the seat narrowed to one room

**The falsifier did its job.** B36's W31TK line for the
episode — `dur=51090 last=29 chain=2->2 paa=0 upb=0
upby=0 upm=0 rdb=11114 rdm=80 rdmax=11/46 ent=0` —
executes two of the spec's registered predictions
(intick-falsifier-spec §5) outright:

- **C1 (deferred first-use uploads) is KILLED for this
  episode:** `upm=0`, `upb=0` against the registered
  conviction threshold `upm/dur ≥ 0.7`. Not one first-use
  bind occurred inside the 51 s tick.
- **C3 (one blocking read) is KILLED:** `rdm/dur =
  0.16%` against the registered `≥ 0.8`, and
  `rdmax=11 ms / 46 B` — the largest single read of the
  tick was eleven milliseconds. The tick's whole read
  traffic (~250 reads, 11,114 B, largest 46 B) is
  stream-parsing noise, not data movement. The frozen
  live stamp TK_READ was an *entry* stamp — the last
  door the tick walked through before the silent room,
  not the room.

The seat, by elimination: inside the tick's world span
[TK_NET → TK_WORLD] (final stamp TK_WORLD=29), in work
that dispatches no PAA action (`paa=0`, chain frozen at
2 — the WaitForever tenure), thinks no first think
(`ent=0`), uploads nothing, and reads nothing of size.
The queue is acquitted by the probe's two payments and
by source (during the stall the queue sat stopped with
two unsubmitted leftovers — a fill and one more — which
the probe's `gxCmdQueueRun` dispatched and drained,
`pend=2->0`; an idle queue, not a wedged one).

**The discriminating pair B37 carries:**

- **(E1-α) A wall-clock-shaped wait inside the world
  span.** The stream/world processing waits on a
  real-time condition (the intro segment's timed
  tenure / stream-clock synchronisation): the tick
  burns wall time while its internal game-time barely
  advances, and exits when the condition matures —
  the family's bimodal ~19.5 s / ~50.2 s quanta read
  as two fixed timed segments of the intro sequence,
  and recovery-by-completion is a wait expiring, not
  work finishing.
- **(E1-β) A population loop over ordinary thinks /
  events.** The ledger counts only *first* thinks; a
  tick that gives the already-created population a
  heavy ordinary think, or drains a large event
  backlog, is invisible to `ent=` and `paa=`. (Priced
  honestly: 51 s over 1,585 entities is ~32 ms per
  entity — (β) needs a heavy per-item cost or a much
  larger iteration count than the entity census, which
  is why it ranks second.)

**Falsifier (rides B37):** three stamps and three
counters inside the world span, folded into W31TK:
`TK_STREAM` (span timing around `ProcessGameStream`'s
block processing), `TK_THINK` (bracketing the world
think dispatch), `TK_PRED` (around `ProcessPrediction`);
counters `iter=` (ProcessGameTick iterations in the
tick), `thk=` (ALL thinks, not first-only), `evn=`
(events processed), plus the tick's internal stream-time
delta. Registered outcomes: `iter=1`, stream-delta ≈ 0,
TK_STREAM owning ≥90% → **α convicted**; `iter=1`,
`thk=` in the thousands, TK_THINK owning the span →
**β convicted**; `iter` large with stream-delta ≈ 51 s
of game time → the catch-up variant of α, named by its
own delta. A flat everything reopens the chain question
under the spec's §5.5 clause — on evidence this time.

**Sub-question filed, not assumed:** B36 produced no
post-game-on short quantum (the 4.8 s W31TK line is a
load-phase tick — chain=0, read-dominated, `rdm=771`,
`rdmax=3/609376` — a different animal, priced and
closed). Whether B36's load work (L3/L4) removed the
short quantum's occupant, or the quantum is simply
queued behind the long one, is a B37-run reading.

---

## E2 — The terminal wedge: the batch is anatomised; the probe was structurally disarmed; the split is decidable in one episode

### E2.1 What was actually in the queue (source-decoded)

B36's park line: `pend=3->4 slotidx=2 type=1
args=14214800,00024960,00000000 cur=5 num=5 last=2`.
Decoded against gx.c, the entry type byte is the GX
command ID (`gxCommand[0] = 0x01000100 | id`):
**0=DMA, 1=ProcessCommandList, 2=MemoryFill,
3=DisplayTransfer, 4=TextureCopy**. So the stuck entry
is not a transfer — it is **the frame's command list**:
buffer at 0x14214800, **149,856 bytes**, flags 0. (The
same decoding names Ep1's kicked slot, type=2, as a
MemoryFill — a render-target clear — and B35's
opening-seconds type=144 as a stale-slot artefact: the
dump read `entries[lastEntry]` with the queue empty.)

The batch composition follows from citro3d's submit
order (renderqueue.c): a frame's clears add MemoryFills
during the frame; `C3D_FrameEnd` adds the list
(FrameSplit) then one DisplayTransfer per used target,
then calls `gxCmdQueueRun`. Five entries, `lastEntry=2`:
**[fill, fill, LIST, transfer, transfer]** — both fills
retired (PSC0 events, a different hardware unit), the
list never retired, the two transfers submitted
(`cur=5=num`) but hostage behind it in the GSP module's
in-order command buffer. The fills completing while the
list stalls is itself a datum: the memory-fill unit
answered; the command processor's leg is where the
silence is.

### E2.2 Why B36's probe could not decide it

`gxCmdQueueDoCommands`' dispatch window is
`batchSize = lastEntry + 3 − curEntry`. At the park:
2 + 3 − 5 = **0**. The probe's added entry (index 5)
could not be submitted until `lastEntry` advanced —
the probe was a passenger, not a test. Its
`outcome=added` is the sound of the window being shut.
At B35's pend=1 the same probe would have had window
to spare; at pend=3 with cur=num it has none. **Any
future probe that acts through the queue is disarmed
in exactly the parks that matter most.** The B37
probe must act below the queue (§E2.4).

### E2.3 The pair, re-priced by the source

- **(E2-a) Accounting loss.** The list (and the two
  transfers behind it) completed in hardware; their
  events (P3D + 2×PPF) were generated and lost between
  the module and `gxCmdQueueInterrupt`'s counter.
  Cost of the claim: **three** events lost in one
  batch — against the B35 shape of exactly one. The
  ring-loss channel (L1) must therefore lose a
  contiguous burst, or not be this episode's channel.
  L2 (the unlocked-memcpy add race) is **weakened to
  near-acquittal for this episode**: the stuck slot is
  well-formed (a plausible list address/size/flags,
  not garble), and the only other submitter (the shot
  thread) was parked in its pre-drain (`shotsite=1`)
  before submitting anything in the window.
- **(E2-b) Completion stop.** The list never completed:
  the GPU command processor stalled executing a
  149,856-byte list — the first frame rendered across
  the session-start boundary (dispatch #3 had fired
  ~18 s earlier; the sampler's load cell still read
  `starting_session` 1584/1585) — and the transfers
  behind it never ran because the module consumes its
  buffer in order. One stalled command explains every
  field, including 130 s of zero counted events with
  vblanks at full rate.

### E2.4 The falsifier: two reads that decide it in one park

1. **The module's own header (zero submissions, zero
   risk).** `gspSubmitGxCommand`'s source gives the
   layout: the GSP command buffer lives in shared
   memory at `gspSharedMem + 0x800 + threadId*0x200`;
   its header word carries `commandIndex` (bits 0–7)
   and `totalCommands` (bits 8–15) — how many commands
   the module still holds. The sampler reads it at
   park classification and prints it beside the slot
   dump. **`totalCommands=0`** (module consumed
   everything, including the list) **→ the events
   existed and were lost: (a) convicted, (b) dead.**
   **`totalCommands≥1` with the index standing at the
   list's slot → the module never got past the list:
   (b) convicted, (a) dead.** This single read is the
   cheapest decisive evidence in the programme's
   history — one shared-memory word, no GX traffic.
2. **The immediate-mode PPF probe (confirmation +
   the accounting sub-split).** During the same park,
   the sampler submits one tiny DisplayTransfer
   **directly via `gspSubmitGxCommand`** — the path
   `GX_FlushCacheRegions` already uses to bypass the
   bound queue — between two static linear buffers,
   and waits on the PPF `LightEvent` (signalled by
   the event thread for every popped event,
   independent of the queue counter) with a 2 s
   timeout, reading `lastEntry` before/after.
   Outcomes: PPF arrives + `lastEntry` advances → the
   module and event path are alive; accounting (a)
   confirmed, and the shortfall's size is measured by
   how far the count still lags. PPF arrives +
   `lastEntry` frozen → the event was popped but not
   counted — the interrupt/filter leg is convicted
   specifically (a third, narrower outcome the B36
   probe could not even express). No PPF in 2 s →
   the module completes nothing, not even a trivial
   transfer queued behind nothing it can blame:
   **(b) convicted a second way.**
3. **The full slot dump.** All outstanding entries
   (`entries[lastEntry..numEntries)`) — types and
   args — not just the first: the batch composition
   in §E2.1 is a best-fit reading; the dump makes it
   a census, and a composition that *isn't*
   fills/list/transfers reopens the anatomy.

With (1) read first, (2) may not even need to fire;
both ride B37 because a park is a one-episode
opportunity and the pair costs nothing while the
engine is healthy.

---

## E3 — F4 arm 1 never engaged: convicted from source

**The defect is structural, and it is ours.** F4's arm
counter (`CTR_ctF4Begins`) lives in `CTR_OpenFrame` —
but `CTR_OpenFrame` is not the frame opener of record.
The single funnel every citro3d begin passes through
is `CTR_OpenFrameFlags`, and the bottom-UI path
(`CTR_BeginFrameForBottomUI`) calls it **directly**
(NONBLOCK, Gfx_CTR.cpp:4039) whenever it runs first,
opening the shared citro3d frame itself; the engine's
own `CTR_BeginFrame` then finds `CTR_bInFrame` already
true and absorbs the begin as a **re-begin** — it never
calls `CTR_OpenFrame` at all.

The run's arithmetic proves the counted path is the
minority: the heartbeat books **80,655 rebegins
against 12,600 ended frames** — the engine's begin
found a frame already open roughly six times for every
time it opened one. The 900-begin trigger therefore
counted only the `CTR_OpenFrame(TRUE)` subset of
12,675 total begins, and that subset stayed under 900
for the entire run. The triangulation is airtight:
`f4arm=0` in every PHASE2 line (the variable read
live), `f4wait[1]=0` in every PHASE2 line (arm 1 never
booked a single begin's wait — had it engaged and
flipped back, its bucket would be non-zero), and no
F4AB line exists in the log. Meanwhile `f4wait[0]`
climbed steadily — because the wait *booking* lives in
`CTR_OpenFrameFlags` (the funnel, line 271) and ran
for every begin on every path. The instrument's two
halves were wired to different funnels; the half that
counted arms sat on the bypassed one.

**Fix shape (B37):** move the arm counter and the arm
switch into `CTR_OpenFrameFlags`, keyed on the funnel's
own begin count (the `CTR_actF4Begins[]` booking
already lives there), and print both the funnel count
and the per-path split (OpenFrame / bottom-UI /
reopen) on the PHASE2 line so a future non-engagement
is visible in one line instead of one verdict. The
A/B's design (900 begins per arm, fence before NONBLOCK)
is unchanged — only its counter moves to where begins
actually happen. Registered expectation: on B37's
first run the arm flips at funnel-begin 900 inside the
menu/load window, and the A/B finally produces its
first arm-1 reading.

---

## 5. B37 brief skeleton (spends in order)

**Gate rule for the whole build (Nate's standing rule,
Dec 7):** no Sam build is delivered — or described as
working — until it is proven in Azahar **visually, on
the real user path** (boot → menu with legible text →
start game → in-game rendering), with captured frames
inspected, not log counters. The menu-content census
below is part of the build so the hardware run carries
the same eye.

1. **E0 — the content leg (the build's headline).**
   M3 falsifier kit (§E0.4): state stamps + staged
   census of the seven frontend textures at pre-upload,
   the `nom3` marker-file A/B, one font-texture readback
   in the settled menu. Fix per outcome (α: gate/move
   the pre-upload behind gfx-init with census
   verification, or remove M3; β: restore/audit the
   upload sub-path the removed submit served). M5's
   deferral chain gets the same census treatment for
   one world texture at first bind (the world-view half
   of E0.5's question).
2. **E2 — the wedge split.** Module-header read +
   full slot dump at park classification; the
   immediate-mode PPF probe with LightEvent observation
   (§E2.4). No fix is pre-built; the channel-specific
   fix is designed on this reading, per the M2 brief's
   standing order.
3. **E1 — the in-tick occupant.** TK_STREAM / TK_THINK
   / TK_PRED stamps + `iter=` / `thk=` / `evn=` /
   stream-delta in W31TK (§E1). No fix pre-built.
4. **E3 — F4 rewired.** Counter and switch moved to
   the `CTR_OpenFrameFlags` funnel; per-path begin
   split on PHASE2 (§E3). The A/B then runs as
   originally designed.
5. **Carried items, in order:**
   - **SAMPLERCHK's class-42 readback** — third build
     owed. The settle gate stays; B37 additionally
     arms it in the post-boot menu window (a settled-
     queue habitat B36 never tried — it armed only
     post-game-on).
   - **Colour's settled-queue reading** — the C2
     authored-bars arm never ran in B36 (its
     settle-gated arming never got a settled queue);
     it rides again, and the C3 sender gets its first
     clean-frame verdict from the same run's menu
     captures — *if* spend 1 restores a menu worth
     capturing. (Dependency stated, not hidden: colour's
     reading is downstream of the content fix.)
   - **F2 (texture units) and F3 (persistent
     geometry)** — from B36's held register, behind
     F2's per-blend-class visual A/B. Their gate is
     exactly the content eye spend 1 builds; they do
     not jump the queue ahead of it.
6. **Receipts the card carries, in order:** the menu
   census lines + the marker A/B outcome (spend 1);
   the first park's module header + slot census + PPF
   probe outcome (spend 2); the first ≥2 s tick's
   W31TK with the new fields (spend 3); the F4AB flip
   line and arm-1's first PHASE2 readings (spend 4);
   SAMPLERCHK's readback verdict; the bars arm's
   `W31COLOURB` lines; a Witness menu capture Nate's
   photo can be compared against.
7. **HELD register (unchanged from patch 43 §3,
   restated so the skeleton is complete):** L5/O2
   delegation (its branch rule re-read on B36's
   hardware figures — `L2DECIDE branch=0` there too);
   O6 cache + D1 staging (Nate's sign-off); mix-rate
   trial + I-4 (#42, Nate's); discovery's console side
   (the durable fix is app-side; `discrx=0` for the
   third consecutive run changes nothing about whose
   move it is); W2VID broadcast mode; class 44; the
   TSE first-capture card still stands runnable on
   B36's CIA and is not a B37 item.

---

## Sources

- B36 hardware record: `phase2/hardware-verdict-
  build36.md` (as corrected), `~/workspace/user/files/
  build36.log`, `build36-witness.log`, the Ghost Packet
  `ghostpacket-SAM-36-20261207-162035.zip` (frames 6–8,
  pinned-park), and Nate's photo of the run
  (`~/workspace/user/files/A7AF34A6-…-photo-….jpg`) +
  his verbal verdict (Dec 7, 2026).
- B36 implementation: `phase2/patches/43-build36.md`;
  tree `phase2/build36/Sources/` — `SeriousSam/
  SeriousSam.cpp` (M3 call site, Init order),
  `SeriousSam/Menu.cpp` (Sam3DSMenuPreUpload),
  `Engine/Graphics/Gfx_CTR.cpp` (CTR_OpenFrameFlags /
  CTR_OpenFrame / CTR_BeginFrame /
  CTR_BeginFrameForBottomUI / CTR_EndFrame, F4 state,
  PHASE2 print), `Engine/Graphics/Gfx_wrapper_CTR.cpp`
  (UploadTexture_CTR).
- Toolchain source: `libctru/.../gpu/gx.c` (command
  IDs, the queue-bypass in GX_FlushCacheRegions),
  `libctru/.../gpu/gxqueue.c` (dispatch window, the
  count, the wait), `libctru/.../services/gspgpu.c`
  (popInterrupt, the event thread, the module command
  buffer header in gspSubmitGxCommand),
  `citro3d/source/renderqueue.c` (FrameBegin/FrameEnd
  submit order, WaitAndClearQueue, FrameSync),
  `libctru/include/3ds/gpu/gx.h` (entry layout).
- Prior research: `phase2/m2-mechanism-research.md`
  (the count model, L1–L4), `phase2/flood-m2-
  reread.md` (Shapes A/B/C), `phase2/intick-stall-
  research.md` + `phase2/intick-falsifier-spec.md`
  (the family, C1–C4, the registered predictions
  §5 that E1 executes), `phase2/colour-mechanism-
  research.md` (the capture-path rotation the photo
  now brackets from the other side).
