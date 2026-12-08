# Patch 46 — Serious Sam Build 39 (v1.39.0)

Lane record: `phase2/build39/conviction-log.md` (living record, all runs).
Tree: `phase2/build39/` (copy of build38 Sources + packaging).
Harness: display **:113** claimed by this lane throughout; Azahar window
id 2097163 on that display; all evidence under `phase2/build39/gate-*/`.

## Conclusions spent (knowledge-spend rule — everything applicable, named)

1. **B38 TSFIX kept** — `UpdateTextureSettings()` called at the end of
   `InitDriver_CTR` + Reload of the textures the zero-TS clamp marked
   TEX_DISPOSED. B39's menu/gate frames confirm it still holds (menu text
   legible, VISCHK tiles full-size).
2. **B37 M3 menu-text fix kept** — frontend pre-upload after CTR context
   creation; SetAsCurrent frame-free hardening. Menu PASS in every B39 run.
3. **B38 Defect 2 (brush wrap) — TESTED AND ACQUITTED, see below.** The
   B38 bracket (wrap convicted by bracket only) is closed by experiment,
   not carried as an assumption.
4. **Pre-TSFIX acquittals voided where their own logic requires it** —
   B38's BIGRING and PASSOFF re-runs ran on diag binaries BEFORE the
   TSFIX landed, so their acquittals were measured against 1×1 textures
   and are VOID, the same way patch 45 voided VISCHK's pre-TSFIX
   acquittals. PASSOFF was therefore re-run post-TSFIX in this lane.
5. **Single-texture-unit structure** — `gl_ctTextureUnits=1`
   (Gfx_CTR.cpp), so `_ctUsableTexUnits=1` and the MT-combined render
   paths never run; multi-layer brush rendering on this port is the
   sequential single passes (TX0, TX1/TX2, SHD, TA1/TA2, FOG/HAZE).
   This is the F2 register item's current factual state (see HELD).
6. **M5 deferred-upload `td_pulFrames` use-after-free — measured, not
   assumed** (M5UAF instrument, below): acquitted as an active fault;
   kept as a named latent hazard; no fix landed (brief's cheap-and-safe
   condition not triggered — it is not the convicted cause of anything).
7. **Gate honesty standard** (phase2/gate-honesty-audit.md): blocking
   visual gate, frames inspected and cited by filename, log receipts
   necessary-not-sufficient, no pre-seeded state in the pass run,
   unproven residue written down. Applied to the B39 ship gate.
8. **Evidence-in-workspace rule**: every B39 run's evidence is under
   `phase2/build39/`; nothing verdict-grade in /tmp.

## Experiment 1 — WRAP A/B (the B38 lane's specified experiment)

Instrument WRAPAB (marker `sdmc:/sam3ds/wrapab.txt`): WRAPSET transition
log in `ctr_SetTextureWrapping`; WRAPBIND census in
`MimicTexParams_CTR` (brush-like binds: ≥128×128, ≥2 levels, world clip
armed) logging `_tpGlobal` vs `td_tpLocal` vs the C3D_Tex object's own
wrap decoded from `tex.param`; plus the specified one-line force —
GPU_REPEAT/GPU_REPEAT on the bound object at **every** Mimic bind.

Run: gate-wrapab, evidence-20261208-043840, diag v1.

**Verdict: WRAP IS ACQUITTED. The B38 bracket is dead.**

- WRAPBIND: **200/200 brush binds obj=(2,2) = GPU_REPEAT/GPU_REPEAT.**
  181× glob=(81,81) loc=(81,81) (GFX_REPEAT both axes, global and local);
  17× loc=(0,0) on first binds (object already REPEAT from the upload
  default); no clamped brush population exists.
- WRAPSET transitions occur on unit 0 only (145× CLAMP, 145× REPEAT,
  10× mixed) — the engine's scene renderer does raise GFX_REPEAT for
  brush layers on this backend (RSRenderTEX → RSSetTextureWrapping →
  SetAsCurrent → gfxSetTexture → CTR_SetTexture → MimicTexParams_CTR),
  and the wrapper applies it.
- Frames under the unconditional REPEAT force: the world is **still
  flat** (shot-5-inworld-60/120, shot-6-after-skip: flat bright-green /
  purple / teal slabs) while the VISCHK strip in the same frames renders
  the same captured brush textures pixel-correct at [0,1]. The sky
  renders correctly; a sandy ground strip textures.
- **Stretched "explosion" triangles: NOT a wrap artifact.** Under forced
  REPEAT they did not heal (a big grey diagonal slab and teal fan shapes
  persist, less violent than B38's spikes but the same surviving fault).
  They are not separately convicted either — see the pass bisect: they
  ride with the flat-world fault, which the SHD conviction below names.

The A/B force was **removed** from the ship build (it was never the fix).

## Experiment 2 — PASSOFF re-run post-TSFIX + pass bisect

PASSSEQ instruments (DrawPort_RenderScene.cpp, marker files):
passoff.txt strips all later passes to base TX0; passshd.txt strips
GF_SHD; passdet.txt strips GF_TX1|GF_TX2|GF_TA1|GF_TA2; passfog.txt
strips GF_FOG|GF_HAZE; markers union.

| Arm | Evidence | World |
|---|---|---|
| Full passes | gate-wrapab / gate-passdet frames | FLAT |
| PASSOFF (all stripped) | gate-passoff, evidence-20261208-045540 | **TEXTURED** — recognisable Hatshepsut court: stone-block courses, framed doorway, obelisks, textured sand floor, façade; caption legible |
| PASSSHD (SHD off) | gate-passshd, evidence-20261208-051644 | **TEXTURED** |
| PASSDET (DET off; SHD+FOG on) | gate-passdet, evidence-20261208-053322 | FLAT |
| SHD-ONLY (DET+FOG off) | gate-shdonly — **interrupted**: Azahar killed during load polling (harness/service kill; evidence-20261208-071134 holds only selector/menu/load shots). NO VERDICT from this arm. | — |

**GF_SHD (the shadow pass) is present in every flat run and absent from
every textured run — convicted as the necessary ingredient of the world
flattening.** DET and FOG are each acquitted alone. An SHD×FOG
interaction is not formally excluded. Method note: the PASSSHD arm was
first logged as "SHD acquitted" — that reading was backwards (stripping
a pass and healing the world convicts the stripped pass); corrected in
the conviction log. The same inversion underlay B38's pre-TSFIX PASSOFF
"acquittal" of the composite.

SHDCHK (gate-shdchk, evidence-20261208-055440): at SetAsCurrent time the
SHD pass is fully correct for all 24 sampled polygons — blend bits
STXF_BLEND_SHADE, factors GFX_DST_COLOR/GFX_SRC_COLOR (the 2·src·dst
multiply), flat=0, shadow objects allocated. The CTR blend-factor switch
is verified correct in code. A correct multiply cannot mathematically
remove base-texture detail — the paradox that pushed the hunt to emit
time (EMITSNAP) and then to the registry (below).

## Experiment 3 — HUD A/B (its own isolation, as owed)

- **M5UAF**: 64 deferred-upload completions checksummed at deferral vs
  completion — **all match=1, zero mismatches.** The deferred mip tails
  are byte-identical at completion (deferral completes at the same
  frame's EndFrame). The held `td_pulFrames` use-after-free is
  **acquitted as an active rendering fault** for this population.
- HUDUP/HUDBIND: in-game small uploads complete; small-texture binds
  sane. HUDRECT: the in-game overlay does **not** draw through
  PutTexture/polygon Fill (zero in-game prints).
- **HUD2D census** (ctr_DrawElements, ortho-gated): 75 unique in-game
  ortho draws; 51 untextured; 42 with vertex colour (0, 1, 0, 0.90) —
  pure green — at staged rects matching the frame blocks exactly.
  The green is **correct data** (HUD bar colour at full value); what is
  broken is the missing tile/icon textures around it.
- **BINDLOG** (gate-bindlog2, evidence-20261208-063922, ortho-gated):
  before every queued HUD draw the only SET call is **tex=0** — the
  engine itself binds handle 0. Healthy binds land elsewhere in the
  same log (the seam is honest).
- **HUDSTATE** (gate-hudstate, evidence-20261208-065503): every HUD
  texture at InitTexture (Tile.tex, HSuper.tex, WColt.tex, IBead.tex,
  IHiScore.tex, IMessage.tex, Crosshair1.tex) has **td_ulObject==0**,
  probe=0, frames=1, pixel data present, TEX_CONSTANT flags — and zero
  texture generations occur after the world load.

**HUD ROOT CONVICTED: THE TEXTURE REGISTRY IS FULL.**
`CTR_CreateTexEntry` scans `CTR_aTex[CTR_MAXTEXTURES]` for a free slot
and returns NULL when full; `ctr_GenerateTexture` then leaves the handle
0, the upload drops, the final bind is tex=0, and the queued tile/icon
draws emit untextured. **CTR_MAXTEXTURES was 1024** while the live
population is ~1150+ handles (file textures + per-polygon shadow maps +
probe objects; handles seen to 1156). HUD textures defer generation to
first SetAsCurrent — in-game, after the world load has filled the
registry. Same failure signature in the SHD pass: gate-emit SHDCHK
polys 10+ read smobj=0 (their shadow objects could not be generated
either). Registry pressure is the common cause of the HUD fault and the
shadow-object failures; whether it is also the whole story for the
world flattening is decided by the B39 ship gate (full passes, registry
fixed, no strips).

## Root fix shipped in B39

- **`CTR_MAXTEXTURES` 1024 → 8192** (Gfx_wrapper_CTR.cpp). CTRTexObj is
  ~100 B, so the table costs ~0.8 MB BSS against the 178 MB mode.
- **WRAPAB force removed** (wrap acquitted; the force was never a fix).
- `SAM3DS_BUILD_NUMBER` 38 → 39 (single source; packaging derives
  -ver 1648 → **TMD parse-back verified: title 0x00040000053A1300,
  title version 1.39.0**).
- Kept: B38 TSFIX, B37 M3 fix, all prior fixes.
- Instrument disposition for the ship binary: all B39 instruments
  (WRAPAB/HUDAB censuses, PASSSEQ, HUDRECT, HUD2D, SHDCHK, EMITSNAP/
  HUDSNAP, SETTRACE, BINDLOG, HUDSTATE, VISCHK) remain compiled in but
  are **marker-gated and inert** without their marker files; the ship
  gate SD contains none of them. The one behavioural A/B (the REPEAT
  force) is removed outright, above.

## Ship gate — INCOMPLETE (environment kills); DELIVERY HELD

B39 binary built and packaged: `builds/sam3ds-BUILD39-178.cia`
(4,093,888 B) + `.3dsx` (7,298,448 B); TMD parse-back verified
(title 0x00040000053A1300, version **1.39.0**). Four gate attempts,
all on display :113, ship SD with NO diag markers:

1. **gate-ship** (evidence-20261208-072145) — INVALID, operator error:
   launched with relative --rom/--out paths; the script cd's into the
   out dir, so Azahar never launched. No evidence value.
2. **gate-ship2** — Azahar Killed at startup (OOM-class kill under
   concurrent-crew memory pressure). No evidence value.
3. **gate-ship3** (evidence-20261208-073022) — healthy run killed by
   the environment at ~07:37: selector recorded, bottom UI shows
   "B39 / LOADING BRUSHES / TEX 404" with the bar moving, load reached
   entity 1408/1585, then the whole process tree died. No in-game
   frames.
4. **gate-ship4** (evidence-20261208-074222) — healthy run: selector
   recorded try 1, load completed, log line 3676 "LOAD state done /
   game on", inworld-0/20/40 captured — all intro-phase frames
   (transition atlas; crawl starfield with a garbled red/pink striped
   slab at right; crawl text not legible) — then a service restart
   killed Azahar before inworld-60 / after-skip, the decisive frames
   in every prior lane.

**No captured frame shows the world or the HUD on the ship binary.**
The delivery condition (recognisable, plausibly-coloured Hatshepsut
with a working HUD, on frames) is therefore **not met**, and per the
Azahar gate B39 is **HELD — not delivered, no test card**. This is a
gate-completion failure, not a build verdict: nothing in the ship4
frames convicts the registry fix either way (the crawl-phase slab is
the same intro-phase garbage seen in earlier lanes' crawl frames and
is not the world). What is needed is exactly one clean gate run to
inworld-60/after-skip on the already-built binary, in a window
without concurrent Azahar gates starving the VM.

## Ship gate — clean run (gate-ship-clean): COMPLETE — VERDICT FAIL; DELIVERY STILL HELD

The one clean run named above was executed by a dedicated
gate lane (evidence:
`phase2/build39/gate-ship-clean/evidence-20261208-080058/`,
display :113, absolute paths, no concurrent emulator —
launched only after the VM-restart toolchain restore finished
and JK M5B16's gate yielded the window under the Dec 8
priority order Jak > Sam > JK). The full real user path
completed in one run; all 18 frames were inspected against
`phase2/azahar-visual-gate.md`. Full account:
`phase2/build39/conviction-log.md` (SHIP GATE — CLEAN RUN).

- **Selector PASS** — both flavours, TFE highlighted,
  "BOTH GAMES FOUND / A PLAY" legible.
- **Menu PASS** — all eight items read as words (SINGLE
  PLAYER, NETWORK, SPLIT SCREEN, DEMO, MODS, HIGH SCORES,
  OPTIONS, QUIT); textured gold logo; menu-a == menu-b
  (stable); bottom UI clean, no firehose.
- **Load PASS as a stage** — difficulty legible (NORMAL);
  parchment presentation in full colour; B39-tagged bottom-UI
  load screen; progress advancing; log "LOAD state done /
  game on" ×1, CLASS77 ×0 (corroboration only).
- **HUD: HEALED by the registry fix, on frames.** In
  inworld-90/120/150 the heart icon is textured, "100" is
  legible, weapon icon and top bars present — no naked tex=0
  green blocks; the green present is the correct health
  colour in-panel. The registry conviction is proven for the
  HUD element.
- **World: STILL FAILS from the player's view.** The three
  first-person frames agree: giant flat slabs crossing the
  view, a rainbow-noise column, horizontal streak artefacts,
  black voids — not a recognisable Hatshepsut. The registry
  fix does **not** heal the full-pass first-person render;
  the SHD-mechanism residue (HELD, below) survives it, and
  its hunt re-opens with registry pressure removed. The
  textured after-skip frame is the intro cinematic camera,
  not the player's view, and does not carry the delivery
  condition.
- Secondary findings recorded in the conviction log:
  bottom-UI text renders as solid tiles from the maroon load
  phase onward through the in-game frames (crisp in menu /
  early load); and SHDCHK printed 36 lines in the ship run
  with no marker files on the gate SD — the instrument
  disposition paragraph above ("marker-gated and inert")
  does not hold for SHDCHK as shipped.

**Gate verdict: FAIL (world element). B39 remains HELD —
not delivered, no test card.** The binary and this record
stand; the next build's brief starts from the isolated
question above.

## HELD register (carried forward)

- **F2 (texture units)** — known state, not a defect claim:
  gl_ctTextureUnits=1 by design ("single-texture path"); multi-layer
  rendering is the sequential-pass path. Raising usable units is a
  design change, not a fix; held.
- **F3 (persistent geometry)** — held, unchanged.
- **GSP park-probe arm** — ships DISABLED; re-activation hardware-first
  or Route B only. Held.
- **E1 tick conviction** — hardware-only question; held.
- **Colour bars census** — uncollected; held.
- **SAMPLERCHK NOREAD** — superseded by VISCHK; closed as superseded.
- **Deferred-upload `td_pulFrames` use-after-free** — ACQUITTED as an
  active fault by M5UAF (64/64 byte-identical completions); remains a
  **named latent hazard by construction** (deferred completion re-reads
  td_pulFrames after SetAsCurrent may have freed it). No fix landed:
  not the convicted cause of anything, and the brief's fix condition
  (cheap and safe, in this lane) was not triggered. Stays named.
- **SHD mechanism residue** — GF_SHD convicted as the flattener's
  necessary ingredient; the emit-time mechanism (probe-object binds /
  unallocated objects at flush for a subset of SHD draws) is recorded
  in the conviction log but the multiply-paradox is not fully resolved
  on paper. The ship gate decides how much of it the registry fix
  closes in practice.
- **NEW — bottom-UI KEYS pill arbitration (cross-port, from JK
  M5B15)**: JK's gate convicted the shared bottom-UI kit's KEYS pill —
  its touch hitbox overlapped the game's own controls (it ate JK's
  NEXT button). JK's fix was arbitration, not relocation: the pill is
  now a pure indicator with no touch hitbox; SELECT toggles KEYS in
  non-game states. JK's impl doc flags Sam's shared-kit slot as
  carrying the same latent class and recommends an arbitration review
  before Sam's next build. **Named item for the FOLLOWING Sam build
  (B40).** Not touched in this lane: this lane's gate work did not
  trip over it directly (the cross-port note's own condition).
- **Bottom-screen engine loading-screen text-as-blocks** (B38 residue)
  — confined to the engine's maroon loading screen; the port's own
  bottom UI renders text correctly. Held.
- **TEXSUBCHK-style C3D_TexInit failure note** — one "C3D_TexInit
  256x256 x6 levels failed" line for tex=1137 in the bindlog2 run,
  not tied to any convicted fault. Named, untied, held.
