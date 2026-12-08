# B38 lane — conviction log (working notes, Dec 7-8 2026)

Target: class 42 at world scale. B37 gate split: brushes + HUD wrong
(flat magenta/tan/purple facets, bright green HUD blocks); models,
fonts, menu, load art right. Failure reproduces in Azahar.

## Acquitted (frame evidence, not counters)
- Sampler / upload / mip chain / descriptor / submission path:
  VISCHK strip (SAMPLERCHK synthetics drawn at the EndFrame seam
  through the production ctr_DrawElements path) renders CORRECTLY
  in menu, load, crawl and temple frames, in the same frames where
  the world is broken. Row A (32px, LOD~3) = muted checker cascade;
  row B (8px, deepest) = authored fingerprints red/green/blue/
  magenta exactly. Row C (a texture bound during world rendering,
  the 256x128 font atlas) renders correctly at 96/32/8 px.
  => SAMPLERCHK's question answered visually in Azahar: the sampler
  fetches its own deepest level correctly. NOREAD readback bypassed.
- LOD family for the saturated population: TEXARM run 2
  (sam_iTexMaxLevel0=1, arm confirmed in log): world still flat,
  MORE saturated (pure blue/magenta/green facets). Desk-study
  prediction confirmed verbatim ("change donor, not gain detail").
- Prep-claim upload lane: CLOSED (SAM3DS_TEXPREP=0, patch 41).
  Brush textures upload inline like every acquitted texture.
- Registry/bind identity: linear table, unique monotonic names;
  SetAsCurrent flow is stock SE.
- Staged UV data (WORLDCLIP): varies per-vertex, sane tiling
  values; texmtx identity; texmod=1.
- Blend translation: GFX (DST_COLOR,SRC_COLOR) shade blend maps
  1:1 to GPU factors; C3D_AlphaBlend argument order verified
  against citro3d headers.
- M5 deferred truncation: cannot touch the vista (uploads happen
  during load, WorldClip disarmed). NOTE: the deferred completion
  re-reads td_pulFrames AFTER SetAsCurrent may have freed them --
  a real latent bug for in-game first-binds, NOT this failure.

## Open anomalies
- VISCHK v2 run: strip rows A/B rendered BLACK in-world (correct
  in menu; correct in v1 and v3 runs in-world). Unresolved; treated
  as capture/phase variance, controls re-proven in v1+v3.
- VISCHK capture gates: brush batches rarely reach 200 verts per
  flush; caps caught only the font (batched glyph draws, 124 vtx).
  v4 adds a biggest-batch slot that converges on brush textures.

## Experiments
- DRAIN (per-draw FrameSplit+gxCmdQueueWait after every armed
  draw): CRASHED the process (svcBreak panic guard, PC=svcBreak)
  within the first armed frames. Vehicle retired; result
  inconclusive for the temporal family.
- BIGRING (64/24MB staging ring, marker bigring.txt): RUNNING.
- PASSOFF (base pass only, marker passoff.txt): QUEUED.

## RUNTIME RESTART (Dec 7 ~20:42 EST) -- /tmp wiped
All gate evidence dirs and the /tmp gate-script variants are gone
(TEXARM 1/2, VISCHK 1/2/3, DRAIN, BIGRING-in-flight). Findings
survive in this log and in the lane report. The build38 tree and
the built ssam-tfe ELF (diag v4: VISCHK v4 + DRAIN + BIGRING +
PASSOFF, all marker-gated) survive in the workspace.
BIGRING run: interrupted mid-run (ring had landed at 24 MB --
64 MB linearAlloc failed); no verdict. PASSOFF run: never started.
Both experiments must be re-run from the standing gate
(tools/azahar-visual-gate.sh) with marker files placed in the
gate SD: sdmc:/sam3ds/{vischk,bigring,passoff}.txt.

## CONTINUATION (Dec 7 ~20:44 EST, second crew)
- Evidence path hardened: .3dsx rebuilt from the surviving ELF
  (phase2/build38/sam3ds-DIAG38-178.3dsx, 7,287,184 B). Diag ELF
  carries SAM3DS_BUILD_NUMBER 37, so gate runs pass --build 37
  and the engine log is build37.log. All runs use --out INSIDE
  phase2/build38/ (gate-bigring/, gate-passoff/) -- nothing in /tmp.
- VISCHK v4 strip layout (from Gfx_wrapper_CTR.cpp CTR_VisChkProbe):
  row A synthetics 32px at (8..152, 8..40); row B synthetics 8px
  at (8..56, 48..56); row C first-capture at (200,8) 96px;
  row D caps 1..3 64px at y 120..184; row E biggest-batch texture
  96px at (216,120)..(312,216) + 32px at (320,120).
- BIGRING re-run: DONE (gate-bigring/evidence-20261208-014653/).
  STAGE size=25165824 bigring=1 (64 MB linearAlloc failed again;
  ring landed at 24 MB). HB telemetry during load: rewinds=0.
  VERDICT: WORLD STILL FLAT (shot-5-inworld-60/150, shot-6):
  temple = flat tan facets, obelisks pure white, sky black,
  HUD green blocks + white squares. Strip rows A/B read correct
  in-world (muted checker cascade; fingerprint red/green/blue/
  magenta exact). => MID-FRAME RING-REWIND / STAGED-DATA
  RECYCLING FAMILY ACQUITTED. (Note: VISCHK captures again
  converged on name=10, the 256x128 font atlas, drawvtx=124 --
  brush batches never beat the font's glyph batch for the
  biggest-batch slot in this run; row E = font again, acquitted
  population. The world itself is the row-E substitute read.)
- PASSOFF re-run: DONE (gate-passoff/evidence-20261208-020142/).
  Log confirms "SAM3DS B38 PASSOFF active: base pass only".
  VERDICT: WORLD STILL FLAT (inworld-60/150, after-skip): base
  pass alone renders flat blue/yellow/magenta/tan facets, no
  brush texture detail anywhere. Colours shifted vs the full
  composite (expected -- SHD/TX passes gone) but no texture
  appears. Strip rows A/B correct again. => LATER-PASS COMPOSITE
  (SHD/TX) FAMILY ACQUITTED. Fault is INSIDE the base TX0 pass's
  own draw.
  BOTH DECISIVE EXPERIMENTS FAILED TO FIX => next instrument:
  VISCHK v5 per-draw census + a FORCED genuine-brush-texture
  capture for row E (v4's biggest-batch slot keeps converging on
  the 256x128 font atlas, name=10, 124-vtx glyph batches; no
  genuine brush texture has ever been displayed by the probe).
  The census + brush capture decide: brush texture correct in
  the probe quad but flat in the world = world draws' state;
  flat in the probe too = brush texture object/upload itself.
- VISCHK v5 BUILT (Gfx_wrapper_CTR.cpp, marker vischk.txt):
  brush-big slot (iLevels>=6, >=128x128, biggest draw) feeds
  row E in preference to the v4 slot; per-draw census (brush
  budget 24, other 4) prints staged s/t/q ranges + fmt/param/
  lodparam/maxlevel/texmod for world draws with >=16 vtx.
  Build OK (engine-build/ssam-tfe, 16,407,776 B);
  sam3ds-DIAG38v5-178.3dsx packaged. Census run: DONE
  (gate-census/evidence-20261208-022248/).
  RESULT: thresholds misfired -- the only texture bound by any
  >=16-vtx armed draw all run was name=10 (font); brushbig
  never fired (no >=6-level texture bound by a big draw).
  EMITSTATE/WORLDCLIP's first 8 armed draws bind 8x8/1-level
  textures (names 236,243-246,1076-1078) with src00==srcCC
  (flat) -- the shade/sky layer population, not brushes.
  DEEPCHK proves genuine 256x256/6-level textures exist and
  read back staged content exactly (names 2-8; 2-5 are the
  SAMPLERCHK synthetics). => VISCHK v6: census = first 2 draws
  per distinct name (cap 64 names, any vtx>=4); brushbig =
  bind-count leader among name>=100, != worldtex name,
  >=128x128, levels>=2. Batch-size gates abandoned.
- VISCHK v6 BUILT + census run DONE (gate-census6/
  evidence-20261208-0240*). CENSUS CONVICTION: the world draws
  bind registry textures whose pixW/pixH are DEGENERATE --
  1x1, 2x1, 1x2, 1x4, 1x8, 8x1, levels=1 (names 116-228+),
  with brush-scale staged UVs (s/t in the hundreds, pixel-space
  ranges for textures that should be 128-512 px). TEXCHK
  at-capture agrees: those names UPLOADED at 1x1, c00==ccc==
  srcavg (a single average-colour texel). TEXCHK at-upload
  (Texture.cpp seam) shows why: world textures carry
  td_iFirstMipLevel = 9..16 at upload (fonts 0, logos 2) --
  the upload starts at the deepest mip, whose texel IS the
  average colour. The firstmip is inflated at LOAD time by
  RemoveOversizedMipmaps (Texture.cpp:1082, called from
  Load_t): ClampTextureSize(TS.ts_pixNormSize|AnimSize,
  gl_pixMaxTextureDimension=2048, GetPixWidth/Height) ->
  td_iFirstMipLevel += ctSkipMips, frames physically rebased
  to the deepest mip. TEX_CONSTANT textures (fonts, logos --
  flags bit 0x40) are exempt via the 4096x4096 area and
  survive; world textures (flags 0x0014xxxx) are not.
  CLAMPDUMP print added inside RemoveOversizedMipmaps (all
  inputs: size fed, mex, firstmip before, TS sizes, tex_i*
  cvars, maxdim, skip) -- v7 build + gate-clamp run to name
  the guilty input. Suspects: tex_iNormalSize far below its
  default 9 at runtime, or GetPixWidth() feeding MEX-scale
  dims (td_iFirstMipLevel still 0 at clamp time).
- CLAMPDUMP RUN (gate-clamp/): GUILTY INPUT NAMED. Every print:
  clamparea=0, TS normsize=0, animsize=0, while
  tex_iNormalSize=9 / tex_iAnimationSize=7 (healthy) and
  maxdim=8192 (innocent). TS (Texture.cpp:60) is
  zero-initialised and written ONLY by UpdateTextureSettings(),
  whose only callers are TexturesInfo (console report) and
  ReloadTextures(). Desktop backends call ReloadTextures()
  from their mode-set tails (Gfx_OpenGL.cpp:461,
  Gfx_Direct3D.cpp:744); the CTR mode path NEVER calls either
  => TS stays {0} all session => RemoveOversizedMipmaps
  strips every non-TEX_CONSTANT texture to 1x1 at load.
  ROOT FIX APPLIED (Gfx_CTR.cpp, end of InitDriver_CTR):
  UpdateTextureSettings() + Reload() of exactly the stock
  textures marked TEX_DISPOSED (the stripped set), mirroring
  the desktop contract; prints a TSFIX receipt line.
  Rebuild + full visual gate on the fixed binary next.
- B38 SHIP BINARY BUILT + PACKAGED: SAM3DS_BUILD_NUMBER 37->38,
  CIA builds/sam3ds-BUILD38-178.cia (4,087,232 B), TMD parse-back
  v1.38.0 VERIFIED (title version raw 1632 at TMD occurrence).
- SHIP GATE RUN 1 (gate-ship/): menu legibility PASS (gold logo,
  all 8 items as words — B37's spend 1 holds), TSFIX receipt
  "77 stripped textures reloaded". Run then went deaf in the
  menu (A/Down probes unanswered) and the Azahar+script died
  mid-poll (~03:40, no inworld shots). Harness forensics:
  multiple crews share the X displays; window ids collide
  across displays (2097163 on both :96 JK and :97 Sam); the
  script's WID can go phantom mid-run. HARNESS issue, not a
  build property — the diag runs tonight navigated fine.
- SHIP GATE RUN 2 (gate-ship2/): full path walked (selector ->
  menu -> NEW GAME -> load 1585 entities -> game on -> MOVE).
  Load presentation in Azahar = texture-tile top screen +
  maroon bottom load bar (blocks for text) — differs from
  B37's parchment shots; noted, not verdict-bearing.
  IN-GAME: STILL FAILING. inworld-60: flat orange/green/red
  surfaces, white column, green/white HUD blocks, bottom text
  as blocks; after-skip: stretched red/green geometry slabs
  (the "explosion" signature) over a textured floor strip,
  pistol correct. => GATE FAIL, DELIVERY HELD.
- BUT the clamp fix is PROVEN at upload level in run 2's log:
  TEXCHK at-upload histogram (128 uploads) is all healthy
  sizes (128x128 x40, 256x256 x19, 64x64 x16, ...), zero 1x1;
  named world textures upload FULL SIZE with real content
  (Brick02 256x128 c00!=(155,124,79) vs ccc=(218,209,195);
  Doors002 512x512). The firstmip=4..6 still printed beside
  them is the mex/pix creation offset (mex extents are
  world-space, e.g. 16384) — upload dims = mex>>firstmip =
  the file's true pixel dims. In the broken builds the clamp
  added its skip ON TOP, collapsing uploads to 1x1.
  => The zero-TS clamp was a REAL second defect, now fixed.
  The ORIGINAL class-42 disease (draw-time fetch at world
  scale) persists underneath it: VISCHK's acquittals were
  all measured against 1x1 brush textures and are VOID for
  full-size brushes. VISCHK re-run on the ship binary
  (gate-vischk38/) is the next instrument: row C/E re-draws
  a now-full-size brush texture through the production path.
- Bottom-screen text renders as BLOCKS in run 2's load/game
  states (run 1's menu state rendered text correctly) — the
  bottom-UI font path in non-menu states joins the HUD green
  blocks as a named residual symptom family.
- VISCHK RUN ON THE SHIP BINARY (gate-vischk38/): DECISIVE.
  In the SAME frames where the world renders as flat
  orange/green/red slabs + stretched "explosion" triangles,
  the VISCHK strip re-draws the world's most-bound FULL-SIZE
  brush textures PIXEL-CORRECT (stone tiles, brick courses,
  sandstone panel, a detailed framed door — row D/E tiles in
  shot-5-inworld-90 / shot-6-after-skip): upload, data,
  binding and fetch are ALL acquitted for full-size brushes.
  Census (this run): name=433 dims=256x256 levels=6 vtx=988
  s=[-169006,169993] t=[-170806,184984] (milli) — the world
  stages UVs spanning +/-170 texture units; small textures
  sit in [0,1] and render fine; brushbig name=437 256x512
  levels=6 binds=372 re-draws perfectly at [0,1].
  BRACKETED CONVICTION (second head of class 42): +/-170 UVs
  are legitimate engine values ONLY under REPEAT wrapping;
  under CLAMP they smear the edge texel across every brush
  surface = the flat slabs in every failing frame. Prime
  suspect: effective wrap at brush binds is CLAMP_TO_EDGE —
  the wrapper's bind-time C3D_TexSetWrap
  (Gfx_wrapper_CTR.cpp:3598-3604) sources _tpGlobal via
  ctr_SetTextureWrapping; whether the engine's brush path
  raises GFX_REPEAT on this backend, or the brush bind path
  applies it, is the open link. NEXT LANE FIRST EXPERIMENT
  (one-line A/B): force GPU_REPEAT at the bind seam + log
  _tpGlobal at brush binds, re-run the visual gate. The
  "explosion" geometry is NOT separately convicted — the
  A/B frames will say whether it was the same artifact.
  HUD green blocks persist and are NOT explained by wrap
  ([0,1]-UV 2D draws) — their own A/B still owed. Bottom
  text blocks were confined to the ENGINE's maroon load
  screen; the port's bottom UI renders text correctly in
  menu and in-game states (this run's frames).
- LANE VERDICT: gate FAIL (in-game stage) => B38 NOT
  DELIVERED, no test card. The zero-TS clamp fix is real
  and stays in the tree (upload-level proof). Patch doc:
  phase2/patches/45-build38.md.
