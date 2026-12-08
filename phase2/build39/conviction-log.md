# B39 lane — conviction log (working notes, Dec 8 2026)

Target: class 42's second head — the brush wrap (convicted BY
BRACKET in B38, fix not landed) — plus the owed HUD A/B.
B38's zero-TS mip-clamp fix (UpdateTextureSettings in
InitDriver_CTR + TSFIX reload of 77 textures) is IN this tree
(copied from phase2/build38) and stays.

## Desk findings before the A/B (source, build39 tree)

- Bind seam: gfxSetTexture -> CTR_SetTexture ->
  MimicTexParams_CTR(tpLocal). Its wrap block applies
  C3D_TexSetWrap to CTR_apBoundTex[unit] ONLY when the texture's
  own td_tpLocal differs from _tpGlobal[unit]; then it syncs
  td_tpLocal := _tpGlobal. The record (td_tpLocal) and the GPU
  state (the CTRTexObj's tex.param) are two separate books.
- ctr_SetTextureWrapping only writes _tpGlobal[unit] (same as
  OGL/D3D). The scene renderer raises it per polygon layer:
  RSRenderTEX -> RSSetTextureWrapping(spo_aubTextureFlags)
  (STXF_CLAMPU/V -> CLAMP, else REPEAT) immediately before
  ptdTextureData->SetAsCurrent() -> gfxSetTexture.
- Upload alloc defaults the object to GPU_REPEAT/GPU_REPEAT
  (UploadTexture_CTR), so a CLAMP on a brush object must have
  been actively applied by a Mimic pass, or never corrected
  after one.
- Divergence candidates the WRAPBIND log discriminates:
  (a) glob=CLAMP at brush binds (engine never raises REPEAT on
      this path / wrong unit) -> engine-side root fix;
  (b) glob=REPEAT, loc=REPEAT, obj=CLAMP (record/object split:
      Mimic synced the record without the object following --
      e.g. the apply targeted a stale apBoundTex or the object
      was re-created after the sync) -> wrapper root fix;
  (c) glob=REPEAT, obj=REPEAT at binds, world still flat ->
      wrap ACQUITTED at the seam; bracket re-opens (per-draw
      census next).
- M5 deferred-upload UAF (held since B38): by construction --
  UploadTexture_CTR queues du.pulTexture = td_pulFrames for the
  mip tail, returns; CTextureData::Upload_t then frees
  td_pulFrames (B37's guard passes: level 0 DID allocate);
  CTR_ProcessDeferredUploads later reads levels 1+ from the
  freed buffer. HUDAB checksums the tail at deferral vs
  completion to convict/acquit with evidence (M5UAF lines).
  B38 ship run had 16 deferrals, incl. HUD-sized textures
  (64x32, 32x64, 16x16) and tex=437 (512x512).

## Instruments added (Gfx_wrapper_CTR.cpp, marker-gated)

- WRAPAB (sdmc:/sam3ds/wrapab.txt): WRAPSET transition log in
  ctr_SetTextureWrapping; WRAPBIND census in MimicTexParams_CTR
  (brush-like binds, WorldClip armed: name/unit/dims/levels +
  glob/loc/obj wrap triples, logged BEFORE any apply); FORCE
  GPU_REPEAT on the bound object at every Mimic, bookkeeping
  untouched.
- HUDAB (sdmc:/sam3ds/hudab.txt): HUDBIND census (small textures
  in-game, first 3 binds/name: alloc, filter, obj wrap, src00/
  srcCC captures), HUDUP census (in-game small uploads: full vs
  truncated levels), M5UAF tail checksums.

## Harness discipline

- Gate: tools/azahar-visual-gate.sh, evidence under
  phase2/build39/ only. Display claimed for this lane: :113
  (checked free at lane start; B38's collisions were on
  :96/:97). Recorded here per the B38 harness note.
- Diag ELF carries SAM3DS_BUILD_NUMBER 38 (tree copy) -> gate
  runs pass --build 38 until the ship bump to 39.

## Runs

(pending)

## WRAP A/B RUN (gate-wrapab/, display :113, markers wrapab+vischk)

VERDICT: WRAP ACQUITTED -- the bracket from patch 45 is DEAD.
- WRAPBIND census (200 prints, cap hit): 200/200 brush binds
  obj=(2,2) GPU_REPEAT/GPU_REPEAT decoded from tex.param.
  181x glob=(81,81) loc=(81,81); 19x loc=(0,0) first-binds with
  the object already REPEAT from the upload default. NO clamped
  brush population exists at the bind seam.
- WRAPSET transitions: unit 0 oscillates 81<->82 (145 each) --
  the engine DOES raise GFX_REPEAT for brush layers and CLAMP
  for shadow/fog layers, on the right unit, all session.
- Frames: with REPEAT native AND forced at every bind, the
  world is STILL flat slabs in the temple views (inworld-60/
  90/120/150, after-skip). The stretched "explosion" slabs
  persist under forced REPEAT (grey diagonal slab in
  after-skip; teal fan in inworld-120) -> they were NOT a wrap
  artifact either; same surviving fault, whatever it is.
- Sky/background frame (inworld-20) textures CORRECTLY (sky
  gradient + clouds, sandy strip) -- background path acquitted
  again. HUD green blocks unchanged (expected: [0,1] draws).
- Root-cause consequence: the engine's brush path DOES raise
  GFX_REPEAT on this backend and the wrapper applies it; there
  is no wrap defect to fix. The A/B force comes back OUT of any
  ship build (it was never the fix).

## Bracket re-opened -- a B38 acquittal voided by its own logic

Patch 45 voids VISCHK's pre-TSFIX acquittals ("measured against
1x1 brush textures"). The same voiding applies to the BIGRING
and PASSOFF re-runs: both ran on diag binaries BEFORE the
TSFIX landed (conviction log timeline: bigring 01:46, passoff
02:01, census 02:22-02:40, TSFIX after). Patch 45's
conclusions-spent carried both as acquitted without that
caveat. With full-size textures the later-pass composite
(SHD/TX) and the staging ring are therefore NOT acquitted.
Next experiment: PASSOFF re-run on the post-TSFIX binary
(gate-passoff/, markers passoff+vischk+hudab). If base-only
textures the world -> a later pass flattens; bisect SHD/TX.
If still flat -> base TX0 pass itself; UVRANGE probe next
(probe quad drawing a captured brush texture at world-range
UVs, splitting vertex-path range handling from per-draw state).

## PASSOFF RUN post-TSFIX (gate-passoff/, display :113, markers passoff+vischk+hudab)

CONVICTION: THE BASE TX0 PASS IS CORRECT. A LATER SEQUENTIAL
PASS FLATTENS THE WORLD.
- shot-5-inworld-60 / shot-6-after-skip: the Hatshepsut court
  is RECOGNISABLE AND TEXTURED -- stone-block wall courses,
  framed doorway, obelisks, textured sand floor, temple facade.
  Caption legible. Black silhouettes where SHD/TX passes are
  off (expected in this arm). HUD green blocks PERSIST under
  PASSOFF (they are not brush-pass composites; DrawPort 2D).
- Structural narrowing (desk): Gfx_CTR.cpp:4773 sets
  gl_ctTextureUnits=1 ("single-texture path for Build 3"), so
  _ctUsableTexUnits=1 and the MT-combined paths (RSRender2TEX,
  RSRenderTEX_SHD, 3TEX) NEVER RUN on this port. The flattener
  is one of the sequential singles: GF_TX1/GF_TX2 (detail),
  GF_SHD (shadow), GF_TA1/GF_TA2 (after-shadow), GF_FOG/GF_HAZE.
  Note: the B38 blend-translation "acquittal" of the SHADE
  blend was measured against 1x1 base textures, where any
  multiply is invisible -- the SHD pass was never truly
  acquitted. Same voiding as VISCHK/BIGRING/PASSOFF(pre-TSFIX).

## HUD A/B (same run's HUDAB data)

- M5UAF: 64 deferred-upload completions, ALL match=1, ZERO
  match=0. The deferred mip tails are byte-identical at
  completion. The held td_pulFrames use-after-free is ACQUITTED
  as an active rendering fault for this population (deferral
  completes at the same frame's EndFrame; bytes intact). It
  stays a NAMED LATENT HAZARD by construction; no fix in this
  lane (not the convicted cause of anything; brief's
  cheap-and-safe condition not triggered).
- HUDUP: in-game small uploads all complete (lvfull==lvnow,
  trunc=0 in samples).
- HUDBIND: small-texture binds sane (allocated, REPEAT, real
  source colours); the alloc=0 rows are the pre-upload bind
  inside SetAsCurrent's own flow, not draws.
- The green blocks are NOT named by texture-side data. New
  instrument: HUDRECT (DrawPort.cpp) -- PutTexture + polygon
  Fill census with texture file names, screen rects, corner
  colours, wrld phase tag, deduped. Rides the PASSSEQ runs.

## PASSSEQ bisect (built into diag v2)

Markers strip one sequential family at a time (union):
passshd -> GF_SHD; passdet -> GF_TX1|GF_TX2|GF_TA1|GF_TA2;
passfog -> GF_FOG|GF_HAZE. Run order: passshd first (shadow
touches every brush polygon in a lit scene; the detail layers
are surface-selective, fog is distance-selective, while the
fault flattens EVERYTHING including close walls).

## PASSSHD RUN (gate-passshd/, display :113, markers passshd+vischk+hudab)

GF_SHD ACQUITTED: with the shadow pass stripped the world is
STILL TEXTURED (same recognisable court as PASSOFF). The
flattener is in {GF_TX1/GF_TX2 detail, GF_TA1/GF_TA2,
GF_FOG/GF_HAZE}. Next arm: passdet.
HUDRECT result: 27 puttex + 2 fill prints, ALL wrld=0 (menu +
NETRICSA computer phase); ZERO in-game prints although the
dedup table never saturated -- the in-game overlay does NOT
draw through CDrawPort::PutTexture / polygon Fill. New
instrument HUD2D: submission-seam census in ctr_DrawElements
gated on the ORTHO projection being active (ctr_SetOrtho /
ctr_SetFrustum now maintain CTR_bProjOrtho), printing bound
texture, staged rect, first colour for every in-game 2D draw.
Rides the passdet run.

## PASSDET RUN (gate-passdet/, display :113, markers passdet+vischk+hudab) + BISECT VERDICT

PASSDET frames: world STILL FLAT (orange/red slabs in
inworld-120/150; after-skip magenta/yellow slabs). Combined
with the earlier arms (all post-TSFIX):
  full passes        : FLAT
  PASSOFF (all off)  : TEXTURED
  PASSSHD (SHD off)  : TEXTURED
  PASSDET (DET off)  : FLAT
GF_SHD -- the SHADOW PASS -- is present in every flat run and
absent from every textured run. DET alone acquitted (present
in the textured PASSSHD run); FOG alone acquitted (same).
**GF_SHD IS CONVICTED as the flattener.** (An SHD x FOG
interaction is not formally excluded, but SHD is the
necessary ingredient; FOG rides along in both textured and
flat runs without effect of its own.)
NOTE ON METHOD: the PASSSHD entry above first read this as
"SHD acquitted" -- that reading was backwards. Stripping a
pass and HEALING the world convicts the stripped pass. (The
same inversion underlay the pre-TSFIX PASSOFF "acquittal" of
the composite in the B38 lane.) Corrected here.

## HUD2D census (same run) -- THE HUD BLOCKS ARE NAMED

75 unique in-game ortho draws; 51 untextured (tex=0), 42 of
those with vertex colour (0.00,1.00,0.00,0.90) -- PURE GREEN,
alpha 0.90. Their staged rects match the frame blocks
EXACTLY: top bars (3,1)-(81,13), (152,1)-(230,13),
(342,1)-(387,13); bottom-left (3,218)-(76,240);
bottom-centre (127,218)-(149,240). The textured in-game 2D
draws are only the intro crawl + letterbox (PutTexture
immediate path -- works). So the HUD's queued path
(InitTexture/AddTexture/FlushRenderingQueue, used by
HUD_DrawTile's 9-quad batches and HUD_DrawIcon) reaches the
submission seam with NO texture bound, and the tile/bar
colours (green = GetCurrentColor at full value) show raw.
The bars being green is CORRECT data (full health); what is
broken is the missing tile/icon textures and the missing
panel rendering around them.
Next instruments (diag v4): SETTRACE in CTR_SetTexture
(every in-game handle bind: registry found? allocated?) and
SHDCHK in RSRenderSHD (blend bits, wrapper blend state,
flat-vs-uploaded branch, shadow object allocation) -- one
run names both root causes.

## SHDCHK RUN (gate-shdchk/, display :113, markers vischk+hudab; first attempt killed by a service restart, relaunched clean)

At SetAsCurrent time the SHD pass is FULLY correct: flags=0x33
(blendbits 0x30 = STXF_BLEND_SHADE), gblend=1, factors=25/23
(DST_COLOR/SRC_COLOR = the 2*src*dst multiply), flat=0,
smobjalloc=1 for all 24 sampled polygons. (smdims are MEX
extents, not pixels -- 65536 = 64 m at 1024 MEX/m.)
SETTRACE: every in-game handle resolves (found=0 count = 0);
shadow handles 1129+ bind empty (0x0/alloc=0) at the
CTR_SetTexture instant and are allocated by the upload that
follows inside the same SetAsCurrent -- the normal
bind-then-upload flow, same as file textures.

## EMIT-SNAPSHOT RUN (gate-emit/, display :113, diag v5)

SHDCHK-EMIT: SHD polys 1-8 emit TEXTURED with the right
shadow binds (emitname 1141..1155, texd=1, blend 25/23,
shadow UVs sane [0,~0.94]). Polys 9-12 emit with
emitname=-1 texd=0 -- apBoundTex NULL at their flush.
HUDSNAP: **all 32** in-game FlushRenderingQueue flushes emit
emitname=-1 texd=0 (texen=1, blend 27/28 correct). The
queued-path bind is simply ABSENT at draw time, for every
queued HUD batch, while PutTexture (immediate) draws keep
theirs. A bind that lands in CTR_SetTexture is being lost
between bind and draw on the queued path -- and at least
some SHD draws lose theirs too. Next instrument: BINDLOG,
a shared-sequence trace of every in-game CTR_SetTexture and
every draw, to see the exact interleaving around the first
queued flushes.

## HUDSTATE RUN (gate-hudstate/, display :113, diag v8, marker hudab)

**HUD ROOT CONVICTED: the texture registry is FULL.**
Every HUD texture at InitTexture (Tile.tex, HSuper.tex,
WColt.tex, IBead.tex, IHiScore.tex, IMessage.tex,
Crosshair1.tex): obj=0 (td_ulObject==NONE), probe=0,
frames=1, hasframes=1 (pixels present), TEX_CONSTANT flags.
Their generation is deferred to first SetAsCurrent -- which
happens in-game, after the world load has filled the
registry. CTR_CreateTexEntry scans CTR_aTex[CTR_MAXTEXTURES]
for a free slot; **CTR_MAXTEXTURES is 1024** (Gfx_wrapper_CTR
.cpp:961) while the live population is ~1150+ handles (file
textures + per-polygon shadow maps + probes; handles seen to
1156). With no free slot, ctr_GenerateTexture leaves the
handle 0, the upload drops ("nothing bound"), the final bind
is tex=0, and the tile/icon draws emit untextured -- the raw
bar colours (green at full health, which is CORRECT data)
show as solid blocks. BINDLOG's SET tex=0 before every
queued flush is exactly this. Same failure signature in the
SHD pass: SHDCHK (gate-emit run) polys 10+ read smobj=0 --
their shadow objects could not be generated either; polys
1-9 generated (even handles) but alloc=0 at bind time, and
their draws bound the ODD handles (the probe objects).
Registry pressure is the common cause of the HUD fault and
the shadow-object failures. Whether it is ALSO the whole
story for the world flattening is decided by the SHD-ONLY
arm (gate-shdonly: passdet+passfog markers strip DET+FOG,
leaving TX0+SHD under the same registry pressure): flat
there convicts the SHD draws themselves; textured there
acquits the registry for the world and points at an
SHD x (DET|FOG) interaction.

## SHD-ONLY ARM (gate-shdonly) -- INTERRUPTED, NO VERDICT
Launched Dec 8 ~07:11 (diag v8, markers passdet+passfog+hudab, display :113, window 2097163). Azahar was Killed during load polling (log: "29087 Killed", then BadWindow on subsequent A presses); evidence-20261208-071134 holds only selector/menu/load shots, no in-game frames. This is a harness/service kill, NOT a verdict for or against the SHD-only hypothesis. The arm is superseded by the root fix below: registry exhaustion is proven as the common cause of the HUD fault and the smobj=0 shadow failures, and the fix is testable directly in the ship gate (full passes, no strips). If the ship gate still shows flat world with a working HUD, the SHD mechanism hunt re-opens with registry pressure removed.

## ROOT FIX LANDED FOR B39 SHIP
- CTR_MAXTEXTURES 1024 -> 8192 in Gfx_wrapper_CTR.cpp (see comment at the define). Expected to restore HUD tile/icon/shadow object generation in-game.
- WRAPAB force REMOVED (wrap acquitted in gate-wrapab; force was never the fix).
- SAM3DS_BUILD_NUMBER 38 -> 39.
- All other B39 instruments remain marker-gated and inert without their marker files on the gate SD (wrapab.txt/hudab.txt/pass*.txt/vischk.txt absent in the ship gate). Disposition recorded in patch 46.

## CROSS-PORT NOTE RECEIVED (JK M5B15, for HELD register)
JK's M5B15 gate convicted the shared bottom-UI kit's KEYS pill: its touch hitbox overlapped the game's own controls (ate JK's NEXT button). JK's fix was arbitration, not relocation: pill is now a pure indicator with no touch hitbox; SELECT toggles KEYS in non-game states. JK's impl doc flags Sam's shared-kit slot as carrying the same latent class and recommends an arbitration review before Sam's next build. Recorded in patch 46 HELD register as a named item for the FOLLOWING Sam build (B40). Not touched in this lane: this lane's gate work did not trip over it directly (per the cross-port note's own condition).

## SHIP GATE ATTEMPTS (B39 binary, no diag markers)
- gate-ship (evidence-20261208-072145): INVALID -- launched with relative --rom/--out paths; the script cd's into the out dir, so Azahar never launched (window id none). Operator error, fixed by absolute paths. No evidence value.
- gate-ship2 (evidence-20261208-0726xx): Azahar Killed at startup (OOM-class kill under concurrent-crew memory pressure; 3 identical blank shots). No evidence value.
- gate-ship3 (evidence-20261208-073022): HEALTHY RUN, KILLED BY ENVIRONMENT at ~07:37. Selector choice recorded try 1, window 2097163 on :113. shot-2 shows the bottom UI self-identifying "B39", LOADING BRUSHES, TEX 404, bar moving; load progressed to entity 1408/1585 in build39.log, then the whole process tree died (no azahar/gate processes survive; memory at 173 MB free with JK M5B16 + Jak B71 gates concurrently resident). No in-game frames captured. NOT a build verdict.

## SHIP GATE ATTEMPT 4 (gate-ship4, evidence-20261208-074222)
Healthy run: selector try 1, load completed (~345 s polling), build39.log line 3676 "LOAD state done / game on". inworld-0 (transition atlas frame), inworld-20/40 (intro crawl starfield; garbled red/pink striped slab at right; crawl text not legible) captured. A service restart then killed Azahar before inworld-60/after-skip -- the decisive frames. GATE INCOMPLETE. B39 HELD per the delivery condition (no frame shows world or HUD on the ship binary). CIA + 3dsx are built and TMD-verified (1.39.0) at builds/sam3ds-BUILD39-178.* -- one clean gate run on that binary is the only outstanding step. Full record: phase2/patches/46-build39.md.

## SHIP GATE — CLEAN RUN (gate-ship-clean, evidence-20261208-080058, display :113)

The one clean run the lane was owed. Environment discipline:
waited out the VM-restart toolchain restore and JK M5B16's gate
(standing priority order, Dec 8: Jak > Sam > JK; no Jak gate was
queued — B71 already delivered — and JK's gate yielded the
window); launched only with no Azahar resident, MemAvailable
~2.0 GB, display :113 claimed for this lane (JK was on :97),
absolute --rom/--out paths (the attempt-1 lesson). The full
real user path completed in ONE run: selector choice try 1,
menu, difficulty, load (game-on after ~450 s of polling),
in-game series + after-skip — 18 frames captured, ALL inspected
against phase2/azahar-visual-gate.md.

FRAME VERDICTS (this gate lane's inspection):
- Selector PASS: both flavours listed, TFE highlighted,
  "BOTH GAMES FOUND / A PLAY" legible, gold on dark.
- Menu PASS: SINGLE PLAYER / NETWORK / SPLIT SCREEN / DEMO /
  MODS / HIGH SCORES / OPTIONS / QUIT all read as words;
  textured gold "SERIOUS SAM — OPEN SOURCE —" logo; menu-a ==
  menu-b (stable across the ~60 s soak, no drift); bottom UI
  clean (wordmark + IN MENU + KB+MOUSE pill, no firehose).
- Load PASS as a stage: difficulty screen legible (NORMAL
  selected, hint line present); the game's parchment
  presentation in full plausible colour (Thebes/Memphis/
  Hatshepsut Temple); bottom-UI load screen self-identifies
  B39 (LOADING MODELS, FILES 0/512, TEX 404); progress bar
  advances across load-16/20/24/28. Log corroboration (after
  frames): "LOAD state done / game on" x1 in engine-tfe.log,
  CLASS77 x0, witness live=FLOW with frames advancing.
- Gameplay — frames CHANGE (black fade -> crawl starfield ->
  cinematic flyover -> first person), and the HUD IS HEALED:
  in inworld-90/120/150 the heart icon is textured, "100" is
  legible, the weapon icon and top bars are present. The green
  on screen is the correct health colour inside its panel —
  NOT the naked tex=0 blocks of B38 / the B39 diag runs. The
  registry fix closes the HUD element, on frames.
- Gameplay — THE WORLD STILL FAILS from the player's view.
  inworld-90, inworld-120 and inworld-150 agree with each
  other (stable signature, not a transient): pistol + HUD
  over giant flat slabs (white/grey/gold) crossing the view,
  a rainbow-noise column at left, horizontal streak
  artefacts, large black voids. Not a recognisable
  Hatshepsut, not plausible stone/sky/ground. The registry
  fix does NOT heal the full-pass first-person render; the
  SHD-mechanism residue in patch 46's HELD register survives
  it. The textured after-skip frame (blue sky, clouds,
  mountains, sand, terraced structure) is the intro cinematic
  camera, not the player's view — it does not carry the
  delivery condition.
- Secondary observation (named, no mechanism claimed):
  bottom-UI wordmark/state text renders as solid coloured
  tiles from the maroon load phase (load-20) onward through
  every in-game frame, though crisp in menu and early load
  (load-16). The maroon-screen portion matches the pre-named
  HELD residue; its persistence on the navy in-game UI is new
  in this run's record (B37's in-game bottom line read
  IN GAME).
- Instrument-disposition discrepancy: 36 SHDCHK lines in the
  ship run's engine log with NO marker files on the gate SD
  (verified: no *.txt in the run's sdmc/sam3ds/). Patch 46's
  "marker-gated and inert without their marker files" claim
  does not hold for SHDCHK as shipped. Flagged for the next
  lane; no verdict input was taken from it.

GATE VERDICT: **FAIL — the world element.** B39 HELD: not
delivered, no test card written. The registry fix is proven
for the HUD only. The next lane's question is unchanged and
now isolated: the full-pass first-person world render with
registry pressure removed — the SHD emit-time mechanism hunt
re-opens per patch 46's HELD register.
