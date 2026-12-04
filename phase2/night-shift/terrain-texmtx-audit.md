# Lane F — B4 audit: TerrainRender's private texture-matrix path vs GAT_CTR

Read-only audit, Dec 4, 2026 (night shift). Sources read in full or in the
cited ranges: `Engine/Terrain/TerrainRender.cpp`, `Engine/Terrain/Terrain.cpp`
+ `TerrainArchive.cpp` + `TerrainLayer.cpp`, `Engine/World/WorldIO.cpp`,
`Engine/Rendering/Render.cpp`, `Engine/Graphics/Gfx_wrapper.cpp`,
`Gfx_wrapper_CTR.cpp`, `Gfx_wrapper_OpenGL.cpp`, `Gfx_wrapper_Direct3D.cpp`,
`Gfx_CTR.cpp`, `OpenGL.h` + `gl_functions.h` (via `SDL/SDLOpenGL.cpp`),
`Engine/Graphics/sam_vshader.v.pica`, Build 11 Lane B audit item B4,
patch 16 (Build 10 texmtx fix), `phase2/renderer-design.md`, and the four
retail `.wld` files at `~/workspace/user-data/sam-tfe/Levels/`.
No files were edited and nothing was built for this audit.

**Headline:** Lane B's B4 is confirmed exactly as filed, and it is the
*only* live raw-`pgl*` hazard on any render path that can execute under
GAT_CTR. The backend side needs **no changes at all** — `ctr_SetTextureMatrix`
is already wired into the wrapper table and correct. The entire fix is
~10 lines inside one file-static function in `TerrainRender.cpp`.

---

## 1. Exact B4 call sites

### 1.1 The one live site: `gfxSetTextureMatrix2`, TerrainRender.cpp:110–127

```cpp
static inline void gfxSetTextureMatrix2(Matrix12 *pMatrix)   // :110
{
  pglMatrixMode( GL_TEXTURE);                                // :112
  if(pMatrix==NULL) {
    pglLoadIdentity();                                       // :114
  } else {
    Matrix16 mrot16;
    Matrix16 mtra16;
    CreateOpenGLMatrix(*pMatrix,mrot16);                     // :119
    Matrix12 mtr12;
    SetMatrixDiagonal(mtr12,1);
    CreateOpenGLMatrix(mtr12,mtra16);                        // :122
    pglLoadMatrixf(mtra16);                                  // :123
    pglMultMatrixf(mrot16);                                  // :124
  }
  pglMatrixMode(GL_MODELVIEW);                               // :126
}
```

Five raw calls, four distinct pointers:

| Pointer | Lines | What it does |
|---|---|---|
| `pglMatrixMode` | 112, 126 | Selects the GL_TEXTURE matrix stack, then restores GL_MODELVIEW |
| `pglLoadIdentity` | 114 | NULL-arg case: reset texture matrix to identity |
| `pglLoadMatrixf` | 123 | Loads `mtra16` — provably always the identity (built from a diagonal-1 `Matrix12` at :120–122) |
| `pglMultMatrixf` | 124 | Multiplies in `mrot16` = the caller's `Matrix12` converted to GL column-major 4×4 by `CreateOpenGLMatrix` (:91–99) |

Net GL semantics of the non-NULL case: **texture matrix := mrot16**
(the identity load is a no-op multiplicand; `load(I); mult(M)` ≡ `load(M)`).
There is no hidden composition to preserve — this matters for §3.

These are the *only* `pgl*` occurrences in the whole `Engine/Terrain/`
directory (tree grep). Everything else in TerrainRender — fog/haze layers,
batched tiles (`RenderBatchedTiles`, :763), shadow/detail passes, wireframe —
already goes through the `gfx*` wrapper pointers.

### 1.2 Callers of `gfxSetTextureMatrix2` (complete: exactly 2)

| Site | Context | Frequency |
|---|---|---|
| `TerrainRender.cpp:1040`, in `RenderTile` | Per **visible layer** of every **highest-LOD** (`tt_iLod==0`) tile: builds `Matrix12 m12` as a uniform diagonal scale of `tl.tl_fStretchX` (`SetMatrixDiagonal(m12, tl.tl_fStretchX)`, :1039) and sets it before that layer's `gfxDrawElements` | Once per visible layer per LOD-0 tile per frame |
| `TerrainRender.cpp:1103`, in `RenderTile` | Reset (`NULL` → identity) after the layer loop, **before** the detail-map and shadow-map passes of the same tile (which must sample unscaled) | Once per LOD-0 tile per frame |

Mid/lowest-LOD tiles never call it (they draw the top-map with plain
texcoords, `RenderTile` :1130ff; batched tiles likewise). Entry chain:
`CRenderer::DrawToScreen` (`Render.cpp:594`) → `RenderTerrains()` (:496) →
`CTerrain::Render` (`Terrain.cpp:91`) → `PrepareScene` + `RenderTerrain()`
→ `DrawQuadTreeNode` → `RenderTile`. `RenderTerrains` runs only when
`re_lhActiveTerrains` is non-empty, i.e. the world actually contains a
`CTerrain` (populated from the world's terrain archive at load,
`RenderAdding.cpp:501`).

### 1.3 Correction of the record (already noted by Lane B, re-verified)

The wrapper pointer `gfxSetTextureMatrix` (`Gfx_wrapper.h:139`, defined
`Gfx_wrapper.cpp:121`) has **zero callers anywhere in the tree**. Patch 16's
phrasing "the engine's only caller of gfxSetTextureMatrix is TerrainRender"
is wrong in the same way Lane B flagged: TerrainRender never calls the
wrapper — it has its own file-static namesake (`gfxSetTextureMatrix2`) that
bypasses the wrapper entirely and talks to raw GL. That is why the CTR
backend can be fully correct (§3.1) and terrain still crashes.

### 1.4 Every other raw-`pgl*` site outside the GL backend — re-audited

Tree-wide grep for `pgl[A-Z]` outside `Gfx_OpenGL*`, `Gfx_wrapper_OpenGL.cpp`,
`Gfx_wrapper.cpp` (wrapper-internal, API-gated), `OpenGL.h` (declarations),
and the Win32/SDL GL loaders:

| Site | Status under GAT_CTR |
|---|---|
| `Terrain/TerrainRender.cpp:112–126` | **LIVE — B4, this audit** |
| `Models/RenderModel_View.cpp:2889–2933` (`RenderPatches_View`: `pglMatrixMode/pglLoadIdentity/pglScalef/pglTranslatef`) | Dead: its only caller (`RenderModel_View.cpp:~2269`) is commented out (`// TODO !!!! // if(...) RenderPatches_View(rm);`). Same *class* of bug (it is the model-patch texture-matrix path — the only other texture-matrix consumer in the engine) but unreachable. If patches are ever re-enabled it becomes B4's twin; §3.4 gives the one-line-per-call route for it. |
| `Models/RenderModel_View.cpp:590–644` (`DrawStrips`, `pglBegin`…) | Gated: reached only under `else if(_eAPI==GAT_OGL)` (:785) + `mdl_bShowStrips`. Safe. |
| `Models/RenderModel.cpp:444–452` (`RenderWireframeBox`) | Returns for non-OGL before the `pglBegin` block. Safe. |
| `Graphics/DrawPort.cpp` (all sites) | Each sits in an `eAPI==GAT_OGL` branch with CTR arms beside them, or falls through as a documented no-op (`DrawPoint3D` :514, `DrawLine3D` :648). Safe (Lane B §"Exonerated", re-verified). |
| `Graphics/DepthCheck.cpp:72` (`pglReadPixels`) | Inside the OGL branch; CTR falls through, points stay invisible. Safe. |
| `Graphics/GfxLibrary.cpp:1603–1604` (`pglViewport/pglScissor`) | Inside `LockDrawPort`'s OGL arm; CTR arm at :1610–1619. Safe. |
| `Terrain/TerrainRayCasting.cpp` `ShowRayPath` (called at end of `RenderTerrain`) | Debug ray visualiser reached unconditionally — but it draws through `CDrawPort` helpers (wrapper path), contains no `pgl*` (grep: none in file). No hazard; worst case on CTR is the known DrawLine3D no-op. |

**Call-site count for the fix: 1 function, 5 raw calls, 2 callers.**

---

## 2. What happens on CTR today — traced, not guessed

### 2.1 The pointers are NULL (not garbage, not stubs)

- `pglMatrixMode`, `pglLoadIdentity`, `pglLoadMatrixf`, `pglMultMatrixf`
  are declared by `OpenGL.h`'s `DLLFUNCTION` macro as extern function
  pointers (`extern output (*p##name) inputs`) and *defined* by the second
  inclusion of `gl_functions.h` inside `Gfx_OpenGL.cpp` — as ordinary
  globals, i.e. zero-initialised.
- They are only ever *assigned* in `OGL_SetFunctionPointers_t`
  (`Engine/Graphics/SDL/SDLOpenGL.cpp:18`), whose only caller is
  `CreateContext_OGL` (:79 of the same file), which the Gfx library calls
  only when the selected API is GAT_OGL. Under GAT_CTR the driver init is
  `InitDriver_CTR` (`Gfx_CTR.cpp`); `CreateContext_OGL` never runs.
- `SDLOpenGL.cpp` *is* compiled into the 3DS build (unconditional in
  `Sources/CMakeLists.txt:972`) — irrelevant: compilation defines the
  pointers, only the OGL context path populates them.
- `gfxSetTextureMatrix2` has **no NULL guard** and no API gate.

### 2.2 The failure

First frame in which a terrain-bearing world renders a highest-LOD tile
with at least one visible layer, execution reaches
`TerrainRender.cpp:1040` → `gfxSetTextureMatrix2(&m12)` → call through
`pglMatrixMode == NULL` → branch to address 0 → **hard crash** (CPU
exception; the port's existing svcBreak/death-capture is what would log
it). It is not a silent skip and not wrong-state rendering: the very first
raw call is the matrix-mode select, before any draw of that layer.

Practical certainty of hitting it on a terrain level: LOD-0 tiles are by
construction the tiles nearest the camera, a real terrain has ≥1 visible
layer, and the player stands on the terrain — so the crash fires on the
**first rendered frame** of any terrain-bearing level, inside
`RenderTerrains`, after brush world + background have already drawn.
Symptom signature for a future test card: level loads, first frame
partially composes, death log PC ≈ 0 (NULL call), last engine markers
from the brush pass. Nothing earlier in the load path touches B4 —
world load, terrain archive read, tile regeneration (`ReGenerate`,
CPU-only) are all clean; the landmine is purely at first render.

### 2.3 Which levels are affected

Terrain exists in a `.wld` iff the brush section is followed by a
`TRAR` chunk (`CWorld::ReadBrushes_t`, `WorldIO.cpp:229`: optional
`PeekID_t()=="TRAR"` → `CTerrainArchive::Read_t` → per-terrain `TERR`
chunks, `TerrainArchive.cpp:36`, `Terrain.cpp:1916`). Files without the
chunk load with zero terrains and `RenderTerrains` iterates an empty list.

Verified against the data on disk (`~/workspace/user-data/sam-tfe/Levels/`):

| Level | `TRAR`/`TERR` present | Terrain |
|---|---|---|
| `01_Hatshepsut.wld` | no | none (matches phase0 census + Lane B) |
| `07_Dunes.wld` | no | none (its "Marker Last Terrain Fight" strings are entity *names* for a fight over brush dunes, not `CTerrain` data) |
| `15_TheGreatPyramid.wld` | no | none |
| `Intro.wld` | no | none |

**First affected TFE level: none — there isn't one.** No retail TFE
campaign level is terrain-bearing; TFE shipped before the terrain system
existed in the world format (the `TRAR` chunk is an optional appendage
older files simply lack). B4's blast radius is therefore:

- **TSE (Second Encounter) levels** — the terrain system's home game
  (its campaign worlds carry `CTerrain` heightfield areas); none are in
  the local data set, so no specific first TSE level can be named from
  evidence on disk — the first one loaded with a LOD-0 tile in view
  crashes, which in practice means the first TSE level attempted.
- Any **mod / Serious Editor–authored** world (TFE or TSE) containing a
  terrain entity, and the editor's own terrain tools if ever run on this
  build.
- Nothing in the current Build 11→15 test path (Hatshepsut, Dunes,
  Great Pyramid, Intro) — B4 stays deferred-safe until TSE data or a
  terrain mod is scheduled, exactly as Lane B filed it.

---

## 3. Fix design

### 3.1 The backend is already done — do not touch it

- Wrapper table, CTR arm (`Gfx_wrapper.cpp:869`):
  `gfxSetTextureMatrix = &ctr_SetTextureMatrix;`
- `ctr_SetTextureMatrix` (`Gfx_wrapper_CTR.cpp:425–429`): stores the
  matrix per active unit — `CTR_MtxFromGL(CTR_afTexMtx[GFX_iActiveTexUnit],
  pfMatrix)`, or identity when `pfMatrix==NULL`. Exactly mirrors
  `ogl_SetTextureMatrix` (`Gfx_wrapper_OpenGL.cpp:826`) and
  `d3d_SetTextureMatrix` (`Gfx_wrapper_Direct3D.cpp:926`, per-unit
  `D3DTS_TEXTURE0+unit`).
- `CTR_UploadMatrices` (`Gfx_wrapper_CTR.cpp:170–171`) emits
  `CTR_afTexMtx[0]` to the `texmtx` vertex-shader uniform on **every**
  draw; the shader (`sam_vshader.v.pica:48–57`) computes
  `texmtx * intex` and does the projective divide. Per-unit storage for
  units 1–3 exists but only unit 0 is emitted — sufficient here, because
  terrain never selects another unit (no `gfxSetTextureUnit` call exists
  anywhere in TerrainRender; `GFX_iActiveTexUnit` is 0 throughout the
  terrain pass, and `RenderScene`'s flow resets it to 0 before
  `RenderTerrains` runs).
- Build 10 (patch 16) identity-initialised all units via
  `CTR_InitMatrixState()` (`Gfx_wrapper_CTR.cpp:96–101`, called from
  `Gfx_CTR.cpp:351` at context creation). Terrain's set/reset pair slots
  into that state machine without disturbing it (§4).

So the fix is entirely on the engine side: make `gfxSetTextureMatrix2`
use the wrapper pointer it should always have used.

### 3.2 State the terrain path expects (contract the fix must preserve)

Per LOD-0 tile, in order:

1. For each visible layer `itl`: texture matrix = uniform scale
   `diag(s, s, s, 1)` with `s = tl.tl_fStretchX` (note: only the X
   stretch is used, applied to both axes by `SetMatrixDiagonal`; the
   layer's texcoords were generated against this convention —
   `Terrain.cpp:1055–1064` tiling math uses the same value). The layer's
   own texture is bound (`tl_ptdTexture->SetAsCurrent()`), wrap REPEAT,
   blend/alpha-test per `tl_fSmoothness`, then drawn. On CTR this matrix
   reaches the shader as `texmtx`, scaling the layer texcoords — with
   REPEAT wrapping this is exactly the GL behaviour.
2. After the last layer: reset to identity (:1103) — **load-bearing**:
   the detail-map pass (`tr_ptdDetailMap`, blend `DST_COLOR/SRC_COLOR`)
   and shadow-map pass (`tr_tdShadowMap`) of the same tile use their own
   dedicated texcoord arrays (`GetDetailTC()`, `GetShadowMapTC()`) that
   assume identity, and everything rendered after terrain in the frame
   (models, particles, HUD, and next frame's menu if the player quits)
   shares the same global `CTR_afTexMtx[0]`.
3. Detail/lightmap-style blending on terrain is **not** multitexture:
   with the engine's single-unit flow these are sequential unit-0 passes
   with CPU-side texcoord arrays — same pattern Lane B verified for brush
   multi-pass. No per-stage (unit≠0) texture matrix is ever required by
   this path; the "per-stage matrices" the design doc mentions reduce,
   for terrain, to one unit-0 matrix at a time, set → draw → reset.

### 3.3 Implementation sketch (build-lane ready)

**One file changes: `Engine/Terrain/TerrainRender.cpp`, function at
:110–127.** Replace the whole body with a wrapper call, reusing the
existing `CreateOpenGLMatrix` converter (:91–99) so the matrix handed to
the wrapper is byte-identical to what GL received as `mrot16`:

```cpp
// Set texture matrix
static inline void gfxSetTextureMatrix2(Matrix12 *pMatrix)
{
  if(pMatrix==NULL) {
    gfxSetTextureMatrix(NULL);
  } else {
    Matrix16 mgl16;
    CreateOpenGLMatrix(*pMatrix,mgl16);
    gfxSetTextureMatrix(mgl16);
  }
}
```

Why this is exact, per backend:

- **CTR:** `ctr_SetTextureMatrix` transposes `mgl16` (GL column-major →
  row-major) into `CTR_afTexMtx[0]`; next `gfxDrawElements` uploads it
  as `texmtx`. NULL → identity. The dropped `pglLoadMatrixf(mtra16)`
  was provably identity (§1.1), so `load(I)·mult(M)` ≡ passing `M`.
- **OGL:** `ogl_SetTextureMatrix` does `pglMatrixMode(GL_TEXTURE);
  pglLoadMatrixf(mgl16)` — same final state as the old two-step. One
  behavioural delta: the old code restored the matrix mode to
  GL_MODELVIEW afterwards; the wrapper (like the D3D arm) leaves the
  mode at GL_TEXTURE. Safe: every `ogl_*` matrix setter re-selects its
  own mode before touching a matrix (`ogl_SetViewMatrix` :
  `pglMatrixMode(GL_MODELVIEW)`; `ogl_SetTextureMatrix`: GL_TEXTURE;
  ortho/frustum: GL_PROJECTION), and no code in the tree issues raw
  matrix ops that rely on an ambient mode outside those setters —
  the one exception is the dead `RenderPatches_View` (§3.4), which sets
  GL_TEXTURE itself on entry. If a future lane wants zero delta on GL,
  it can wrap the two calls in the TerrainRender function with the
  mode set/restore — but that would re-introduce raw `pgl*` and defeat
  the fix; do not.
- **D3D:** previously terrain on D3D hit the same raw-GL calls (D3D
  builds never populate `pgl*` either — B4 is not CTR-specific, it's
  "any non-GL backend"); after the fix it routes to
  `d3d_SetTextureMatrix`, i.e. the fix also repairs a latent upstream
  bug. Worth one line in the patch note.

**No other changes required:**

- Callers :1040 and :1103 stay untouched (same signature, same
  semantics: pointer = set, NULL = reset).
- No CTR backend change, no wrapper-table change, no shader change.
- Includes: `TerrainRender.cpp` already sees `gfxSetTextureMatrix` —
  it calls other `gfx*` pointers throughout (declaration:
  `Gfx_wrapper.h:139`). No new include expected; if the TU somehow
  lacks it, it includes whatever header the neighbouring `gfxDrawElements`
  calls use.
- Naming: keep the function name `gfxSetTextureMatrix2` (callers and
  any external references stay valid); the patch note should state it
  is now a thin adapter over the wrapper.

**Verification hooks a build lane gets for free:** the existing
TEXMTXLOG (patch 16, `CTR_UploadMatrices`) logs the uploaded `texmtx`
for the first 8 draws of a run — on a terrain test build, re-arming it
(or bumping its counter at first `RenderTerrains`) should show a
non-identity diagonal (`s·1000` on [0] and [5]) for a layer draw and
identity again for the detail/shadow draws. Expected-value check: pick
a layer with `tl_fStretchX ≠ 1` from the terrain's layer table
(`TerrainLayer.cpp:365` shows it is stream-loaded per layer).

### 3.4 Optional same-lane extra (not required, flag only)

If `RenderPatches_View` (`RenderModel_View.cpp:2878`) is ever
re-enabled, its texture-matrix block (:2889, :2922–2924, :2932–2933)
needs the same treatment, but it composes scale∘translate rather than
a single matrix, so it needs a CPU-side 4×4 compose (or two wrapper
calls can't express mult). It is dead code today; **do not** fold it
into the B4 fix — file it as a note on the patch so the re-enable, if
it ever happens, trips over the warning first.

---

## 4. Interaction risks

1. **Build 10 identity-init — complementary, not conflicting.** Before
   this fix, `CTR_afTexMtx[*]` is written only by `CTR_InitMatrixState`
   (identity at context creation). After the fix, terrain becomes the
   first and only writer. The invariant the menu/2D path depends on —
   "texture matrix is identity unless terrain set it" — is preserved by
   the :1103 reset at the end of every LOD-0 tile, which runs
   unconditionally after the layer loop (even when zero layers were
   visible: the loop body is skipped but :1103 is outside it — check
   the brace structure when applying: the reset is at `RenderTile`
   scope, after the `for(itl…)` loop, inside `if(tt.tt_iLod==0)`).
   Residual leak scenario: an exception/longjmp out of the layer loop
   between :1040 and :1103 would leave a scaled matrix for subsequent
   draws. The render path does not throw across draws in normal
   operation (same assumption GL builds live with — GL has the identical
   leak shape), so no extra guard is warranted; noted for completeness.
2. **Menu/2D path.** Shares `CTR_afTexMtx[0]` and the `texmtx` uniform.
   Menus never run concurrently with terrain in a frame, and by the
   reset invariant the matrix is identity whenever terrain is not
   mid-tile. The 2D/HUD draws that follow terrain *within* a frame
   (weapon viewmodel is a model — identity assumption; HUD quads) are
   protected by the same reset. No ordering change: `RenderTerrains`
   already sits between the brush passes and HUD in `DrawToScreen`.
3. **Unit mismatch (pre-existing, not introduced).** `ctr_SetTextureMatrix`
   indexes by `GFX_iActiveTexUnit` while upload emits unit 0 only.
   Terrain never changes the active unit (§3.1), so set and emit agree.
   If a future path sets a matrix on unit ≠0 it would be stored but
   never emitted — a silent no-op, not a crash; out of B4's scope.
4. **Projective divide.** The shader divides by `(texmtx·tc).w`. The
   terrain matrix is a pure diagonal scale with `[15]=1` and the
   texcoords are 2-component (w=1 on intake), so `w` stays 1 — the
   divide is exact, same as identity. No NaN/constant-UV failure mode
   of the Build ≤9 kind can reappear through this matrix.
5. **Stretch semantics parity.** Because the fix reuses
   `CreateOpenGLMatrix` and the wrapper's existing GL→backend
   conversion (the same `CTR_MtxFromGL` the view matrix uses and
   hardware has already validated), there is no new transpose
   convention to get wrong; and the matrix actually used is diagonal,
   which is transpose-invariant anyway — the lowest-risk possible
   first consumer of the texmtx path.
6. **Performance.** One extra uniform upload per draw already happens
   today (`CTR_UploadMatrices` runs per `ctr_DrawElements`); the fix
   adds only a 16-float transpose + copy per layer per tile. Negligible
   against the staging-ring costs Lane B §3 measured.

---

## 5. Summary for the build lane

| # | Item | Where | Fix |
|---|---|---|---|
| B4 | `gfxSetTextureMatrix2` calls NULL `pglMatrixMode/pglLoadIdentity/pglLoadMatrixf/pglMultMatrixf` | `TerrainRender.cpp:110–127` (callers :1040, :1103) | Replace body with `gfxSetTextureMatrix(mgl16)` / `gfxSetTextureMatrix(NULL)` via existing `CreateOpenGLMatrix` — ~10 lines, one file |
| — | CTR backend (`ctr_SetTextureMatrix`, wrapper table :869, `CTR_UploadMatrices` unit-0 emit) | `Gfx_wrapper_CTR.cpp:425`, `Gfx_wrapper.cpp:869` | **No change — already correct** |
| — | First affected level | — | None in TFE retail (all four local `.wld`s verified `TRAR`-free); first TSE/mod world with terrain crashes on its first frame until fixed |
| note | `RenderPatches_View` is the same bug class, dead code | `RenderModel_View.cpp:2878` | Leave alone; warn in patch note |
