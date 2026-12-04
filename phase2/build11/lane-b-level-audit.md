# Lane B — Build 11 level-load audit: New Game → Hatshepsut through GAT_CTR

Read-only audit, Dec 4, 2026. Sources: `Gfx_wrapper_CTR.cpp` (1312 lines),
`Gfx_CTR.cpp`, `Gfx_wrapper.cpp`, `Gfx_wrapper_OpenGL.cpp`,
`DrawPort_RenderScene.cpp`, `DrawPort.cpp`, `Render.cpp` (+ included
Rend*.cpp), `Shader.cpp`, `ShadowMap.cpp`, `TerrainRender.cpp`,
`RenderModel_View.cpp`, `DepthCheck.cpp`, `GameMP/Game.cpp`,
`Engine/Network/SessionState.cpp`, `SeriousSam/Menu.cpp`,
`phase2/renderer-design.md`, Lane A's Build 10 EmitState audit, patch 16,
`phase0/desktop-real-data.md` (retail Hatshepsut census: 1,585 entities,
no terrain). Build type is Release/`-DNDEBUG` (phase1 CMakeCache), so
every `ASSERT(...)` cited below is a no-op in the shipping binary —
assert-only API gates are exonerated wherever they appear.

---

## (a) Recommendation: GO — conditional on fixes B1 + B2 (+B3)

Put "start New Game" on Build 11's test card, **but only after the
convergence pass lands B1 and B2 (and B3, which is three lines moved)**.
Reasoning:

- **Without B1 there is no test to run.** `RenderScene()` — the brush
  world renderer, i.e. essentially all of Hatshepsut's geometry, its
  sky/background world and its translucent pass — returns immediately
  for any non-OGL API. Nate would load the level, hear it, see models
  and HUD over a flat background colour, and learn nothing else. B1 is
  a two-line fix with the engine's own D3D branch as precedent.
- **Without B2 the first busy view can corrupt its own draws.** The
  staging ring's split vertex/index allocation is a latent corruption
  bug the menu never triggers (it never fills 8 MB in a frame) and a
  world frame plausibly does. It produces garbage geometry, not a
  clean crash — exactly the kind of symptom that would burn a whole
  hardware cycle misdiagnosing the renderer.
- Everything else on the level path is either verified correct
  (matrices, multi-pass fallback, shadow path), visual-only
  degradation (clip planes, lens flares, depth bias), or a
  performance risk (ring rewind stalls, first-sight upload budget
  cycles) that a first attempt is *supposed* to measure.
- The load path itself (§5) crosses no new platform seam that can
  hard-fail silently: it is synchronous stream I/O of the same kind
  boot already proves, exception-guarded at `CGame::NewGame`, with the
  music/sound switch on the already-running SDL audio backend.

If the convergence pass can only land one fix, land B1 and put the
attempt on the card anyway, with B2 named on the card as "expect
possible garbage geometry in busy views; a photo of it is a valid
result." Do not ship the attempt with neither.

---

## (b) Provable bugs, with exact fixes

### B1 — PROVEN, level-blocking: `RenderScene()` refuses GAT_CTR

`Engine/Graphics/DrawPort_RenderScene.cpp:1843–1849`:

```cpp
#ifdef SE1_D3D
  if( eAPI!=GAT_OGL && eAPI!=GAT_D3D) return;
#else
  if( eAPI!=GAT_OGL) return;          // <-- line 1848, the live branch
#endif
```

`SE1_D3D` is defined nowhere in the tree (grep: no `#define SE1_D3D`
exists; all uses are `#ifdef`), so the `#else` branch is what compiles,
and under `GAT_CTR` every `RenderScene()` call returns before
`SetProjection`, before binning, before a single polygon. This is the
same class as the Builds 3–9 bugs — a GL-side assumption the backend
silently inherits — except this one is upstream of the backend: the
backend never sees the draws at all.

Blast radius, all via `CRenderer::DrawToScreen`
(`Engine/Rendering/Render.cpp`):

- main opaque brush pass (`Render.cpp`, `DrawToScreen` → `RenderScene(
  re_pspoFirst, …, FALSE)`);
- translucent brush pass (same, `TRUE`) — includes Hatshepsut's water;
- the background/sky world: `RenderScene(re_pspoFirstBackground, …)`
  when a background viewer exists (Egypt levels use one), so the sky
  dies with the world;
- mirror sub-renders go through the same `CRenderer::Render()` →
  `DrawToScreen` chain, so mirrors lose their reflected scene too
  (their depth pre-pass survives — see §4).

What still renders without the fix: models/SKA entities (separate
path through `RenderModels`), particles, lens-flare quads (suppressed
anyway, §4), the flat sentinel background (`RenderSceneBackground`,
no API gate), HUD/weapon, menus. Net screenshot: floating enemies and
a weapon over a flat colour. Diagnosable, but a wasted test.

**Exact fix** (`DrawPort_RenderScene.cpp`, the `RenderScene` prologue):

```cpp
#ifdef SE1_D3D
  if( eAPI!=GAT_OGL && eAPI!=GAT_D3D && eAPI!=GAT_CTR) return;
#else
  if( eAPI!=GAT_OGL && eAPI!=GAT_CTR) return;
#endif
```

(Or, equivalently and more in the tree's spirit, delete the gate for
CTR the way `RenderSceneZOnly` and `RenderSceneBackground` in the
same file already have no gate.) Nothing else in `RenderScene`
assumes OGL: everything below the gate talks to the `gfx*` pointers
only, and the one OGL-specific line in the function,
`ogl_bAlternateClipPlane`, is already guarded by `eAPI==GAT_OGL`
(line 1885). `_ctUsableTexUnits` then clamps to
`gl_ctTextureUnits == 1` at line 1886 — see §3.

### B2 — PROVEN, corruption: staging ring split allocation can overwrite a live draw

`Gfx_wrapper_CTR.cpp`, `ctr_DrawElements`:

- line 670: vertex block `CTR_StageAlloc(sizeof(CTRVtx) * ctVtx)`;
- the CPU then expands all vertices into that block and flushes cache;
- line 698: index block `CTR_StageAlloc(sizeof(INDEX_T) * ctIdx)`.

`CTR_StageAlloc` (lines 530–560): on overflow it does
`C3D_FrameSync(); CTR_slStageOff = 0;` and hands back the start of the
ring. If the **index** allocation is the one that overflows, the
rewind lands the index block on top of the **vertex block staged
moments earlier in the same call**; `memcpy` of the indices stomps the
vertices, and `C3D_DrawElements` (line 756) submits a draw whose
vertex data is index bytes. No NULL, no log, no crash — garbage
triangles for that draw, and the same hazard exists in miniature in
`CTR_TestQuadDraw` (lines 864/870).

The menu can never reach this (a menu frame stages kilobytes). A world
frame restages the full group vertex array on *every* pass draw (§3),
so ring-end straddles go from impossible to routine.

**Exact fix:** make the two allocations atomic. In
`ctr_DrawElements`, before staging anything, reserve the combined
footprint once:

```cpp
const size_t slVtxBytes = sizeof(CTRVtx) * ctVtx;
const size_t slIdxBytes = sizeof(INDEX_T) * ((pidx==NULL) ? (ctVtx/4)*6 : ctElem);
// if the pair does not fit in the remaining ring, sync+rewind FIRST,
// while nothing from this draw is live in the ring:
if( CTR_slStageOff + ((slVtxBytes+15)&~15) + ((slIdxBytes+15)&~15) > CTR_slStageSize
 && CTR_pubStage!=NULL) { C3D_FrameSync(); CTR_slStageOff = 0; }
```

then keep the two `CTR_StageAlloc` calls (they can no longer rewind
mid-draw; the existing single-draw-too-big NULL return still applies).
Apply the same reserve-first pattern in `CTR_TestQuadDraw`, or simply
retire TESTQUAD (recommended, §4) and delete that copy of the hazard.

### B3 — PROVEN, correctness race: GX budget check sits between staging and submit

`ctr_DrawElements` calls `CTR_GxBudgetCheck("draw")` at line 755 —
*after* staging, immediately before `C3D_DrawElements` at 756. When
the budget fires, `CTR_GxBudgetCheck` (`Gfx_CTR.cpp:168`) ends the
frame and `CTR_OpenFrame(FALSE)` runs `CTR_ResetStaging()`
(`Gfx_CTR.cpp:128`), zeroing the ring offset. The draw is then
submitted into the new frame still pointing at its staged blocks,
which the new frame's draws will overwrite from offset 0 while the
GPU reads them asynchronously — a use-after-rewind race on the very
draw that tripped the budget. (Lane A's P2 already established the
budget *does* fire during upload bursts; in a level, first-sight
texture/shadow uploads interleave with draws all through the first
minutes, so this stops being a frame-1-only curiosity.)

**Exact fix:** move the single call from line 755 to the top of
`ctr_DrawElements`, before the first `CTR_StageAlloc` (right after
the early-out guards). A force-cycle then happens between draws,
never inside one. Same ordering argument applies to
`CTR_ClearColor`/`CTR_ClearDepth` — those already check before
submitting anything of their own, no change needed.

### B4 — PROVEN but NOT on the Hatshepsut path (latent crash): terrain's private texture-matrix function calls raw GL

Correction to the record first: the wrapper pointer
`gfxSetTextureMatrix` has **zero** callers in the whole tree
(tree-wide grep; the design doc / Lane A phrasing "the engine's only
caller is TerrainRender" is imprecise). `TerrainRender` has its own
file-static namesake:

`Engine/Terrain/TerrainRender.cpp:110–127`, `gfxSetTextureMatrix2()` —
calls `pglMatrixMode`, `pglLoadIdentity`, `pglLoadMatrixf`,
`pglMultMatrixf` directly. The `pgl*` pointers are only ever populated
by `OGL_SetFunctionPointers_t` in
`Engine/Graphics/SDL/SDLOpenGL.cpp`, which runs only from
`CreateContext_OGL` — never under GAT_CTR — so on 3DS every one of
them is NULL. Callers: `TerrainRender.cpp:1040` (per highest-LOD tile
layer) and `:1103` (reset). Any terrain tile render = call through a
NULL function pointer = hard crash.

Why it is not a Build 11 blocker: Hatshepsut contains no terrain
(retail `.wld` strings: no terrain entries; phase0 census log for the
level: 0 terrain mentions; `CRenderer::RenderTerrains` iterates
`re_lhActiveTerrains`, empty for this level). TFE's retail levels are
brush-only. This is a landmine for later levels/mods, not for L1.

**Exact fix (when terrain is scheduled, not required for Build 11):**
route `gfxSetTextureMatrix2` through the wrapper pointer with the
same matrix composition it already builds: replace the `pgl*` block
with `gfxSetTextureMatrix(mtra16-with-mrot16-multiplied-in)` — i.e.
compose `mtra16 * mrot16` on the CPU (the function already builds
both matrices) and pass the product to `gfxSetTextureMatrix`, and
`gfxSetTextureMatrix(NULL)` for the reset at :1103. Until then, the
backend side is already correct: `ctr_SetTextureMatrix` stores per
unit and `CTR_UploadMatrices` emits unit 0 — terrain is the one
consumer that would actually exercise it.

### Exonerated suspects (checked, not bugs)

- `CModelObject::RenderPatches_View` (`RenderModel_View.cpp:2878`)
  calls `pglMatrixMode/pglLoadIdentity/pglScalef/pglTranslatef`
  unguarded — but its only caller (line 2269) is **commented out**.
  Dead code, no hazard.
- `DrawStrips` (`RenderModel_View.cpp:590`, raw `pglBegin` strip
  renderer) is reached only under `else if(_eAPI==GAT_OGL)`
  (line 785) and `mdl_bShowStrips`. Safe.
- `RenderWireframeBox` (`RenderModel.cpp:416`) returns for
  non-OGL before its `pglBegin` block. Safe.
- Every `pgl*` site in `DrawPort.cpp` sits inside an
  `eAPI==GAT_OGL` branch, and the CTR arms (point/line/border quads,
  clears) exist beside them. `DrawPoint3D` (:514) and `DrawLine3D`
  (:648) have OGL/D3D arms only and fall through under CTR — the
  known no-ops from the design doc, unchanged.
- `DepthCheck.cpp`'s `pglReadPixels` is inside the OGL branch;
  under CTR `UpdateDepthPointsVisibility` falls through and leaves
  `di_bVisible = FALSE`. No crash (see §4 for the consequence).
- `UpdateLODBias`, `gfxUnlockArrays`, `gfxSetTruform`,
  `OGL_CheckError` in `Gfx_wrapper.cpp`: all OGL branches properly
  gated, CTR branch present where needed.
- `LockDrawPort`'s `ASSERT(gl_eCurrentAPI==GAT_OGL || GAT_NONE)`
  (GfxLibrary.cpp:1581): assert-only, and the build is NDEBUG.
  Its CTR arm (viewport/scissor, axes swapped) is present at
  :1610–1619 and is what mirror sub-drawports will use.

---

## 1. Matrix path for 3D — VERIFIED, with one cross-lane warning

**Frustum.** `ctr_SetFrustum` (`Gfx_wrapper_CTR.cpp`, matrices
section) is term-for-term `ogl_SetFrustum`'s `glFrustum`: 
`[0]=2N/(R−L)`, `[2]=fA=(R+L)/(R−L)`, `[5]=2N/(T−B)`, `[6]=fB=(T+B)/(T−B)`,
`[10]=fC=−(F+N)/(F−N)`, `[11]=fD=−2FN/(F−N)`, `[14]=−1`, rest zero —
including the shared negated-cache convention on `GFX_fLast*`. The
asymmetry terms are exercised for real in a level:
`CDrawPort::SetProjection` (`DrawPort.cpp:376–383`) derives L/R/T/B
from the projection's four clip planes, which are asymmetric whenever
the view is offset, and wildly so for mirror/warp projections. The
menu never tested any of this (ortho only); the code is nevertheless
an exact replica, so the risk is not transcription — it is the fold
below.

**View matrix.** `ctr_SetViewMatrix` mirrors `ogl_SetViewMatrix`
including the identity-only cache, and converts with
`CTR_MtxFromGL` (transpose, GL column-major → row-major math).
Callers on the world path: `SetProjection`/`SetOrtho` pass NULL
(identity — the projection already carries the viewer transform for
brush rendering), models pass a real matrix
(`RenderModel.cpp:206`, `TerrainRender.cpp:175`). The transpose
convention is the same one UNIFLOG/CLIPLOG already validated for the
menu's composed MVP; a non-identity view matrix is new load but not
new code.

**Z-fold under real depth ranges — verified algebraically.**
`CTR_UploadMatrices` computes clip `z' = fA·z + fB·w` with
`fA=(max−min)/2`, `fB=(min+max)/2 − 1` from `GFX_fMin/MaxDepthRange`.
The world path does **not** use 0..1 for everything:
`CRenderer::Initialize` sets the main projection's depth range to
**0..0.9** and the background projection's to **0.9..1.0**
(`Render.cpp`, `Initialize` / `AddInitialSectors`). Checking the
fold against GL semantics for the main range: near (NDC −1) →
z'/w = −1.0 (PICA clip near, depth-buffer 1.0 after inversion);
far (NDC +1) → −0.1 (buffer depth 0.1 = 1 − 0.9 ✓). Background:
near → −0.1, far → 0.0, i.e. buffer depths 0.1..0.0 — strictly
behind the main pass under the flipped compare (LESS→GREATER),
exactly as GL's 0.9..1.0 window range puts it behind. The fold
composes correctly with sub-ranges; `RenderSceneZOnly`'s
colour-mask-NONE prepass and `FillZBuffer` interact with it only
through the same globals. No bug.

**⚠ Cross-lane warning for the convergence pass (Lane A's mirror
fix):** the current tilt fold (`x'=y, y'=−x`) is a pure rotation —
determinant +1, winding preserved. Any mirror fix that negates a
single axis in `CTR_UploadMatrices` makes the determinant −1 and
**inverts winding for every draw**. The menu will not notice
(it renders with `GFX_NONE` culling — Lane A exonerated cull state
for the 2D path), but the world culls `GFX_BACK` everywhere
(`SetProjection` sets it; `RSPrepare` per group), so a naive
one-sign fix trades a mirrored menu for an inside-out world:
front faces culled, interiors visible through walls. The mirror fix
must be paired with one of: (i) flip the cull mapping in
`CTR_EmitState` (swap the `GPU_CULL_FRONT_CCW`/`GPU_CULL_BACK_CCW`
selection), (ii) invert `GFX_bFrontFace` handling at emit time, or
(iii) fix the mirror in the display-transfer/viewport layer instead
of the fold. Whichever Lane A chooses, Build 11's card must check
culling in the level (look at a wall face-on; look inside a room
from a doorway) and not just menu text direction. For reference, the
existing EmitState cull table itself is correct for both front-face
modes, including the mirror-projection flip the engine does via
`shaCullFace`/`gfxFrontFace(GFX_CW)` (`Shader.cpp:662`,
`RMRender.cpp:1493`, `RenderModel_View.cpp:1744`): FRONT+CCW→
FRONT_CCW, FRONT+CW→BACK_CCW, BACK+CCW→BACK_CCW, BACK+CW→FRONT_CCW
— all verified against the code at `CTR_EmitState`.

## 2. Texture matrix — trace end to end

- The wrapper pointer `gfxSetTextureMatrix` has **no callers**
  (see B4). `ctr_SetTextureMatrix` therefore never runs in a level;
  `CTR_afTexMtx[*]` stays at the Build 10 identity default, and
  `CTR_UploadMatrices` emits `CTR_afTexMtx[0]` on every draw.
- Brush/model UVs in SE1 are carried **in the texcoord arrays
  themselves** (mapping vectors are applied CPU-side when the
  texcoords are generated — `RSSetTextureCoords`,
  `shaSetTexCoordArray` flows), not in a GL texture matrix. So
  identity is not an approximation for the world path; it is the
  correct value, and Build 10's fix is precisely what makes world
  texturing possible at all.
- Terrain (the only would-be consumer) is absent from Hatshepsut
  and broken independently (B4). Detail/shadow/fog passes in
  `RenderScene` select texcoords per pass on unit 0 — none of them
  touches the texture matrix.
- Multi-pass interaction: because nothing ever writes a non-identity
  texture matrix, there is nothing to leak between passes. The
  per-unit storage in `ctr_SetTextureMatrix` is indexed by
  `GFX_iActiveTexUnit` while upload always reads unit 0 — a latent
  mismatch if a future caller sets a matrix on unit ≠0, but with no
  callers it cannot fire in Build 11.

## 3. Multi-pass world rendering with 1 texture unit

**How the engine responds.** `RenderScene` clamps
`_ctUsableTexUnits = Clamp(gap_iUseTextureUnits, 1, gl_ctTextureUnits)`
= 1 (line 1886). All multitexture branches in `RSRenderGroup`
(`GF_TX0_TX1`, `GF_TX0_SHD`, triple/quad variants) require
`_ctUsableTexUnits>=2` at the binning stage, so groups are binned
single-texture and `RSRenderGroupInternal` runs its sequential
fallback: FLAT → TX0 → (on `GF_KEY`: `gfxDepthFunc(GFX_EQUAL)`) →
TX1 → TX2 → SHD → TA1 → TA2 → FOG → HAZE, each a separate set of
`gfxDrawElements` with its own texture bind, texcoord array and
blend setup. This is the engine's designed old-hardware path, not an
emergency mode. Models behave the same way: `shaOverBrightningEnabled`
requires `gl_ctTextureUnits>1` (`Shader.cpp:756`), so overbright
folds into the CPU colour math, and detail/bump/reflection/specular
layers are sequential unit-0 passes. Fog and haze are likewise extra
passes with CPU-generated UVs and the shared fog/haze textures
(`shaDoFogPass`, `Shader.cpp:124`; brush GF_FOG/GF_HAZE in
RenderScene) — **there is no GL fog anywhere in this engine**: no
`glFog`, no fog pointer among the 46, nothing for the backend to be
missing. Fog state is `CFogParameters` + generated texcoords.

**State leakage between passes.** Structurally minimal, by the
backend's design: the `ctr_*` state functions only write the `GFX_*`
globals, and `CTR_EmitState` re-reads *all* of them (cull, depth
test/func/write via the shared mask word, alpha test, blend factors,
TEV stage 0 + texture bind, modulation scale) on every single draw.
There is no backend-side cache to go stale. Specific checks:

- Depth func EQUAL for post-key passes: the flip table leaves
  EQUAL/NOTEQUAL/NEVER/ALWAYS unchanged — correct, since equality
  is symmetric under the depth inversion.
- Blend: shade passes use `DST_COLOR/SRC_COLOR` (the 2× modulate
  blend); `CTR_BlendFactor` covers the full `GfxBlend` enum
  (values 21–28), no default-arm surprises.
- Alpha test: fixed GEQUAL 0.5 in EmitState matches the only place
  the engine ever sets it (`pglAlphaFunc(GL_GEQUAL, 0.5)` in
  `InitContext_OGL`, `Gfx_OpenGL.cpp:203`; there is no alpha-func
  wrapper pointer). GF_KEY groups rely on exactly this.
- Texture unit selection: `gfxSetTextureUnit` for non-OGL only
  caches `GFX_iActiveTexUnit` (`Gfx_wrapper.cpp:337`). With
  `_ctUsableTexUnits==1`, RenderScene only ever selects unit 0 in
  its single-pass flow and `RSEnd` resets to 0. One latent wart:
  `CTR_SetTexture`/`MimicTexParams_CTR` index bound-texture and
  `_tpGlobal` by the active unit while `CTR_EmitState` binds only
  unit 0 — if any future path left the active unit at 1, binds
  would land in a slot the TEV never samples. No caller does this
  in the L1 path (models/particles/terrain contain no
  `gfxSetTextureUnit` calls at all).
- View/projection globals (`CTR_afProj/View`) are singletons, as in
  GL; mirror recursion and background rendering re-set them via
  `SetProjection` before each pass batch. No leak beyond GL's own
  semantics.

**Staging ring under world volume — the honest estimate.** CTRVtx
is 44 bytes (3+4+4 floats). Critical multiplier the menu never had:
`ctr_DrawElements` restages the **entire bound vertex array on every
draw**, and RenderScene binds the whole group's `_avtxPass` array
once, then draws it in per-texture batches — so a group of *V*
vertices drawn in *D* batches across *P* passes costs up to
*V × D × P × 44 B* of ring per frame. The ring holds ~190k
vertex-slots (8 MB). A modest Hatshepsut view (a few tens of
thousands of brush vertices in a handful of groups, 2–4 texture
batches per group, TX0+SHD+occasional TX1/fog passes) plausibly
stages **2–10 MB per frame** — i.e. rewinds range from "occasionally"
to "several per frame" depending on viewpoint, and the big open
courtyard is the worst case. Each rewind is a `C3D_FrameSync` —
a full GPU pipeline drain mid-frame: correct output (once B2 is
fixed), but a hard FPS floor and visible hitching, not a crash.
The 2 MB fallback ring (if the 8 MB linearAlloc ever fails) would
thrash constantly; the existing one-shot allocation-failure log
line is the tell. Also note draws do **not** book GX submissions
(`CTR_GxSubmit` is called only by uploads per mip level, clears and
TESTQUAD), so the GX budget force-cycles only during upload bursts
— which in a level means first-sight textures and shadow-map
uploads interleaved with gameplay frames: expect occasional
mid-frame presents (flicker of a partial frame) in the first
minutes, governed by B3's fix for correctness.

**Verdict for §3:** multi-pass is correct-by-design; performance is
the open question the test is for; B2/B3 are the correctness
prerequisites.

## 4. Defaults & known degradations on the world path

| Item | Code path | Class | Effect in Hatshepsut |
|---|---|---|---|
| Clip planes recorded-not-emitted | `SetProjection` enables plane 0 for `pr_bMirror \|\| pr_bWarp` (`DrawPort.cpp:392–406`) → `ctr_ClipPlane`/`ctr_EnableClipPlane` store only (`Gfx_wrapper_CTR.cpp`) | Visual-only | Mirror/water reflections render **unclipped** inside the mirror sub-drawport: reflected world can paint outside the mirror polygon's silhouette (bounded by the sub-rect viewport + the ZOnly depth pre-pass). No crash; SE1 mirrors are same-raster sub-drawports (`Render.cpp:777–850`), not offscreen targets, so nothing else is needed. Hatshepsut has a pool ("pool water", WaterFX textures in the .wld) — expect the artifact there, not at spawn. |
| Depth bias recorded-not-emitted | `ctr_EnableDepthBias` flag only; in-game callers are SKA wireframe debug (`RMRender.cpp:2552`) and terrain editing/raycast (not in game) | Visual-only | Essentially unreachable in normal play. Model shadow planes already bias on the CPU (`plShadowPlaneObj.pl_distance += …`, `RenderModel_View.cpp:2974`). Decal z-fighting remains a theoretical risk for coplanar brush decals; none known in L1. |
| Brush shadows | `CShadowMap::SetAsCurrent` → CPU-mixed texture → `gfxUploadTexture` (same path as any texture); dynamic layers mixed on CPU (`UpdateDynamicLayers`) | **Works** | Shadow maps are *textures*, not offscreen renders. First-sight uploads feed the GX-budget/ring behaviour in §3. `RenderShadows()` (the renderer-into-CPU-mask path, `Render.cpp:991`) is called only from `LayerMaker` and `CWorld::CalculateNonDirectionalShadows` (in `RenderView` when shadows = SHT_FULL) — pure CPU, `re_pdpDrawPort = NULL`, never touches the backend. Possible first-frame CPU cost, no GPU hazard. |
| Model shadows | CPU-projected geometry with 4-float texcoords (`RenderShadow_View`, `_atx4SrfShad`) through the normal draw path | Visual-only | Projective divide is per-vertex in the shader (design doc item 3): shadow UVs interpolate linearly after per-vertex divide — wobble on large shadow triangles, classic approximation. Renders, no crash. |
| Offscreen canvases | `LockRaster` → `SetCurrentViewport` → top screen only (`GfxLibrary.cpp:2109`) | Visual-only (no in-game user) | No game-path code creates a second canvas: shadow baking is CPU (above), mirrors are sub-drawports (above). The design doc's "shadow rendering is a world-phase item" turns out to be moot for SE1's actual shadow architecture. |
| Lens flares | `RenderLensFlares` → `CDrawPort::IsPointVisible` has `#ifdef __arm__ return FALSE` (`DrawPort.cpp:1167–1170`); `DepthCheck` CTR fallthrough would also return FALSE | Visual-only | Flares **never appear** on 3DS. Pre-existing ARM decision in the engine, not a backend gap. The flare quads themselves would render fine (`RenderLensFlare` uses the common quad arrays). |
| Sky / background | Background viewer → `RenderScene` with background projection (depth range 0.9–1.0, verified §1); no viewer → `RenderSceneBackground` flat quad (works today) | Blocked by B1, then works | With B1 fixed, sky is ordinary brush rendering at far depth. Without a background viewer it degrades to the sentinel flat colour. |
| PolygonMode LINE/POINT | `ctr_PolygonMode` recorded; draws always triangles | Visual-only | Only reachable via debug toggles (`wld_bShowTriangles`, `mdl_bShowTriangles`, SKA wireframe) — all default off. If enabled, wireframe overlays render as filled triangles instead. Leave the toggles alone on the test card. |
| DrawPoint3D / DrawLine3D | `DrawPort.cpp:514, 648` — no CTR arm, fall through | Visual-only | Debug/entity-target helpers silently draw nothing. `RenderEntityTargets` is prefs-gated off by default. |
| Partial-rect FillZBuffer | CTR arm: scissored clear (`DrawPort.cpp` FillZBuffer CTR branch) | Visual-only | Used by mirror depth fill path via full-rect mostly; if citro3d's clear ignores scissor it degrades to a full-depth clear — worst case mirrors/shadow prepass lose depth discrimination for a frame. `FillMirrorDepth` itself uses `RenderSceneZOnly` (no API gate — works; colour mask NONE flows through EmitState's mask word correctly). |
| Texture registry / linear memory | 1024-slot `CTR_aTex`; `C3D_TexInitWithParams` failure logs and leaves the texture unallocated → EmitState treats the draw as untextured | Visual-only | L1's texture set (menu set + level set) is far below 1024 live names. A failed alloc shows as flat-coloured polygons, not a crash. Watch for the `C3D_TexInit … failed` log line. |
| TESTQUAD probe still live | `CTR_EndFrame` → `CTR_TestQuad`, first 120 frames (`Gfx_CTR.cpp`, `Gfx_wrapper_CTR.cpp:920+`) | Test contamination | Build 11's first ~120 frames *of the whole run* are consumed by the menu, so it should be spent before New Game — but if Nate goes straight in, the first seconds in-level may still carry the magenta/textured quads, plus their staging/GX bookkeeping. **Recommend retiring TESTQUAD in Build 11** (its question is answered) or gating it to the menu; do not let it paint over the first level screenshots. |
| Mirror-fix winding interaction | §1 warning | **Crash-risk: no. Visual-risk: high if unaddressed** | A one-sign fold fix inverts culling for the whole world while the menu stays perfect. Must be co-verified in-level. |

## 5. The load path itself

Trace: menu NEW GAME → `StartSinglePlayerNewMenu`
(`Menu.cpp:969`, sets `gam_strCustomLevel = sam_strFirstLevel` =
`Levels\01_Hatshepsut.wld`, `SeriousSam.cpp:168`) → difficulty select
→ `StartSinglePlayerGame` (`Menu.cpp:976`) → `CGame::NewGame`
(`GameMP/Game.cpp:1138`) → `_pNetwork->StartPeerToPeer_t` → session
state read → `CSessionState::ReadWorldAndState_t`
(`SessionState.cpp:1642`) → `CWorld::LoadBrushes_t(ga_fnmWorld)` +
`ReadState_t`. All synchronous, all `CTStream` file I/O over the
`.gro` set + loose `Levels\01_Hatshepsut.wld` in `sdmc:/sam3ds/data/`
— the same stream/gro machinery boot and menu texture loading
already prove on hardware. `NewGame` wraps session start in
`try/catch(char*)`: a missing/corrupt world file returns to the menu
with a console error, it does not crash. There is **no level
streaming** in SE1 — the whole world (1,585 entities in L1) loads up
front; the "loading" the player sees is this synchronous block plus
first-frame texture/shadow uploads.

New seams crossed that the menu never touches, assessed:

- **Music switch.** Level start fires `CMusicHolder::ChangeMusicChannel`
  (EntitiesMP) → `CSoundObject::Play_t` on MP3s from `1_00_music.gro`,
  through the SDL audio backend that already runs at boot (phase1:
  audio failure degrades to `SF_NONE`, no blocker). New load: MP3
  decode + the full in-game WAV soundscape on the mixer. Risk is
  CPU/perf and a possible long first decode, not a new platform API.
  If the level loads but is silent, check the boot log's SDL audio
  lines before suspecting the level.
- **Entity class loading.** 1,585 entities instantiate the full
  EntitiesMP class set (spawners, triggers, movers…) — pure CPU/VM
  work in code that already initialised at boot (Classes load was a
  phase-1 milestone). Memory is the real unknown: phase0's desktop
  RSS (~218 MB peak) is *not* a 3DS prediction (it includes llvmpipe
  and full-res desktop textures), but the port's own budget planning
  put in-level at ~64–110 MB against the New 3DS's headroom. A
  memory exhaustion inside `LoadBrushes_t` throws and lands in the
  `NewGame` catch (back to menu) for stream allocations, or aborts
  in the engine's `AllocMemory` fail path — either way it will be
  visible in the log as a failed load, not a silent hang. This is
  the #1 non-renderer risk of the attempt and the main reason the
  logging in §(d) matters.
- **Save writes.** None during load or normal play entry. Quicksave
  (F-quick keys / menu) writes `Temp\` + `SaveGame\` files via the
  same stream code — SD write access is already proven by the boot
  log itself. Not on the Build 11 critical path; do not quicksave
  during the first attempt (it would confound the log).
- **First in-game frame composition.** `CGame::Render` →
  per-viewer `RenderGameView` → `RenderView` (`Render.cpp:948`) →
  `CRenderer::Render` → `DrawToScreen`: background/flat → models →
  opaque scene → translucent scene → lens flares (suppressed) →
  HUD/weapon via the model path → messages. Every stage except
  `RenderScene` already has a working CTR path or is CPU-only;
  B1 is the single gate.

---

## (d) Logging/markers Build 11 should carry into the attempt

The existing markers were designed for the menu and mostly **expire
before the level starts**: CLIPLOG caps at 32 draws, UNIFLOG/
TEXMTXLOG at 8 uploads, the F1 draw/upload markers at 200 — all
consumed by menu rendering. Build 11 needs level-scoped markers:

1. **Load bracket markers (new, `GameMP/Game.cpp` /
   `SessionState.cpp`, or via the shell):** `SAM3DS B11 LOAD begin
   world=<name>` at `CGame::NewGame` entry, `LOAD brushes done` after
   `LoadBrushes_t` returns in `ReadWorldAndState_t`, `LOAD state
   done / game on` at `NewGame` success, and the catch path already
   prints — rebrand it `SAM3DS B11 LOAD FAILED: %s`. These three
   lines alone split "didn't load / loaded but didn't render /
   rendered then died" from one log.
2. **First-world-frame marker + re-armed CLIPLOG:** reset the
   CLIPLOG counter (or add a second 32-draw window) at the first
   `RenderScene` call that passes the B1 gate, and log the first
   frustum upload specifically: `SAM3DS B11 WORLDCLIP fL/fR/fT/fB/
   near/far` (milli) from `SetProjection` values + the CLIPLOG
   clip/w for a *perspective* vertex (expect z/w in (−1000, 0),
   w ≠ 1000 — the menu's ortho rows all had w=1000 and cannot
   validate the perspective row). One line in `ctr_SetFrustum`
   (first call only) logging fA/fB/fC/fD milli covers the asymmetry
   terms.
3. **Ring telemetry (new, cheap):** in `CTR_StageAlloc`'s rewind
   branch, count rewinds and log the first 8 with bytes-requested
   and running total (`SAM3DS B11 RING rewind #n req=%d total=%d`),
   plus a per-frame staged-bytes total in the existing heartbeat
   (`HB … staged=%d rewinds=%d`). This turns §3's estimate into a
   measurement from Nate's first run and tells us whether the ring
   needs to grow or draws need splitting before Build 12.
4. **GX budget lines:** keep the existing `gx-budget reset at %s`
   line (rebranded B11) — during the level it is the first-sight
   upload detector; correlate its timestamps against the LOAD
   markers.
5. **Retire or rebrand the spent markers:** TESTQUAD off (see §4);
   UNIFLOG/TEXMTXLOG may stay (they self-limit to the menu's first
   draws and prove the identity default again on the new binary);
   all `SAM3DS B10` strings → `B11`, engine log → `build11.log`,
   per the established per-build convention (patch 16 §5 pattern).
6. **Death capture:** unchanged mechanism (svcBreak/death capture
   already points at the build log); make sure the LOAD markers
   flush — `CPrintF` flushes per call (phase1 finding), so a crash
   mid-load still leaves `LOAD begin` as the last line, which is
   itself the diagnosis.

**Test-card wording suggestion:** "NEW GAME → Tourist (fewest
spawns) → expect: long load (log lines LOAD begin/brushes/state),
then the temple courtyard. Photo 1: the spawn view — walls textured
or flat? Photo 2: turn 180°. Note any garbage/spiky triangles
(ring), any see-through walls (culling/mirror-fix), and whether
HOME still exits clean. Do not quicksave, do not open Video
options."

---

## Summary for the convergence pass

| # | Item | Where | Fix size |
|---|---|---|---|
| B1 | RenderScene GAT_OGL gate blocks the whole brush world | `DrawPort_RenderScene.cpp:1848` | 1 line |
| B2 | Ring split alloc overwrites live vertices on rewind | `Gfx_wrapper_CTR.cpp:670/698` | ~6 lines |
| B3 | GX budget check between staging and submit (rewind race) | `Gfx_wrapper_CTR.cpp:755` → top of function | move 1 call |
| B4 | Terrain texture-matrix calls NULL `pgl*` (not in L1) | `TerrainRender.cpp:110–127` | deferrable |
| ⚠ | Mirror fix (Lane A) may invert world culling | `CTR_UploadMatrices` fold ↔ `CTR_EmitState` cull table | co-fix + in-level check |
| — | Retire TESTQUAD; add LOAD/RING/WORLDCLIP markers | §(d) | small |
