# SERIOUS SAM — BUILD 40: SHD EMIT-TIME MECHANISM HUNT (living record)

Opened Dec 8, 2026 (overnight lane, Nate asleep; gate priority
Jak > Sam > JK). Evidence base: patch 46 (Build 39), the B39
conviction log (preserved in phase2/build39/), and the B39 clean
ship gate (phase2/build39/gate-ship-clean/
evidence-20261208-080058/ — 18 frames + engine-tfe.log +
witness-tfe.log).

## State inherited (do not re-derive)

- Selector / menu / load PASS on frames. HUD HEALED by the
  registry fix (CTR_MAXTEXTURES 1024 → 8192) — that half of
  class 42 is CLOSED; B40 keeps 8192 untouched.
- WORLD first-person still fails: giant flat slabs
  (white/grey/gold), a rainbow-noise column at left, horizontal
  streaks, black voids. Stable across inworld-90/120/150.
- Brackets: PASSOFF (TX0 only) TEXTURED; PASSSHD TEXTURED;
  PASSDET (DET off, SHD on) FLAT; full FLAT. GF_SHD is the
  necessary ingredient. SHD blend state CORRECT AT BIND TIME
  (SHDCHK, 24 polys, flags 0x33, 2·src·dst multiply, flat=0).
  All pre-TSFIX acquittals (PASSOFF/BIGRING/DRAIN from the 1×1
  era) are VOID; the B39 PASSSEQ arms were re-run post-TSFIX and
  are the valid brackets.
- The B39 SHD-only arm (gate-shdonly) was begun twice, never
  returned a verdict. Re-running it on the current tree is
  EXP-1 below.

## Desk findings new in this lane (source, build40 tree = build39 sources)

1. **SHDCHK post-fix data (clean ship run, engine log lines
   4045+)**: polys 1–9 bind emitname = smobj+1 with
   smobjalloc=0 at the post-SetAsCurrent check; polys 10–12
   emitname = smobj, alloc=1; polys 13–24 repeats, alloc=1.
   Source (ShadowMap.cpp): CShadowMap owns TWO objects —
   sm_ulObject and sm_ulProbeObject. The +1 binds are the
   engine's designed PROBE path: SetAsCurrent generates the
   probe object, uploads the shadow into it at a reduced mip
   level (Prepare raised iWantedMipLevel by the probe offset),
   and returns with the probe bound. Probe exits when the
   shadow is tiny OR (SMF_PROBED && allowedUploadBurst>=0).
   So the early polys legitimately sample the probe; later
   polys the real object. flat=0 throughout: the _ptdFlat
   branch is not in play. UV ranges sane everywhere.
2. **CTR_EmitState reprograms TexEnv 0 and rebinds
   C3D_TexBind(0, &ptx->tex) on EVERY emit** from
   CTR_apBoundTex[0]; bTextured requires bAllocated. Whatever
   SHD leaves in apBoundTex[0] is what the next emit binds —
   the emit-time question is therefore about the OBJECT the SHD
   pass leaves bound/uploaded and the state of that object, not
   about stale TexEnv (emit rewrites it) or the vertex path
   (shared with TX0, which renders fine alone).
3. **Realloc churn hazard (candidate)**: UploadTexture_CTR, on
   shape change (pixAllocW/H or iLevels differ), does
   C3D_TexDelete + C3D_TexInitWithParams. Shadow objects change
   pixel dims as their upload mip level varies with distance,
   so they realloc-churn in-game; a freed VRAM block can be
   reissued while earlier queued draws still reference it.
   NOTE: B38's DRAIN acquittal of the temporal family was
   measured against 1×1 textures and is VOID by the same logic
   that voided PASSOFF/BIGRING. BIGRING's rewinds=0 stands as a
   counter fact about the staging ring only.
4. **_tpCurrentCTR dangling pointer (named latent hazard)**:
   MimicTexParams_CTR stores &tpLocal; in the probe path
   tpLocal is tpTmp, a STACK copy inside
   CShadowMap::SetAsCurrent — dead on return. The next
   UploadTexture_CTR that runs without a preceding
   gfxSetTexture reads tp_bSingleMipmap through the dangling
   pointer. CTR_ProcessDeferredUploads is exactly such a caller
   (it assigns CTR_apBoundTex[0] directly, never calls
   CTR_SetTexture). Wrong bSingle → wrong ctLevels → realloc /
   incomplete mip chain on deferred completions. This does NOT
   by itself discriminate SHD (deferred completions also occur
   in PASSSHD arms), so it is filed as a hazard to fix if the
   census implicates level-count corruption, not as the
   headline hypothesis.
5. **RSRenderSHD flushes EVERY polygon** (AddElements +
   FlushElements per poly) and refills the shared _atexPass[0]
   texcoord array per group, like every other pass. Nothing
   there is SHD-unique except the per-poly flush cadence and
   the texture it binds.

## Hypotheses and falsifiers

- **H-A (shadow content wrong)**: the object the SHD draws
  sample does not contain the shadow map's data (probe upload
  reads the cached chain at the wrong offset / the upload
  lands in the wrong object / realloc replaces content between
  upload and draw). Falsifier: EXP-2 (SHDFLAT) — if binding a
  known white texture through the same pass renders the world
  textured, the pass machinery is innocent and content is the
  fault; the census (EXP-3) then compares the bound object's
  upload stamp against the shadow source checksum.
- **H-B (emit-state poisoning)**: SHD leaves state (bound
  object, LOD/maxLevel, stage offsets) that the FOLLOWING
  groups' TX0 draws inherit. Falsifier: EXP-3 diff of the first
  TX0 emit records of the group after the first SHD group,
  full vs PASSSHD runs — identical records kill H-B.
- **H-C (realloc recycling)**: shadow-object reallocs free
  VRAM that is reissued to world textures while queued draws
  still reference it (or vice versa). Falsifier: EXP-3 counts
  C3D_TexDelete+reinit events per frame for shadow objects and
  records address reuse; zero reallocs in world frames kills
  H-C. Also discriminated by EXP-1 (SHD-only arm keeps the
  same realloc cadence).
- **H-D (interaction)**: SHD alone is innocent; SHD×(DET|FOG)
  poisons. Falsifier: EXP-1 — TX0+SHD only (passdet+passfog
  markers). Textured there + flat in full = H-D; flat there =
  SHD alone sufficient (H-A/H-B/H-C).

## Experiments (in order)

- **EXP-1**: SHD-only arm on the current tree: markers
  passdet.txt + passfog.txt (+ vischk.txt, hudab.txt for the
  standing probes). Full gate drive to first-person frames.
- **EXP-2**: SHDFLAT A/B (new marker shdflat.txt): in
  CShadowMap::SetAsCurrent, take the flat-texture branch
  regardless of IsFlat(). World textured ⇒ content fault
  (H-A); still flat ⇒ machinery/state fault (H-B/H-C).
- **EXP-3**: SHDCENS emit-time census (marker shdcens.txt):
  per-upload stamps stored on CTRTexObj (source level-0 FNV,
  dims, levels, bSingle, realloc flag); per-draw emit records
  for the first world frames (bound name, alloc dims/levels,
  last-upload stamp, stage ring offset); SHD draws additionally
  print the shadow source FNV computed in SetAsCurrent.
  Run full and PASSSHD; diff.
- **EXP-4 (bottom-UI thread)**: BUICENS (marker buicens.txt):
  dump CTR_texFont fields (data pointer, param word, dims) +
  16-texel readback at (a) menu BUI draw, (b) each load-phase
  change, (c) first in-game BUI draw. Desk state: the atlas is
  white-on-transparent, built once by CTR_BuildFontTexture
  (guarded by CTR_bFontReady, which EndDriver resets); both
  BUI draw paths set identical explicit state and bind the
  atlas directly. In-game tiles are BLUE — not an atlas colour
  and not a vertex colour — so the glyph range samples memory
  that is not the atlas as built: atlas clobbered, or a
  different object sampled. The readback splits those.

## Hygiene / carried items landing in B40 regardless

- **SHDCHK gating fix**: SHDCHK/SHDCHK-EMIT print
  unconditionally (36 lines in the clean ship run, no markers
  present) — patch 46's "marker-gated and inert" disposition
  does not hold as shipped. Gate both blocks on the existing
  hudab marker predicate (CTR_HudABMarkerPresent()), preserving
  the B39 runs' semantics (their SHDCHK runs carried hudab).
  Patch 47 corrects the record.
- **KEYS-pill arbitration** (from JK M5B15's F3 conviction,
  carried in patch 46's register): Sam's bottom-UI KEYS pill
  becomes a pure indicator with no touch hitbox; SELECT
  toggles KEYS in non-game states (JK's proven pattern).
- CTR_MAXTEXTURES stays 8192. F2/F3 stay HELD (see patch 47).

## Run log

- Dec 8: build40 tree created from build39 (gate evidence dirs
  pruned; CMakeCache repointed; cmake re-configured clean).
  Baseline build of the unmodified tree running to prove the
  copy before any B40 edit lands.
- Dec 8: BASELINE BUILD PASS — "[100%] Built target ssam",
  class-77 destructor check OK, ELF at engine-build/ssam-tfe.
  The copied tree is sound; later failures are attributable to
  B40 edits.
- Dec 8: **EXP-1 VERDICT — FLAT. H-D (interaction) is DEAD.**
  SHD-only arm (markers passdet+passfog+vischk+hudab) on the
  B39 ship binary (sam3ds-DIAG39v8-178.3dsx), gate dir
  phase2/build40/gate-shdonly/, evidence-20261208-083645.
  PASSSEQ strip lines confirmed in the engine log (DET family
  + FOG/HAZE stripped, SHD present). In-world frames
  (shot-load-88, shot-5-inworld-0): the same stone panels that
  render textured in PASSOFF stand in a field of giant flat
  ORANGE/BROWN slabs and a PURPLE curtain — no base-texture
  detail on the affected surfaces. TX0+SHD alone reproduces
  the flattening, so SHD needs no accomplice pass. Caveats:
  the run was slow under build contention (Azahar ~1 FPS) and
  captured only inworld-0 of the timed series; the camera is
  the intro cinematic's, not the player's — the comparison
  rests on the same camera family in the PASSOFF arm's
  inworld-90 (recognisable textured court, same panels).
  Also observed: this run's in-game bottom screen (TouchKB
  status surface) rendered CRISP ("SERIOUS SAM" / "IN GAME"
  legible) — the B39 clean run's tiles did NOT reproduce here;
  EXP-4's census will say whether the atlas state differs or
  the tiles are load-phase-only. (Gate invocation note: the
  script was passed --build 39 while the diag binary writes
  build38.log, so its game-on poll ran to the 1500 s timeout
  before capturing inworld frames; harmless, frames complete.)
  Next: EXP-2 (SHDFLAT) is the discriminator — white multiply
  through the same pass: textured ⇒ shadow content/sampling
  fault (H-A); still flat ⇒ the pass's own emit/order (H-B).
  All instruments (SHDFLAT + SHDCENS + BUICENS + SHDCHK gating
  + KEYS arbitration) land in ONE diag build, DIAG40v1.
- Dec 8: DIAG40v1 built clean first try (all five edited TUs +
  link + class-77 check OK); instruments verified present in
  the ELF by string scan. SAM3DS_BUILD_NUMBER bumped to 40;
  packaging script/RSF copied to build40 variants.
- Dec 8: **EXP-2 (SHDFLAT) — ARM INVALID AS BUILT; frames
  confounded; one hard finding.** Gate dir gate-shdflat/,
  evidence-20261208-091812 (full inworld series + after-skip).
  The arm's premise failed: the SHD draws bound name 5994
  (_ptdFlat's object) with **alloc=0, dims=0x0, lv=0** in every
  census line (SHDCENS stamp=0; SETTRACE "tex=5994 found=1
  dims=0x0 lv=0 alloc=0") — _ptdFlat NEVER UPLOADED in the CTR
  backend (it is a 1×1 CTextureData, td_pulFrames=&_ulWhite;
  GfxLibrary.cpp's ReloadTextures calls its SetAsCurrent, yet
  the object stays unallocated). So the arm tested "untextured
  vertex-colour draw at blend 25/23" (≈2× brighten — the
  frames are indeed blown out), NOT a white multiply. Frames
  additionally ignited the stochastic explosion (psychedelic
  fans at inworld-90/120/150; the B36-class ignition, which
  also occurs without shadow content — it does not convict
  SHDFLAT). EXP-2 therefore returns NO verdict on H-A vs H-B.
  The _ptdFlat non-upload is filed as its own named defect
  (harmless today: genuinely-flat shadows are rare and the
  untextured path approximates them; it must be understood
  before any future flat-path arm is trusted).
- Dec 8: **EXP-4 (BUICENS) — the atlas is INNOCENT.** All 64
  census prints in the SHDFLAT run (menu + in-game "bui"
  draws) show CTR_texFont byte-stable: data=0x30335800,
  size=16384, FNV=0e5dc5d5, first-glyph vertex/UV constant.
  Yet the same run's bottom text renders as tiles (inworld-0
  onward). Conclusion: the tiles are an EXECUTION-side fault
  (the glyph draw samples something else despite a correct
  object, correct data and correct vertices), in the same
  family as the top screen's session-start texture-page
  substitution (this run's inworld-0 top shows a weapons
  atlas where PASSOFF's run showed the parchment — and the
  B39 clean run's inworld-0 shows the same weapons page, so
  the substitution is run-variant, not a B40 regression).
  Caveat: the 64-print cap was consumed by "bui" draws; no
  where=load print landed, so the load-phase transition
  itself is not covered. The tiles thread stays OPEN with
  the data family acquitted; the next instrument for it
  would have to watch the BUI draw's own command stream.
- Dec 8: EXP-3 (full-config SHDCENS, gate-cens/) running —
  the decisive dataset for the real shadow objects:
  boundobj vs emitname, srcchk vs stampchk, alloc/levels,
  realloc counts (7 REALLOC lines already in the SHDFLAT
  run's log, all pre-world or world-early).
- Dec 8: **EXP-3 VERDICT — the shadow CONTENT path is
  ACQUITTED; H-A and H-C are DEAD.** Gate dir gate-cens/,
  evidence-20261208-093747; frames show the same stable flat
  signature as the B39 clean run (slabs, purple patch, healed
  HUD), no explosion. Census, first 48 SHD draws + 700 draws:
  - Every allocated shadow object: emitname == boundobj,
    uploaded=1, **srcchk == stampchk** (the wrapper's upload
    checksum equals ShadowMap's source checksum), alloc dims
    == source dims, full chain (lv=3, maxlv=2), data ==
    updata, **realloc=0** (whole run: 2 REALLOC lines).
  - Staged UVs sane, vertex colours white, blend 25/23,
    param=00002206 (REPEAT/REPEAT) — identical param word on
    every texture in the run, so wrap/filter do not
    discriminate SHD from TX0. texmtx is identity for all
    world rendering (wrapper header: nothing calls
    gfxSetTextureMatrix) — not the poison.
  - 19 of 48 SHDCENS rows are stamp=0: their TexInit FAILED
    in Azahar (log lines 4286–4308: "C3D_TexInit 32x64 x3
    levels failed" et al., emulated linear-heap exhaustion;
    the run total is 144 failures, same order as the B39
    clean run's 147 — so heap state does NOT explain the
    clean run's slabs, and EXP-1's 8,275-failure run is
    recorded as environment-confounded: its "SHD sufficient"
    reading is downgraded to suggestive, not probative).
  So: every CPU-side fact about the SHD draw is verified
  correct, and the composite still flattens. The one span
  never verified anywhere: **the shadow mip TAILS (levels
  1..max)**. Level 0 is byte-exact (FNV), but a minified
  surface samples mostly the deepest levels, and DEEPCHK's
  >=64x64 arming gate never fired for shadow-sized uploads
  (32x64 / 64x32 / 16x16). A garbage tail yields exactly the
  observed signature: per-polygon flat colour ≈ the tail's
  average, base detail destroyed only where SHD runs.
  EXP-5 (DIAG40v2): (a) shadow-class DEEPCHK capture (arm
  relaxed to <=256/axis under shdcens) — srcavg vs
  stageddeep vs readback for shadow objects; (b) the
  maxlevel0.txt marker arm (the existing sam_iTexMaxLevel0
  A/B, marker-armed): full config sampling level 0 only —
  textured world ⇒ tails convicted; still flat ⇒ tails
  acquitted and the fault is in level-0 sampling/fetch
  itself (the VISCHK class, reopened with SHD specifics).
- Dec 8: EXP-5a (gate-shddeep/, DIAG40v2, shdcens) — LOW
  YIELD: Azahar SEGFAULTED shortly after game-on (host-side
  crash; guest log ends mid-render at a RINGFENCE line).
  SHDCENS rows reconfirmed EXP-3 exactly (same checksums,
  7381a105 / 012cd725 — the shadow uploads are deterministic
  across runs). The shadow DEEPCHK readback never printed:
  SAMPLERCHK's own verdict this run was NOREAD x4 (its
  readback path found no settled queue — the known B35/B36
  pattern), and no captured object was re-bound through a
  normal draw before the crash. The DEEPCHK shadow question
  stays OPEN; EXP-5b supersedes it (a forced level-0 world
  answers the same question visually). One EXP-5a frame
  worth noting: CENS #521 shows a 256x512 lv=6 texture
  drawing with chk=1f78334d, stageoff past 8.3 MB with
  RINGFENCE rewinds=1 — the ring wrapped once in-world; no
  verdict attached (BIGRING's rewinds=0 was a different,
  smaller world state).
- Dec 8: **EXP-5b (maxlevel0) — the mip/LOD level selection
  is a NECESSARY ingredient; tails are the prime suspect.**
  First attempt (gate-maxlevel0/) died silently mid-load
  (Azahar gone, log frozen at 45 KB; gate script killed and
  the run repeated clean as gate-maxlevel0b/,
  evidence-20261208-101829). TEXARM print confirms the arm:
  "arm=1 applied to 173 textures". Frames (inworld-90 =
  after-skip, identical): the flat slabs are GONE, replaced
  by noisy/aliased textured panels (a grey noise-textured
  slab, a floating sky-texture panel, red granite, brown
  textured fields) — surfaces now show level-0 texture
  content through the SHD multiply instead of per-polygon
  flat colours. Not a recognisable court (aliasing, the
  cinematic camera, ~147 Azahar TexInit failures), so NOT a
  heal — but the flat→textured direction change under a
  level-0 clamp convicts the level-selection span: with the
  GPU left to choose levels, the SHD sample collapses to a
  per-polygon constant; forced to level 0 (byte-exact per
  EXP-3), detail survives. Base textures' tails are fine
  (PASSOFF is textured with mips on), so the defect is
  specific to the SHADOW chains or their LOD treatment.
  Desk facts assembled beside it: the first court shadow
  maps' level 0 is EXACTLY uniform (128,128,128) at (0,0),
  centre and average (VISCHK census + WORLDCLIP src00/srcCC
  in gate-shddeep's log) — a real uniform shade for those
  ground polygons, which makes a correct multiply a no-op;
  the observed slabs are therefore NOT the level-0 content.
  Blend factors verified from the enum (25=GFX_DST_COLOR,
  23=GFX_SRC_COLOR → 2·src·dst as designed). The cached
  chain layout + upload offset arithmetic read as correct
  in design (Cache() + GetMipmapOffset semantics checked).
  EXP-6 (DIAG40v3, gate-tailchk/): TAILCHK — at upload time,
  for every deep-chained upload in the shdcens arm: srcavg
  vs the SOURCE chain's deepest centre texel (srctail) vs
  the staged deepest texel (stageddeep). The split:
  srctail wild ⇒ the engine's cached tails are broken
  (LayerMixer span); srctail sane, stageddeep wild ⇒ the
  wrapper's walk/swizzle breaks tails; both sane ⇒ the
  GPU's level fetch/LOD is the fault.
- Dec 8: EXP-6 first run — INSTRUMENT MISS, no verdict: the
  TAILCHK print rode the DEEPCHK capture cap (48), which the
  load era consumed before the first shadow upload; all 48
  rows are frontend/load textures (for those, srctail ≈
  stageddeep throughout — the wrapper's walk is faithful for
  ordinary chains). DIAG40v4 moves the print to its own
  world-armed cap (96); re-run as gate-tailchk2/.
- Dec 8: **EXP-6 VERDICT (gate-tailchk2/) — the shadow tails
  are ACQUITTED; the shadow data is a no-op at every level.**
  TAILCHK rows for the court shadow objects (names 6121+,
  checksums matching EXP-3's population): srcavg = srctail
  = stageddeep = (128,128,128) on every row (one stageddeep
  reads 129 — centre-texel rounding, immaterial). The whole
  shadow chain, level 0 through the deepest level, in the
  source AND as staged, is the same uniform 128 grey. A
  correct fetch therefore multiplies by 2×0.502 ≈ 1.004 —
  the SHD pass SHOULD be invisible, and PASSSHD should be
  indistinguishable from full. It is not (EXP-3 frames vs
  the B39 PASSSHD frames, same camera family: textured
  stone becomes flat white/grey slabs; dark regions gain
  purple/red). Combined with EXP-3 (identity, state, blend,
  UVs, colours all correct) and EXP-5b (clamping maxLevel
  changes the failure's shape), the conclusion is forced:
  **the GPU in the gate environment is not fetching the
  bytes the CPU verifiably placed at the bound address for
  these draws** — the fault lives in the fetch span itself,
  the one span no CPU-side instrument can see, and the span
  Azahar is documented-suspect for (programme-support/
  emulator-divergence.md: GPU correctness is not a gate
  claim; SAMPLERCHK returned NOREAD x4 in EXP-5a while
  reading fine in EXP-3 — the emulator's GPU readback/fetch
  behaviour varies run to run). The bottom-UI tiles are the
  same signature in miniature (BUICENS: atlas object, data
  and vertices byte-stable while the glyphs sample foreign
  colours). EXP-7 (gate-drain/, running): the post-TSFIX
  DRAIN A/B — a full pipeline drain after every world draw.
  If the signature moves, the fetch corruption is temporal;
  if it is identical, the fetch is deterministically wrong
  in this environment and the question becomes a hardware
  one (B39/B40 code has never had a hardware verdict; the
  Azahar gate cannot settle a fetch-span dispute).
- Dec 8: **EXP-7 INVALID — the DRAIN arm crashes the guest
  on the current build.** All inworld frames are the same
  Azahar exception dialog (Exception Type: Break, PC at
  libctru svcBreak); the guest log's last line is the port's
  own break handler: "SAM3DS BREAK type=0 (libctru svcBreak
  -- a panic guard fired) cmdbuf=0x30219890 off=0
  size=256988" — a near-full command buffer at the break.
  The B38-era drain design (FrameSplit + queue wait after
  every world draw) is not safe against the current build's
  queue bookkeeping. Filed as a defect of the DIAGNOSTIC,
  not of the ship path (drain is marker-only, never in a
  ship configuration); the temporal question stays open by
  this route. The hunt therefore closes on EXP-6's
  position: every CPU-verifiable fact about the SHD path
  is correct, and the failure lives in the GPU fetch span
  in the gate environment — the span the programme's own
  emulator-divergence policy says a gate may not verdict,
  and the span whose emulator behaviour has varied run to
  run all night (SAMPLERCHK NOREAD vs clean, crisp vs
  tiled bottom UI on the same binary family).
  DISPOSITION: B40 ships as a HELD build (the gate rule is
  the gate rule — the Azahar first-person frames do not
  show a recognisable Hatshepsut). The lane's
  recommendation, for the parent to put to Nate: the
  decisive remaining verdict is a HARDWARE run of this
  exact code — B39/B40 have never had one, his eyes
  outrank the emulator, and if the fetch span is an
  Azahar artefact the world may simply work on the real
  GPU; if it fails there too, the fetch-span instruments
  (VISCHK-class, on hardware via the Witness) become the
  next lane with a real target.
- Dec 8: SHIP PACKAGED + SHIP GATE RUN. Packaging script
  (packaging/build-cia-build40.sh, RSF sam3ds-build40-178)
  produced builds/sam3ds-BUILD40-178.cia (4,097,472 B) +
  .3dsx (7,303,900 B); TMD parse-back verified (title
  0x00040000053A1300, version raw 1664 = 1.40.0). Ship gate
  (gate-ship/, evidence-20261208-112312; vischk+hudab, the
  B39 clean-gate configuration): selector PASS, menu PASS
  (bottom crisp; the pill renders its new SEL:KB label),
  load PASS, **in-game FAIL** — the same flat-slab
  signature with the healed HUD; bottom text tiles again.
  Hygiene receipt: 36 SHDCHK lines with hudab present,
  0 in both no-hudab diag gates — the gating fix is
  verified both ways. Patch doc written:
  phase2/patches/47-build40.md (conclusions-spent, the
  hunt record, HELD register incl. F2/F3, the GSP arm, E1,
  the colour census, mix-rate + decache as Nate's open
  calls, _ptdFlat, the drain diagnostic, the
  _tpCurrentCTR hazard). **B40 IS HELD. Lane closed.**
