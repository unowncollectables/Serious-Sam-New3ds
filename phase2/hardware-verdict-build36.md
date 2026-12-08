# SERIOUS SAM — Build 36 (v1.36.0) HARDWARE VERDICT

---

## ⚠ CORRECTION — Dec 7, 2026, on Nate's own verdict (his eyes outrank the log)

**Nate's verdict on this run: he did NOT get gameplay — not once. The menu has
LOST ITS TEXT: his photo of the run shows the top screen as white bars where the
menu text belongs, with the menu's central emblem blown out into a solid green
shape; the bottom screen reads IN MENU. And "the same exact frame explosion
killed the DS again."**

This supersedes the reading below wherever they conflict. Specifically
**RETRACTED, pending the E0 reconciliation in
`phase2/b37-mechanism-research.md`**: the claims that "game-on was reached" in
any sense Nate could see, that "the run then played in-game for minutes," and
that the post-load window's frame/draw counts describe gameplay. The log's
counters (12,675 engine frames, 322,375 draws, a completed load) are real as
counters; what the engine was actually *showing* during them is now the open
question — the heartbeat's own books already lean Nate's way (`live=MOVE`
appears **zero** times in the whole run; the post-load window reads
overwhelmingly STILL). What survives the correction untouched: the load's
timing and the crash pair's `load end` lines as log facts, the probe's
discrimination of the two episodes, and the TouchKB receipt. The headline
below ("the load is transformed; the park moved") stands only in its
load-half; its gameplay implication is withdrawn.

---

Run: Dec 7, 2026, 16:20 EST. Evidence: Ghost Packet `ghostpacket-SAM-36-20261207-162035.zip` (summary + digest + 3 saved frames + pinned-park frame), `build36.log`, `build36-witness.log`, `boot-841e79dd.log`. Session: 8 min 25 s, 1,223 samples, 2 packets lost in 1 gap, sampler core 2, stream `net=2641/0` (zero loss to the end). **Nate's verdict tap: not set** (packet summary, verbatim). The app's own outcome line: **"locked up (the engine parked)"**. No written note from Nate in the packet.

## Headline

**The load is transformed; the park is not dead — it moved.** Hatshepsut completed on hardware in **145.1 s** (B33: 469.5 s — a 3.2× improvement), the B34 crash pair both came home, game-on was reached, and the run then played in-game for minutes. But the session ended parked: **two** FRAME_BEGIN dwell episodes, with **two different seats** — the probe earned its keep by separating them. Episode 1 was a 51-second **in-tick** stall that recovered on its own; Episode 2 was a true FrameBegin park after a completed tick, terminal, 137 s and counting when the session ended. The B35-style *menu* park did not recur.

## The 13 receipts, in order

### 1. The park — RECURRED, twice, neither time in the menu; the probe discriminated them

No park episode in the menu window. The probe fired once in the opening seconds on a settled-looking queue (`pend=0->0 slotidx=9 type=144 cur=9 num=9 last=9`, `outcome=no-complete`) and the session proceeded to load normally — no B35 repeat.

- **Episode 1 (session 179.5–228.3 s, ~8 s after game-on): an in-tick stall, NOT a queue park.** The sampler's frozen waypoint was `TK_READ(28)` at engframes=3251, and the in-tick ledger (receipt 8) records the matching tick: `W31TK dur=51090 last=29` — a single **51.09 s tick** ending at TK_WORLD. The probe kicked twice during it (`pend=2->0 slotidx=0 type=2`, both `outcome=paid` then `paid-but-parked`): the payment **completed** — the queue was healthy — and the engine stayed parked because it was never waiting on the queue; it was inside the tick. The episode ended when the tick finished, not because of the kick. `paid-but-parked` here is a dwell-classification artefact, and the probe data is what proves it.
- **Episode 2 (session 365.3–500.1 s, terminal): the M2 seat, in-game.** Final state: frame 12,675's tick **completed** (`tkwp=24` TK_EXIT), and the next FrameBegin never returned — `engwp=FRAME_BEGIN` dwell 137 s at session end, `gxpend` pinned **4/32**, `lsub=disp`. The probe fired once: `pend=3->4 slotidx=2 type=1 outcome=added`, follow-up `outcome=no-complete pendat=4 pendnow=4` — **the probe's own fresh entry was accepted into the ring and never completed in the remaining ~130 s**; the final `gxpend=4/32` includes it. The queue had stopped turning over. A load bracket reading `starting_session` sat at 1584/1585 through the episode — the park ignited at a session (re)start boundary, the burst-then-quiet shape the M2 research predicted.
- **Falsifier fields:** vblank counters advanced ~59.8/s through the whole terminal park (vbt 30444→30476 across the final samples) — **M1 (vblank starvation) acquitted again**; the M5 family likewise. What Episode 2 narrows the channel to: (a) the queue's bookkeeping wedged so new entries are never submitted (the accounting-loss model's downstream shape — consistent with every field), vs (b) the GSP/GPU stopped completing work that was submitted. The slot dump names the stuck entry (slotidx=2, type=1, args `14214800,00024960,00000000`). Splitting (a) from (b) is B37's first job; the probe design is vindicated either way — one episode produced both the acquittal of the queue (Ep. 1) and the conviction that the queue itself stopped (Ep. 2).

### 2. The load — COMPLETE on hardware

- **The B34 crash pair both `load end`**: `PARLOAD item 173 load end state=2` (RocketLauncher Body.mdl) and `item 174 load end state=2` (RotatingPart.mdl). 263 `load end` lines total. The whole-prepare mutex's hardware receipt — the receipt B35's menu park denied it — is **collected**.
- **Game-on reached**: `LOAD state done / game on`. Obtain-split summary on hardware: `complete=1 foreign=0 overflow=0 failed=0` — the gate's `failed=` anomaly did **not** recur.
- In-game play followed: engine frames ran to 12,675 and draws to 322,375 before Episode 2.

### 3. MAPOBTAIN — substance collected, the predicted artefact absent

`SAM3DS B36 MAPOBTAIN site=hook root=tfe` and `MAPOBTAIN done ok=1` both printed in the hardware log, inside the completed load. **Zero `MAPICON missing` lines appear in any of the three returned logs** — the gate's predicted 18 did not print. Most consistent reading (inference, stated as such): on the real card — fully populated from the complete SD package — the obtain found nothing missing to report, where the gate's fixture root lacked the set. The class-79 mechanism itself (per-flavour obtain completing without aborting the load) is evidenced by `ok=1` inside a load that then completed. Class 79's hardware receipt is therefore **collected in substance**; the 18-line artefact is a gate-fixture artefact, not a hardware miss.

### 4. Load pricing — 145.1 s vs B33's 469.5 s (3.2×)

Digest session figure: load 26.0 s → 171.1 s = **145.1 s** (LOADTIMER clock agrees: state-done t=203,626 ms less load-begin t=56,682 ms ≈ 147 s). Against B33's hardware 469.5 s: **~324 s saved**. Final `INFLATESPLIT … decode_ms=4860 refill_ms=45208 lockwait_ms=0` — **lockwait is 0 at every tag** (the zip_csLock removal is proven in the only place it could be), and refill, not decode, is now the larger half, exactly as the gate predicted. `L2DECIDE D_ms=3964 … branch=0` — delegation held by its own rule on hardware too. `L4 precache memo classes=42 skipped=1543 entities=1585` printed exactly as gated.

### 5. Colour — NOT collected this run

The only frames the packet saved (frames 6/7/8, 16:26:47–16:26:57) are all **terminal-episode captures**: a washed pink/cream field with dark dashed horizontal banding, no legible content. `pinned-park.png` is byte-identical to frame 8. No frame from normal play was saved, so the RGBA8-capture/CPU-convert sender has **no colour verdict from this packet** — the garbled park frames are a distressed-buffer artefact and are not evidence about the sender's colour correctness in either direction. `W31XF` funnel lines fired (16; e.g. `class=shot pend=6->1 xfers=1`); `SHOTSTAT` shows the shot path working under distress (`req=7 sent=3 dropped=4 chunks=210 chunkfail=0`). **No `W31COLOURB` lines** — the authored-bars census never ran (its settle-gated arming never got a settled queue at request time).

### 6. SAMPLERCHK — armed; NOREAD by design on a distressed queue

SAMPLERCHK **armed** on hardware (build lines present; all four staged textures' `staged_deep` match `expect_deep` exactly — staging verified). Readback verdict: **NOREAD ×4**, with the witness skip line naming the reason: `samplerchk skipped: queue not settled pend=3 (readback completes as NOREAD)`. Per the card, that is the designed outcome on a busy queue, not a failure. The class-42 readback question itself remains **uncollected** — third build running.

### 7. TEXARM vista pair (arm=0) — collected, unchanged

`TEXARM arm=0 applied to 1 textures (sampler clamp only, no re-upload)` — the unchanged reading, same shape as B35, as the card specified.

### 8. In-tick ledger — FIRED, and it convicted Episode 1

Two `W31TK` lines: `dur=4817 last=29 chain=0->0` (a 4.8 s tick, load/early phase) and `dur=51090 last=29 chain=2->2 tkms=56621` — the **51.09 s tick** whose window matches Episode 1's dwell. Its cost was not read volume (`rdb=11114 rdm=80` in that call). The falsifier's first hardware data names the stall's seat inside the tick (last waypoint TK_WORLD, frozen sampler waypoint TK_READ) — a new, separate problem from the queue park, and B37 inherits it as its own item.

### 9. TouchKB under post-load in-game distress — the fix HELD

`fbtimo` climbed to **15** by session end (`fbmaxwait=9`), and the SD log's tail counts the bounded-wait timeouts firing one after another through the terminal park (`bottom-UI frame-open timed out (8 ms budget) -- draw skipped, loop continues`, timeouts 5→15). The bottom UI never wedged the engine's distress path; the B33 mechanism (class 80) stayed closed under a genuine 137 s park. **Receipt collected.**

### 10. Frame pricing — collected; the F4 A/B never flipped

PHASE2 lines: menu window `hist=8/8/11`, `gpu_draw≈4.1 gpu_proc≈2.6–3.1`; in-game dense view (final lines, t=341–359 s) `hist=30/34/35`, `gpu_draw≈3.2–4.4`, **`gpu_proc≈21.9–24.6`** — GPU processing time is the dense frame's price, as the untraced-bucket research suspected. **Miss named:** `f4arm=0` in every PHASE2 line including the last, `f4wait` second field 0 throughout — F4's arm 1 (NONBLOCK + fence) **never engaged** despite 12,675 engine frames against its 900-frame trigger. The A/B's first full reading is still owed.

### 11. Discovery — still zero

`discrx=0` in **all 1,223 samples**, `disc=0` throughout. Third consecutive broadcast-only run (B34, B35, B36); the console received no datagram of any kind. The one-tap unicast test was not performed. The research's ranked suspects (PC egress interface for limited broadcast; AP broadcast relay) stand untouched, and the app-side unicast-adoption fix remains the durable path.

### 12. TSE leg — not run

Single TFE session. The TSE first-capture card still stands, runnable on this same CIA.

### 13. Verdict tap — not set

Fourth consecutive packet (B33-era pattern continues: B34, B35, M5B13, B36) with the tap unset. The app's machine outcome stands in its place: **locked up (the engine parked)**.

## Exit quality

**No clean exit.** No `W31END` line; the sampler streamed to the session's end (`net=2641/0`, `live=STILL`) with the engine parked, and the session was ended externally. The Witness's eyes stayed open for the entire park — the capture path's pre-drain did not blind it this time because no capture completed during the episode (shots dropped 4 of 7 requests instead).

## What this run settles, and what B37 inherits

Settled on hardware: the load (145 s, pair home, game-on — the race fix's receipt finally collected); the load economics (lockwait 0, refill > decode, delegation correctly held); class 79 in substance; the TouchKB fix under real distress; SAMPLERCHK's designed NOREAD; the probe itself as an instrument — it separated a tick stall from a queue park in a single run.

Inherited by B37, in order: (1) the Episode-2 channel split — queue-bookkeeping wedge vs completion stop — with the stuck slot named (slotidx=2, type=1); (2) the 51 s in-tick stall at TK_READ/TK_WORLD, a new named problem; (3) F4 arm 1's non-engagement; (4) colour's still-owed clean frame and SAMPLERCHK's still-owed readback (both need a settled-queue moment the run never offered); (5) discovery, unchanged, awaiting the app-side unicast fix or Nate's one-tap test.
