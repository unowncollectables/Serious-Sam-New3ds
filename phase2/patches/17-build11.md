# Patch 17 — Build 11: ORIENT probe + swizzle row reversal + level-load path opened

Build 11 (UniqueId 0x53A0C, CTR-P-SAM12, title 0x00040000053A0C00).
Inputs: `hardware-verdict-build10.md` (menu visible, image mirrored
horizontally), `build11/lane-a-mirror-inquest.md` (Lane A),
`build11/lane-b-level-audit.md` (Lane B). All markers rebranded
B10 -> B11; banner "Serious Sam 3DS Build 11"; engine log
`build11.log` (Console.cpp, BootMark3DS, SeriousSam `_strLogFile`).

## 1. The mirror: what was proven, what ships

Lane A's verdict: no single code defect producing a pure s-axis flip
is provable from source — upload, Morton swizzle, bind, TEV, shader
(byte-identical picasso regeneration), engine UV generation and the
font/atlas path all audit clean, several empirically. The photo
discriminator says the glyphs are the CORRECT glyphs, mirrored per
sampled element (order preserved) — so a global s'=1-s transform
(texmtx/shader/UV) would BREAK atlas text while appearing to fix the
logo, and was NOT shipped.

One convention gap IS proven (inquest SS3): PICA's tiled layout is
sampled with tiled row 0 at the far end of the t axis, and SE's
source buffers are top-first. JK's identical swizzle is correct only
because id Tech 3's loaders deliver GL-bottom-first buffers.

**Shipped fix (t axis):** `CTR_SwizzleLevel` now reverses the source
row at both granularities — tile row `sty = ctTilesY-1-ty` and
within-tile row `7-y` — a full row reversal of each mip level.
Engine UVs untouched. No fold change, so no winding/culling side
effect (the tilt fold is a pure rotation, det +1; Lane B's warning
about fold-based mirror fixes does not apply to this fix site).

**The s axis is convicted by hardware, not guessed:** the ORIENT
probe (SS3 below) isolates sampler / staging / engine-UV in one run.

## 2. ORIENT probe (replaces TESTQUAD; CTR_TestQuad -> CTR_OrientProbe)

One procedural 64x64 texture, built in code at backend first use:
quadrants TL red / TR green / BL blue / BR white; black right-pointing
arrow in the top half (shaft y 13..17 x 6..43; head x 44..55,
half-height (56-x)*2/3 about y=15); black F in the bottom half
(bar x 40..43 y 36..59; top bar y 36..39 x 40..57; mid bar y 46..48
x 40..53). Full box-downsampled mip chain (the layout
UploadTexture_CTR walks). Uploaded through the production seam
(ctr_GenerateTexture -> CTR_SetTexture -> UploadTexture_CTR,
format CTR_TF_RGBA8 = the value TS.ts_tfRGBA8 carries under GAT_CTR).

Three quads, first 120 frames, same EndFrame seam TESTQUAD used:
- **Q1** sampler only: CTR_TestQuadDraw, identity MVP + texmtx,
  UVs (0,0),(1,0),(1,1),(0,1) in TESTQUAD's vertex order.
- **Q2** + wrapper staging: ctr_DrawElements under the menu ortho,
  TESTQUAD's UV assignment from the screen top-left, clockwise.
- **Q3** + engine UV generation: CDrawPort::PutTexture's exact
  assignment (v0=(U0,V0) TL, v1=(U0,V1) BL, v2=(U1,V1) BR,
  v3=(U1,V0) TR) WITH its 0.25px inset (0.25/64), replicated at the
  wrapper seam. Substitution note: a live CDrawPort is not safely
  reachable at the EndFrame seam (drawport lock is released by then);
  DrawPort.cpp's fill was audited GL-standard (inquest SS1c) and Q3
  reproduces its output arrays verbatim, so the Q2-vs-Q3 delta is
  exactly the engine UV assignment + inset.

ORIENTLOG markers (inquest SS7):
1. `ORIENT tex=%u size=64x64 crc=%08x` at creation.
   **Expected CRC32 of the level-0 source: 5bce0915.**
2. `ORIENT src TL=.. TR=.. BL=.. BR=..` / `ORIENT stg ..` at the
   probe texture's level-0 upload (hook in UploadTexture_CTR,
   staged corners decoded back through Morton + tile addressing).
   **Acceptance: stg == src, corners (255,0,0,255) / (0,255,0,255) /
   (0,0,255,255) / (255,255,255,255).** Any permutation IS the
   data-layout transform, named in numbers.
3. `ORIENTDRAW q=1|2|3 v0..v3 pos=(..) uv=(..) tex=%u` (milli),
   first 4 probe frames.
4. `ORIENT frame=%d quads=3 tex=%u` heartbeat, all 120 frames.

Photo acceptance: all three quads read TL red / TR green / BL blue /
BR white, arrow pointing right, F upright. Deviations convict per
the inquest SS6 outcome table (Q1 flip -> data layout; Q1 clean +
Q2 flipped -> staging/uniforms; Q1+Q2 clean + Q3 flipped -> engine
UV seam).

## 3. Level-load path (Lane B audit fixes)

- **B1 (level-blocking):** RenderScene's API gate rejected every
  non-OGL API, so the world pipeline never ran under GAT_CTR.
  Gate now admits GAT_CTR in both branches
  (DrawPort_RenderScene.cpp). First entry arms WORLDCLIP.
- **B2 (corruption):** ctr_DrawElements staged vertices then indices
  from the staging ring; an index-alloc rewind could land on the
  live vertices. Index count is now computed up front and the
  COMBINED footprint reserved via CTR_StageEnsure() before staging;
  same reserve in CTR_TestQuadDraw. RING telemetry added: rewinds
  print (`RING rewind #n staged=.. total=..`, first 8 + every 64th).
- **B3 (race):** CTR_GxBudgetCheck("draw") moved from between
  staging and submit to the top of ctr_DrawElements.
- **B4 (deferred, documented):** TerrainRender's private
  gfxSetTextureMatrix2 calls raw pgl* pointers (NULL under GAT_CTR)
  — a crash on any terrain tile. Hatshepsut is brush-only (census:
  1,585 entities, zero terrain), so New Game is not blocked;
  the fix belongs to the first terrain level's build.

Markers: LOAD brackets in CWorld::Load_t / Read_t
(`LOAD begin world=..`, `LOAD brushes done`,
`LOAD state done / game on`, `LOAD FAILED: ..` on throw);
WORLDCLIP (first 8 draws after the first RenderScene, same
computation as CLIPLOG — a perspective vertex must show
z/w in (-1000, 0) milli); FRUSTUM one-shot (first 4
ctr_SetFrustum calls: fA/fB/fC/fD + near/far, milli).

NOT in this build (Lane B verified-OK, untouched): frustum replica,
z-fold sub-ranges, multi-pass fallback, shadow model, mirror
sub-drawports, CPU fog. Lens flares absent on ARM by the engine's
own #ifdef.

## 4. Identity / packaging

- ELF preserved: phase2/runs/ssam-tfe-BUILD11.elf
- builds/sam3ds-BUILD11-178.cia (title 0x00040000053A0C00 verified
  in-file, CTR-P-SAM12 present, Build 10 title absent) + .3dsx
- Packaging: phase2/build11/packaging/ (script + RSF + this card)
- Data unchanged: sdmc:/sam3ds/data/ (TFE .gro set, as Build 10)

## 5. What Nate's run decides

1. ORIENT photo + log: the s-axis fix site (inquest SS6 table) —
   and whether the menu is now fully unmirrored (the SS3 t-fix plus
   whatever the probe convicts; if Q1-Q3 all read correct and the
   menu is STILL mirrored, the flip lives in the real textures'
   .tex load/mipmap chain — the probe's one bypassed path).
2. Menu legibility/navigation (expected improved by the t-fix:
   the menu glyphs' vertical distortion was the SS3 signature).
3. New Game -> Hatshepsut: LOAD brackets + WORLDCLIP in the log;
   courtyard visibility, culling check (turn 180°), ring telemetry
   if geometry garbles. Do NOT open Video options (unaudited);
   do NOT quicksave.
