# SERIOUS SAM — Build 32 hardware verdict

Evidence (all Nate-supplied, Dec 6, 2026):
- `ghostpacket-SAM-32-20261206-202535.zip` — The Witness app's own Ghost
  Packet: receiver capture (14,474 lines, 2,273 samples), auto-digest,
  summary, Nate's verdict tap.
- `build32.log` — engine log (3,497 lines).
- `build32-witness.log` — SD file channel (14,494 lines). Its tail is
  sample-for-sample identical to the receiver capture's tail; the two
  channels agree throughout. Nothing in this verdict rests on one
  channel alone.

Run identity: SAM/32, session 14 min 42 s (882 s), wall start 20:25:35,
TFE. Packet loss negligible: 20 packets in 20 single-packet gaps
(app count); console-side net counter ends 14493/0 (zero send errors).

---

## 1. The conviction check — the load hole is CONVICTED

The witness-link investigation (flood-pump-research.md) convicted a
stamp-coverage hole: the menu→NewGame load runs synchronously inside
the pump's key handler, suspending every engine-layer stamp for the
load's duration. It named one convicting fact and three predicted
shapes. All four check out.

**The convicting fact — the engine log marches through the freeze
window.** While the stream sat on PACING, build32.log's LOADTIMER
stages kept printing inside the window: load-begin t=60,885 ms →
preload-textures t=184,069 (dt 123,184) → preload-brushes t=223,948 →
state-preload t=329,462 → entities-created t=336,916 → LOADSTATE
pass2-read dt=210,657 → precache dt=56,662 → state-done t=604,641 →
"LOAD state done / game on" → WDSTATE gameon=1. Total load
load-begin→state-done = **543.8 s (9 min 04 s)**. The app's episode 1:
session 16.9 s → 558.6 s, peak engine dwell **9 min 04 s**. The two
clocks agree to the second. The engine was loading the whole time the
stream called it parked.

**Predicted shape 1 — ring ends at PACING, hook pairs after, no
PUMP_DONE.** Confirmed, with one refinement (below). The digest's
ring excerpt ends the last full menu frame …SWAP_RET → LOOP_HEAD →
PACING (engframes=630), then BEGINFRAME(6), then a long run of
UPLOAD stamps — the loading hook's own cadence. Across all **1,413
consecutive hole samples, engwp never leaves PACING**, and the
backend waypoint distribution during the hole is ENDFRAME ×1,126,
UPLOAD ×280, BEGINFRAME ×6, SUBMIT ×1, **PUMP_DONE ×0**. The pump of
the following iteration consumed the New Game press and never
returned; no PUMP_DONE stamp exists anywhere in the hole.

Refinement the investigation did not predict: the sampler's
`engframes` field creeps during the hole (630 → 1,254), tracking the
hook's ENDFRAME completions (frames= 632 → 1,266, draws 10,134 →
25,110, staged 13,429,712 → 17,791,360). That field counts backend
frame completions, not engine ticks — the engine-layer evidence is
engwp, and it held PACING for the entire 9 minutes. Nobody should
re-read the creep as engine life; equally, the backend counters
advancing throughout are positive proof the load was progressing,
not wedged.

**Predicted shape 2 — single W31HEAD.** Confirmed: exactly 1 in the
capture.

**Predicted shape 3 — W31STEP absent during the hole, present
after.** Confirmed: zero W31STEP lines before game-on; the first is
the cinematic's chain dispatch #1 at engine t=621.92 (post-load).
Five W31STEP lines total in the run (see §2).

**Self-resumption.** Confirmed: the first post-hole FRAME_BEGIN
engwp lands at session 560.1 s, unprompted — the stream stood back
up to flowing the moment the load returned control to the frame
loop. No restart, no intervention.

**What the app said at the time.** The app's live CRASHED @ PACING
call (Nate's screenshot) was the false positive that started this:
the counters its signature keyed on were dark at engine layer while
the backend counters in its own capture advanced. That is precisely
the ambiguity the B33 W31LIVE discriminator exists to remove (§5).

---

## 2. The full run story

**Menus (session 0 → ~15 s).** Clean. Frames complete the full
caller loop — the ring shows LOOP_HEAD/PACING/PUMP_DONE/BEGINFRAME
cycling at engframes 628–630 in the final menu frames.

**Load (session ~15 s → 558.6 s; engine 543.8 s).** Episode 1 above.
Composition from LOADTIMER/LOADSTATE: preload-textures 123.2 s,
preload-brushes 39.9 s, state-preload stage 105.4 s, pass2-read
210.7 s (still the single largest block, inside the state-done
stretch), precache 56.7 s. Heap at game-on 26,822,696 B.

**Cinematic, played per the card (session ~560 s → park).** Two
recovered in-tick stalls, filed as the B31 family, not as new
defects:
- Episode 2: session 561.4 → 579.1 s (18 s), frozen at FRAME_BEGIN.
- Episode 3: session 582.2 → 629.8 s (48 s), frozen at FRAME_BEGIN.
Both sit inside the intro chain's opening (chain dispatches #1–#2 at
engine t=621.92/621.97 land in this window), both recovered on their
own, and frames kept completing throughout at reduced rate
(engframes 1,267 → 1,299 across episode 3's window — ticks taking
seconds, loop alive). Same magnitudes, same phase, same recovery as
B31's EP2 (20.0 s) and EP3 (48.8 s) in-tick stalls. The WaitForever
acquittal from B31's addendum stands — nothing here reopens it.
- W31STEP receipts: **5 total, all cinematic** — chain #1 (action 22,
  t=621.92), #2 (WaitForever, t=621.97), #3 (StopScroller, t=729.70),
  #4 (WaitForever, t=729.70), #5 (WaitForever, t=729.70). The chain
  never advanced past #5 of 9; no skip release, no StartComputer.

**Episode 4 — the terminal park, filed separately and precisely.**
This is a genuine in-run park, not a coverage hole, and it is the
caller-segment evidence B31's verdict and the research report's
§6.3 were both waiting for ("the next caller-segment evidence must
come from a run that gets into the game" — this run did).

- Last stamp: **PUMP_DONE (waypoint 15)**. INPUT_DONE never stamped;
  FRAME_BEGIN never stamped; the tick for frame 5588 was never
  entered. The park sits in the **post-pump housekeeping stretch**
  (PUMP_DONE → INPUT_DONE): patch-39 census occupants are
  cursor/ComputerMouseMove, the addon-exec state machine,
  input/pause state updates, the StartMenus gate, TouchKB_Frame,
  then the DoGame prologue — every constituent non-blocking in
  source.
- Park counters (frozen from the stamp to stream end):
  engframes=5587, frames=5604, draws=161,624, staged=589,950,144,
  gxsub=15, ringoff=7,341,936, cmdbuf=0, sampler seq frozen at
  207351. First frozen sample session 724.8 s (engdwell 1,014 ms);
  app episode 725.8 → 877.3 s (2 min 31 s); final sample dwell
  153,498 ms and still climbing when the stream stops.
- Context at the park: intro chain at 5 of 9 dispatches, WaitForever
  (paa=12) in tenure — HB2's paaage reads 1.2 s → 11.2 s → 21.1 s at
  HB frames 4800/5100/5400 and is frozen by the park thereafter. No
  modal state anywhere near the end: the last INPUT lines (before
  the t=729.70 dispatches) read gate=0 menu=0 comp=0 console=0
  mode=1, and no FRONTEND/menu/computer transition follows them.
  This is not a menu, computer, or console park.
- Run-up signature: DEEPCHK first-binds (names 599, 646, 771 —
  stageddeep == readback, clean), gx-budget resets with
  engstall 106–174 ms, and RINGFENCE rewinds #1–#8 inside ~2.5 s of
  engine time with the staged total racing. The engine log's last
  heartbeat is HB frame=5400 (engframes=5387); the log ends on a
  DEEPCHK line ~200 frames before the witness park — print cadence,
  not a separate event.
- Classification: the flood family's terminal park, refined by two
  stamp generations. B31: "after SWAP_RET, FRAME_BEGIN never
  stamped." B32: the window is now the post-pump housekeeping
  stretch only. Two named suspects are CLEARED by this park —
  **LimitFrameRate** (B32's prime suspect: the last stamp is two
  stamps past the pacer; its falsifier fired and it is innocent)
  and **the message pump itself** (PUMP_DONE stamped; the pump
  returned). Draws froze flat from the park stamp onward — on this
  evidence the ignition left no render-side trace; do not file
  episode 4 as an in-render event.

**PREP receipts.** Final line: core=2 enqueued=356 prepared=164
bytes=665,024 **hits=0** (hitsopening=0, hitsfree=0) inline=38
cancelled=192 discarded=0. Third consecutive hardware run with
hits=0 (B29, B31, B32); the B30 gate's 9 hits have never reproduced
on hardware. The worker runs perfectly and prepares a set the
hardware bind order never consumes.

**TEXARM / class 79.** TEXARM arm=0 (build32.log line 232) — not
exercised, 8th card. Class 79: NETRICSA was never opened — zero
NETRICSA / ObtainMapData / StartComputer lines in build32.log (the
single FRONTEND computer line is the boot-time menu state) —
UNVERIFIED, 9th consecutive card.

**Exit state.** None. No W31END, no engine shutdown lines; the
stream stops mid-park at session 877.3 s (wall ≈20:40:12) and the
engine log stops mid-gameplay. The run was ended by hand during
episode 4; files were pulled at 20:43–20:44.

---

## 3. The dropped frames — the wire/app leg failed, the sender is perfect

W31SHOTSTAT discrimination, per the research report's three legs:

- **Console send leg — EXONERATED.** Final SHOTSTAT: frames=372,
  chunks=50,925, **chunkfail=0** — and chunkfail=0 at every
  intermediate checkpoint (12/1,470; 24/3,150; 36/4,830; …). 374
  W2SHOT headers total (361 reason=park, 13 reason=periodic), all
  captured and chunked by the dedicated shot thread across the
  whole run, including ~1 full-res frame per second throughout
  the 9-minute hole. No sendto failure, no wedged thread.
- **Frames stuck — NO.** The frame counter advanced to 374.
- **Wire/app leg — THE FAILURE.** The Ghost Packet contains **zero
  completed frames** (no frame files at all), and Nate's live app
  read "frames 0 ok / 3 dropped" mid-run. 374 frames sent, 0
  assembled. The protocol's whole-frame-or-nothing assembly over
  broadcast UDP is the losing leg: a 140-chunk full-res frame dies
  on any single lost packet, and the false park made it worse —
  the sender fired its most fragile frame type (400×240, 140
  chunks) roughly once a second for nine minutes (~361 park
  frames, ≈50k chunk packets), a self-inflicted broadcast flood
  in which essentially every frame statistically eats a loss.

What this means for the v2 sender's next iteration: do not touch
the capture/copy/send path — it is proven end to end. Fix the
frame economics: (a) park frames **one per episode**, not one per
second (the first park frame is the evidence; the 360th is
congestion); (b) default the park frame to half-res (35 chunks) or
add chunk-level redundancy/repair so one lost packet costs a
re-send, not the frame; (c) pace chunk bursts instead of blasting
140 back-to-back broadcast packets.

---

## 4. Nate's verdict (from the packet, verbatim)

verdict.txt, in full:

```
Nate's verdict: Works
Set at: 2026-12-06T20:30:19
```

No note. Timing matters for the record: the tap was set at
20:30:19, during episode 1 — it is Nate's live verdict on the
loading game and the app ("its not crashed and is still going
atm"), filed before episodes 2–4 existed. The app's own summary
outcome ("locked up (the engine parked)", last seen PUMP_DONE) is
the machine's classification of the run's end, and on episode 4 it
is correct.

---

## 5. What B33's witness work must carry

The research report's fix shape (§6), marked against this evidence:

1. **Independent heartbeat — CONFIRMED, now load-bearing.**
   Sampler reads raw engine memory directly (backend counters +
   `CTR_gLoadCounts`), bypassing the stamp path. This run is the
   proof of need: for 9 minutes the stamp path said "frozen" while
   raw counters (draws, staged, ENDFRAME completions) said
   "loading, progressing" in the same capture.
2. **W31LIVE discriminator (ENGINE FROZEN / WITNESS STALE /
   LOADING) — CONFIRMED, with an app-side rider.** The in-band
   field must actually drive the app's state: on this run the app
   sat in CRASHED @ PACING through a load its own capture showed
   progressing. LOADING (load counts advancing, description shown)
   is the state that prevents the recurrence.
3. **Load-coverage stamps — CONFIRMED.** LoadingHook_t waypoint +
   WitnessPrintf brackets at NewGame entry/exit and the LOADSTATE
   phase boundaries; LoadGame/JoinGame share the synchronous shape
   and get the same brackets. The hole's boundaries in this
   capture (PACING at engframes=630 → silence → FRAME_BEGIN at
   session 560.1) are exactly where those brackets would have
   spoken.
4. **Stamp path unchanged — REFINED by episode 4.** §6.3 froze the
   stamp path because B32's screenshot bore on a load, not a park.
   The full run then produced the caller-segment evidence §6.3 was
   waiting for, and it indicted the one stretch with no internal
   stamps: **PUMP_DONE → INPUT_DONE**. B33 adds stamps inside the
   post-pump housekeeping stretch (per-occupant, patch-39 census
   order) — the caller-segment window is now one stretch wide and
   it gets subdivided before the next run, not after.
5. **Screenshot sender economics — NEW, from §3.** One park frame
   per episode; half-res default or chunk repair; paced bursts.
   Sender mechanics untouched.

Filed: episodes 2/3 = recovered in-tick stalls (B31 family, no new
defect); episode 4 = flood-family terminal park, post-pump
housekeeping stretch, pacer and pump both cleared; episode 1 = the
load hole, convicted, fix specced and now evidence-confirmed.
