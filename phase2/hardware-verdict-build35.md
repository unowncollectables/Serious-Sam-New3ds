# SERIOUS SAM — Build 35 hardware verdict (menu park run)

**Run:** Nate, Dec 7, 2026 12:24 PM app time. Session 1 min 03 s,
211 witness samples, zero packet loss. The run **parked in the
menu, ~27 frames in, before any game was started** — no Luma
dump (the packet holds only the witness log, digest, summary;
this was a park, not a crash, and Nate ended it by hand; no
W31END was written). His app verdict tap: **not set**
(summary.txt + digest.txt agree). The app's own classification —
"locked up (the engine parked)", last seen FRAME_BEGIN, one
56 s episode — is accurate.

**Headline:** the park family ignited at its earliest point yet —
in the menu, before a single load — and the falsifier stamps
B35 carried read it on the first try. Both vblank counters
advanced at full rate through the entire park while exactly one
GX queue entry never retired, and the last submission class was
the display transfer: **M2, the poisoned tail entry, is the
reading; M1 (vblank-leg starvation) is acquitted.** The B34
TouchKB fix fired exactly as designed (one 8 ms timeout, repaint
skipped, housekeeping completed) and TouchKB is acquitted for
this park — the engine died one frame later, in its own begin,
behind the queue. Everything downstream of the menu — the load
receipt, NETRICSA, TEXARM, SAMPLERCHK, W2VID — is unexercised,
because the run never got there.

---

## 1. Receipt 1 — the load, items 201/202: UNEXERCISED

No load was ever started. `build35.log` contains **zero**
`load end` lines, no NewGame, no LOADTIMER stage past `menu`
(t=46690); the FRONTEND line reads `gameon=0`, and every one of
the 211 witness samples shows `loadvalid=0 loaddone=-1
loadtotal=0 bracket=-`. Nate reached the menu and the engine
parked before a game could be started (§7).

**The race fix therefore has no hardware reading.** The B35
Azahar gate PASS (full load, items 201 AND 202 both printing
`load end`) remains the only evidence for the serialised
`PrepareModelForRendering`. The closing receipt is still owed;
it carries to the next build's card unchanged.

## 2. Receipt 2 — TouchKB under distress: THE FIX FIRED; TOUCHKB ACQUITTED

The B34 bounded poll fired on hardware for the first time:

- Engine log, after `endframe 27` (the last completed frame):
  `SAM3DS B34 bottom-UI frame-open timed out (8 ms budget) --
  draw skipped, loop continues (timeout 1)` — then one more
  `F1 dogame`, then the log ends.
- Witness, every sample from the park onward: **`fbtimo=1
  fbmaxwait=8`** — the poll consumed exactly its 8 ms budget,
  once, and skipped.
- The stamp ring for that frame completes the housekeeping
  stretch in order: … HK_MENUGATE(20) → **HK_TOUCHKB(21)** →
  INPUT_DONE(16) → FRAME_BEGIN(1). TouchKB returned; input
  completed; the next frame *began*.

So the mechanism B33 convicted — the bottom-UI frame-open
waiting forever — is closed: under genuine queue distress
(§7's stuck queue was already forming; the engine log's
menu-phase `gx-budget reset … engstall=209ms / 546ms` lines
show the queue stalling during the menu's first texture
uploads) the poll waited its budget and let go.

The card's narrower ask — fbtimo readings under *post-load,
in-game* distress — remains technically unexercised: there
was no load and no in-game episode in this run. What this run
does establish is stronger in one respect: the fix fires,
the budget is exact (8 of 8 ms), and the park that followed
is **not** TouchKB's — it sits one frame later, inside the
frame, behind the GX queue (§7).

## 3. Receipt 3 — NETRICSA map page (class 79): UNEXERCISED

Never in-game; the map page was never opened. Class 79 stays
UNVERIFIED on hardware. **11th asking** on the next card.

## 4. Receipt 4 — TEXARM vista pair: UNEXERCISED

No vista was ever rendered. The engine log's
`TEXARM arm=0 applied to 1 textures` line is the boot-time
sampler application, not the vista pair. Carries unchanged.

## 5. Receipt 5 — SAMPLERCHK: NEVER ARMED

No SAMPLERCHK lines exist in either log. The probe arms at
the first world bind; no world was ever bound. There is no
DEEP / FOREIGN / AVG / NONE verdict to route through the
spec's decision table — the probe simply never ran. It
carries to the next build unchanged, still needing one
ordinary in-world run and nothing from Nate's eyes.

## 6. Receipt 6 — W2VID, discovery, and the colour probe

### 6.1 Discovery adoption: DID NOT FIRE — and now the console can see it

`disc=0 discrx=0` in **all 211 samples**. The boot line reads
`W31NET udp 255.255.255.255:39731 rc=00000000 disc=listen` —
the socket exists and listens; across the whole run the
console received **zero datagrams of any kind**. This is the
B35 probe doing its job: B34's failure was unobservable from
the console side by construction; B35's is a counted zero.
Whatever the app sent (or failed to send), nothing arrived —
not one beacon, not one stray packet — while the console's
own sends climbed past `net=76/0` with no errors. The
adoption path has now never fired in two builds, and the
fault is localised no further than "nothing reaches the
console's socket," with the console side now instrumented
enough to say that much for certain.

### 6.2 W2VID / Live View: UNEXERCISED

No `W2MODE`, `W2ACK`, or `W31VID` lines exist. With adoption
never firing there was no unicast target, and the run parked
~1.5 s into streaming in the menu besides. The video sender
has no hardware reading. Its sequencing premise — unicast
only, on an adoption path — is still unproven at the root
(§6.1), so this stays blocked behind discovery, not behind
the sender.

### 6.3 The colour probe: arm A convicts at the source; arm B is VOID; arm C never ran

The probe fired in the menu (two of three arms completed
before the park):

- **Arm A (current flags, RGB565)** — `W31COLOUR variant=A-cur565
  rnz=5991 gnz=22662 bnz=4853 rsum=100140 gsum=264397
  bsum=84989` over 24,000 px, sent as W2SHOT frame=1. This is
  the **console's own census of its staging buffer** — the
  bytes about to be chunked. Green is nonzero in 94.4% of
  pixels; red in 25.0%, blue in 20.2%; the green sum is
  ~2.6× red and ~3.1× blue. The green dominance B34 convicted
  app-side is **present in the console's staging buffer
  itself**: the cast is in the transfer output at the source,
  not introduced by the wire or the app's decode. (The
  percentages differ from B34's ~94%-zero R/B — a different
  frame and a pre-chunk console census rather than a decoded
  app frame — but the direction and the locus agree.)
- **Arm B (RAW_COPY + RGBA8 + CPU convert)** — `rnz=0 gnz=0
  bnz=0 rsum=0 gsum=0 bsum=0 bytenz=0,0,0,0`. The raw-copy
  transfer produced a **completely zero buffer on hardware**,
  the same result the B35 Azahar gate saw. Arm B as
  implemented captures nothing at all; it is **void** — it
  can neither acquit nor convict the format question, and
  the zero-transfer itself is a defect to explain (the
  transfer never landed in the staging buffer).
- **Arm C (variant)** — never ran; the park intervened.

Net: the colour question stays open, narrowed — the current
path's output is green-cast at the console's own buffer
(confirmed), and the one arm that could have isolated the
transfer flags returned zeros instead of evidence.

## 7. Receipt 7 — the falsifiers' first readings

### 7.1 Vblank falsifier: M2 — M1 AND M5 ACQUITTED

The park, from the ring: frame `engframes=25` completed
perfectly (ENDFRAME → SWAP_RET → LOOP_HEAD → PACING →
PUMP_DONE → all five HK stamps → INPUT_DONE), FRAME_BEGIN(1)
stamped for the next frame, and then nothing — no
RENDER_START, ever. The sampler read the parked engine live
for the full episode:

| field | first STILL sample | last sample (~57 s later) | reading |
|---|---|---|---|
| `vbt=` | 792 | 4182 | **advancing, ~59.8/s — full vblank rate** |
| `vbb=` | 793 | 4183 | **advancing in lockstep (+1 offset throughout)** |
| `gxpend=` | 1/32 | 1/32 | **pinned — one entry never retires** |
| `lsub=` | disp | disp | last submission: the display transfer |

Read against the spec's candidate definitions (§1 of
`vblank-falsifier-spec.md`; the spec file's §4 table is
missing — a truncation artifact in the spec itself, flagged
by the B35 crew — but §1's definitions are unambiguous for
this shape):

- **M1 (vblank-leg starvation) — ACQUITTED.** Neither
  screen's frameCounter froze; both advanced at vblank rate
  for the entire 56 s park. The bottom-screen leg convicted
  once in the B18/B19 era is innocent here.
- **M5 (cyclic variant) — ACQUITTED.** It requires the bottom
  counter frozen; the bottom counter never stopped.
- **M2 (poisoned tail entry) — THE READING.** Both counters
  healthy, the queue holding exactly one entry that never
  retires, and `lsub=disp` names it as the spec's prior
  favourite: **the final `C3D_FrameEnd` display transfer**.
  The engine's next begin passed (or never needed) the
  vblank leg and parked behind that unretired entry, in the
  frame, after FRAME_BEGIN — which also relocates this
  park's seat precisely: not housekeeping (all HK stamps
  fired), not the pacer, not the pump, but the engine's own
  frame-open against a queue whose tail never completes.

Context: the queue was distressed before it died — the
engine log shows `gx-budget reset` lines with
`engstall=209ms` and `engstall=546ms` during the menu's
first texture uploads, and the last FLOW sample already
showed the queue mid-collapse (`gxpend=4/32 lsub=draw` at
engframes=22, three frames before the end). What makes a
display transfer stop retiring is the next research
question; that it *is* the display transfer, and that the
vblank legs are innocent, is now measured, not theorised.

### 7.2 In-tick falsifier: UNEXERCISED

No `W31TK` lines; `tkwp=0 tkms=0` in every sample. No world
tick ever ran, so there was no episode to ledger. Carries
unchanged.

## 8. Nate's verdict tap

**Not set.** Quoted from the packet exactly:
*"Nate's verdict: not set"* (summary.txt; digest.txt agrees).

## 9. What remains open

- **The race fix (B35 item 1) is still unverdicted on
  hardware** — no load ran. Receipt: a full load with items
  201 AND 202 both printing `load end`. Carries to the next
  card, first position.
- **M2 is convicted as a shape, not yet as a mechanism.**
  One display-transfer entry stopped retiring, in the menu,
  within ~25 frames — the earliest and cheapest ignition the
  park family has ever produced, which makes it the most
  reproducible one. The next step is research into what a
  FrameEnd display transfer waits on and what the menu's
  first-seconds upload stalls (engstall 209/546 ms) share
  with it — **not** another instrument build around the same
  wall.
- **Discovery has never fired in two builds** and the
  console now proves it receives nothing at all (discrx=0,
  total). W2VID stays blocked behind this. The open
  question moves app/network-side: are beacons actually
  leaving the PC, and does broadcast reach the console's
  socket on this network at all.
- **The colour probe's arm B is void as implemented** —
  its transfer returns a zero buffer on hardware and in
  the gate alike. The current path's green cast is
  confirmed at the console's staging buffer; the format
  isolation arm C never ran. Both carry.
- **Class 79 / NETRICSA (11th asking), TEXARM vista pair,
  SAMPLERCHK, in-tick falsifier** — all unexercised, all
  carry unchanged. SAMPLERCHK and the in-tick ledger need
  only an ordinary in-world run.
- **TouchKB** — the fix is proven to fire and acquitted
  for this park; its *post-load in-game distress* reading
  is still owed, folded into the next run that gets there.
