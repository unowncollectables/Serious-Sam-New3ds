# SERIOUS SAM — Build 34 hardware verdict (crash run)

**Run:** Nate, Dec 6, 2026 ~11:45 PM app time. Session 4 min 50 s,
738 witness samples, zero packet loss. The run **ended in a Luma
exception** (`crash_dump_00000041.dmp`) during the NewGame load.
Nate's report, verbatim: *"all i did was hit the live view in
witness and it luma crashed the ds."* His app verdict tap: **not
set** (summary.txt + digest.txt agree).

**Headline:** the crash is **not** the Witness, and not the Live
tap. The dump convicts a race in the load's own machinery: two
PARLOAD workers preparing two models at the same time through
**shared file-static scratch arrays** in the model strip-builder.
One worker dereferenced the other's just-cleared array. The Live
tap is acquitted on mechanism (§1.3). The TouchKB fix was never
reached by this run — the B33 ignition point is post-load, and
this run died at 36% of the load (§2). Screenshots assembled on
hardware for the first time — and their colour is wrong (§3).
Auto-discovery never fired (§2.3).

---

## 1. The crash

### 1.1 The dump (official Luma parser, `crash_dump_00000041.dmp`)

- **Processor: ARM11, core 1.** (Engine main thread is core 0,
  the witness sampler is core 2 — neither is the crashing thread.)
- **Exception type: data abort. Fault status: Translation —
  Section. Access type: Read. FAR = 0x00000000.** A read through
  a NULL pointer.
- **Current process: Serious (00040000053A1300)** — the frozen
  Sam title.
- Registers: pc=0x0015C5C0, sp=0x0886E008, r0=r11=0x0091BF1C,
  r1=0, r3=0, r4=0x08B0AE00, r9=0x24. (lr=1 is residue, not a
  return address; the stack carries the real chain, §1.2.)
- The stack dump holds the load's own context in plain sight:
  the wide-char path `/sam3ds/data/1_00c.gro` and the model name
  fragment `…pons/RocketLauncher/Body.mdl`.

### 1.2 Symbolication (against the gate ELF, `ssam-tfe`, not stripped)

- **PC 0x0015C5C0 → `PrepareModelForRendering(CModelData&)` + 0xA78**
  (the static `PrepareModelMipForRendering` / `PrepareSurfaceElements`
  inlined into it, RenderModel_View.cpp).
- Return addresses on the stack, in order:
  `CModelData::Read_t(CTStream*)` +0xB88 → `CSerial::Load_t(CTFileName)`
  +0x44 → **`ParWorkerProc(void*)` +0xE0** — the PARLOAD worker proc.
  (Also on the stack: the function pointer
  `qsort_CompareSurfaceDiffuseTypes` — the surface-sort comparator
  PrepareModelMipForRendering passes to qsort, in the same call.)
- The faulting instruction (last word of the code dump) is
  `LDR r1, [r1, r3, LSL #2]` with r3=0 and r1=0 → read of address 0.
  The three instructions before it set the trap:
  `MOV r3, #0` … `LDR r1, [r0, #0x130]` … `LDR r1, [r1, r3, LSL #2]`.
  The base pointer loaded from `[r0+0x130]` was **NULL**.
- r0 = 0x0091BF1C is the address of the file-static **`_atri`**
  (RenderModel_View.cpp). The compiler anchors the TU's statics
  there; `[r0+0x130]` is the cell at 0x0091C04C = **`_atriDone` + 4**.
  `CStaticArray`'s layout is `{ INDEX sa_Count; Type *sa_Array; }`
  (Templates/StaticArray.h:28–29) — so +4 is **`_atriDone.sa_Array`**,
  and `Clear()` sets exactly `sa_Count=0; sa_Array=NULL`
  (StaticArray.h:58–61). The fault is an `_atriDone[i]` access —
  the index starting at 0 fits PrepareSurfaceElements' final
  element-dump loop (`paiElements[iel++] = _atriDone[itri].i0…`) —
  executed while `_atriDone` had **no array**.

### 1.3 The mechanism, convicted

`_atri` and `_atriDone` are **one pair of file-static scratch
arrays shared by every `PrepareModelForRendering` call** (plus
the shared counters `_ctTriangles`, `_ctStrips`, … beside them).
PARLOAD loads models **in parallel** on cores 1+2. The engine
log's tail is the race caught mid-stride:

```
build34.log (last lines):
  item 201 kind=2 load begin file=Models/Weapons/RocketLauncher/Body.mdl
  item 202 kind=2 load begin file=Models/Weapons/RocketLauncher/RotatingPart.mdl
  — and nothing after. Item 201 never prints "load end".
```

Two workers were inside model loads simultaneously; both reach
`PrepareSurfaceElements`, which does `_atri.Clear(); _atri.New(n);
_atriDone.Clear(); _atriDone.New(n);` and later reads
`_atriDone[itri]`. Worker A's dump loop ran while worker B was
between its `_atriDone.Clear()` and its `_atriDone.New()` —
`sa_Array == NULL` — and A's next element read went through the
null base. Data abort, FAR 0, core 1. **The dump, the symbols,
the source layout, and the log tail all name the same event.**

**Why B33 survived the same code:** B33's log shows items 201
and 202 *serialised in effect* — `item 201 load end state=2`
prints **before** `item 202 load begin`. The overlap never
happened, so the shared scratch never collided. B34's log shows
the opposite order. The race is structural and was latent in
every PARLOAD build; B34's run lost the coin flip. What shifted
the timing between the two runs is not decidable from one run
each, and nothing in patch 41 touches PARLOAD (§5: "PARLOAD's
load-window workers on cores 1+2 are unaffected").

**The Live tap is ACQUITTED.** Byte for byte, the shipped app
sends, on tapping Live (wvideo.py `mode_line`, wcore.py
back-channel): one datagram `SAM/34 W2MODE mode=live rate=5`
(30 bytes) to the console's source address, then — while the tag
stays in live mode — `SAM/34 W2ACK frame=0 key=1` (26 bytes)
re-sent ~1×/s (frame=0/key=1 because no video frame was ever
held; B34 has no video sender to ACK). The console's receive
path (Gfx_CTR.cpp `Sam3DSWitnessDiscPoll`, read at the source)
is inert for both: a fixed 64-byte stack buffer, `recvfrom`
bounded by `sizeof(aBuf)`, an 8-byte `memcmp` against
`"W2BEACON"` — non-beacons fall through `continue`, **consumed
and ignored**, touching no state. Beacons themselves may only
rewrite the sampler's own send target. The poll runs on the
sampler thread (core 2); the crash is on a PARLOAD worker
(core 1) in state no network code reads or writes. There is no
path from a W2MODE/W2ACK datagram to `_atriDone`. The tap
happened during the load; the crash happened during the load;
the dump shows the load's own machinery did it. (Caveat, stated
plainly: the console logs nothing about received hints — by
design they are ignored silently — so the acquittal rests on
mechanism, not on timeline exclusion. The race needs no network
input and would fire with the app closed.)

**New bug class, proposed for the registry:** *shared static
scratch in a load-time prepare path, raced by parallel load
workers* — Sam CONVICTED B34. (The same-shape audit for JK's
load path belongs with its next verdict; Jak is Grok's.)

---

## 2. The run up to the crash

### 2.1 Shape of the run

Boot → menu (W31LOAD gfx-init 37.9 s, menu at 44.0 s engine
time; menus healthy, `live=FLOW`, engframes past 7,900) →
NewGame at session 78.0 s → **load, still in progress when the
process died** at session 284.6 s (digest: Load 1, 78.0→284.6 s,
filed 3 min 27 s). Load stages marched normally:
load-begin → preload-textures (119.7 s) → preload-brushes
(28.6 s) → brushes-done → PARLOAD model phase
(`loaddesc=loading_models`). Last samples: **loaddone=186 of
512 (36%)**, still climbing steadily (173→186 across the final
seconds) — the load was healthy until the instant it wasn't.
No episodes: "the engine never parked" (digest), no W31END —
the sampler streamed until the process died under it.

**Never reached:** load completion, the cinematic, gameplay —
and therefore the B33 ignition point (post-load free play,
HK_MENUGATE after game-on). B33's completed bracket was
469.5 s; B34 died ~207 s into its bracket. **No load-duration
comparison is possible and none is claimed.**

### 2.2 The TouchKB fix — alive, unexercised, still unverdicted

- `fbtimo=0` in **all 738 samples** — the bounded bottom-UI
  frame-open never once hit its 8 ms budget.
- `fbmaxwait` peaked at **7 ms** (736 of 738 samples sit at the
  7 ms plateau) — the poll was genuinely waiting out ordinary
  in-flight frames in the menu phase and absorbing them, which
  is the fix working as priced, at one millisecond under its
  own trip line.
- But the run produced **no RINGFENCE distress episode** and
  never reached the post-load housekeeping stretch where B33
  parked. The fix's falsifier (patch 41 §3: fbtimo climbing
  while engframes advance, under distress) **did not run**.
  Verdict on the fix: **no verdict** — B34 neither proves nor
  refutes it. It stays the first reading on B35's card.

### 2.3 Auto-discovery — never fired (open defect)

`W31NET … disc=listen` (the bind succeeded; discovery armed),
then **`disc=0` in all 738 W31 lines and no `W31DISC` line of
either flavour, ever.** The stream stayed on limited broadcast
(255.255.255.255:39731) for the full 4 min 50 s, and the chunk
pacing stayed at the 4 ms broadcast rate (the 1 ms unicast rate
never unlocked). Both sides implement the spec on paper — the
app broadcasts `W2BEACON v=3 port=39731` from its listener
socket every beacon interval (wcore.py `send_beacon`), the
console polls every 250 ms wake with an exact tag compare
(§1.3) — yet no beacon was ever adopted. From the console's
capture alone the failure is unobservable by construction: the
console cannot log what never arrived, and the app swallows
beacon send errors silently (`except OSError: return False`).
Candidates, in order: (a) the app's beacon never leaves the PC
(send failing silently, or bound in a way Windows won't
broadcast from); (b) PC→console broadcast delivery on this
WLAN/AP differs from the proven console→PC direction; (c) a
console-side receive subtlety the source read doesn't show.
**Not convicted; carried to B35 with a probe** (§4): the
console must log a receipt for *any* received datagram (count +
first tag seen) so the next run separates "nothing arrives"
from "arrives but mismatched", and the app should surface
beacon send failures instead of swallowing them.

### 2.4 Receipts

- **PREP lane closed** line present (build34.log:1375) ✓ — the
  lane stayed closed; PARLOAD (a different, older mechanism)
  did the load's parallel work, as patch 41 §5 says.
- **Screenshots:** SHOTSTAT frame=12 req=16 sent=12 dropped=4
  chunkfail=0 — 12 periodic frames fully sent, 4 requests
  dropped by the frame-open discipline (by design), zero chunk
  failures console-side. The app assembled frames on hardware
  **for the first time** (Nate's live screenshot: 5 ok in view,
  filmstrip filling; the packet saves 7). All 12 shots are from
  the menu phase — the sender does not fire during the load.
- **NETRICSA / class 79:** not exercised (never in game) —
  10th card owed. **TEXARM:** build34.log carries only the
  standing boot line (`arm=0 applied to 1 textures`); no vista
  pair was possible. Both fold into B35's card again.

---

## 3. The screenshot content — real menu, wrong colours

Nate, on the assembled frames: *"there but [not] possible to
really see yet."* The packet's saved PNGs confirm him precisely.

**What the frames actually show:** the game's main menu —
legible text, correct layout, correct geometry (the menu-item
column and the big logo block are both readable in frame 8).
Content changes across the run in three groups (frames 1/4/6
identical, 8/10 identical, 12 different) — a mostly-static menu
with small changes, consistent with menu navigation. **Surface,
timing, orientation, downscale geometry: ACQUITTED.**

**The defect:** the colour is drowned in dark green. Full-frame
census of frame 8: the dominant pixels are (0,16,0), (0,12,0),
(0,20,0) — red and blue channels are zero across ~94% of the
frame; only ~1,400 of 24,000 pixels carry any R or B at all
(the near-white text cores, max 255/255/255). The logo — a
large saturated red/gold object on the real screen — reads as
bright **green**. No lighting of the actual menu produces
R≈B≈0 with G carrying the picture.

**Where it is not:**
- **Not the app.** `rgb565_to_ppm` (wcore.py:312) is the
  textbook decode (LE word, R=(v>>11)&0x1F, G=(v>>5)&0x3F,
  B=v&0x1F, standard expansion). The green was in the bytes the
  console sent.
- **Not byte order.** Re-decoding frame 8 with each 16-bit word
  byte-swapped floods the frame saturated red — strictly worse.
- **Not the chunk protocol** (byte-exact per the frame
  diagnosis's selftest; SHOTSTAT chunkfail=0) and **not the
  2×2 downscale** (channel-neutral averaging — it cannot delete
  two channels).
- **Not the source surface or the remap** (geometry and text
  are right; a permutation cannot change colours).

**Convicted:** the console's capture transfer as configured —
`C3D_SyncDisplayTransfer` with `IN_FORMAT(RGBA8) →
OUT_FORMAT(RGB565)`, `SCALING(NO)`, from the RGBA8 top target
(Gfx_CTR.cpp `Sam3DSWitnessShotSend`). The staging buffer's
RGB565 already holds green-only pixels before chunking: R and
B are lost (or never routed) **inside the transfer conversion
step as this port drives it**. The exact sub-cause (flag word
vs format pairing vs the port's presentation-path flag
heritage) is **not** decidable from the packet — it needs one
desk probe, carried to B35 (§4): capture the same static menu
three ways — current flags, `RAW_COPY` RGBA8 with CPU-side
conversion, and one format variant — and compare channel
censuses. Note this defect is **first-visible in B34, not
proven new in B34**: B32/B33's frames never assembled anywhere,
so no earlier hardware frame exists to acquit or convict. The
sender has likely been green since it shipped; only now can
anyone see it.

---

## 4. B35 carry list

1. **THE CRASH FIX (first, gates everything):** serialise
   `PrepareModelForRendering` — a mutex around the prepare
   (the strip-builder scratch `_atri`/`_atriDone` and its
   counters are one shared workspace; prepares are load-time,
   so a lock costs nothing the render path can feel), **or**
   make the scratch per-worker. The lock must cover the whole
   prepare, including the profile-timer calls inside it (the
   same shared-state shape). Add the same-shape audit of every
   file-static scratch reachable from `ParWorkerProc` while the
   tree is open. Gate: Azahar load with both PARLOAD workers
   forced through items 201/202 concurrently; hardware receipt
   = a full load with items 201 **and** 202 printing
   `load end`, in either order, overlapped or not.
2. **Discovery probe (now load-bearing):** console logs a
   receipt for any received datagram (count + first tag);
   app surfaces beacon-send failures. B35's video sender is
   unicast-only by design — shipping it on top of an adoption
   path that has never fired would stream video at a broadcast
   target it was designed never to use. Probe first, sender on
   top, same build.
3. **Screenshot colour probe:** the three-way capture
   comparison of §3 (current flags / RAW_COPY+CPU convert /
   one variant) against the static menu, read by channel
   census. Small, desk-sized, decisive.
4. **SAMPLERCHK** (texarm-desk-study §5) — rides as already
   specced; unchanged by this verdict.
5. **Vblank falsifier stamps** (fence-distress-research: both
   frameCounters + queue depth + last-submit class in the
   witness cell) — rides as already specced; unchanged.
6. **Console video sender (W2VID)** — still B35's headline
   feature, now explicitly sequenced *after* items 1–2 in the
   same build: the crash fix removes the load's landmine, the
   discovery probe gives the sender a target it can trust.
   The app's back-channel is now hardware-proven inert against
   a non-video console (this run), so the sender's ACK/MODE
   handling lands on a tested surface.
7. **Card, again:** the TouchKB fix's first real reading
   (fbtimo under distress, post-load — §2.2), NETRICSA map
   page (class 79, 10th asking), TEXARM vista pair — plus the
   load completing at all, which is item 1's receipt.

*Filed from: ghostpacket-SAM-34-20261206-234531.zip (summary,
digest, witness log, frames 1–12), build34.log,
build34-witness.log, crash_dump_00000041.dmp (official Luma
parser + symbolication against the B34 gate ELF), patch doc 41,
the B34 Sources (Gfx_CTR.cpp, RenderModel_View.cpp,
Templates/StaticArray.h), the Witness app sources (wcore.py,
wvideo.py, wframes.py), and build33.log for the serialisation
comparison.*
