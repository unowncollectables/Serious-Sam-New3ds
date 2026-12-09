# Gate-honesty audit — Build 36, and the new Sam gate standard

Written Dec 7, 2026, after Nate's B36 hardware verdict corrected the
gate's story: the Azahar gate reported PASS — full load, "game-on,"
the crash pair home — and the shipped build gave him a menu with its
text lost (white bars, the emblem blown out green), no gameplay, not
once, and a run killed by the same frame explosion as before. His
photo is the ground truth; this audit is about why the gate could not
see any of that, and the standard that replaces it.

Sources audited: the brief's gate list (`phase2/b36-brief.md` §3),
the gate actually run (`phase2/build36/azahar-gate.sh`,
`azahar-gate-deep.sh`, harness lineage `tools/azahar-sam.sh`), the
build report (`phase2/patches/43-build36.md` §4), the evidence the
gate retained (`phase2/build36/gate-evidence/`), the delivery card
(`builds/test-card-build36.md`), and the corrected hardware verdict
(`phase2/hardware-verdict-build36.md`).

---

# Part 1 — The audit

## 1.1 The gate B36 actually ran, check by check

The brief named nine gates. Every one of them is a log, byte, or
source-text check. Not one of them looks at a picture.

| # | Gate | What it actually measured | What it could not see |
|---|------|---------------------------|------------------------|
| 1 | I2 corpus byte-diff | Decompressed bytes of 6,319 archive members, old zlib vs new zlib, host-side. | Anything about the running game. (A real and total check — of a decoder.) |
| 2 | I3 race audit | A written table of human verdicts on 11 lock sites, from reading code. | Any runtime behaviour; a wrong verdict reads exactly like a right one. |
| 3 | Load gate | Azahar run; the harness **polls the engine log for a literal string** and greps for PARLOAD `load end` lines and L2 reconciliation counters. | The screen. The first tick. Whether a single in-game frame was ever rendered, let alone correct. Hardware GPU behaviour of any kind. |
| 4 | Menu gate | Log stage marks ("menu reached"), a soak past engframes≈25, **zero `gx-budget reset` lines**, M3 pre-upload log lines appearing inside the menu bracket. | Whether the menu's text renders. Whether anything on screen is legible, correctly coloured, or even changing. |
| 5 | U1 grep gate | Source-text counts of frame-open/wait call sites before/after the bottom-UI rebuild. | Any runtime fact whatsoever. |
| 6 | F2 blend A/B | **Not run** — F2 didn't land. The one visual-adjacent gate on the list, and it is the one that didn't happen. | — |
| 7 | TSE gate | A log stage line ("first tick"), **zero CLASS77 lines** (absence of a string), and which SD root the log files landed under. | The TSE screen. And see §1.4: the passing run didn't drive the real selector. |
| 8 | SAMPLERCHK gate | That the check **cannot run** in Azahar: NOREAD is the designed emulator outcome, so the gate passes by the check's own silence. | The class-42 readback question — for the third build running. |
| 9 | Version / TMD parse-back | The shipped CIA's container metadata. | Everything about the game; a packaging fact. |

Two structural facts about this list:

- **The pass conditions are mostly absences and bookkeeping**: a
  string appearing (`load end`, `game on`), a string *not* appearing
  (`gx-budget reset`, `CLASS77`), counters reconciling
  (complete=1, foreign=0), a census matching its prediction
  (MAPICON 18/19). Absence-of-a-symptom-string and
  bookkeeping-balances are the two weakest evidence shapes there
  are, and they were the gate's entire diet.
- **The brief knew, and scoped the honesty too narrowly.** Brief §3
  gate 4 states the menu-gate pass is "necessary, not sufficient" —
  but only about *the park* ("the gate could not reproduce B35's
  park"). The same sentence was never written about the thing the
  gate also couldn't see and Nate actually hit: whether the menu
  *displays*. The caveat covered the failure the programme was
  already afraid of, not the failure that shipped.

## 1.2 Where "game-on" came from — exactly

`LOAD state done / game on` is a `CPrintF` at the end of
`CWorld::Load_t` (`Sources/Engine/World/WorldIO.cpp`, line ~158,
a Build 21-era stamp). It prints when the load *function* finishes:
world file read, entity state applied, registry window closed. It is
printed **from inside the load call itself** — before control returns
to the game loop, before the first world tick, before one in-game
frame is rendered or presented, and with no reference to what any of
those will look like.

The gate's load mode (`azahar-gate.sh`) polls the engine log every
15 s for that literal string and sets `GAMEON=1` on match. That is
the entire content of "game-on" in the gate: **a string match on the
load function's own completion print.**

The word then travelled. Patch 43 §4: "Load gate: PASS — full TFE
load in Azahar … to game-on." The test card: "Full TFE Hatshepsut
load to game-on." The delivery message to Nate: "the load completes
… game-on reached." At each hop the qualifier (a log line, in an
emulator) fell away and the plain-English meaning (the game is on,
you are playing it) took its place. On hardware the same string
printed, the engine then counted 12,675 frames and 322,375 draws —
and the heartbeat's own `live=MOVE` appeared **zero times** in the
run, while Nate watched a frozen, text-less menu. The string was
true. Everything it was allowed to imply was false.

The programme had already been bitten by exactly this shape and
fixed it in exactly one place: B23's gate stopped at game-on and the
TSE session-start destroy crash sat one step beyond it, so the
`tsenew` mode's poll target was upgraded to a first-tick line. The
TFE load mode's poll target was never upgraded. The lesson was
learned for one flavour's crash and not generalised to the claim
itself.

## 1.3 Every point where a counter stood in for a visual fact

1. **"Game-on" string → playable game.** §1.2. The load function
   returning stood in for: first tick run, world rendered, player
   in game.
2. **Engine frame counters and the PHASE2 histogram → "play."**
   Patch 43 cites `hist=9/14/18 in TSE play`; frames counted and
   timed stood in for frames *displaying*. A menu looping a broken
   frame counts frames identically to a game playing — hardware
   B36 proved it (12,675 frames, `live=MOVE` zero times).
3. **`load end` lines → the load works.** PARLOAD's per-item
   bookkeeping is a genuine receipt — for the B34 race fix, which is
   what it was designed to prove. In delivery it was read as "the
   full load passes," full stop: the workers finishing their items
   stood in for the world those items build being reachable and
   renderable.
4. **Draw counts and GPU draw/proc times → rendering.** Submitted
   work stood in for correct pixels. The GPU will happily process
   322,375 draws of garbage.
5. **M3 pre-upload log lines inside the menu bracket → the menu is
   ready.** The gate verified the frontend textures were *uploaded*
   (bookkept) before the menu mark. Nate's photo shows what that
   population looks like on hardware when its presentation is
   broken: text quads drawing as white bars, the emblem a solid
   green blob. The uploads were counted; their display was never
   examined — in the gate or, as it turned out, anywhere.
6. **Zero `gx-budget reset` lines → menu health.** Absence of one
   symptom string stood in for the menu working.
7. **The C0 desk test → colour fixed.** C0 re-decoded **B34's**
   captured frame bytes offline through candidate transforms until
   one produced a legible menu, and verified the re-expansion
   byte-exactly. That proves a correct transform *exists*. It was
   then cited as the colour receipt for B36, whose own capture path
   was never visually verified anywhere: the gate produced no B36
   frame for anyone to look at, and on hardware no clean frame ever
   arrived (colour verdict: NOT collected — third build running for
   the readback, and the sender's first visual proof is still owed).
8. **MAPICON line counts (18 TFE / 19 TSE) → class 79 closed.** The
   gate's receipt was a census of missing-icon lines in the gate's
   *fixture* data root. On Nate's real card the count was zero —
   not because the mechanism failed, but because the receipt was
   measuring the fixture. A gate receipt that doesn't transfer to
   the real data set is a receipt about the gate.
9. **`SELECT choice=` in boot.log → the selector was driven.** The
   harness retries the A key until the log records the choice. The
   log line is the success criterion; the screen is never consulted
   — the same substitution, one level down, inside the harness
   itself.

## 1.4 The screenshots that existed and weren't evidence

The harness is not blind: `azahar-gate.sh` captures frames at every
stage (`shot-1-selector.png`, `shot-3-menu.png`,
`shot-5-inworld.png`, periodic `shot-load-N.png`, deep-mode
`shot-deep-N.png`). B35's gate evidence retained them. For B36:

- `phase2/build36/gate-evidence/` — the evidence the patch doc
  cites — contains **three log files and no images at all**.
- A tree-wide search finds **no `shot-*.png` from any B36 gate run**
  retained anywhere. The only PNGs under `build36/` are the C0 desk
  test's re-decodes of B34's frame.
- Despite that, patch 43 §1 (U1) states: "**Gate screenshot confirms
  the layout in-menu**." A visual claim, in the build report, citing
  a screenshot that is not in the evidence and that no inspection
  record describes. This is the audit's single most concrete
  finding: by B36, "the gate looked at it" had become a form of
  words that could be written without a picture existing.

Whether a B36 menu frame was glanced at on someone's screen during
the run is unknowable from the record — and that is the point: an
inspection that leaves no artefact and no written finding is not a
gate, it's a memory.

## 1.5 The TSE pass bypassed the path it was testing

Patch 43 §4, gate 7, in its own words: the stock script's D-down tap
missed the selector twice under Azahar, so "the passing run used a
variant script with the highlight supplied by a pre-seeded
lastgame.ini — a gate-harness workaround, no port change." The one
gate whose subject is a user-path choice (pick TSE at the selector)
earned its pass with the choice pre-made by a config file — the
auto-launch bypass the real-user-path rule (Dec 5) exists to forbid,
wearing a harness-workaround label. It also means the TSE gate's
pass says nothing about whether a player can actually select TSE —
on the build whose other flavour's menu turned out to be broken.

## 1.6 What Azahar could and couldn't have caught — honestly

Azahar renders through a host-GL shim at ~5–10 % speed, its SD layer
is host files, and its GPU path is not the PICA texture-presentation
path that failed on Nate's hardware. So even a perfect visual gate
in Azahar might have shown a legible menu while hardware showed
white bars — emulator divergence is real, and the programme's own
`emulator-divergence.md` already lists GPU correctness among the
things a gate pass may never claim.

That does not acquit the B36 gate; it indicts it further, in two
ways. First, the gate didn't run the visual check it *could* have
run: an inspected Azahar menu frame would at minimum have proven
the user path end-to-end in the emulator, and the in-world frames
would have proven the world renders and changes — claims the
delivery made anyway, on strings. Second, because divergence is
known, the hardware-only residue (PICA presentation, colour) had to
be carried as *explicitly unproven* into the delivery — instead the
desk test and the counters let it be carried as settled. The new
standard below therefore has two halves: visual proof in Azahar for
everything Azahar can show, and a written unproven-residue list for
everything it can't, which the hardware card — not the delivery
message — is responsible for.

## 1.7 The three biggest lies, in one place

1. **"Game-on" was the load function announcing its own return** —
   a string printed before the first tick or rendered frame — and
   the gate, the patch doc, the test card, and the delivery each
   repeated it with fewer qualifiers until it meant "you can play
   it." Nate could not, and never did.
2. **Every visual question was answered by a counter.** Menu
   legibility by upload bookkeeping, play by frame counts, colour
   by an offline re-decode of an older build's frame, rendering by
   draw totals. The harness captured real screenshots; B36's
   evidence retained none, no inspection was recorded, and the
   build report still wrote "gate screenshot confirms the layout."
3. **The checks that could have spoken were built to be silent, and
   the one real-path pass bypassed the path.** SAMPLERCHK's gate
   passes when the check cannot run; the menu gate's honesty
   caveat covered the park it feared, not the display it shipped;
   the TSE pass pre-seeded the selector choice it existed to test.

---

# Part 2 — The new Sam gate standard (standing rules)

Implements Nate's directive of Dec 7, 2026: **no Sam build is
delivered — or even talked about as working — until it is proven in
Azahar VISUALLY on the real user path (boot → menu with legible text
→ start game → in-game rendering), with captured frames inspected,
not log counters.** (Nate extended the same rule to JK and Jak the
same hour; this document is the Sam instance of it.) These rules are
standing: every future Sam build brief incorporates them by
reference, and a brief that weakens one must name the weakening and
Nate's explicit approval of it.

## Rule 1 — Language law: counters are bookkeeping, pictures are proof

1.1. The words **working**, **game-on**, **in game**, **plays**,
**load passes / load works** (unqualified), **menu works**, and any
plain-English equivalent are reserved for states proven by
inspected frames under Rule 2. They may never be asserted from log
lines, counters, or emulator bookkeeping, in a patch doc, a test
card, a dashboard entry, or a chat delivery.

1.2. The log string `LOAD state done / game on` is reported, when it
is reported at all, as **"load function returned (log)"**. Engine
frame counts, draw counts, GPU times, and heartbeat states are
reported as what they are — counters — never as evidence that
anything was displayed.

1.3. Every gate result in a build report carries a **"sees"**
column: what the check actually observes. A check whose "sees"
entry is a log string may not be cited in support of a visual claim.

## Rule 2 — The visual path gate (blocking)

Before any Sam CIA is delivered as a working build, the shipped
binary (the .3dsx sibling of the exact CIA, built from the same
tree state) must be driven in Azahar **on the real user path** —
boot → selector → menu → New Game → in-world — by key input alone,
and frames must be captured **and inspected** at each stage:

2.1. **Selector frame.** The selector renders, both flavours
listed, highlight visible. Inspected: correct layout, legible text.

2.2. **Menu frames (the legibility gate).** At least two captures
of the game's own menu, seconds apart. Inspection must confirm, in
writing, in the build report: (a) menu item text is **legible** —
the inspector names at least three menu items read off the frame;
(b) the emblem/art renders with correct shape and plausible colour
(not a solid blob, not channel-rotated); (c) the two frames are
consistent (no corruption appearing between them). A menu whose
text cannot be read off the captured frame fails the gate, whatever
the log says.

2.3. **Start-game transition.** The load is started by navigating
the menu (no auto-launch, no console commands, no pre-seeded state
— Rule 4). Loading-screen frames captured during the load and
inspected for the expected presentation (game's own loading screen
on top, progress indication per the standing UX rules).

2.4. **In-game frames (the rendering gate).** At least three
captures after the load: at entry, and at two later points with
input applied between them (turn/move). Inspection must confirm,
in writing: (a) the world is rendering — recognisable level
geometry, not a void, a flood, or a frozen frame; (b) **the frames
change** — the world region differs between captures in a way
consistent with the input applied (this is the anti-counterfeit
clause: it defeats both the frozen-frame failure, where counters
climb over a static picture, and the garbage-frame failure, where
draws process nonsense); (c) HUD/in-game text, where the game
presents it, is legible.

2.5. **Soak frame.** A final capture after a menu soak and after an
in-game soak of the lengths the brief specifies, inspected for the
same properties. A park, freeze, or corruption visible in any
inspected frame fails the gate; a park the log reveals but frames
can't reach is reported as a log finding *alongside* the visual
result, never instead of it.

2.6. **Frame retention.** Every inspected frame is retained in the
build's `gate-evidence/` directory, named by stage, and **cited by
filename** next to each inspection finding in the build report. No
retained frame, no finding; no finding, no visual claim. A gate run
whose frames were not retained is an incomplete gate and is
reported as such — the B36 failure (§1.4) is the standing example.

## Rule 3 — Log gates remain: necessary, never sufficient

3.1. The existing log/byte/source gates (corpus byte-diff, race
audits, load bookkeeping receipts, absence checks, TMD parse-back,
grep gates) all remain in force. They can stop a build. They can
never, alone or together, pass one as working.

3.2. Every build report's gate table lists the visual gate (Rule 2)
as its own row, first among the runtime gates, with its outcome
stated in visual terms (what was seen, frame filenames), not as a
bare PASS.

3.3. A check whose designed emulator outcome is its own silence
(the SAMPLERCHK pattern: "NOREAD is the pass") may not be listed as
a gate. It is listed as **not exercisable in the gate**, with the
hardware receipt it still owes named beside it.

## Rule 4 — The real user path, no bypasses, in the gate too

4.1. The pass run drives the build the way a player uses it: boot
to the game's own selector/menu, navigate by input, start the game
from the menu. Pre-seeded state (a planted `lastgame.ini`, a
config-supplied highlight, a save placed to skip a stage) is
forbidden in the pass run. A workaround run is a diagnostic; it may
inform a fix; it may never be the run the gate's pass rests on —
the B36 TSE pass (§1.5) is the standing counterexample.

4.2. The pass run uses the complete, current SD data set (the same
package Nate's card holds), so gate receipts are earned against
real data, not fixtures. A receipt that only a fixture can produce
(the MAPICON-count pattern, §1.3.8) must be labelled a fixture
receipt wherever it is cited.

## Rule 5 — The unproven-residue list (emulator honesty)

5.1. Azahar's visual pass proves the user path in Azahar. What
Azahar cannot show — hardware PICA texture presentation, hardware
colour through the production capture path, hardware timing/race
behaviour, performance — is **not** proven by any gate, visual or
otherwise, and every build report must carry an explicit
**unproven-residue list**: the named items the hardware run is
still the first proof of. (Per `emulator-divergence.md`: network
delivery, GPU correctness, performance numbers, and race-freedom
are never gate-claimable.)

5.2. The delivery message to Nate states the visual-gate result and
the residue list. It does not upgrade residue items into
expectations ("should arrive in correct colour" is a claim; "colour
is on the residue list — your frames are its first proof" is the
honest form).

5.3. Nate's hardware verdict outranks every gate result, always. If
his eyes contradict a gate pass, the gate is wrong by definition,
the verdict file records his reading as the headline, and the gate
standard gets an audit entry naming what it missed — this document
is the first such entry.

## Rule 6 — Failure handling

6.1. Any Rule 2 failure stops delivery of the build as a working
build. The build may be delivered only as an explicitly-named
diagnostic build, with the visual failure stated first in the
delivery and shown (the failing frame attached or linked).

6.2. A build whose visual gate could not be run (harness down,
emulator broken) is not delivered as working, and the reason is
stated as a gate failure, not skipped past. "The gate couldn't run"
and "the gate passed" are opposites; reports must never let one
read as the other.

## Rule 7 — Brief boilerplate

Every future Sam build brief opens its gates section with:

> "Gates: the visual path gate (gate-honesty-audit.md, Rule 2) is
> the delivery gate. All log gates are necessary-not-sufficient and
> are reported with their 'sees' column. No build is described as
> working on log evidence. The report carries the unproven-residue
> list."

and its hardware card's receipts are ordered *after* the visual
findings, as the hardware confirmations of a build already proven
to show a game — not as the first moment anyone looks at one.

---

*Filed with the B36 verdict correction. The next Sam build (B37) is
the first briefed under this standard; its gate report is the
standard's first test.*
