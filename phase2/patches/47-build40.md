# Patch 47 — SERIOUS SAM BUILD 40 (v1.40.0): THE SHD EMIT-TIME HUNT

Status: **BUILT, PACKAGED, GATE FAIL AT IN-GAME (Azahar) — HELD,
not delivered.** Living record: phase2/build40/conviction-log.md
(every experiment below is filed there with its evidence dir).
CIA: builds/sam3ds-BUILD40-178.cia (4,097,472 B); TMD parse-back
verified — title 0x00040000053A1300, title version **1.40.0**
(raw 1664 = 1024 + 16×40, from SAM3DS_BUILD_NUMBER, the single
source). No SD changes. No test card: the delivery condition
(first-person frames showing a recognisable, plausibly-coloured
Hatshepsut with the healed HUD) is not met in the gate
environment, so per the standing rule the build is held and the
failing frames are reported instead (see §4).

## 1. Conclusions spent (knowledge-spend rule)

- **Patch 46 (B39) in full**: the registry fix
  (CTR_MAXTEXTURES 8192) is KEPT untouched — the HUD half of
  class 42 stays CLOSED (re-confirmed on EXP-3's frames: green
  heart + legible "100"). The pass brackets (PASSOFF/PASSSHD
  textured; PASSDET/full flat) were the hunt's starting
  brackets; the pre-TSFIX acquittals stayed void and were not
  relied on (EXP-1 re-derived the SHD-only arm post-fix).
- **gate-honesty-audit.md Part 2**: all verdicts in this lane
  are frame verdicts from inspected frames, cited by filename;
  log instruments are evidence, never the verdict.
- **B38 TSFIX + the zero-TS mip-clamp conviction**: relied on
  as landed; the hunt never re-opened it (gate proof in B38:
  stripped textures reload at real sizes).
- **frame-explosion-identification.md**: its three-beat shape
  (fetch breaks at scale → garbage frames → loop dies) framed
  the EXP-2 reading (that run ignited; the ignition is
  stochastic and also occurs without shadow content, so it
  convicts nothing about SHD by itself).
- **emulator-divergence.md**: load-bearing in this lane's
  conclusion — GPU-correctness and memory numbers are NOT gate
  claims; the fetch span is exactly the non-verdict span (§3).
- **JK M5B15's F3 conviction** (the KEYS-pill arbitration):
  landed here as scoped (§2).
- **B39's SHDCHK bind-time acquittal**: extended, not repeated
  — B40's census covers the emit seam SHDCHK couldn't reach.

## 2. What landed in B40

1. **SHDCHK gating fix (hygiene, patch 46 record corrected).**
   Patch 46 described SHDCHK as "marker-gated and inert" in the
   ship build; it was not — the B39 clean ship run's log carries
   36 SHDCHK lines with no marker files present. In B40 both
   SHDCHK blocks in DrawPort_RenderScene.cpp gate on the hudab
   marker (new extern seam CTR_HudABMarkerPresentExt in
   Gfx_wrapper_CTR.cpp), preserving the B39 diagnostic runs'
   semantics (their SHDCHK runs carried hudab). The correction
  is recorded here and in the conviction log: patch 46's
   disposition text does not hold for SHDCHK as shipped in B39.
2. **KEYS-pill arbitration (from JK M5B15, carried in patch
   46's register).** Sam's bottom-UI KB+MOUSE pill (the TouchKB
   tab) is now a **pure indicator with no touch hitbox**:
   TouchKB_HitTestToggle always answers FALSE and TK_TouchDown
   has no tab branch, so a bottom-screen touch target can never
   again sit over something the user means to tap. **SELECT
   toggles the overlay in non-game states** (menu / console /
   NETRICSA / main menu — TouchKB_StatusText() != "IN GAME"),
   read directly via hidScanInput/hidKeysDown (KEY_SELECT =
   BIT(2)), the same in-tree pattern GameSelect3DS and
   NetricsaHID3DS already use; in game the button is left to
   the game. The pill's label now reads SEL:KB / SEL:BACK.
   Compile-proven in every B40 diag build; NOT gate-exercised
   (the Azahar harness drives A-button path only) — recorded as
   code-reviewed + pattern-proven, awaiting a hardware touch.
3. **Diagnostic instruments (all marker-gated, inert in ship
   configuration)**: SHDCENS emit-time census (wrapper draw
   census + RSRenderSHD stamp comparison), SHDFLAT A/B arm,
   maxlevel0 marker arm for the existing sam_iTexMaxLevel0 A/B,
   BUICENS bottom-UI atlas census, TAILCHK upload-time tail
   triple, REALLOC event prints, CTR_GetTexStamp accessor.
   These are the hunt's tools; they stay in the tree for the
   next lane under their markers (shdcens.txt, shdflat.txt,
   maxlevel0.txt, buicens.txt).

## 3. The hunt — what seven experiments established

Full record: phase2/build40/conviction-log.md. Summary:

- **EXP-1 (SHD-only arm, B39 binary)**: TX0+SHD alone flattens
  the world (gate-shdonly/). H-D (an SHD×pass interaction needs
  an accomplice) is dead in its strong form — with the recorded
  caveat that the run's Azahar heap state was catastrophic
  (8,275 TexInit failures under host contention), so the arm is
  suggestive, not probative, on its own.
- **EXP-2 (SHDFLAT)**: arm invalid as built — _ptdFlat's object
  (name 5994) has NEVER been allocated in the CTR backend
  (alloc=0, dims=0x0 in every census), so the arm tested an
  untextured colour draw, not a white multiply. Filed as its
  own named defect: the flat texture's upload never lands
  (its SetAsCurrent retry path notwithstanding); harmless
  today (genuinely flat shadows are rare), must be understood
  before any future flat-path arm is trusted. The run also
  ignited the stochastic explosion; no verdict taken from it.
- **EXP-3 (SHDCENS, full config)**: **the shadow content path
  is ACQUITTED.** For every allocated shadow object:
  emitname == boundobj, srcchk == stampchk (ShadowMap's source
  FNV == the wrapper's upload FNV), alloc dims == source dims,
  full mip chain, data pointer stable, realloc=0 (2 REALLOC
  lines in the whole run). Staged UVs sane, vertex colours
  white, blend = DST_COLOR/SRC_COLOR (enum-verified 25/23 →
  2·src·dst), param word identical on every texture
  (REPEAT/REPEAT), texmtx identity for all world rendering.
  19/48 SHDCENS rows are stamp=0 — their TexInit failed in
  Azahar's smaller homebrew heap (144 failures this run, same
  order as the B39 clean run's 147, so heap state does not
  explain the clean run's slabs either).
- **EXP-4 (BUICENS)**: **the bottom-UI atlas is INNOCENT.**
  CTR_texFont is byte-stable (data pointer, size, full-atlas
  FNV, first-glyph vertex/UV) across menu and in-game draws in
  a run whose bottom text renders as tiles. The tiles are an
  execution/fetch-side fault, the same signature as the world
  thread in miniature. (Caveat: the 64-print cap was consumed
  by "bui" draws; no where=load print landed.)
- **EXP-5a (shadow DEEPCHK)**: low yield — Azahar segfaulted
  after game-on; SAMPLERCHK read NOREAD ×4 (its readback found
  no settled queue); no shadow readback printed. EXP-5b
  superseded it.
- **EXP-5b (maxlevel0)**: forcing every texture to level 0
  CHANGES the failure's shape — flat slabs become noisy,
  aliased, textured panels. The level-selection span is a
  necessary ingredient of the Azahar signature.
- **EXP-6 (TAILCHK)**: **the shadow tails are ACQUITTED.**
  For the court shadow objects: srcavg = srctail = stageddeep
  = (128,128,128) at every level. The entire shadow chain, in
  the source and as staged, is one uniform 128 grey — a
  correct fetch multiplies by ≈1.004, i.e. the SHD pass
  should be invisible, and full should equal PASSSHD. It does
  not (EXP-3 vs B39 PASSSHD frames).
- **EXP-7 (DRAIN)**: invalid — the B38-era drain design
  crashes the guest on the current build (svcBreak panic
  guard, command buffer at 256,988 B). A defect of the
  diagnostic only; drain stays marker-only, never shipped.

**Conclusion of the hunt.** Every CPU-verifiable fact about
the SHD path is correct — content at every mip level, object
identity, upload checksums, sampler state, blend, UVs, vertex
colours, pass order. The failure lives in the GPU FETCH SPAN
in the gate environment: the draws do not return the bytes
verifiably placed at the bound address. That span is (a) the
one span no CPU-side instrument in this programme can see,
(b) the span emulator-divergence.md explicitly removes from
gate verdicts, and (c) observably inconsistent across Azahar
runs tonight (SAMPLERCHK NOREAD vs clean reads; crisp vs
tiled bottom UI on the same binary family; EXP-1's heap
catastrophe vs EXP-3's healthy heap). H-A (content), H-B
(emit-state poisoning), H-C (realloc recycling) and H-D
(pass interaction) are all dead. **No root fix is claimed,
because no root cause in the port's code was convicted.**
The named next step is a hardware verdict on this exact code
(B39/B40 have never had one): if the world works on the real
GPU, the Azahar fetch span was the whole story; if it fails
there too, the fetch-span instruments (VISCHK-class) go to
hardware via the Witness and the hunt resumes with a target
that can answer.

## 4. Ship gate (standing visual gate, ship binary)

Gate dir: phase2/build40/gate-ship/, evidence-20261208-112312
(vischk + hudab markers, the B39 clean-gate configuration),
binary builds/sam3ds-BUILD40-178.3dsx:

- **Selector PASS** (shot-1-selector.png): both games found,
  TFE highlighted, wordmarks crisp.
- **Menu PASS** (shot-2-menu-a.png, shot-3-menu-b.png):
  legible green menu over the logo; bottom screen crisp
  ("SERIOUS SAM" / "IN MENU"); the pill reads **SEL:KB** —
  the §2 arbitration label renders as designed.
- **Load PASS** (shot-load-4..40 series; game-on reached).
- **In-game FAIL** (shot-5-inworld-90.png,
  shot-6-after-skip.png): the same stable signature as B39 —
  giant flat slabs (white/grey/gold), a rainbow-noise column,
  horizontal streaks, black voids; the HUD is healed (green
  heart, legible "100"); the bottom wordmark/state text
  renders as tiles again. NOT a recognisable Hatshepsut.
  **Gate FAIL at in-game; B40 is HELD** (see the header).
- Hygiene receipt: the ship log carries 36 SHDCHK lines with
  hudab.txt present (the gate configuration) and the two
  no-hudab diag gates (gate-tailchk2, gate-maxlevel0b)
  carry **0** — the §2 gating fix verified both ways.

## 5. HELD register (carried honestly)

- **F2 (texture units)**: HELD, unchanged. Factual state:
  gl_ctTextureUnits=1 by design; multi-layer rendering is the
  sequential-pass path; raising units is a design change.
- **F3 (persistent geometry)**: HELD, unchanged.
- **GSP park-probe arm**: still DISABLED (B37 disposition);
  re-activation remains hardware-first or Route B.
- **E1 tick stamps**: collected in B37; conviction still
  reserved for hardware.
- **Colour census**: still uncollected.
- **Sam mix-rate decision (dashboard #42)**: still Nate's —
  two PersistentSymbols.ini lines, zero code; unanswered.
- **Decompressed-cache decision** (phase2/decache-decision-
  brief.md): still Nate's; default NO stands. The separate
  D1 builder-side pre-decompressed staging call likewise.
- **_ptdFlat non-upload** (new in B40, EXP-2): the flat
  texture's backend object is never allocated; genuinely
  flat shadows currently draw through the untextured path.
  Named defect, unfixed — no fix attempted because its
  mechanism is not yet convicted (the B37 retry guard should
  have caught it and demonstrably does not; that gap is the
  first thing the next lane should read).
- **DRAIN diagnostic crash** (new in B40, EXP-7): the
  marker-only drain A/B svcBreaks the guest on the current
  build. Diagnostic-only; do not re-arm without rework.
- **Bottom-UI tiles**: data family acquitted (EXP-4); the
  fault is in the BUI draw's fetch/execution span, shared
  signature with §3's conclusion. Open.
- **_tpCurrentCTR dangling pointer** (named in the B40 desk
  phase): MimicTexParams_CTR stores &tpLocal; the shadow
  probe path passes a stack copy (tpTmp) whose lifetime ends
  at SetAsCurrent's return, and CTR_ProcessDeferredUploads
  reads tp_bSingleMipmap through the pointer without a
  preceding gfxSetTexture. A real latent hazard, NOT
  convicted of any observed symptom (deferred completions
  also occur in textured PASSSHD arms); no fix landed —
  fixing it blind, mid-hunt, would have muddied attribution.
  First candidate for the next lane's hygiene list.
- **Azahar TexInit population**: in the emulator's homebrew
  heap, ~150–8,000 texture allocations fail per run
  (environment-dependent); on hardware's 178 MB profile this
  population is expected to be far smaller. Every Azahar
  frame verdict in this lane carries that caveat.

## 6. Files

- Tree: phase2/build40/ (Sources, engine-build, packaging/
  build-cia-build40.sh + sam3ds-build40-178.rsf).
- Diags: sam3ds-DIAG40v1..v4-178.3dsx (v1 = instruments +
  hygiene + KEYS; v2 = + maxlevel0 arm + shadow DEEPCHK;
  v3 = + TAILCHK (cap-flawed); v4 = + TAILCHK world-armed cap).
- Gates: gate-shdonly/ (EXP-1), gate-shdflat/ (EXP-2),
  gate-cens/ (EXP-3), gate-shddeep/ (EXP-5a), gate-maxlevel0/
  (EXP-5b attempt, died), gate-maxlevel0b/ (EXP-5b),
  gate-tailchk/ (EXP-6 attempt), gate-tailchk2/ (EXP-6),
  gate-drain/ (EXP-7), gate-ship/ (§4).
- Builds: builds/sam3ds-BUILD40-178.cia (HELD) + .3dsx.
