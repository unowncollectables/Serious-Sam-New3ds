# SERIOUS SAM — Build 33 hardware verdict

Evidence (all Nate-supplied, Dec 6, 2026):
- `ghostpacket-SAM-33-20261206-212102.zip` — The Witness app's Ghost
  Packet: receiver capture (6,159 lines, 2,983 samples), auto-digest,
  summary. **No frames and no verdict file in the packet** (see §3
  and §4).
- `build33.log` — engine log (3,641 lines).
- `build33-witness.log` — SD file channel (6,162 lines, 2,984
  samples; the receiver capture is the same stream minus its last
  3 lines). Nothing in this verdict rests on one channel alone.

Run identity: SAM/33, session 18 min 45 s (1,125 s), wall start
21:21:02, TFE, sampler core 2. Packet loss negligible: 4 packets in
4 single-packet gaps (app count). All session times below are
seconds from the W31HEAD (rel).

---

## 1. The load — honest at last

Patch 40's load coverage works on hardware, end to end.

**live=LOAD for the entire bracket, counters climbing.** The
in-band discriminator's transitions for the whole run are five:
FLOW (rel 5.0) → **LOAD (rel 173.0)** → STILL (rel 642.7) → FLOW
(rel 717.9) → STILL (rel 848.5). During the LOAD window the paired
W31LIVE lines show `bracket=newgame` throughout, and the load
counters progress in the open: `loaddone` 0/256 (desc
`loading_world_textures`, loadpct 0 → 1000 per-mille) through the
texture phase, then 0 → **1584/1585** (desc `loading_entities`),
closing through `preparing_world` → `precaching` →
`starting_session` at loadpct=1000. There is **no live=STILL and
no live=MOVE anywhere inside the bracket**, no false-park episode,
and no park frame fired during the load (§3). The LOADING_HOOK
waypoint stamps in the load's ring (seq 317652). The 9-minute
silent load of B31/B32 can no longer read as a crash — this is
the B32 §5 fix shape, confirmed in full.

**Duration: 469.5 s (7 min 49.5 s) — 74.3 s shorter than B32's
543.8 s.** The authoritative figure is the bracket itself:
`W31LOAD newgame begin` (what=Levels/01_Hatshepsut.wld) →
`W31LOAD newgame end ok=1 depth=0 dur=469535`. Stage record:
load-begin t=222,978 → preload-textures dt=119,650 →
preload-brushes dt=28,630 → state-preload dt=98,156 →
entities-created dt=7,020 → state-done t=691,940 (dt=215,434),
with the LOADSTATE sub-stages mirrored as specced — pass2-read
dt=**165,966** (vs ~210 s in B32), post-read 95, prepare-world
161, precache dt=49,077.

**The app filed it as a load.** The packet digest records Load 1
(session 169.1 → 636.4, 7 min 47 s, `loading_entities`) and Load 2
(638.8 → 657.2, 18 s — the bracket's closing tail), **time
loading 8 min 06 s total, and zero park episodes**. The app-facing
story stayed honest for the load itself. (The digest's "Load 2"
window overlaps the bracket close and the start of §2's post-load
wait; the console bracket — 173.0 → 642.7 — is the precise
record.)

One residual, filed under §2 rather than here: the instant the
bracket closes, the label flips to STILL for 75.2 s. That is not
the load (loadpct already 1000, bracket closed) — it is the
post-load in-tick wait, a different animal with its own family
history.

---

## 2. The park — TouchKB_Frame is CONVICTED

### 2a. Recovered stalls (the in-tick family, twice)

After game-on, before flow resumes, the engine sits at
FRAME_BEGIN in two dwells, both squarely in the B31/B32 recovered
in-tick family (B31 EP2 20.0 s, B32 EP3 48.8 s — WaitForever
tenure, recovery unaided):

- **20.6 s** — rel 643.9 → 662.2, engwp=FRAME_BEGIN throughout,
  engframes pinned at 10167, max engdwell 20,582 ms.
- **53.8 s** — rel 665.1 → 716.9, engwp=FRAME_BEGIN throughout,
  engframes pinned at 10171, max engdwell 53,807 ms.

Between them the tick advances exactly 4 frames (10167 → 10171),
coinciding with the chain's first two dispatches (W31STEP
chain=1 action=22 t=699.95; chain=2 action=12 t=700.00). The
console discriminator reads this whole window STILL (raw counters
creep sub-sample — engframes +47 across 75.2 s, in two bursts);
the app files it as neither load nor episode. It is a legitimate
cinematic wait wearing a STILL label — a witness-honesty
refinement for the carry list (§5.5), not a load-coverage failure
and not a park.

Flow resumes at rel 717.9 and runs clean for 129.4 s:
engframes 10,214 → 16,689, **no engdwell ≥ 2 s anywhere in the
span**, chain dispatch #3 during it (W31STEP chain=3 action=12
t=848.42; engine HB2 shows paa=12 WaitForever with paaage
resetting at the dispatch, then climbing — the same posture as
B32's episode 4), PHASE windows at ~300 engine frames per
10.06 s in the final minutes.

### 2b. The terminal park

The park ring (W31RING, seq 609464–609474) records the last
completed loop iteration in full:

RENDER_END → SWAP_CALL → ENDFRAME → SWAP_RET → LOOP_HEAD →
PACING → PUMP_DONE → HK_CURSOR → HK_ADDON → HK_INPUTSTATE →
**HK_MENUGATE** — and nothing after it. **No BEGINFRAME follows
HK_MENUGATE in the terminal iteration.**

From the first STILL sample (rel 848.5) to the end of the capture
(rel 1125.3), every counter is frozen: engframes=16689,
frames=16704, draws=381246, staged=831,505,952, live=STILL on
both views, engdwell climbing to **277,956 ms** at the final
sample. The park was still in force when the run ended by hand
(no W31END; §4). The engine log ends ~200 frames earlier — its
last heartbeat is frame 16500 and its tail closes with the
queue-distress run-up (RINGFENCE #1–#8 rewinds inside ~2.5 s of
engine time, gx-budget resets at engstall 132/216 ms) — so the
park itself is witness-only evidence, which is the system working
as designed.

**Verdict on patch 40 §4's falsifier: CONVICTED.** The falsifier
says a park whose last stamp is HK_MENUGATE convicts the
[HK_MENUGATE → HK_TOUCHKB] span; a park at HK_TOUCHKB or
INPUT_DONE would have cleared it. The last stamp is HK_MENUGATE.
The span's only other constituent is the `gm_bMenuOn` store,
acquitted in patch 40's audit (a single field store). The named
mechanism therefore stands as the convicted cause:

> **TouchKB_Frame → CTR_BottomUIBegin → CTR_BeginFrame →
> C3D_FrameBegin(C3D_FRAME_SYNCDRAW)** — an unbounded wait for
> the previous frame's GPU draw completion, in port-added code,
> executed unconditionally in the post-pump housekeeping stretch,
> downstream of exactly the ring/fence distress the engine log's
> tail records. The completion signal never came; the main
> thread never reached INPUT_DONE or DoGame again.

Cleared by this run, finally and formally: LimitFrameRate (the
park is four stamps past the pacer), the message pump, and the
four other housekeeping occupants — HK_CURSOR, HK_ADDON,
HK_INPUTSTATE and the StartMenus gate all stamp in the terminal
iteration before the park. B31's caller-segment question, opened
three builds ago, is now closed to a single function.

**App filing gap (app-side note, not a console defect):** the
packet digest files **zero episodes** for this run and 5 min
28 s of "witness-stale time," with outcome "no clean ending
recorded" and last-seen HK_MENUGATE. A terminal freeze of
278 s with both views frozen (live=STILL on the console's own
discriminator) should file as a park episode even when the
session ends by disconnect; the digest's episode list understates
what its own summary line already knows. The SD log's STILL tail
is the stronger record and convicts regardless.

---

## 3. Screenshot economics — the flood is dead

Console-side counters (build33-witness.log):

- SHOTSTAT, last of 3 (at frame=36): **req=49 sent=36 dropped=13
  chunks=1260 chunkfail=0**. W2SHOT headers continue past it
  (frames 37–43), so the run's console totals are **≥43 frames
  completed, ≥1,505 chunks sent, chunkfail=0 at every
  checkpoint**.
- All 43 W2SHOT headers are **periodic half-res** (200×120,
  35 chunks). **Zero park frames — against B32's ~361.** The
  one-frame-per-episode latch and the paced bursts hold on
  hardware: the load episode fired no park frame (there was no
  false park to fire at), and no full-res frame of any kind was
  sent all run.

The terminal episode's single intended park frame is also
absent — by the documented trade-off, not by sender failure.
Patch 40 §5 predicts this exact case: the park sits *inside*
C3D_FrameBegin, so a frame is permanently open; the park request
waited its bounded 2 s for the frame to close and dropped (the
queued-copy trap rule outranks the picture). The economics
policy is proven; the convicting park simply has no portrait,
and §2 shows it did not need one.

**Zero completed frames at the app indicts nothing.** This run
(21:21) predates the app's SO_RCVBUF fix (shipped ~23:12 the
same evening) and streamed broadcast (W31NET:
255.255.255.255:39731) — the two delivery legs the frame
diagnosis convicted. The console-side offer is proven above:
43 frames out, zero chunk failures.

---

## 4. The run story

- **Phases:** boot/menu FLOW, rel 5 → 173 (engframes → 9,665) →
  NewGame load, 469.5 s → post-load in-tick waits, 75.2 s total
  (§2a) → flowing cinematic/free play, rel 717.9 → 847.3
  (129.4 s, engframes 10,214 → 16,689) → terminal park,
  rel ~847.3 → capture end (≥278 s, still parked).
- **PREP: hits=0 — again.** Final engine-log census: core=2,
  enqueued=356, prepared=162, **hits=0** (hitsopening=0,
  hitsfree=0), inline=38, cancelled=194, queued=0. The worker
  prepares; the hardware bind population in free play still
  never intersects. Fourth straight hardware zero (B29, B31,
  B32, B33).
- **W31STEP:** all 3 dispatches on the record (chain=1 action=22
  t=699.95; chain=2 action=12 t=700.00; chain=3 action=12
  t=848.42). At the park the chain sits at **3/9 in WaitForever
  (paa=12) tenure** — B32 episode 4's posture (5/9 there). The
  step-trace channel fix is fully vindicated on hardware.
- **TEXARM: arm=0** (gfx-init, 1 texture) — again.
- **Class 79: unexercised — again.** NETRICSA was never opened:
  every INPUT line in the engine log carries comp=0, and the
  final INPUT reads gate=0 menu=0 comp=0 mode=1. The manual
  map-page exercise remains owed.
- **Exit state:** none. The run ended by hand mid-park; there
  is no W31END and no clean-ending record in either log.
- **Nate's verdict (from the packet, verbatim):** "not set" —
  no verdict tap and no note were recorded for this run.

---

## 5. B34 carry list (evidence-supported)

1. **The TouchKB fix — attempted, not just stamped.** The prime
   suspect is convicted by its own falsifier (§2b);
   attempt-the-fix applies. Remove the unbounded SYNCDRAW wait
   from the post-pump housekeeping stretch: a bounded wait with
   a witness-visible timeout counter, or move the bottom-UI
   frame-open out of the stretch / skip it when no bottom-UI
   content needs drawing. Keep an HK stamp pair around whatever
   replaces it so the fix is verdictable on the next park —
   or on its absence.
2. **Auto-discovery client update** (already specced via the
   live-view design): the app beacon replaces witness.cfg in
   the setup path; unicast becomes automatic. No config step
   for Nate, per his standing rule.
3. **App digest honesty:** file a park episode for a terminal
   STILL ended by disconnect (§2b) — the episode list should
   match what the summary already records.
4. **PREP lane: decide, don't carry unchanged.** Four straight
   hardware zeros with a healthy worker (prepared=162) means
   the enqueue predicate still misses the free-play bind
   population. Widen it again with a stated prediction, or
   close the lane and reclaim the core-2 worker.
5. **Witness-honesty refinement (low priority):** the post-load
   WaitForever window reads live=STILL because raw counters
   creep sub-sample (§2a). The heartbeat could read chain/PAA
   tenure as a movement signal so a legitimate cinematic wait
   stops wearing the frozen label.
6. **Card items folded forward, again:** the manual NETRICSA
   map-page exercise (class 79's deterministic proof) and the
   TEXARM vista pair — both still unexercised after this run.
