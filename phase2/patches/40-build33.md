# Patch 40 — Build 33: witness completion (independent heartbeat + load coverage) + the indicted stretch subdivided

**Base:** Build 32 whole. **No flood fix is claimed or attempted** —
the freeze holds; this build is instruments only, in three parts,
each specced by Build 32's hardware verdict
(`hardware-verdict-build32.md`) and the witness-link investigation
(`flood-pump-research.md` §6, confirmed by the verdict with one
supersession — §3 below):

1. **The independent heartbeat + load coverage** (verdict §5 items
   1–3): the sampler stops depending on the stamp path to know the
   engine is alive, and the load — B32's 9-minute blind spot — is
   covered end to end.
2. **The indicted stretch** (verdict §5 item 4, the supersession):
   per-occupant stamps across the post-pump housekeeping stretch,
   PUMP_DONE → INPUT_DONE, where B32's terminal park (episode 4)
   sat. Prime suspect named in §4, deliberately UNFIXED.
3. **Frame economics** (verdict §5 item 5 / §3): the screenshot
   sender was perfect (374 frames, 50,925 chunks, chunkfail=0) and
   the app assembled zero — the policy, not the machinery, was the
   failure. Sender mechanics untouched; the policy is rebuilt.

Version 1.33.0 from the single source (`SAM3DS_BUILD_NUMBER 33`):
build33.log, build33-witness.log, SAM/33 witness tag, CIA -ver
1552 (TMD parse-back verified: title 0x00040000053A1300,
version_raw 1552). POST_BUILD class-77 destructor check: OK
(printed at both links).

---

## 1. The independent heartbeat (sampler, Gfx_CTR.cpp)

Every sample (250 ms, emitted or not), the sampler now reads raw
engine memory directly, bypassing the stamp path entirely:

- the backend counters — `CTR_ctEngineFramesEnded`,
  `CTR_ctFramesEnded`, `CTR_ctDrawsTotal`,
  `CTR_StageTotalStaged()` (plain aligned reads / a getter over a
  plain counter; the same benign-race discipline the cell snapshot
  already accepts);
- the load-progress struct `CTR_gLoadCounts` — fraction, done/
  total, kind, validity, description (bounded copy, sanitised to
  one key=value-safe token);
- the load-bracket state written by §2's brackets (depth + name).

From those it computes, per sample, the **in-band discriminator**
carried on the W31 line itself as a new trailing field and on the
new paired line (§2):

| live= | meaning | app state it maps to |
|-------|---------|----------------------|
| FLOW  | engine-layer stamps fresh (<1 s) | WORKING |
| LOAD  | stamps dark, but a load bracket is open or the load counts are live | LOADING |
| MOVE  | stamps dark, no load open, but raw counters moved in the last 250 ms | WITNESS STALE |
| STILL | stamps dark and nothing raw moved either | ENGINE FROZEN (candidate) |

The precedence is deliberate: FLOW first (the stamp path is the
finest signal when it speaks); LOAD from *ground truth* (a bracket
is open — §2 — or the load's own loops are publishing counts),
not from inference; MOVE names an instrumentation hole honestly
instead of calling it a crash; STILL is the only reading that may
wear the red word, and it now requires *two* independent views to
agree that nothing moved. The B32 load would have read LOAD for
its whole 9 minutes — with the counters in §2's line showing
`loaddone`/`loadpct` climbing — instead of CRASHED @ PACING.

**The W31LIVE line** is emitted paired with every W31 sample (5 s
heartbeat while flowing; every sample while parked/loading):

```
W31LIVE t=<ms> live=<FLOW|LOAD|MOVE|STILL> raweng=<n> rawframes=<n>
  rawdraws=<n> rawstaged=<n> bracket=<fn|-> loadvalid=<0|1>
  loaddone=<n> loadtotal=<n> loadkind=<0|1|2> loadpct=<per-mille>
  loaddesc=<token|->
```

so a verdict never has to take the label on faith: the raw numbers
the discriminator read are on the record, on both channels, with
the same sequence discipline as every witness line (it rides
`Sam3DSWitnessEmit`; the receivers' gap accounting already treats
non-W31 lines as counted lines — the W31RING/W31STEP precedent).

## 2. Load coverage

- **Brackets** (`Sam3DSWitnessLoadBegin/End`, Gfx_CTR.cpp; called
  from GameMP/Game.cpp): entry/exit of `CGame::NewGame`,
  `CGame::LoadGame`, `CGame::JoinGame` — the three synchronous
  session starts, all of which run the whole world load inside
  the call, inside the pump's key handler (the M1 chain). Every
  exit path is covered (provider failure, load throw, player-add
  failure, success). Each call emits `W31LOAD <fn> begin
  depth=<d> what=<world>` / `W31LOAD <fn> end ok=<0|1> depth=<d>
  dur=<ms>` through the witness emit **and** records the bracket
  in the sampler-visible state the heartbeat reads. Depth-counted
  for nesting.
- **Phase boundaries**: `Sam3DSLoadMark` (Engine/Base/Memory.cpp)
  now mirrors every LOADTIMER mark onto the witness channels —
  `W31LOAD stage=<name> t=<ms> dt=<ms>`. One site in the helper
  every mark funnels through covers all of them: boot, archives,
  gfx-init, menu, and the WorldIO load phases (load-begin,
  brushes-done, preload-textures/-brushes/-terrains,
  state-preload, entities-created, state-done). Before the
  sampler is live the mirror falls back to CPrintF (the
  WitnessPrintf contract), so early marks print once in the
  engine log instead of vanishing.
- **LOADSTATE sub-stages**: the four timed sub-stage prints in
  WorldIO.cpp (precache, pass2-read, post-read, prepare-world)
  gain witness mirrors with identical dt values —
  `W31LOAD sub=<name> dt=<ms>`. pass2-read (210 s of B32's
  544 s load, its longest bare phase) now has its closing
  bracket on a channel that cannot lose its tail.
- **Hook waypoint**: `LoadingHook_t` (GameMP/LoadingHook.cpp)
  stamps waypoint 22 (LOADING_HOOK) at render entry — after its
  0.2 s throttle commits to a render, before either render
  branch. **Any layer on purpose**: it must not refresh engdwell,
  or the discriminator loses the "engine layer dark" signal that
  distinguishes a load from flow. The hook stamp proves the load
  is *rendering*; `CTR_gLoadCounts` (read raw) proves it is
  *progressing*.

The stamp path itself is otherwise unchanged: same cell, same
ring, same cadence, same channels. Waypoint 22 and the W31LOAD /
W31LIVE lines are additive — receivers keying on W31* tokens see
new line kinds they may ignore; identity rides the SAM/33 tag.

## 3. The indicted stretch — per-occupant stamps (waypoints 17–21)

B32's episode 4 parked with last stamp PUMP_DONE: the pacer
(LimitFrameRate) and the pump are both *cleared by that park*,
and the verdict's §5.4 refinement superseded research §6.3's
"stamp path unchanged" — the caller-segment window is now the
post-pump housekeeping stretch only, and it gets subdivided
before the next run, not after. Stamps in SubMain
(SeriousSam.cpp), patch-39 census order, all counting as ENGINE
layer (the patch-39 §2 argument: a park here must name its
occupant via engwp):

| stamp | placed after | span it closes |
|-------|--------------|----------------|
| 17 HK_CURSOR | the cursor block + `ComputerMouseMove` | [PUMP_DONE → HK_CURSOR] |
| 18 HK_ADDON | the addon-exec state machine | [HK_CURSOR → HK_ADDON] |
| 19 HK_INPUTSTATE | `UpdateInputEnabledState` + `UpdatePauseState` | [HK_ADDON → HK_INPUTSTATE] |
| 20 HK_MENUGATE | the per-frame StartMenus gate | [HK_INPUTSTATE → HK_MENUGATE] |
| 21 HK_TOUCHKB | `TouchKB_Frame` + the `gm_bMenuOn` store | [HK_MENUGATE → HK_TOUCHKB] |
| (16 INPUT_DONE) | — unchanged — | [HK_TOUCHKB → INPUT_DONE] is now empty by construction |

## 4. Prime suspect — named, NOT fixed (per discipline)

**TouchKB_Frame's frame-open**: `TouchKB_Frame` →
`CTR_BottomUIBegin` → `CTR_BeginFrame` → `CTR_OpenFrame` →
`C3D_FrameBegin(C3D_FRAME_SYNCDRAW)`.

The audit of the stretch's five occupants, against episode 4's
recorded state (last INPUT line: gate=0 menu=0 comp=0 console=0
mode=1; in-game, single player):

- **Cursor/ComputerMouseMove** — the block runs only while the
  computer is on; episode 4 had comp=0, so it was *skipped
  entirely* that frame. When on, it is UI bookkeeping with no
  waits. Acquitted for this park.
- **Addon-exec** — both branches are transition-only
  (`_iAddonExecState` 1 or 2, the latter also requiring the
  console open); no addon was pending. Inert that frame.
  Acquitted for this park.
- **UpdateInputEnabledState** — in steady state both transition
  branches are no-ops (no Enable/Disable calls); the body is
  field reads plus an `IsIconic` shim query. **UpdatePauseState**
  → `CNetworkLibrary::SetLocalPause` is, in source, a single
  store (`ga_bLocalPause = bPause`). Acquitted by inspection.
- **StartMenus gate** — its condition needs `GM_NONE`; in-game
  the mode is `GM_SINGLE_PLAYER`, so the gate was inert that
  frame. Acquitted for this park.
- **TouchKB_Frame** — runs *unconditionally, every iteration*.
  Its draw step opens the bottom-UI surface via
  `CTR_BottomUIBegin`, which — finding no frame open (the
  previous frame was ended by DoGame's swap, so at this point
  in the loop `CTR_bInFrame` is always FALSE) — calls
  `CTR_BeginFrame`, which opens the *next* citro3d frame with
  `C3D_FRAME_SYNCDRAW`: **an unbounded wait for the GPU to
  signal draw completion of the previous frame**. It is the
  stretch's only wait of any kind, it is port-added code (not
  stock engine), and it sits downstream of exactly the queue
  machinery whose distress fills episode 4's run-up (RINGFENCE
  rewinds #1–#8 inside ~2.5 s of engine time, gx-budget resets
  with engstall 106–174 ms, the staged total racing). If the
  completion signal never comes, the main thread parks here:
  after PUMP_DONE and the four acquitted occupants, before
  INPUT_DONE, with draws frozen flat because the thread never
  reaches DoGame — episode 4's signature, field for field. It
  also retrodicts the stamp shape: BEGINFRAME stamps inside
  `CTR_OpenFrameFlags` only *after* `C3D_FrameBegin` returns,
  and episode 4 recorded no BEGINFRAME after its PUMP_DONE.

**Falsifier:** a B33 park whose last stamp is HK_TOUCHKB (or
INPUT_DONE) clears TouchKB and moves the indictment to the
DoGame prologue span. A park whose last stamp is HK_MENUGATE
convicts the [HK_MENUGATE → HK_TOUCHKB] span, whose only other
constituent is the `gm_bMenuOn` store — a single field store,
acquitted above — leaving TouchKB_Frame itself, with the
SYNCDRAW wait as the named mechanism inside it. This build
changes nothing in TouchKB, the bottom UI, or the frame path:
the stamps decide on hardware.

## 5. Frame economics (sender policy; mechanics untouched)

B32's sender was exonerated by its own counters (chunkfail=0 at
every checkpoint); the failure was policy: the sampler re-armed
the park shot whenever the cell's `engframes` field changed —
and that field creeps during loads (backend stamps copy the
backend frame counter into the cell), so a *false* park inside
a load re-fired a 140-chunk full-res frame ~once a second for
9 minutes (~361 park frames, ≈50k broadcast packets, each frame
dead on any single lost chunk). B33:

- **One full-res park frame per park EPISODE.** The re-arm (for
  the park shot *and* the ring dump, which shared the defect)
  now keys on engine-layer recovery only: the episode must end
  (engdwell < 1 s observed) before either can fire again. A
  9-minute load now costs exactly one park frame and one ring
  dump, however long it runs.
- **Periodic frames stay half-res** (200×120, 35 chunks) on the
  existing 5 s heartbeat while frames flow — unchanged.
- **Paced bursts**: the shot thread sleeps 1 ms between chunks
  (a full-res frame leaves over ~140 ms instead of back-to-back)
  and rests 200 ms after any frame before starting another —
  a per-frame send budget, so the shot thread can never become
  a continuous transmitter.
- **Measurable economics**: `W31SHOTSTAT` now reads
  `frame=<id> req=<accepted> sent=<completed> dropped=<refused
  or frame-open-killed> chunks=<n> chunkfail=<n>`, and is
  emitted on every full-res (park) frame as well as on the
  previous triggers (chunk-failure change, every 12th frame).
- **The episode latch is acceptance, and a park request may
  wait** (two gate fixes, both found by the TSE gate below):
  the first cut latched the episode at *request* time, so a
  park request that lost the slot race to an in-flight periodic
  frame was dropped and never retried — the episode got zero
  frames. The request now returns acceptance and the sampler
  retries across the episode until the slot takes it. And a
  park request that finds a frame open at pickup *waits*
  (bounded 2 s, on the shot thread) for the frame to close
  instead of dropping: during a load, hook frames are open much
  of the time, and the wait costs the game nothing. If the
  frame never closes, the request drops — the queued-copy trap
  rule outranks the picture (a park sitting mid-frame forever
  therefore gets no frame; B31/B32's terminal parks sit between
  frames, where the wait returns immediately). Periodic frames
  keep the original drop discipline — they are expendable.

## 6. Gate evidence (Azahar; file channel is the proof — Azahar
refuses network sends, W31NETERR errno=1, as in every prior gate)

Both flavours gated on the final shipped binary
(`gate-load/evidence-20261207-024648/`,
`gate-tsenew/evidence-20261207-024114/`):

**TFE (load mode)** — `LOAD state done / game on` + `S5
first-tick` reached.

- Witness file (1,286+ lines): W31HEAD SAM/33 core=2; the load
  is covered end to end — `W31LOAD newgame begin
  what=Levels/01_Hatshepsut.wld` → stage mirrors in order
  (load-begin, preload-textures, preload-brushes, brushes-done,
  state-preload, entities-created) → `sub=pass2-read dt=59634
  entities=1585` → sub=post-read / prepare-world / precache →
  stage=state-done → `newgame end ok=1 dur=125709`.
- Inside the load window: **live=LOAD ×~990, live=STILL ×0** —
  the discriminator never once called the load frozen, and
  W31LIVE shows the counters climbing (loaddone → 1584,
  loadpct → 1000). The B32 screenshot's exact configuration
  (engwp stuck at PACING, bracket open) now reads LOAD with
  `bracket=newgame loaddesc=loading_world_textures`.
- LOADING_HOOK in 13–21 samples per gate; all five HK stamps
  present in samples/ring; engwp reaches HK_TOUCHKB.
- Park economics: exactly **1 park frame and 1 ring dump inside
  the load episode** (B32's hardware load: ~361 frames). Two
  further dumps belong to genuinely separate post-load dwell
  episodes (Azahar slow-motion ticks, raw counters advancing
  between them — life, then re-arm, as designed).
- SHOTSTAT closes arithmetically: final `req=32 sent=25
  dropped=7`, chunkfail=1085 = 23 half-res × 35 + 2 full-res ×
  140, every chunk refused by the emulator exactly as B32.
- W31STEP ×11–25; PREP census reproduced (core=2 queued=165
  enqueued=357; B32 gate 165/358); DEEPCHK clean.

**TSE (tsenew mode)** — game-on + `S5 first-tick` reached,
**zero CLASS77 lines** (the class-77 gate holds on the new
tree). Witness coverage mirrors TFE's: bracket open for
`Levels/LevelsMP/1_0_InTheLastEpisode.wld`, all stage/sub
mirrors (926 entities), live=LOAD ×664–692 in-window, STILL
×0, LOADING_HOOK present, W31STEP present, PREP census
core=2 queued=211 enqueued=343–345. Park economics after the
§5 gate fixes: exactly 1 park frame + 1 ring dump inside the
load episode; SHOTSTAT closes (req=25 = sent=15 + dropped=10;
chunkfail=630 = 14×35 + 140).

**In-gate colour, stated once**: live=STILL readings and PACING
dominance appear in both gates *outside* load windows — the
Azahar slow-motion artifact class patch 39 already names (at
5–10% emulation speed a single tick spans many 250 ms samples,
and between its submits nothing raw moves). The load windows —
the discriminator's actual test — read LOAD throughout, and
the hardware cadence is two orders of magnitude faster than
the gate's.

## 7. Freeze compliance

No traversal, frame-path, pacing, or load behaviour changed
anywhere: the new stamps are stores; the sampler's new work is
reads of plain counters on its own thread; the brackets and
mirrors fire a handful of times per load through the existing
locked emit; TouchKB, the bottom UI, the pacer, the pump and
the housekeeping are byte-identical to B32 except for the stamp
calls between them. The screenshot capture/copy/send path is
untouched — only its request policy and pacing changed.

## 8. Deliverables

- `builds/sam3ds-BUILD33-178.cia` (+ .3dsx), TMD-verified 1.33.0.
- `builds/test-card-build33.md` — Witness app first, TFE intro
  PLAYED, free play after; returnable = the receiver capture
  (Ghost Packet) + build33.log.
- Push paths staged at `~/workspace/repo-push/sam-build33.paths`
  — NOT pushed (second wave is Nate's call).
