# Sam B37 — spend 4 (E3: F4 rewiring) + carried-items CODE-SITE DESIGN

**Date:** Dec 7, 2026. **Kind:** DESIGN ONLY — paper. No code in
the B36 tree (or anywhere) was edited by this note. Draft code
below is for the B37 implementer to transcribe, with file:line
anchors against the B36 tree at
`phase2/build36/Sources/`. Research basis:
`phase2/b37-mechanism-research.md` §E3 and §5 item 5.

Files named throughout:

- **GC** = `Engine/Graphics/Gfx_CTR.cpp`
- **GW** = `Engine/Graphics/Gfx_wrapper_CTR.cpp`
- **GH** = `Engine/Graphics/Gfx_CTR.h`

---

# PART A — F4: move the arm counter + switch into the funnel

## A.1 The defect, restated from the four functions

F4 state today (GC:204–218):

```cpp
static INDEX CTR_iF4Arm = 0;              // 0 = SYNCDRAW, 1 = NONBLOCK+fence
static INDEX CTR_ctF4Begins = 0;          // engine begins on this arm
static u64   CTR_aullF4WaitMs[2] = { 0, 0 };
static INDEX CTR_actF4Begins[2]  = { 0, 0 };
#define CTR_F4_ARM_FRAMES 900
```

The four frame-open functions, as read:

1. **`CTR_OpenFrameFlags( BOOL bClear, u8 uFlags)`** — GC:235–286.
   The single funnel: every citro3d begin in the port passes
   through it. On success it sets `CTR_bInFrame = TRUE` (GC:262)
   and runs the booking block (GC:266–273), which already books
   the begin's wait into `CTR_aullF4WaitMs[CTR_iF4Arm]` and
   increments `CTR_actF4Begins[CTR_iF4Arm]` — for **every**
   successful begin on **every** path. The booking block sits
   strictly after the success point: a failed NONBLOCK open
   returns at GC:243, and the B21 recovery (FrameEnd + SYNCDRAW
   retry, GC:257–260) falls through to the same single booking.
2. **`CTR_OpenFrame( BOOL bClear)`** — GC:288–323. The arm
   *chooser* and, today, the arm *counter*. Arm 1: bounded fence
   `gxCmdQueueWait(…, 250 ms)` then
   `CTR_OpenFrameFlags( bClear, C3D_FRAME_NONBLOCK)` (GC:298–310);
   on refusal it falls through to the SYNCDRAW open (GC:314).
   Arm 0: SYNCDRAW open directly. `CTR_ctF4Begins` is incremented
   **only here** (GC:302–307 arm-1 success, GC:316–322 arm-0
   success, both additionally gated on `bClear`), and the arm
   flip + `F4AB` print also live here. Callers:
   `CTR_BeginFrame` (GC:370) and the GX-budget force-cycle
   (GC:3207, `CTR_OpenFrame( FALSE)`).
3. **`CTR_BeginFrame( void)`** — GC:351–395. The engine's begin.
   If `CTR_bInFrame` is already TRUE it absorbs the begin as a
   re-begin (`CTR_ctRebegins++`, GC:354–367) and **never calls
   `CTR_OpenFrame`** — this is the bypass: 80,655 rebegins vs
   12,600 ended frames in B36. Only a closed-frame begin reaches
   `CTR_OpenFrame( TRUE)` (GC:370).
4. **`CTR_BeginFrameForBottomUI( void)`** — GC:4034–4063. When
   it runs first it opens the shared citro3d frame **directly**
   via `CTR_OpenFrameFlags( TRUE, C3D_FRAME_NONBLOCK)`
   (GC:4039), in a 0.5 ms poll loop against an 8 ms budget
   (the B34 class-80 fix — this path must stay NONBLOCK and
   must stay a poll). Every frame it wins, the engine's later
   `CTR_BeginFrame` becomes a re-begin per (3), and
   `CTR_OpenFrame` — and with it the arm counter — never runs.

Plus a fourth funnel caller the research did not name:
**`CTR_ReopenFrameNonBlock`** (GC:329–336), the B19/B21
ring-sync recovery, calling
`CTR_OpenFrameFlags( TRUE, C3D_FRAME_NONBLOCK)` at GC:333.
It is the "reopen" leg of the per-path split below.

Net: the counter sat on the one path most begins bypass;
the booking sat on the funnel and ran for all of them.
`f4wait[0]` climbed all run while `f4arm` never left 0 —
the instrument's two halves wired to different funnels (§E3).

## A.2 The fix — design invariants

- **The A/B design is unchanged:** 900 begins per arm
  (`CTR_F4_ARM_FRAMES`, GC:218), arm 1 = bounded 250 ms fence
  (`gxCmdQueueWait`) before the NONBLOCK open, arm 0 =
  SYNCDRAW, arms alternate, `F4AB` line prints on each flip.
- **Only the counting/switching moves.** The funnel does
  **not** choose or override flags. Flag choice stays exactly
  where it is today: `CTR_OpenFrame` picks fence+NONBLOCK vs
  SYNCDRAW from `CTR_iF4Arm` (GC:298/314); the bottom-UI path
  keeps its NONBLOCK poll contract (B34); the reopen path
  keeps NONBLOCK; force-cycles (`bClear=FALSE`) keep
  SYNCDRAW. Letting the funnel override flags by arm would
  break the bottom-UI poll's class-80 fix and the
  force-cycle's mid-frame-surgery contract — the draft
  therefore moves the *counter* and the *flip*, not the
  *choice*.
- **Counting is keyed on the funnel's own begin count:**
  one increment per **successful** funnel begin, taken in
  the existing booking block (GC:266–273), which only
  executes after `C3D_FrameBegin` has succeeded (see the
  double-count audit, §A.5).
- **One deliberate keying change vs B36, named:** B36's
  counter additionally required `bClear` (force-cycle opens
  were excluded). The funnel booking has no such gate, and
  §E3 directs keying on the funnel count, so B37 counts
  every successful funnel begin including the rare
  `bClear=FALSE` force-cycle opens. Force-cycles are
  flood-only events; outside a flood they do not occur, and
  inside one the arms advancing faster is harmless to the
  A/B's reading (the wait totals are per-arm sums, and the
  force-cycle's wait books to whichever arm is current,
  exactly as its booking already did in B36).

## A.3 Draft code

### A.3.1 State block — GC:204–218 (edit in place)

Add the funnel total + the per-path split beside the existing
F4 state; retitle `CTR_ctF4Begins`' comment (it now counts
funnel begins, not "engine begins"):

```cpp
static INDEX CTR_iF4Arm = 0;              // 0 = SYNCDRAW, 1 = NONBLOCK+fence
static INDEX CTR_ctF4Begins = 0;          // SAM3DS B37: funnel begins on this arm
static u64   CTR_aullF4WaitMs[2] = { 0, 0 };
static INDEX CTR_actF4Begins[2]  = { 0, 0 };
#define CTR_F4_ARM_FRAMES 900
/* SAM3DS B37 (E3): the funnel census. CTR_ctF4FunnelBegins
 * counts every successful CTR_OpenFrameFlags begin (the arm
 * counter above is keyed on it); CTR_actF4Path[] splits the
 * same begins by entry path so a future non-engagement is
 * visible on one PHASE2 line instead of one verdict. */
static INDEX CTR_ctF4FunnelBegins = 0;
static INDEX CTR_actF4Path[3] = { 0, 0, 0 };  // 0=OpenFrame 1=bottom-UI 2=reopen
#define CTR_F4PATH_OPENFRAME 0
#define CTR_F4PATH_BOTTOMUI  1
#define CTR_F4PATH_REOPEN    2
```

### A.3.2 Funnel signature + booking block — GC:235, GC:266–273

The funnel gains a path tag (three callers, four call sites —
see A.3.3). The arm increment + flip move into the existing
booking block, **after** the wait booking, so begin #900's
wait books to the arm that actually opened it:

```cpp
static BOOL CTR_OpenFrameFlags( BOOL bClear, u8 uFlags, INDEX iF4Path)
{
  // ... body unchanged down to the booking block (GC:266) ...
  {
    const u64 ullWait = osGetTime() - tmBeginT0;
    CTR_ullBeginWaitMsWin += ullWait;
    CTR_ctBeginWaitsWin++;
    CTR_aullF4WaitMs[CTR_iF4Arm] += ullWait;
    CTR_actF4Begins[CTR_iF4Arm]++;
    /* SAM3DS B37 (E3): the arm counter + switch live HERE, in
     * the funnel every begin passes through -- B36 counted in
     * CTR_OpenFrame, which the bottom-UI-first path bypasses
     * entirely (the engine begin then absorbs as a re-begin),
     * so arm 1 never engaged in 12,675 begins. This block runs
     * exactly once per successful begin (see the design
     * note's double-count audit). */
    CTR_ctF4FunnelBegins++;
    CTR_actF4Path[iF4Path]++;
    CTR_ctF4Begins++;
    if( CTR_ctF4Begins>=CTR_F4_ARM_FRAMES) {
      CTR_ctF4Begins = 0;
      CTR_iF4Arm = 1 - CTR_iF4Arm;
      CPrintF( TRANS("SAM3DS B37 F4AB arm=%s (next 900 funnel begins) f4beg=%d f4path=%d,%d,%d\n"),
               CTR_iF4Arm ? "NONBLOCK+fence" : "SYNCDRAW",
               (int)CTR_ctF4FunnelBegins,
               (int)CTR_actF4Path[0], (int)CTR_actF4Path[1],
               (int)CTR_actF4Path[2]);
    }
  }
  // ... rest unchanged ...
}
```

(If the implementer prefers the B36 F4AB wording verbatim,
keep two prints; the single-print form above preserves both
arm names and adds the census at the flip moment. Either is
acceptable — the arm name and the 900-begin cadence are the
contract, not the string.)

### A.3.3 Call sites — the only other edits in Part A

| Site | B36 text | B37 change |
|---|---|---|
| GC:301 (`CTR_OpenFrame`, arm-1 attempt) | `CTR_OpenFrameFlags( bClear, C3D_FRAME_NONBLOCK)` | append `, CTR_F4PATH_OPENFRAME` |
| GC:314 (`CTR_OpenFrame`, SYNCDRAW) | `CTR_OpenFrameFlags( bClear, C3D_FRAME_SYNCDRAW)` | append `, CTR_F4PATH_OPENFRAME` |
| GC:333 (`CTR_ReopenFrameNonBlock`) | `CTR_OpenFrameFlags( TRUE, C3D_FRAME_NONBLOCK)` | append `, CTR_F4PATH_REOPEN` |
| GC:4039 (`CTR_BeginFrameForBottomUI` poll) | `CTR_OpenFrameFlags( TRUE, C3D_FRAME_NONBLOCK)` | append `, CTR_F4PATH_BOTTOMUI` |

And in `CTR_OpenFrame` (GC:288–323): **delete** the two
counter/flip blocks (GC:302–307 and GC:316–322). What remains
is exactly today's chooser — fence + NONBLOCK attempt under
arm 1 with SYNCDRAW fall-through, plain SYNCDRAW under
arm 0 — reading `CTR_iF4Arm`, which the funnel now flips.
The stale comment at GC:290–297 ("arm selection…") should be
reworded to say the counter/switch moved to the funnel (E3);
the fence rationale in it stays.

No other callers of `CTR_OpenFrameFlags` exist in the tree
(grep-verified: GC:301, 314, 333, 4039 are all of them).

## A.4 PHASE2 — new fields

Print site: GC:3447–3458 (inside `CTR_EndFrame`'s
300-frame heartbeat block; format string at GC:3447, F4 args
at GC:3454–3455). Existing fields `f4arm=%d f4wait=%d,%d`
are **kept unchanged**. Append two fields immediately after
`f4wait`:

```
f4beg=%d f4path=%d,%d,%d
```

- `f4beg` = `CTR_ctF4FunnelBegins` — lifetime successful
  funnel begins (the count the arm switch is keyed on).
- `f4path` = `CTR_actF4Path[0], [1], [2]` — lifetime split:
  OpenFrame / bottom-UI / reopen, in that order.

Resulting line fragment:

```
… f4arm=%d f4wait=%d,%d f4beg=%d f4path=%d,%d,%d mixer=unmeasured …
```

with args appended in the same order after the existing
`(int)CTR_aullF4WaitMs[1]`. Both new counters are lifetime
(not windowed), deliberately: the B36 failure mode was a
lifetime fact (arm never flipped in 12,675 begins) that a
windowed field could have hidden. Sanity relation a reader
can check on any line: `f4beg == f4path[0]+f4path[1]+f4path[2]`
and `f4beg == f4-begins[0]+f4-begins[1]` (the
`CTR_actF4Begins[]` sum — not printed today; printing it is
**not** required, the two relations above already close the
books with `f4beg` + `f4path`).

**Registered expectation (from §E3, restated):** on B37's
first run the arm flips at funnel-begin 900 inside the
menu/load window — the bottom-UI path opens most menu
frames, so `f4path` should show the bottom-UI leg dominant
in the menu window, and the first `F4AB` line + arm-1
`f4wait[1]` growth appear in the same run, not the third.

## A.5 Double-count audit — every way a begin could count twice

1. **Bottom-UI poll retries (GC:4038–4040).** One logical
   bottom-UI open calls the funnel repeatedly (0.5 ms poll,
   8 ms budget). Only the successful call reaches the
   booking block: a failed NONBLOCK open returns at GC:243,
   before `CTR_bInFrame` is set and before any booking.
   Failed polls count **zero**. ✓
2. **`CTR_OpenFrame` arm-1 fall-through (GC:301 → GC:314).**
   Fence, NONBLOCK attempt, SYNCDRAW on refusal: the failed
   attempt never books (same GC:243 return); the SYNCDRAW
   success books **once**. One logical begin, one count,
   whichever arm/flag actually opened it — and its wait
   books to the arm that was current, as in B36. ✓
3. **B21 in-funnel recovery (GC:257–260).** `C3D_FrameBegin`
   FALSE → `C3D_FrameEnd` + SYNCDRAW retry, inside the one
   funnel call. The booking block executes once, after the
   final success. ✓
4. **Absorbed re-begins (GC:354–367).** `CTR_BeginFrame`
   with a frame already open never calls the funnel — a
   re-begin is not a citro3d begin and is not counted. The
   80,655-strong re-begin population stays visible on its
   own HB field (`rebegins=`, GC:3319); it simply stops
   being the invisible majority that starved the counter. ✓
5. **Force-cycle opens (GC:3207).** `CTR_OpenFrame( FALSE)`
   passes the funnel once per force-cycle and counts once,
   tagged `CTR_F4PATH_OPENFRAME`. Not a double-count — a
   genuine citro3d begin — but it does mean the OpenFrame
   leg of `f4path` mixes engine begins and force-cycle
   begins. Named here so a flood run's `f4path` is read
   correctly; separating them is a fourth path tag if a
   future verdict ever needs it, deliberately not added now.
6. **Threading.** All four funnel call sites run on the
   frame-loop thread (engine begin, budget check, ring-sync
   recovery, bottom-UI housekeeping). The witness sampler
   only *reads* PHASE2's printed values; the F4 statics
   gain no new cross-thread writer. No lock, no volatile
   change — same discipline as the existing booking. ✓

---

# PART B — Carried items

## B.1 SAMPLERCHK — menu-window arm (the class-42 readback, third build owed)

### B.1.1 Where it arms today, and its settle gate

**Arming site** — GW:1043–1057, inside `CTR_EmitState`, at
the DEEPCHK first-bind site (DEEPCHK readback at GW:1046,
SAMPLERCHK arm at GW:1054–1057):

```cpp
if( !CTR_bSamplerChkRan && !CTR_bSamplerChkArmed
    && CTR_bWorldClipArmed && ptx->iLevels>=3) {
  CTR_bSamplerChkArmed = TRUE;
}
```

Flags at GW:875–881 (`CTR_bSamplerChkArmed` /
`CTR_bSamplerChkRan`). The gate `CTR_bWorldClipArmed` is
the game-on edge: it is set by `CTR_ArmWorldClip()` at the
first `RenderScene`, so menu binds precede it and never
arm — B36 armed **only post-game-on**, by design.

**Probe + readback chain.** `CTR_SamplerChkProbe()`
(GW:1863–1928) runs at the `CTR_EndFrame` seam (called
GC:3259): builds the four synthetics through the production
upload path, draws four quads, sets
`CTR_bSamplerChkPending`, and calls
`Sam3DSWitnessSamplerChkRequest()`. The shot thread
executes the readback in `Sam3DSWitnessSamplerChkExecute`
(GC:1736–1762).

**The settle gate (readback side)** — GC:1744–1761: frame
closed (`Sam3DSWitnessWaitFrameClosed( 2000)`) **and**
queue settled (`Sam3DSShotQueueSettled( 2000)`, GC:1519–1540:
`gxpend == 0` on two polls 50 ms apart inside the budget).
Anything else completes the probe as NOREAD with the reason
printed (`samplerchk skipped: queue not settled pend=%d`).
B36's outcome: armed post-game-on, executed, **NOREAD ×4 at
pend=3** — the gate working as designed on a distressed
queue; the class-42 verdict itself still uncollected.

### B.1.2 The B37 addition — arm in the settled post-boot menu window

Minimal shape: **one exported predicate in GC + one
disjunct at the existing arm site in GW.** Nothing else in
the chain changes; in particular the readback's settle
gate is not touched (B.1.3).

**What marks "settled menu" in code** — three conjuncts,
all readable inside GC:

1. **Menu stage:** the menu LOADTIMER mark has fired. That
   mark is the first `CTR_EndFrame` (GC:3287–3300, the
   `bMenuMarked` block: "the first presented frame is the
   menu coming up"). The draft records the frame count at
   the mark in a new file-static.
2. **Frames elapsed:** ≥ 300 ended frames since the mark
   (`CTR_ctFramesEnded`, GC:111 — one full PHASE2 window;
   ≈5 s at menu cadence), so the arm cannot fire during
   the boot/menu-entry burst.
3. **Queue settled, single-poll:** `CTR_GxQueuePending`
   (GC:150–156, file-static in GC — one reason the
   predicate lives in GC, not GW) reads `pend == 0` at
   the moment of the arming bind. This is an *arming*
   condition only — a light, instantaneous sample, not
   the readback's sustained-settle test.

**Draft — GC, beside the F4/menu-mark machinery:**

```cpp
/* SAM3DS B37 (carried, samplerchk-spec follow-through):
 * the frame count at the menu LOADTIMER mark (set in
 * CTR_EndFrame's bMenuMarked block below); -1 until then. */
static INDEX CTR_ctFramesAtMenuMark = -1;

/* SAM3DS B37: TRUE when the settled post-boot MENU window
 * is open for SAMPLERCHK's menu arm: menu mark passed,
 * >= 300 frames ended since it, and the GX queue empty at
 * this poll. An ARMING predicate only -- the readback's
 * own settle gate (Sam3DSShotQueueSettled in the witness
 * execute) is unchanged and still decides NOREAD. */
BOOL CTR_SamplerChkMenuWindow(void)
{
  if( CTR_ctFramesAtMenuMark<0) return FALSE;
  if( CTR_ctFramesEnded - CTR_ctFramesAtMenuMark < 300) return FALSE;
  int iPend, iMax;
  CTR_GxQueuePending( &iPend, &iMax);
  return iPend==0;
}
```

Set the mark inside the existing block (GC:3288–3291):

```cpp
    static BOOL bMenuMarked = FALSE;
    if( !bMenuMarked) {
      bMenuMarked = TRUE;
      CTR_ctFramesAtMenuMark = CTR_ctFramesEnded;   // SAM3DS B37
      ...
```

Declare it in GH after the `CTR_SamplerChkProbe`
declaration (GH:133):

```cpp
/* SAM3DS B37: settled-menu arming predicate for SAMPLERCHK
 * (defined in Gfx_CTR.cpp; see CTR_EmitState's arm site). */
BOOL CTR_SamplerChkMenuWindow(void);
```

**Draft — GW arm site (GW:1054–1057), one disjunct added:**

```cpp
    // SAM3DS B37 (carried): the menu window is a second
    // arming habitat -- a settled queue the run reaches
    // BEFORE game-on. B35/B36 armed only post-game-on
    // (CTR_bWorldClipArmed), and B36's queue never settled
    // there (NOREAD at pend=3). The predicate (menu mark +
    // 300 frames + pend==0 at this bind) lives in
    // Gfx_CTR.cpp; the readback's settle gate is unchanged.
    if( !CTR_bSamplerChkRan && !CTR_bSamplerChkArmed
        && ptx->iLevels>=3
        && (CTR_bWorldClipArmed || CTR_SamplerChkMenuWindow())) {
      CTR_bSamplerChkArmed = TRUE;
    }
```

The probe then runs at the next `CTR_EndFrame` seam
(GC:3259) exactly as today — synthetics built, quads drawn
into one menu frame (bottom strip, y 236–240 — the same
one-frame footprint the post-game-on probe has always had),
readback requested.

### B.1.3 What is deliberately NOT changed

- **The readback settle gate stays at full strength.**
  `Sam3DSWitnessSamplerChkExecute` (GC:1736–1762) and
  `Sam3DSShotQueueSettled` (GC:1519–1540) are untouched:
  frame-closed 2 s budget, `gxpend==0` twice 50 ms apart.
  The menu arm changes **when the probe is armed**, never
  **whether the readback trusts the queue**. If the queue
  is distressed at execution time, B37 prints the same
  designed NOREAD with the same reason line.
- **One-shot semantics stay.** `CTR_bSamplerChkRan`
  latches at the probe (GW:1868): a menu-window shot
  consumes the run's single readback, and the post-game-on
  arm will not re-fire. That is the trade the brief's §5
  item 5 accepts — the menu is the settled habitat B36
  never tried, and a second shot would be a spec change,
  not a minimal addition. Named here so the B37 verdict
  reads a menu NOREAD correctly: it closes the item for
  that run, it does not leave a game-on retry pending.
- **Flagged risk for the implementer (not silently
  designed around):** the arm still requires a bind of a
  texture with `iLevels>=3` at the predicate moment. Menu
  binds are dominated by the frontend population (the M3
  pre-upload set); the source alone does not prove a
  ≥3-level texture binds in the settled menu window. If
  the B37 gate's menu soak shows the predicate open but
  no arm, the fallback is a one-line variant — arm from
  the `CTR_EndFrame` seam when the predicate first holds,
  via a small exported setter next to GW:880 — and this
  note should be amended with that reading rather than
  the threshold quietly dropped (the ≥3 condition is the
  spec's "synthetics enter amid a deep-chained
  population" requirement, §3.1 of the samplerchk spec).

## B.2 Colour bars arm (C2 / `W31COLOURB`) — why it never fired in B36; B37 change verdict

**The machinery.** The colour probe lives on the witness
side of GC. Arming: the sampler thread, at a periodic-still
slot (`!bParked && (ctSamples % 20)==0 &&
snap.iFrames!=iLastShotFrames`, GC:2824–2845), sets
`Sam3DS_bColourArmed = TRUE` and signals the shot thread
(GC:2836–2838) — once per run (`Sam3DS_bColourDone` latch,
GC:1792). The shot thread's proc picks it up when no shot
request is pending (GC:2309) and runs
`Sam3DSWitnessColourRun()` (GC:2004–2052), which is:
settle gate → A/Bp captures (`W31COLOUR`) → Bpp
known-answer (`W31COLOURK`) → **bars**: `CTR_ColourBarsArm()`
(GC:2030; GW:1676–1680, 180-frame window), wait ≤3 s for
`CTR_ColourBarsDrawn()`, then frame-closed + settled again
(GC:2037–2039) and the per-patch census
`Sam3DSColourBarsCensus` printing `W31COLOURB arm=%s
patch=%d mean=(…) expect=(…)` (GC:1974–2002, prints at
GC:2041/2043). The bars themselves draw at the
`CTR_EndFrame` seam via `CTR_ColourBarsProbe()` (GC:3264;
GW:1684–1724).

**Why it never fired in B36 — precisely.** The arm *did*
fire: the sampler armed the probe and the shot thread ran
it. The run died at `Sam3DSWitnessColourRun`'s **first**
gate, `Sam3DSShotQueueSettled( 3000)` (GC:2013): the
witness log's only colour line in the whole B36 run is
`W31COLOUR skipped: queue not settled pend=4`, after which
the function returns. Everything downstream of that gate —
the A/Bp captures, Bpp, `CTR_ColourBarsArm()` — never
executed. The bars were therefore never armed
(`CTR_iColourBarsFramesLeft` stayed 0, GW:1674), never
drawn (`CTR_ColourBarsProbe` inert at every EndFrame),
and never censused: zero `W31COLOURB` lines, as the B36
verdict records (receipt 6). The queue never offered a
settled moment at the attempt: the run's habitats were the
load, then the intro-wait session under distress — pend=4
at the one attempt the run got.

**Does B37 need a code change for the bars to fire in a
settled menu? The mechanism rides unchanged.** Nothing in
the arming chain is stage-gated: the sampler arms at the
first periodic-still slot with frames flowing, menu
included; the run's gates are purely queue-state gates.
A settled menu — `gxpend==0` sustained, the menu's normal
state — passes `Sam3DSShotQueueSettled( 3000)`, the bars
arm, draw within their 180-frame window, and census under
both flag sets. No edit to the arm, the run, the bars, or
the census is required, and none is drafted.

**One latch caveat, stated as an optional hardening, not
a requirement:** `Sam3DSWitnessColourRun` sets
`Sam3DS_bColourDone = TRUE` at entry (GC:2006–2007),
*before* the settle gate — so a first attempt that lands
in a distressed moment (e.g. a periodic slot during the
load) spends the run's only attempt, exactly as B36's
pend=4 skip did, and a later settled menu gets nothing.
Whether B37 repeats that depends on when the first
periodic slot lands relative to the menu settling — a
timing fact, not a code fact. If the B37 brief wants the
bars reading *guaranteed* a settled-menu attempt, the
minimal hardening is: on the settle-skip return only,
clear `Sam3DS_bColourArmed` **without** latching
`Sam3DS_bColourDone`, with a bounded retry count (suggest
12 attempts ≈ the sampler's 5 s slot cadence for a
minute) after which the latch sets as today. This note
takes no position beyond naming it: the spend-1 content
fix is what creates the settled menu; the latch decides
whether the probe is still alive when it arrives.

## B.3 F2 (texture units) — what its A/B requires; B37 unblock status

F2 turns on the PICA's real texture units (`gl_ctTextureUnits`
still reports 1): it changes the vertex format (a second
texcoord set in `CTRVtx`), the shader attribute layout, and
requires TEV combiner setups for every `STXF_BLEND_*`
combination the engine's merged multitexture paths emit
(walk-cost-research W1; b36-brief F2; patch 43 §3 "NOT
LANDED"). Its per-blend-class visual A/B therefore requires,
**for each blend class separately** (base+shadow, +detail,
and each remaining `STXF_BLEND_*` combo the merged paths can
produce), a same-scene comparison of merged-path output
against the known-good single-texture output, close enough
to convict a wrong combiner setup — a class that blends
wrong does not announce itself in any counter; it looks
like a slightly wrong picture, which is precisely the
failure B36 shipped blind (research §E0.3: PHASE2 prices
time, and a wrong-content quad costs what a right one
costs). Nothing in B37's spends changes the vertex format,
the TEV plumbing, or F2's implementation surface, so B37
unblocks **nothing about landing F2** — what it unblocks
is the *gate*: spend 1's content eye (the menu census, the
settled-menu SAMPLERCHK readback, and the Azahar visual
gate on the real user path) is the first instrument set in
the programme that could actually run a per-blend-class
A/B and read its result. Per §5 item 5 F2 stays behind
that gate and does not jump the queue ahead of it; the
honest B37 statement is "F2's gate becomes runnable,"
not "F2 becomes landable."

## B.4 F3 (persistent static-brush geometry) — what its A/B requires; B37 unblock status

F3 caches each static brush polygon's interleaved
vertex+texcoord+colour+index block in linear memory at
first draw, so the per-frame walk becomes bind-and-draw of
cached blocks (walk-cost-research W2 phase 1; patch 43 §3
"NOT LANDED"). Its visual A/B requires showing cached
geometry is pixel-identical to rebuilt geometry **across
the invalidation surface** — shadow-map updates,
hue/saturation cvar changes, detail-bias changes — because
the failure mode is not a crash but a stale block: a
shadow that stops moving, a colour shift that never
arrives, visible only to an eye comparing before/after on
the same view, per invalidation class. It additionally
carries a sequencing dependency F2 does not: the HELD
register ties the geometry work behind F2's numbers
(patch 43 §3), and a cached block's layout depends on the
vertex format F2 changes — landing F3 first would bake
the single-unit format into every cached block and make
F2 re-cut the cache. B37 unblocks F3 even less directly
than F2: the same content-eye dependency (spend 1) applies
to its A/B, and F2's A/B verdict still stands in front of
it. Nothing in B37 should be read as F3 progress; its
carried status is unchanged — named, gated, queued behind
F2, which is queued behind the eye B37 spend 1 builds.

---

## Sources

- B36 tree (all anchors verified by direct read/grep this
  pass): GC (F4 state GC:204–218; funnel GC:235–286;
  `CTR_OpenFrame` GC:288–323; reopen GC:329–336;
  `CTR_BeginFrame` GC:351–395; force-cycle GC:3207;
  EndFrame seams GC:3259/3264; menu mark GC:3287–3300;
  PHASE2 GC:3388–3460; bottom-UI GC:4034–4063; settle gate
  GC:1519–1540; SAMPLERCHK execute GC:1736–1762; colour
  GC:1791–2052; shot proc GC:2309; sampler arming
  GC:2836–2838), GW (SAMPLERCHK flags GW:875–881;
  `CTR_EmitState` GW:980–1067, arm GW:1054–1057; bars
  GW:1674–1724; probe GW:1863–1928), GH:133–142.
- `phase2/b37-mechanism-research.md` §E3, §5 item 5.
- `phase2/hardware-verdict-build36.md` receipts 5–6
  (SAMPLERCHK NOREAD pend=3; no `W31COLOURB` lines) and
  the B36 witness log's single colour line
  (`W31COLOUR skipped: queue not settled pend=4`).
- `phase2/patches/43-build36.md` §3 (F2/F3 not-landed
  register), `phase2/b36-brief.md` (F2/F3/F4 definitions),
  `phase2/walk-cost-research.md` §4 (W1/W2 pricing and
  gates).
