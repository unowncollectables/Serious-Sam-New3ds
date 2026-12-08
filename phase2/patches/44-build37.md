# Patch 44 — Serious Sam Build 37 (v1.37.0) — INTERNAL, NOT DELIVERED

**Gate verdict: FAIL at the in-game stage (Azahar visual gate, run 2).**
The menu is fixed and *seen* fixed — the first Sam build whose menu
text is proven back by frames, not counters. The load completes and
the game runs in-world. But the world itself renders as flat
magenta/tan/purple facets with no recognisable texturing, so under
Nate's Azahar rule (Dec 7, 2026) this build is **not delivered and
not called working**. The CIA in `builds/sam3ds-BUILD37-178.cia`
(TMD parse-back v1.37.0, title 0x00040000053A1300) is an internal
artefact only. No test card was written.

Built to `phase2/b37-mechanism-research.md`'s skeleton with spend 1
resolved by conviction (`phase2/menu-text-loss-forensics.md`).
Designs: `phase2/build37-notes/{e2-instruments,e1-tick,
e3-carried}-design.md`. Evidence: `phase2/build37/visual-gate-run/`
(run 1), `visual-gate-run2/` (run 2, the gate of record),
`visual-gate-run3/` (run 3), `b36-control-run/` (B36 control).

## 1. Conclusions spent (knowledge-spend rule)

- **Spend 1 — menu text loss, CONVICTED and FIXED.**
  `menu-text-loss-forensics.md`: B36's M3 frontend pre-upload ran
  in `Init()` before `StartNewMode()` created the CTR backend;
  uploads were silent no-ops under GAT_NONE, and
  `CTextureData::SetAsCurrent` freed `td_pulFrames` (no TEX_STATIC
  on the frontend population), orphaning the only pixel copies.
  The menu then drew `alloc=0` textures as flat vertex-colour
  bars. **Fix landed, two parts:** (a) the M3 block (three logo
  `SetAsCurrent(0, TRUE)` + `Sam3DSMenuPreUpload()` +
  `Sam3DSLcdPreUpload()`) moved to immediately after the
  `StartNewMode(...)` call in SeriousSam.cpp — log proof in
  run 2: `CTR context created` at engine log line 241, M3 lines
  at 339 / 375 / 386. (b) The class hardened in Texture.cpp:
  `SetAsCurrent`'s frame-free is now conditional on a confirmed
  backend allocation (`Sam3DSBackendTextureAllocated`, new in
  TexPrep_CTR.h / Gfx_wrapper_CTR.cpp, reading the CTR
  registry's `bAllocated`), and a retry trigger forces
  `bNeedUpload` when frames survive but the backend object is
  unallocated — no texture can be silently orphaned again.
  Effect textures excluded; non-3DS builds keep the stock free.
- **Spend 2 — E2 wedge split: instruments 2+3 LANDED and
  exercised; instrument 1 (module-header read) BUILT but
  SHIPPED DISABLED — convicted in Azahar, twice (see §4).**
  The full outstanding-slot census (`W31SLOT`, one line per
  entry in `entries[lastEntry..numEntries)`, dumped before the
  kick) and the immediate-mode PPF probe (`W31PPF`, hand-built
  DisplayTransfer via `gspSubmitGxCommand`, PPF callback →
  own LightEvent → bounded 2 s wait, `ppfdata=` pattern guard)
  both ran in gate run 2's park episodes. The module-header
  arm (own relay-queue registration + shared-memory mapping,
  `W31GSPARM`, `modidx=`/`modtot=` on the W31PARK line) is
  present in the tree with its call sites commented out and
  the conviction recorded at the site; the read reports
  `modidx=-2 modtot=-2` (unarmed) by design.
- **Spend 3 — E1 tick occupant stamps LANDED, first lines
  collected.** Waypoints 31/32/33 (TK_STREAM/TK_THINK/TK_PRED;
  the stamp range gate extended to match — the design's named
  trap), span accumulators, `iter=`/`thk=`/`evn=` counters
  (single funnels verified: HandleTimers is the tree's only
  ETimer dispatch; ProcessGameTick's sole caller is the
  ALLACTIONS case), `sdelt=` from `ses_tmLastProcessedTick`
  (advances exactly one 50 ms quantum per iteration). Run 2
  produced the first extended W31TK lines: (i) `dur=11181
  last=29 iter=0 thk=0 evn=0 sstr=11178 wspan=11178 sdelt=0` —
  the stream span owns 100% of an 11.2 s tick with zero
  iterations processed: the wait lives inside block
  processing with the stream clock standing still (the
  design's registered degenerate case; α's shape at block
  level, conviction reserved for a hardware line with
  iter≥1); (ii) `dur=4904 iter=2 sdelt=100` — the quantum
  arithmetic confirmed exactly (2 × 50 ms).
- **Spend 4 — E3 F4 rewiring LANDED, registered expectation
  MET.** Counter + flip moved into the `CTR_OpenFrameFlags`
  funnel (new path-tag parameter; `CTR_OpenFrame` is chooser
  only now); PHASE2 gains `f4beg=`/`f4path=`. Run 2:
  `F4AB arm=NONBLOCK+fence (next 900 funnel begins) f4beg=900
  f4path=3,897,0` — arm 1 engaged for the first time in the
  programme, inside the menu window, with the bottom-UI leg
  dominant (897/900) exactly as §E3 predicted; second flip at
  1800; final PHASE2 `f4beg=3900 f4path=141,3759,0` — the
  checkable relation `f4beg == sum(f4path)` holds, and
  `f4wait=1137,21` prices arm 1's begins as cheap.
- **Spend 5 — carried items.** SAMPLERCHK settled-menu
  arming LANDED (`CTR_SamplerChkMenuWindow()` predicate:
  menu mark + ≥300 ended frames + single-poll pend==0; one
  disjunct at the existing arm site; readback settle gate
  untouched). In run 2 the probe built and armed
  (`SAMPLERCHK armed filter=21 lodBias=0 build=OK`) and the
  readback executed — verdict NOREAD in Azahar
  (got=(-1,-1,-1) ×4), the emulator's known transfer-readback
  limit; the token remains a hardware receipt, fourth build
  running. Colour bars arm: rides unchanged, plus the
  design's optional latch hardening TAKEN (bounded
  retry-on-skip, 12 attempts) — run 2 shows it working:
  `W31COLOUR skipped: queue not settled pend=6 try=1/12`,
  `try=2/12`, where B36's single attempt was spent for good;
  one later attempt completed a capture and
  `W31COLOURB skipped: bars frame not presented or queue not
  settled` printed — the bars census itself is still
  uncollected.

## 2. HELD register (named, with reasons)

- **F2 (texture units) / F3 (persistent geometry): HELD.**
  Their A/Bs need the content eye; B37 built the eye (the
  visual gate) but the in-game stage's failure (§3) means
  neither A/B can be read yet. Queued behind the world-
  rendering conviction, per the carried design.
- **L5/O2 load delegation: HELD** by its own branch rule
  (`L2DECIDE branch=0` on B36 hardware figures).
- **O6 decompressed cache + D1 builder-side staging: HELD**
  — Nate's product calls, still open.
- **Mix-rate trial + I-4 (#42): HELD** — Nate's decision.
- **Discovery console side: HELD** — the durable fix is
  app-side; discrx=0 in every gate run again.
- **W2VID broadcast mode, class 44: HELD** (skeleton §5.7).
- **E2 instrument 1 re-activation: HELD by conviction**
  (§4) — hardware-first evidence or Route B (libctru
  accessor patch + rebuild) only; not to be retried in
  Azahar as-is.
- **TSE first-capture card:** still stands runnable on
  B36's CIA; not a B37 item. B37's TSE leg was not gated
  (the TFE gate failed first).

## 3. The visual gate — three runs and a control

**Control (B36 binary, same harness/environment, ~4 min):**
log at 1,390 lines, 32 CLIPLOGs, menu flow healthy — the
environment and harness are acquitted of run 1's wedge.

**Run 1 (first B37 binary, GSP arm at sampler start): FAIL
at the menu stage — wedge.** Engine log froze at 261 lines,
one CLIPLOG; witness: draws=1, gxpend=2/32 pinned, SUBMIT
dwell climbing past 425 s. `W31GSPARM mytid=0` — the arm
registered before libctru's gspInit and took tid 0.
Evidence: `visual-gate-run/evidence-20261207-224149/` (all
captures show the selector; the engine never presented a
menu frame).

**Run 2 (bisect binary — arm call sites disabled, everything
else identical): the gate of record.** Full user path
completed. Evidence:
`visual-gate-run2/evidence-20261207-225953/`.

| Stage | Verdict | Sees |
|---|---|---|
| Selector | PASS | `shot-1-selector.png`: SERIOUS SAM / THE FIRST ENCOUNTER highlighted, THE SECOND ENCOUNTER below, "BOTH GAMES FOUND", "A PLAY" — legible, gold-on-dark, no colour rotation |
| Menu legibility | **PASS** | `shot-2-menu-a.png` + `shot-3-menu-b.png` (~60 s apart, identical): logo textured gold ("SERIOUS SAM — OPEN SOURCE —"), eight items read as words — SINGLE PLAYER (highlighted), NETWORK, SPLIT SCREEN, DEMO, MODS, HIGH SCORES, OPTIONS, QUIT — corner icons textured, bottom screen "IN MENU". B36's white bars are gone |
| Bottom UI | PASS | IN MENU → LOADING BRUSHES (B37 tag, TEX 155, TIME 0:27, bar 30%) → PRECACHING (100%) → STARTING SESSION → IN GAME, across the series |
| Load | PASS | `shot-load-4.png`…`shot-load-32.png`: the game's own parchment map presentation (Thebes / Memphis / Hatshepsut Temple legible), changing across the series; 263 `load end` lines; session started |
| In-game | **FAIL** | `shot-5-inworld-60.png`, `shot-5-inworld-90.png`, `shot-5-inworld-150.png`, `shot-6-after-skip.png`: the game runs — bottom screen IN GAME, frames change with the intro camera, the caption "Dayr el-Bahri, Egypt, 1378 B.C." is legible, the pistol model renders shaded and correct — but the world is flat magenta/tan/purple facets with no recognisable stone/sky/ground texturing, and bright green blocks sit at fixed screen positions where HUD elements belong. Not plausible colours; not a recognisable Hatshepsut |

Log falsifiers for spend 1 (run 2, engine-tfe.log): M3 lines
AFTER `CTR context created` (241 → 339/375/386); menu-window
CLIPLOG census alloc=1 for every frontend texture shown
(tex=1, 20, 4, 2, 16, 18, …; B36: all alloc=0). "Upload
dropped" is NOT the demanded zero: 20 run-wide — exactly 1
in the menu window (line 381, 32×32, between the menu and
lcd pre-upload lines; the hardened retry healed it — the
menu renders complete) and 19 in the load phase, all 0×0
placeholders (lines 1665–1750). Recorded as read, not
rounded to the falsifier.

**Run 3 (arm "fixed" — deferred until engine-live + relay
event handle kept): FAIL at the menu stage — wedge again.**
Engine parked at frame 4: `engwp=FRAME_BEGIN engdwell=848877
engframes=4 gxpend=10/32 lsub=disp`, sampler streaming
throughout (witness log 6,798 lines). `W31GSPARM mytid=0
modtid=1 hdrs=0000000c,…` — even deferred, the registration
took tid 0 in Azahar, and the latch's tid-1 slot is not
proven to be libctru's. The final packaged binary was
therefore rebuilt with the arm disabled — configuration-
identical to run 2's (CIA 4,082,624 B, same as run 2's
package; TMD parse-back v1.37.0 verified from the shipped
CIA itself).

## 4. The GSP arm conviction (spend 2, instrument 1)

Two Azahar wedges in two arm-active runs, both within
frames of arming, both with the queue's completions
stopping while the sampler streamed on; the arm-disabled
run completed the full path. The deferral + handle-keeping
hardenings (both from the design doc's own risk note) did
not cure it. Reading: under Azahar's GSP service, a second
relay-queue registration from the app breaks the completion
accounting the queue depends on. Whether real hardware
behaves the same is untested; under the Azahar rule the
question is moot for delivery. The instrument's other two
legs are acquitted by run 2: the slot census printed clean
(two MemoryFill entries in the sampled episode), and the
PPF probe's transfer EXECUTED (`ppfdata=1`) though no PPF
callback fired within 2 s in Azahar (`outcome=no-ppf`) —
the callback-delivery leg is an Azahar unknown, recorded
as such, not a conviction.

## 5. Unproven residue (named, per the gate standard)

- Hardware PICA presentation of everything above (Azahar
  is necessary, never sufficient — and here it failed).
- The in-world rendering failure's seat: world brushes and
  HUD sprites sample wrong while models, fonts, the menu
  and the loading art sample right. That split is the
  class-42 face at world scale; B37's SAMPLERCHK readback
  (its settling instrument) remains NOREAD in Azahar.
  Convicting it is the next lane's work, not this build's.
- The GSP module-header reading on hardware (arm disabled;
  W31GSPARM's mytid=0 anomaly in Azahar unresolved between
  "Azahar assigns tid 0 to any app registration" and
  "selector/engine re-registration ordering").
- E1's α conviction (needs a hardware W31TK with iter≥1);
  SAMPLERCHK's readback verdict (hardware); the colour
  bars census (hardware); performance everywhere.

## 6. What B38 inherits

1. The world-rendering conviction (brushes + HUD sampling)
  — the gate now fails there, in the open, with frames.
2. The menu is proven infrastructure: text, logo, icons,
  bottom UI, load presentation — all frame-verified.
3. F4's A/B finally runs (arm 1 engaged, priced cheap).
4. E1/E2 instruments ride (minus the header arm) — the
  first hardware park/tick lines will be the richest yet.
