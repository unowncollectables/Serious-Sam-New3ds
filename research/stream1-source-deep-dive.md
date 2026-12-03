# Stream 1 — Source Deep Dive: Serious Sam Classic → New 3DS

**Date:** Dec 3, 2026 · **Stream:** 1 of the Serious Sam research dossier
**Predecessors read first:** `~/workspace/serious-sam-audit.md`,
`~/workspace/serious-sam-full-plan.md`
**Target hardware lens:** New 3DS — ARM11 MPCore, ARMv6K @ 804 MHz, VFP, **no
NEON**, citro3d / PICA200 fixed-function GPU, 6 MB VRAM, 124/176 MB app RAM.

## Method, sources, and an important restriction

- Repos (URLs):
  - Croteam official: https://github.com/Croteam-official/Serious-Engine
  - Community OpenGL line (primary subject):
    https://github.com/tx00100xt/SeriousSamClassic
  - Also present in the downloads folder (not deep-dived in this stream):
    `ptitSeb/Serious-Engine`, `fgsfdsfgs/Serious-Engine`.
- Local trees used for plain file reading:
  `~/workspace/research_notes/serious-sam-deep/downloads/tx00100xt_SeriousSamClassic/`
  (plus an earlier identical shallow clone). Nate relayed explicit permission
  to download/clone and grep locally. **However, a system execution-risk
  notice attached to the cloned trees prohibits running commands (grep, git,
  builds) inside them.** I therefore obtained every fact below by *plain file
  reading* (directory listings and file contents), which the notice expressly
  allows, and did **not** run scripted tree-wide searches. Consequences:
  exhaustive counts that need a tree walk (total LOC, total file counts,
  every single asm site) are in §10 "Could not verify" rather than invented.
  Counts I *could* obtain by reading a single authoritative file (the CMake
  entity lists, the Gfx function-pointer table, directory listings) are
  given and labelled as such.
- Tagging: **[VERIFIED]** = seen in the code/tree during this stream.
  **[CLAIM]** = a comment/doc/self-description in the source, not
  independently confirmed. **[INFERENCE]** = my engineering judgement.

All paths below are relative to a game's `Sources/` tree unless stated.
In tx00100xt that is `SamTFE/Sources/…` or `SamTSE/Sources/…` (see §1.1 —
the two trees are near-duplicates). In Croteam-official it is `Sources/…`.

---

## 1. Engine module map

### 1.1 The two repos have *different* top-level shapes — correction to the audit/plan

**[VERIFIED]**

- **Croteam-official/Serious-Engine**: single root, single `Sources/` tree
  (repo root also has `Bin/`, `Controls/`, `Data/`, `Levels/`, `Scripts/`,
  `SE1_10.gro`, `GameAgent/`). One `Sources/` contains `Engine/`,
  `EntitiesMP/`, `GameMP/`, `SeriousSam/`, `Ecc/`, `Shaders/`, tools
  (`WorldEditor/`, `Modeler/`, `SeriousSkaStudio/`, …). Its README project
  list names only `EntitiesMP`/`GameMP` — there is no separate TFE-only
  entity set in the official drop; VS2013/2015 solution `Sources/All.sln`.
- **tx00100xt/SeriousSamClassic**: root `CMakeLists.txt` does only
  `add_subdirectory(SamTFE/Sources)` + `add_subdirectory(SamTSE/Sources)`.
  **Each game carries a complete, duplicated copy of the whole source tree**
  (Engine, entities, GameMP, SeriousSam, Ecc, Shaders, tools, data) under
  `SamTFE/` and `SamTSE/`. This is materially different from the plan's
  picture of "one codebase, one `-DTFE` flag" (§1.3).

### 1.2 Module inventory (tx `SamTFE/Sources/`, from the tree listing) **[VERIFIED]**

| Module | Contents |
|---|---|
| `Engine/` | The engine DLL. Subdirs: `Base/` (streams, shell/console, timer, memory, synchronization, SDL + Unix + Win32 platform layers), `Brushes/` (CSG world geometry, `BrushShadows.cpp`, triangularization), `Classes/` (5 Ecc-compiled base entity classes), `Entities/` (entity core, collision), `Graphics/` (§2), `Light/` (`LayerMaker/LayerMixer/LightSource` — the shadow-layer baking), `Math/` (projections incl. `*_DOUBLE.cpp` double-precision variants), `Models/` (classic .mdl models, LOD/mips), `Network/`, `Rendering/` (`Render.cpp` — world renderer, portals/mirrors), `Ska/` (§3.6), `Sound/` (§7), `Templates/` (stock/cache containers), `Terrain/` (TSE-era terrain), `World/` (`World.cpp`, `WorldIO.cpp` — §8), `zlib/`, `GameAgent/` |
| `Entities/` | **TFE-only** entity set (`.es` files, §4) — present only in the SamTFE tree's non-MP set |
| `EntitiesMP/` | The MP/TSE-style entity set (`.es` files). In the SamTFE tree it exists but is *not* the set the TFE build compiles (see §1.3) |
| `GameMP/` | Game DLL logic, 12 compilation units in CMake: `Game.cpp` (CGame, §8), `Camera.cpp`, `Computer.cpp` (the NETRICSA computer), `Console.cpp`, `Controls.cpp`, `CompMessage/CompModels`, `LCDDrawing.cpp`, `LoadingHook.cpp`, `Map.cpp`, `SessionProperties.cpp`, `WEDInterface.cpp` |
| `SeriousSam/` | Main executable: `SeriousSam.cpp` (main loop, §1.4), `MainWindow.cpp`, `Menu*.cpp`, `GLSettings.cpp`, `CmdLine.cpp`, `LevelInfo.cpp`, `Credits.cpp`, `VarList.cpp`, `LCDDrawing.cpp`, `SplashScreen.cpp` |
| `Shaders/` | The surface-"shader" DLL (§2.6): 20 units in CMake (`BaseShader`, `BaseTransparent`, `DetailShader`, `Reflection`, `Specular`, `MultiLayerShader`, `DisplaceShader`, `AddShader`, `ColorShader`, `InvisibleShader`, `Translucent`, `Common`, + `*DS.cpp` dual-source variants) |
| `Ecc/` | Entity Class Compiler (§4): `Main.cpp`, `Parser.y`, `Scanner.l`, `bison.simple` |
| `amp11lib/` | GPL MP3 decoder library (§7.4), own `CMakeLists.txt` |
| `libogg/`, `libvorbis/` | Bundled Xiph libs (in-tree copies; also `External/libogg`, `External/libvorbis`, `External/SDL2` at Sources level) |
| Tools (not runtime) | `WorldEditor/`, `Modeler/`, `SeriousSkaStudio/`, `EngineGui/`, `GameGUIMP/`, `DedicatedServer/`, `RCon/`, `MakeFONT/`, `TEXConv/`, `DecodeReport/`, `Depend/`, `LWSkaExporter/` |
| Data-in-tree | `Models/`, `ModelsMP/` (model *sources*/assets shipped in the repo tree), `SamTFE.sln` |

Engine DLL source list (`ENGINE_SRCS` in `SamTFE/Sources/CMakeLists.txt`,
**[VERIFIED]** by reading it): ~190 compilation units for `Engine` proper,
plus a separate static `engine_safemath` library (15 units — brush/entity/
world collision + double-precision projection/geometry — compiled with
`-fno-unsafe-math-optimizations`; on Pandora it additionally gets
`-mfpu=vfpv3`). That safemath split matters for ARM: the collision/geometry
core is deliberately kept in strict-FP code.

### 1.3 How TFE vs TSE is actually selected — the `-DTFE` story is wrong for tx

**[VERIFIED]** — this corrects audit §1.1 / plan §1.1/§5.1:

- In **tx00100xt**, selection is **by directory + `INTERNAL_NAME`**, not by
  a `-DTFE=TRUE` configure switch:
  - `SamTFE/Sources/CMakeLists.txt`: `set(INTERNAL_NAME "serioussam")` →
    `add_definitions(-DFIRST_ENCOUNTER=1)`, `MP=""`, entity set = `Entities/`,
    Ecc executable target named `ecc`.
  - `SamTSE/Sources/CMakeLists.txt`: `set(INTERNAL_NAME "serioussamse")` →
    no `FIRST_ENCOUNTER`, `MP="MP"`, entity set = `EntitiesMP/`, Ecc target
    named `ecc-se`.
  - There *is* `option(TFE "Compile a The First Encounter version" FALSE)`
    in both files, but in the code I read it is **never tested** — selection
    flows from `INTERNAL_NAME STREQUAL "serioussam"`. Treat `-DTFE` as a
    dead/vestigial option in this line. (The audit's "-DTFE=TRUE" claim
    likely came from another line's docs; do not build a plan on it.)
- **Runtime/compile-time identity in code**: `#ifdef FIRST_ENCOUNTER` in
  `SeriousSam/SeriousSam.cpp` selects `Entities/Global.h` vs
  `EntitiesMP/Global.h`, first level (`Levels\01_Hatshepsut.wld` vs
  `Levels\LevelsMP\1_0_InTheLastEpisode.wld`), intro level, and game name
  (`serioussam` vs `serioussamse`, both version string `"1.10"`).
  **[VERIFIED]**
- **Consequence for the 3DS plan**: the plan's §5.1 idea — "compile the
  shared engine once, select the game by which data is present" — is *not*
  what upstream does. Upstream ships **two executables from two duplicated
  trees**. A one-binary 3DS build is still possible, but it is a
  *restructuring* (the trees differ mainly in entities, game name/levels,
  and the `FIRST_ENCOUNTER` define), and Phase 0 should price it as such,
  not assume it. The duplication also means any engine patch in tx must be
  applied twice (or the trees diffed) — worth checking how much the two
  `Engine/` copies actually diverge (could not diff — §10).

### 1.4 Main loop location **[VERIFIED]**

- Entry: `SeriousSam/SeriousSam.cpp::SubMain()` → `Init()` →
  `while(_bRunning) { message pump; DoGame(); … }`.
- `DoGame()` (same file): if a game is on, `CGame::GameMainLoop()`
  (`GameMP/Game.cpp`); redraw via `CGame::GameRedrawView(pdp, …)`; then
  menu/console/computer rendering; `pvpViewPort->SwapBuffers()`.
- Simulation tick: `Engine/Base/Timer.h` — `CTimer::TickQuantum`, commented
  "20 ticks per second"; `CTimerHandler::HandleTimer()` is the tick hook.
  `CGame` has its own `CGameTimerHandler` (`GameMP/Game.h`), and the sound
  library has `CSoundTimerHandler` (§7). In `SINGLE_THREADED` builds,
  `DoGame()` calls `_pTimer->HandleTimerHandlers()` manually at the top —
  i.e. the "interrupt" model collapses to a poll on the main thread.
  **[VERIFIED]**
- Frame-rate limiter: `LimitFrameRate()` in `SeriousSam.cpp`
  (`sam_iMaxFPSActive=500` default, 10 inactive) — a sleep-based cap,
  trivially adaptable.

---

## 2. The GFX API seam — the key deliverable

### 2.1 What the seam actually is **[VERIFIED]**

The seam is **not** a virtual class. It is a **table of global C function
pointers** plus a handful of non-pointer functions that branch on the
current API enum:

- Declaration: `Engine/Graphics/Gfx_wrapper.h`
- Definition/dispatch: `Engine/Graphics/Gfx_wrapper.cpp`
- Assignment: `GFX_SetFunctionPointers(INDEX iAPI)` in `Gfx_wrapper.cpp`
  fills every pointer with one of three implementations:
  - `ogl_*` — from `Engine/Graphics/Gfx_wrapper_OpenGL.cpp` (included at
    the bottom of `Gfx_wrapper.cpp`)
  - `d3d_*` — from `Engine/Graphics/Gfx_wrapper_Direct3D.cpp`, only
    `#ifdef SE1_D3D`
  - `none_*` — a complete **no-op dummy backend** (see §2.7 — this is gold
    for the port's Build 0)
- Library/context layer above it: `Engine/Graphics/GfxLibrary.h` —
  `class CGfxLibrary` (`_pGfx` global): display-mode start/stop, canvas
  (viewport/drawport) creation, `SwapBuffers`, raster/drawport locking,
  adapter enumeration. API enum `GfxAPIType { GAT_NONE=-1, GAT_OGL=0,
  GAT_D3D=1 (SE1_D3D only), GAT_CURRENT=9 }`. `CGfxLibrary::gl_gaAPI[2]`
  holds per-API adapter info.
- Backend implementations of the context layer:
  `Engine/Graphics/Gfx_OpenGL.cpp` + `Gfx_OpenGL_Textures.cpp` +
  `Engine/Graphics/SDL/SDLOpenGL.cpp` + `SDL/SDLAdapter.cpp` (and
  `Win32/Win32OpenGL.cpp`, `Win32/Win32Adapter.cpp`);
  `Engine/Graphics/Gfx_Direct3D.cpp` + `Gfx_Direct3D_Textures.cpp` +
  `Gfx_Direct3D_Colors.cpp` for D3D.

### 2.2 The interface surface a citro3d backend must implement — counted

Counted directly from the pointer declarations in `Gfx_wrapper.h` /
definitions in `Gfx_wrapper.cpp` **[VERIFIED]**:

**Function-pointer surface: 50 pointers**, in groups:

| Group | Count | Members (names as in header) |
|---|---|---|
| Enable | 9 (+2 TruForm = 11) | `gfxEnableDepthWrite/DepthBias/DepthTest/AlphaTest/Blend/Dither/Texture/Clipping/ClipPlane` (+ `gfxEnableTruform`) |
| Disable | 9 (+1 = 10) | matching `gfxDisable*` (+ `gfxDisableTruform`) |
| State setters | 8 | `gfxBlendFunc(GfxBlend,GfxBlend)`, `gfxDepthFunc(GfxComp)`, `gfxDepthRange`, `gfxSetColorMask`, `gfxCullFace`, `gfxFrontFace`, `gfxClipPlane(const DOUBLE*)`, `gfxPolygonMode` |
| Matrices/projection | 4 | `gfxSetOrtho`, `gfxSetFrustum`, `gfxSetViewMatrix(const FLOAT*)`, `gfxSetTextureMatrix(const FLOAT*)` |
| Texture state/objects | 5 ptr + 3 direct | ptr: `gfxSetTextureWrapping`, `gfxSetTextureModulation(INDEX)`, `gfxGenerateTexture(ULONG&)`, `gfxDeleteTexture(ULONG&)`; direct (branch internally, §2.3): `gfxSetTexture`, `gfxUploadTexture`, `gfxSetTextureUnit`, plus filtering/bias helpers `gfxSetTextureFiltering`, `gfxSetTextureBiasing`, `gfxGetTextureFiltering` |
| Vertex arrays + draw | 9 | `gfxSetVertexArray(GFXVertex4*,INDEX)`, `gfxSetNormalArray`, `gfxSetTexCoordArray(GFXTexCoord*,BOOL b4)`, `gfxSetColorArray`, `gfxDrawElements(INDEX,INDEX_T*)`, `gfxSetConstantColor`, `gfxEnableColorArray`, `gfxDisableColorArray`, `gfxLockArrays` (+ direct `gfxUnlockArrays`) |
| Misc | 2 | `gfxFinish`, `gfxSetTruform` (direct, not a pointer) |

Plus the **state-caching layer the engine keeps itself**: `Gfx_wrapper.cpp`
caches current blend/depth/cull/texture-unit state in globals
(`GFX_bDepthTest`, `GFX_eBlendSrc/Dst`, `GFX_abTexture[GFX_MAXTEXUNITS]`, …)
and the wrappers early-out on no-change. A citro3d backend inherits this
for free — it only sees *actual* state changes. **[VERIFIED] [INFERENCE:
this materially shrinks the backend's job vs raw GL.]**

Plus the **CGfxLibrary context surface** (not pointers — virtual-by-branch
methods a port must supply equivalents for): `SetDisplayMode`,
`ResetDisplayMode`, `SetCurrentViewport`, `SwapBuffers`,
`CreateWindowCanvas/DestroyWindowCanvas`, `CreateWorkCanvas/
DestroyWorkCanvas`, `Lock/UnlockRaster`, `Lock/UnlockDrawPort`,
`EnumDisplayModes`, `PretouchIfNeeded`, `ReduceShadows`, `Benchmark`.
On 3DS most collapse to trivial implementations (fixed display mode, one
viewport), exactly as the `none_*` backend + SDL adapters prefigure.

### 2.3 The non-pointer functions are shared code, not backend code **[VERIFIED]**

`gfxSetTexture`, `gfxUploadTexture`, `gfxGetTextureSize`,
`gfxGetTexturePixRatio`, `gfxGetFormatPixRatio`, `gfxSetTextureUnit`,
`UpdateLODBias`, `gfxSetTextureFiltering/Biasing`, `gfxSetPattern`,
`gfxFlushElements`, `gfxFlushQuads` live in `Gfx_wrapper.cpp` itself and
dispatch per-API to small backend helpers (`UploadTexture_OGL`,
`MimicTexParams_OGL`, `GetTexturePixRatio_OGL`, …; `_D3D` twins under
`SE1_D3D`). So a citro3d backend must additionally provide that helper
quartet (upload, tex-param mimicry, pix-ratio ×2) — call it **~55 entry
points total** for a complete backend. That is the seam inventory the
plan's item 2.0 asked for, at header granularity.

### 2.4 Draw-call flow: buffered immediate-mode over static arrays **[VERIFIED]**

- There is **no retained geometry and no per-object draw API**. Producers
  (world renderer, model renderer, particles, 2D UI) append into global
  static stack arrays declared in `GfxLibrary.h`:
  `CStaticStackArray<GFXVertex> _avtxCommon`, `_atexCommon` (texcoords),
  `_acolCommon` (colors), `_aiCommonElements` (indices), `_aiCommonQuads`.
- Flush: `gfxFlushElements()` / `gfxFlushQuads()` (`Gfx_wrapper.cpp`) →
  `gfxSetVertexArray` + `gfxSetTexCoordArray` + `gfxSetColorArray` →
  `gfxDrawElements(ctElem, pidx)` → `gfxUnlockArrays()`. Quads are
  expanded to indexed triangles (6 indices/quad, generated in
  `AddQuadElements`).
- Vertex format (`Engine/Graphics/Vertex.h`) **[VERIFIED]**:
  - `GFXVertex4 { FLOAT x,y,z; GFXColor col; SLONG shade; }` (non-MSVC
    layout; the header warns: *"IF YOU CHANGE THIS STRUCT, YOU WILL BREAK
    THE INLINE ASSEMBLY ON GNU PLATFORMS"*)
  - `GFXNormal4 { FLOAT nx,ny,nz; ULONG ul; }`
  - `GFXTexCoord { FLOAT u,v; }`, `GFXTexCoord4 { s,t,r,q }` for projective
    mapping (the `b4` flag on `gfxSetTexCoordArray`)
  - `GFXColor { UBYTE r,g,b,a }` / ABGR word.
  - Structs are `#pragma pack(1)` on non-Win32.
- **3DS read**: this is a CPU-built, per-flush array submission model —
  structurally identical to filling a citro3d linear-memory vertex buffer
  and issuing `C3D_DrawElements`. No VBO/retained state to emulate. The
  cost is exactly what the plan feared (CPU submission), but the *shape*
  is the friendliest possible one for citro3d. **[INFERENCE]**

### 2.5 Textures: `CTextureData`, 32-bit-everything in RAM **[VERIFIED]**

- `Engine/Graphics/Texture.h`: `class CTextureData : public CAnimData`
  (animated textures = multi-frame). All engine textures are
  **4 bytes/texel in system RAM** (`#define BYTES_PER_TEXEL 4`); frames +
  full mip chains are held CPU-side in `td_pulFrames`; upload converts to
  the API format named by `td_ulInternalFormat` / `TextureSettings TS`
  (`ts_tfRGB8/RGBA8/RGB5/RGBA4/RGB5A1/LA8/L8/CRGB/CRGBA` — the backend
  *fills in* these format tokens at init, so a citro3d backend can map
  them to PICA formats incl. ETC1 for the `CRGB*` compressed slots).
- Identity: `td_ulObject` (single) or `td_pulObjects` (per-frame) — a
  `ULONG` that is a GL bind name in OGL and a *pointer-to-pointer* to
  `LPDIRECT3DTEXTURE8` in D3D (documented in `Gfx_wrapper.h`). A citro3d
  backend can store a `C3D_Tex*` cast the same way. **[VERIFIED mechanism,
  INFERENCE for the cast]**
- Binding path: `CTextureData::SetAsCurrent(frame)` → `gfxSetTexture` +
  `gfxUploadTexture` (upload-on-demand, with an upload-burst limiter
  `CGfxLibrary::gl_slAllowedUploadBurst`). Effect textures
  (`CreateEffectTexture`, `td_pubBuffer1/2`) are CPU-generated dynamic
  textures.
- **Render-to-texture**: the `CRenderTexture` class in `Texture.h` is
  **entirely commented out**. `CGfxLibrary` still keeps
  `gl_lhRenderTextures` list. Actual render-target usage in the shipping
  engine is via portals/mirrors re-rendering the scene into the same
  framebuffer with a different projection/clip plane (§3.2), *not* via a
  texture target API. **[VERIFIED]** — good news for 6 MB VRAM.

### 2.6 The "shader" system is CPU code over the same seam **[VERIFIED]**

- `Engine/Graphics/Shader.h/.cpp`: `class CShader : public CSerial` loads
  a **function pointer from a dynamically loaded library**
  (`hLibrary`, `ShaderFunc`, `GetShaderDesc`) — SE1 "shaders" are native
  code plug-ins (the `Shaders/` DLL, §1.2), not GLSL. `SHADER_MAIN(name)` /
  `SHADER_DESC(name,…)` macros export `Shader_<name>` / `Shader_Desc_<name>`.
- The `sha*` API (~60 functions in `Shader.h`) is the shader's view of the
  world: `shaSetVertexArray/NormalArray/Indices/TextureArray/UVMapsArray/
  ColorArray/FloatArray`, `shaCalculateLight`, `shaRender`,
  `shaDoFogPass`, `shaModifyColorForFog`, plus pass-through state calls
  (`shaBlendFunc`, `shaCullFace`, `shaEnableBlend`, …) that forward to the
  `gfx*` seam.
- Example (`Shaders/BaseShader.cpp`, read in full): 1 texture, 1 UV map,
  1 color, 0 floats, 2 flags; does CPU lighting (`shaCalculateLight`),
  optional 2× texture modulation ("overbrightening"), opaque path =
  render + separate fog pass; translucent path = two-sided two-pass
  render. **Every effect is expressed as fixed-function state + extra
  passes** — there is nothing here PICA200 TEVs can't express; the cost is
  pass count, not capability. **[VERIFIED + INFERENCE]**
- Shader descriptor/params (`ShaderDesc`, `ShaderParams` in `Shader.h`):
  named texture/UV/color/float/flag slots — data-driven, so converted
  content keeps working if the backend honours the `sha*` contract.

### 2.7 The D3D backend proves the seam — and there's a third, null backend **[VERIFIED]**

- D3D8 implementation files (exist in-tree, gated by `SE1_D3D`, off by
  default; Croteam README confirms the switch + DX8 SDK requirement):
  `Engine/Graphics/Gfx_Direct3D.cpp`, `Gfx_Direct3D_Textures.cpp`,
  `Gfx_Direct3D_Colors.cpp`, `Gfx_wrapper_Direct3D.cpp`. D3D-specific
  surface the engine tolerates: vertex/index buffers + streams in
  `CGfxLibrary` (`gl_pd3dVtx/Nor/Col[]/Tex[]/Idx`, `GFX_MAXLAYERS=5`,
  `GFX_MINSTREAMS=3`), a vertex-shader handle (`d3dSetVertexShader`),
  swap chains in `CViewPort` (`vp_pSwapChain`, `vp_pSurfDepth`).
- The **`GAT_NONE` dummy backend** in `Gfx_wrapper.cpp` (complete set of
  `none_*` stubs assigned by `GFX_SetFunctionPointers`) is a *third*
  implementation — and the exact template for the plan's Build 0 null
  backend. The plan budgeted writing one (item 0.4); upstream already
  ships the pattern, the port only fills it in.
- **Verdict on the seam**: real, narrow (~55 entry points), exercised by
  two production backends + one null backend. This is the strongest
  single finding of the stream. A citro3d backend is an implementation
  task with a checklist, not a research task.

### 2.8 Engine-side classes above the seam (the port does *not* rewrite these)

- `CDrawPort` (`Engine/Graphics/DrawPort.h/.cpp`, `DrawPort_RenderScene.cpp`,
  `DrawPort_Particles.cpp`): clipping/scissor rect over a `CRaster`, text,
  2D texture quads (`PutTexture`, `InitTexture/AddTexture/FlushRenderingQueue`
  — the UI path uses the same `_avtxCommon` flush), particles API
  (`Particle_*`), `RenderLensFlare`, `IsPointVisible` (→ §3.3),
  `FillZBuffer`, `GrabScreen`.
- `CViewPort` (`ViewPort.h`): window + `CRaster` + `SwapBuffers`.
- `CRaster` (`Raster.h/.cpp`): the framebuffer abstraction drawports clip
  against.
- `CFontData`/font rendering, `CDisplayMode`, `CGfxAPI` adapter info —
  all engine-side.

---

## 3. Renderer feature inventory

### 3.1 Shadows — they are *lightmap-style shadow maps*, not PC shadow mapping **[VERIFIED]**

This is the second-biggest finding, and it **revises the plan's §2.2
downgrade framing**:

- SE1 shadows = per-polygon **shadow maps baked/mixed as textures**:
  `Engine/Graphics/ShadowMap.h` — `class CShadowMap` holds
  `sm_pulCachedShadowMap` (static lights) + `sm_pulDynamicShadowMap`
  (dynamic lights), mip levels (`sm_iFirstMipLevel…sm_iLastMipLevel`),
  uploaded as an ordinary texture (`sm_ulObject`, `sm_tpLocal`) and
  multiplied over the polygon in a pass. `CBrushShadowMap` (brushes) is
  "the one that matters" per the header comment.
- Production pipeline: `Engine/Light/LayerMaker.cpp` (per-light layers),
  `LayerMixer.cpp`, `Engine/Brushes/BrushShadows.cpp`; caching/uncaching
  managed by `CGfxLibrary::gl_lhCachedShadows`, `ReduceShadows()`,
  `CShadowMap::Cache/Uncache/UpdateDynamicLayers`. Dynamic shadows are
  *re-mixed into the CPU shadow map* and re-uploaded, not rendered into a
  depth target.
- **[INFERENCE]** On PICA200 this maps to: keep the CPU mixing (it's
  texture-space, resolution is per-polygon and era-small), upload as a
  second texture unit / lightmap pass. There is **no shadow-depth-target
  problem to solve** — the audit's "no clean PICA equivalent" worry was
  aimed at modern shadow mapping; SE1 doesn't do modern shadow mapping.
  The real costs are CPU re-mix on dynamic-light changes and texture
  upload bursts (which the engine already rate-limits,
  `gl_slAllowedUploadBurst`).
- Which entities cast: dynamic layers come from moving lights/entities
  via the LayerMaker; per-level/per-entity counts are data, not code —
  not obtainable by reading (§10).

### 3.2 Portals & mirrors — recursive scene re-render, clip plane, max depth 8 **[VERIFIED]**

- World renderer: `Engine/Rendering/Render.cpp` (`RenderView()` declared
  in `Render.h`); render prefs `CWorldRenderPrefs::wrp_bMirrorsOn`.
- Portal/sector linking is a world-load step: `CWorld::… LinkPortalsAndSectors()`
  (`Engine/World/WorldIO.cpp`, §8). `Entities(MP)/MirrorMarker.es` is the
  level-side mirror entity; `CWorldRenderPrefs::wrp_pmoSelectedPortal` is
  editor-only.
- Mirror recursion shows up concretely in `Engine/Graphics/DepthCheck.cpp`:
  `_tvLast[8]` — comment "8 is max mirror recursion" — and every depth
  check carries an `iMirrorLevel`. So mirrors/portals are rendered by
  **re-rendering the world view through the portal with a clip plane**
  (`gfxClipPlane` + `gfxEnableClipPlane` in the seam), up to 8 levels
  deep in the worst case — *not* by render-to-texture (consistent with
  §2.5's commented-out `CRenderTexture`).
- **[INFERENCE]** 3DS cost model: each live portal = a partial scene
  re-traversal + a clip plane (PICA has no user clip planes in citro3d's
  fixed-function path — the usual substitute is scissor + oblique
  projection or alpha-tested discard; this is a genuine backend work
  item). Per-level portal/mirror *counts* require parsing `.wld` data —
  §10. The converter-accounting idea in plan §6.1 remains the right way
  to get them.

### 3.3 Lens flares — 1×1 depth readback, with a built-in delayed mode **[VERIFIED]**

- `Engine/Graphics/DepthCheck.cpp`: `CheckDepthPoint(pdp, pixI, pixJ,
  fOoK, iID, iMirrorLevel)` / `CheckDelayedDepthPoints()`. OGL path =
  `pglReadPixels(…, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, …)`; visible iff
  stored depth < read depth. Used by `CDrawPort::RenderLensFlare` /
  `IsPointVisible`.
- The D3D path (same file) is a famous hack: DX8 can't read depth, so it
  locks the back buffer, draws tiny triangles with XOR-modified color,
  and re-reads color to infer z-pass. **[VERIFIED]** — evidence the
  engine already tolerates *not* having a real depth read.
- Built-in degradation: `gap_iOptimizeDepthReads` (0 = immediate,
  1/2 = delayed/batched, re-check at most every 0.1 s at level 2, points
  kept `KEEP_BEHIND 8` swaps). On 3DS: depth readback from PICA is
  expensive/awkward; running flares in delayed mode or unoccluded is an
  engine-supported configuration, not a hack. **[INFERENCE]**

### 3.4 Fog & haze — LUT-based, per-vertex, extra pass **[VERIFIED]**

- `Engine/Graphics/Fog.h`: `CFogParameters` (directional/height fog:
  H0..H3 height LUT, far LUT, sizes `fp_iSizeL/fp_iSizeH` must be pow2;
  attenuation AT_LINEAR/EXP/EXP2; graduation constant/linear/exp) and
  `CHazeParameters` (distance-only LUT, `hp_iSize` pow2). Implementation
  `Fog.cpp` + `Fog_internal.h`.
- Fog is applied as a **separate pass with its own UV map** (see
  `shaDoFogPass`, `shaSetFogUVMap/shaSetHazeUVMap`, and SKA's
  `_aTexMipFogy/_aTexMipHazey` arrays in `RMRender.cpp`) — i.e. fog is
  texture-LUT × vertex data, *not* GL fixed-function fog. Level-side
  entities: `Entities(MP)/FogMarker.es`, `HazeMarker.es`.
  **[INFERENCE]** PICA's native fog won't reproduce height fog; the LUT
  pass maps to a second texture unit multiply — affordable, but it's a
  pass, and disabling fog/haze is an engine prefs toggle
  (`wrp_bFogOn/wrp_bHazeOn`).

### 3.5 Multitexture **[VERIFIED]**

- `GFX_MAXTEXUNITS = 4` (`GfxLibrary.h`), `GFX_MAXLAYERS = 5` passes per
  polygon suggested max; `_tpGlobal[GFX_MAXTEXUNITS]` texture params;
  brush polygons carry up to 3 texture layers (`wrp_abTextureLayers[3]`
  in `Render.h`). World rendering is multi-pass where units are lacking:
  the D3D/OGL wrappers + `gfxSetTextureModulation(1|2)` (MODULATE ×1/×2
  for overbright) are the mechanisms. PICA200 has 3 texture units in
  citro3d — the engine's own multi-pass fallback logic is the bridge.
  **[VERIFIED + INFERENCE]**

### 3.6 Models: two systems — classic MDL LOD and SKA

**Classic models** (`Engine/Models/`): `Model.cpp`, `RenderModel.cpp`,
`RenderModel_View.cpp`, `RenderModel_Mask.cpp` (mask = shadow pass),
`MipMaker.cpp`, `VertexGetting.cpp`, `Normals.cpp`. LOD = model "mips":
`#define MAX_MODELMIPS 32` (`Engine/Models/Model.h` — note: the tx
`Model.h` is a stubby header; constants verified, full struct layout lives
in the other model headers). Mip switching is by mip factor/distance in
the render-model code. **[VERIFIED at constant/file level; threshold
table not extracted — §10]**

**SKA skeletal** (`Engine/Ska/`): `Mesh`, `Skeleton`, `AnimSet`,
`ModelInstance`, renderers `RMRender.cpp` + `RMRenderMask.cpp`.
- `Skeleton.h` **[VERIFIED]**: `SkeletonLOD { FLOAT slod_fMaxDistance;
  CStaticArray<SkeletonBone> }` — skeleton LODs are *distance-switched
  bone subsets*; `SkeletonBone { iID, iParentID, Matrix12 abs, QVect rel,
  fOffSetLen, fBoneLength }`. **No hard-coded bone-count limit exists in
  the header** — bone count is data-driven (per-mesh/skeleton arrays).
- **Skinning is on the CPU** **[VERIFIED]**: `RMRender.cpp` builds final
  skinned arrays in RAM — `static CStaticStackArray<MeshVertex>
  _aFinalVtxs, _aMorphedVtxs; CStaticStackArray<MeshNormal> _aFinalNormals`
  (+ morph targets, weights `RenWeight`) — then hands them to the same
  `sha*`/`gfx*` array submission as everything else. There is no GPU
  skinning path anywhere in the seam (the vertex format has no bone
  indices). Mesh LOD + skeleton LOD distances are tweakable via
  `ska_fLODMul/ska_fLODAdd` console vars and per-instance custom LOD
  distances in `RMRender.cpp`.
- TSE uses SKA for some enemies (e.g. `EntitiesMP/GruntSka.es`); TFE is
  predominantly classic MDL. **[VERIFIED from entity lists]**

### 3.7 Stereo — the engine already has a stereo module **[VERIFIED]**

- `Engine/Graphics/Stereo.h/.cpp`: `Stereo_IsEnabled()`,
  `Stereo_SetBuffer(eye)`, `Stereo_AdjustProjection(pr, eye, fFactor)`
  (STEREO_LEFT/RIGHT/BOTH). It was built for shutter-glasses stereo
  (separate draw buffers), but the *projection-adjustment* half is
  directly reusable for 3DS parallax; the buffer half maps to citro3d's
  left/right targets. The plan priced stereo as greenfield measurement;
  the projection math at least is upstream code. **[INFERENCE]**

---

## 4. ECC pipeline **[VERIFIED]**

- **What Ecc is**: `Sources/Ecc/` — a flex/bison compiler
  (`Scanner.l`, `Parser.y`, `Main.cpp`, `Main.h`). Input: one `.es` file.
  Output (from `Ecc/Main.cpp::main`): three files per class —
  `<Name>.cpp` (implementation), `<Name>.h` (declaration),
  `<Name>_tables.h` (property/event tables) — written via `_tmp` files and
  `ReplaceFile`/`ReplaceIfChanged` (headers only replaced if changed, to
  avoid rebuild cascades). Generated files carry the header "generated by
  Entity Class Compiler, (c) CroTeam 1997-98". Usage: `Ecc <es_file> [-line]`.
- **Where `.es` files live**: `Sources/Entities/*.es` (TFE set),
  `Sources/EntitiesMP/*.es` (MP/TSE set), plus engine base classes in
  `Sources/Engine/Classes/*.es` (5: `BaseEvents`, `MovableBrushEntity`,
  `MovableEntity`, `MovableModelEntity`, `PlayerEntity`). Shared hand-written
  support code in `Entities/Common/` resp. `EntitiesMP/Common/`
  (`Common.cpp`, `Particles.cpp`, `PathFinding.cpp`, `HUD.cpp`, …) is
  compiled into the Entities library directly, not generated.
- **Entity class counts** — counted from the authoritative `entity(…)`
  macro invocations in each tree's `CMakeLists.txt` **[VERIFIED count of
  list entries]**:
  - Engine base classes: **5**
  - TFE (`SamTFE` tree, `Entities/`): **~130** `entity()` entries
    (incl. `PlayerWeapons`, which CMake swaps between
    `PlayerWeapons_old.es` and `PlayerWeaponsHD.es` for XPLUS — see below;
    `GhostBusterRay` is present as a file but commented out of the build)
  - TSE (`SamTSE` tree, `EntitiesMP/`): **~150** `entity()` entries
  - Note both trees physically contain *both* `Entities/` and
    `EntitiesMP/` folders; only the `INTERNAL_NAME`-selected set is built.
  - Exact counts ±2: the lists were counted by reading, not by script (§0).
- **How the tx CMake build invokes it** **[VERIFIED]** (`SamTFE/Sources/CMakeLists.txt`):
  - `add_parser_and_scanner("Ecc/Parser" "Ecc/Scanner")` generates the
    parser/scanner with **flex + bison at build time** (host tools
    required: flex, bison).
  - `add_executable(ecc Ecc/Main.cpp Ecc/Parser.cpp Ecc/Parser.h Ecc/Scanner.cpp)`
    (TSE tree: target `ecc-se`).
  - `macro(entity _NAME)`: `add_custom_command(OUTPUT .cpp/.h/_tables.h,
    DEPENDS ${ECC}, COMMAND ${ECC} "${_NAME}.es")`; all entities depend
    on the `ParseEntities${MP}` custom target; Entities/Game/Shaders
    libraries `add_dependencies(… ParseEntities)`.
  - **Cross-compiling escape hatch (explicit in a CMake comment)**:
    "Build ECC from source if there wasn't a prebuilt-one specified on
    the command line. Normally we build it here, but we might need a
    prebuilt, native binary if we're cross-compiling" — i.e. pass
    `-DECC=<host ecc>` and the target build skips building it. This is
    exactly the GitHub-Actions host-stage pattern the plan wants, already
    supported upstream. **[VERIFIED]**
  - XPLUS wrinkle: at *configure* time CMake `execute_process(cp …)`
    overwrites `Entities(MP)/PlayerWeapons.es` with the HD or old variant
    in the source tree — a build that mutates its own sources; a 3DS
    pipeline should pre-decide the variant instead.
- **Host-tool build requirements**: a host C++ compiler, flex, bison;
  Ecc itself is plain C (FILE* I/O, no engine dependencies — `Main.cpp`
  includes only its `StdH.h`/`Main.h`). Trivially buildable in Actions.
  **[VERIFIED from Main.cpp/CMake]**

---

## 5. x86 ASM locations

Method note: scripted tree search was not available (§0); the sites below
are those found by reading the build system, the sound mixer, and headers
— they include every asm site the *build* can select. A residual risk of
additional minor sites is logged in §10.

| Site | What it does | Portable C fallback? **[VERIFIED]** |
|---|---|---|
| `Engine/Sound/SoundMixer386.asm` | NASM x86 implementation of the software mixer's inner loops (`MixMono_asm`/`MixStereo_asm`) | **Yes, doubly gated**: only built if `USE_ASM && USE_I386_NASM_ASM` (CMake option `USE_I386_NASM_ASM` defaults **FALSE**); `SoundMixer.cpp` calls the asm only under `#if defined(__GNU_INLINE_X86_32__) && defined(USE_I386_NASM_ASM)` |
| `Engine/Sound/SoundMixer.cpp` — MSVC inline asm blocks | MMX versions of `MixMono/MixStereo`, `ResetMixer`, `CopyMixerBuffer_*`, `ConvertMixerBuffer` (interpolation, filtering, volume ramps, clamp) | **Yes**: every function has `#elif __GNU_INLINE_X86_32__` and a final `#else` **plain C implementation** (the C `MixMono/MixStereo` are complete: fixed-point 32:16 offsets, linear interpolation, per-channel filter + volume). `USE_ASM=OFF` in CMake adds `-DUSE_PORTABLE_C=1` |
| `Engine/Sound/SoundMixer.cpp` — GNU inline asm blocks | Same mixer ops, GCC syntax | Same C `#else` path |
| `Engine/Graphics/Vertex.h` — `GFXColor` ctor/`Set` | MSVC `_asm bswap` for color byte-swap | **Yes**: non-MSVC path is `ul.abgr = ByteSwap(col)` in C |
| `SeriousSam/SeriousSam.cpp` — Pandora block | ARM `vmrs/vmsr fpscr` snippet (RunFast mode) under `PLATFORM_PANDORA` | n/a — ARM, Pandora-only, inert elsewhere |
| Build-level | CMake `USE_ASM` (default **TRUE**) only *permits* asm "when available"; on non-x86 nothing selects it. FreeBSD packaging (found via web) builds with `-DUSE_ASM:BOOL=FALSE` on non-x86 — ecosystem precedent | — |

**[INFERENCE]** For ARM11 the mixer C path is the one that will run; it is
real, maintained code (it carries its own bug-fix comments), not a stub.
The plan's "force USE_ASM off" is a one-line CMake choice, already the
configuration every non-x86 build uses.

Other math: I found **no** asm in the graphics seam or SKA paths I read;
`Engine/Math` ships explicit `*_DOUBLE.cpp` precision variants instead.
The `GFXVertex4` struct-layout warning (§2.4) is a *layout* constraint
from the GNU asm era — on a no-asm build it is moot, but keep the struct
as-is anyway.

---

## 6. Threading assumptions **[VERIFIED from the files read]**

- **No job system.** Nothing resembling a task/job scheduler appears in
  the engine structure (module map §1.2) or the files read. Work is:
  main thread + timer handlers + (optionally) a sound-mixing context +
  network threads inside `Engine/Network/` (not deep-read — §10).
- **Timer model**: `CTimer` (`Engine/Base/Timer.h`) requires `_MT`
  ("Multithreading support is required!"), maintains a handler list
  (`CTimerHandler`), and on the original Win32/SDL builds the handlers
  fire from a timer interrupt/SDL timer. `SINGLE_THREADED` is a first-class
  CMake option (`USE_SINGLE_THREAD` → `-DSINGLE_THREADED=1`): timer
  handlers are then pumped manually from `DoGame()` and synchronization
  uses `Engine/Base/NullSynchronization.cpp` instead of
  `Engine/Base/Unix/UnixSynchronization.cpp`. **The engine officially
  supports running with no real threads at all.** **[VERIFIED]**
- **Sound mixing**: `CSoundLibrary` has `CSoundTimerHandler sl_thTimerHandler`
  ("handler for mixing sounds in timer") and a critical section
  `sl_csSound` (`Engine/Sound/SoundLibrary.h`). Mixing is therefore
  timer-driven (interrupt thread where available, main-thread pump in
  single-threaded mode), decoupled from rendering by design — consistent
  with Nate's audio-clock rule.
- **Sim/render**: single-threaded, same thread, tick-then-draw in
  `DoGame()` (§1.4). Split-screen renders multiple viewports sequentially
  through the same path.
- **Loading**: synchronous with a progress hook (`GameMP/LoadingHook.cpp`,
  `CallProgressHook_t` throughout `WorldIO.cpp`) — loads block, with a
  callback that redraws a loading screen. No async streaming.
- **[INFERENCE]** For 3DS: `USE_SINGLE_THREAD` + a manually pumped timer
  is the lowest-risk configuration; the second core is *not* needed by
  the engine's model, and sound can later move to NDSP without touching
  the mixer's contract.

---

## 7. Sound engine model **[VERIFIED]**

### 7.1 Architecture (`Engine/Sound/`)

Files: `SoundLibrary` (device/format/mixer ownership), `SoundObject`
(one playing voice), `SoundData` (loaded sample), `SoundDecoder`
(encoded-stream decoding), `SoundMixer` (the software mixer),
`Wave` (WAV loading), `SoundProfile`, plus platform headers
`DSOUND.H`, `eax.h`, `al_functions.h` (OpenAL function table),
`ov_functions.h` (Vorbis function table).

- `CSoundLibrary` (`SoundLibrary.h`): formats are an enum —
  `SF_11025_16`, `SF_22050_16`, `SF_44100_16` (16-bit only). Owns the
  32-bit mixer buffer (`sl_pslMixerBuffer`), a decode buffer
  (`sl_pswDecodeBuffer`), the aware/active-listener lists, EAX/DirectSound
  state on Win32. API: `SetFormat`, `UpdateSounds()` (3D params),
  `MixSounds()`, `Listen(CSoundListener&)`.
- **Software mixer, always**: `MixSound(CSoundObject*)` in
  `SoundMixer.cpp` mixes each voice into the shared 32-bit buffer with
  resampling (per-voice pitch = sample-rate ratio), linear interpolation,
  a one-pole low-pass per channel (the "filter"), volume ramping between
  mixes, then `NormalizeMixerBuffer`/`ConvertMixerBuffer` clamps to
  16-bit out. Output backends (waveOut/DirectSound/OpenAL/SDL) only
  *play* the mixed buffer. **[INFERENCE]** This is ideal for NDSP: the
  port replaces the thin output layer, not the mixer.

### 7.2 Voices — there is no fixed channel pool in code

- A "voice" is a `CSoundObject`; entities own them (e.g. each enemy can
  hold sound objects). I found **no hard-coded maximum voice count** in
  `SoundLibrary.h`/`SoundObject.h` — the limit is practical (mixer CPU),
  governed by per-sound 3D culling: `CSoundParameters3D { sp3_fFalloff
  (distance when inaudible), sp3_fHotSpot (full-volume radius),
  sp3_fMaxVolume, sp3_fPitch }`, and the mixer *skips* voices whose
  volume is ~0 on both channels (with an explicit "sounds skipped"
  profile counter). **[VERIFIED]**
- This answers the audit's open question #3 honestly: **the engine has
  no default simultaneous-channel constant to copy**; the effective cap
  is set by falloff/hotspot tuning in data + mixer cost. The plan's
  NDSP voice budget therefore has to be enforced by the port (e.g. a
  priority cap in `UpdateSounds`), not inherited. **[INFERENCE]**
- Positional model: per-voice `CSoundParameters` (L/R volume, L/R
  filter, phase shift = interaural delay, pitch, delay) computed from
  listener-relative position in `CSoundObject::Update3DEffects` /
  `Set3DParameters(fMaxDistance, fMinDistance, fMaxVolume, fPitch)`;
  flags `SOF_3D`, `SOF_VOLUMETRIC` (no 3D inside hotspot),
  `SOF_SURROUND` (phase-inverted trick), `SOF_MUSIC` (music volume bus),
  `SOF_LOOP`, `SOF_LOCAL`. EAX environment presets exist on the Win32
  path only (`SetEnvironment`) — droppable on 3DS.

### 7.3 Sample formats

Voices must be 1–2 channel, 16-bit (`MixSound` ignores anything else —
checked in code). Encoded sounds (`SDF_ENCODED`) are decoded on the fly
into the decode buffer during mixing. **[VERIFIED]**

### 7.4 Music: two decoder paths behind `CSoundDecoder`

- `Engine/Sound/SoundDecoder.h`: `CSoundDecoder` holds
  `CDecodeData_MPEG *sdc_pmpeg` and `CDecodeData_OGG *sdc_pogg`;
  `InitPlugins/EndPlugins`, `Decode(buf, bytes)`, `Reset()`. So **both
  MP3 and OGG go through the same streaming decoder interface** feeding
  the mixer as ordinary (looping) sound objects with `SOF_MUSIC`.
- MP3 side: the original engine expected the external `amp11lib` DLL.
  The tx tree **bundles a full GPL reimplementation** at
  `Sources/amp11lib/` (`amp11lib.cpp/.h`, `amp1dec/amp2dec/amp3dec.cpp`,
  `ampdec`, `ampsynth`, `mpgsplit`, `binfile/`), built by CMake as
  `amp11lib${MP}` (`BUILD_AMP11LIB` default TRUE). Its interface
  (`amp11lib/Interface.txt`, read in full) is a procedural `al*` API:
  `alInitLibrary`, `alOpenPlayer`, `alOpenInputFile`,
  `alOpenDecoder(hFile)`, `alEnableRedirection`,
  `alSetRedirection(decoder, player)` — a stream-redirection design with
  its own redirection thread when enabled. **[VERIFIED]**
- OGG side: bundled `libogg`/`libvorbis` (+ `ov_functions.h` dynamic
  loading table); TSE music is OGG, TFE music is MP3 — both land in the
  same decoder abstraction. **[VERIFIED mechanism; the TFE=MP3/TSE=OGG
  split is from the audit]**
- 3DS note: the plan's transcode-at-build-time decision remains sound
  (MP3 decode via amp11lib is a full software decoder), but it is a
  *choice*, not a necessity — a working GPL MP3 path exists in-tree.

---

## 8. Save format **[VERIFIED]**

- **Entry points**: `CGame::SaveGame(fnGame)` / `LoadGame(fnGame)`
  (`GameMP/Game.h`; also `Save_t/Load_t` for players/controls and
  highscores, `GetQuickSaveName`, `SaveThumbnail`). A save is, at its
  core, a **serialized world state** written by the engine's world code.
- **World serialization**: `Engine/World/WorldIO.cpp` —
  `CWorld::Save_t` creates a `CTFileStream`, writes the engine build
  version (`_pNetwork->WriteVersion_t`), then `CWorld::Write_t`:
  chunk `WRLD` → `WriteBrushes_t` (the level geometry itself) →
  `WriteState_t` → chunk `WEND`. **A save therefore embeds the world's
  brushes as well as its state** (it is a self-contained `.wld`-shaped
  file), loaded by the same `Read_t` path as levels, with
  `CheckVersion_t(…, bNeedsReinit)` auto-converting + re-saving old
  builds. **[VERIFIED]**
- **State chunk** (`WriteState_t`): chunk `WSTA` + version integer;
  world info (`WLIF`/`DTRS`: name, spawn flags, description), background
  color, entity-ID counter (`NFID`), background viewer (`BGVW`),
  backdrop (`BRDP`/`BDRO`), viewer + thumbnail placements
  (`VWPS`/`TBPS`), then entities in **two passes** (chunk `ENs2`:
  pass 1 = ID + class name + placement for every entity; pass 2 = each
  entity's own `Write_t` property stream, with a back-patched size),
  entity order (`ENOR`), and entity→sector links.
- **Versioning**: `WORLDSTATEVERSION_CURRENT = 9`
  (`WORLDSTATEVERSION_NOCLASSCONTAINER`), with named ancestors
  8 (multitexturing) and 7 (shadows-per-mip); the reader accepts 9, 8
  (`ReadState_old_t`) and 7 (`ReadState_veryold_t`) and throws on
  anything else. Plus the outer engine-build check above. Entity
  classes/properties themselves serialize through the Ecc-generated
  tables (§4) over `CTStream` (`Engine/Base/Stream.*`), with the
  `CSerial` contract (`Read_t/Write_t`, `Engine/Base/Serial.h`).
- **What's in a save, concretely**: full world (brushes + all entity
  states incl. player/weapons/inventory via the Player entity classes),
  session/game state held by `CGame` (players, controls, highscores are
  separate files via `CGame::Save_t`), and a thumbnail
  (`CGame::SaveThumbnail`). **[VERIFIED at the world layer; the exact
  CGame-level wrapper layout in `Game.cpp` was not read line-by-line —
  §10]**
- **[INFERENCE]** Save compatibility for the port is "free" if the port
  keeps the stream format and entity property tables identical — one
  more reason not to fork the entity set. Save size is dominated by the
  embedded brushes; worth measuring per level in Phase 1 (plan §6.2
  reserves 4 MB workspace).

---

## 9. Corrections & additions to the existing audit/plan (summary for the dossier)

1. **TFE/TSE selection (corrects audit §1.1, plan §1.1/§5.1)**: tx line =
   two duplicated trees + `INTERNAL_NAME`/`FIRST_ENCOUNTER`, *not* a
   `-DTFE` switch (the option exists but is unused in the files read).
   One-binary-by-data-presence is a restructuring, not upstream behaviour.
2. **The GFX seam is smaller and friendlier than feared (extends plan
   §2.2)**: ~50 function pointers + ~5 shared-code helpers, a state cache
   in the wrapper, buffered array submission (`_avtxCommon` →
   `gfxDrawElements`), and a shipped null backend to copy for Build 0.
3. **Shadows are texture-space, not depth-target (softens plan §2.2)**:
   CPU-mixed per-polygon shadow maps uploaded as textures. No PICA
   shadow-mapping problem exists; the costs are CPU mix + upload bursts.
4. **Render-to-texture is vestigial**: `CRenderTexture` is commented out;
   mirrors = recursive re-render + clip plane, depth ≤ 8. The clip plane
   is the one seam feature with no direct citro3d equivalent.
5. **No fixed audio channel cap exists** (closes audit open-question #3
   in the negative): voices are unbounded `CSoundObject`s culled by
   distance/volume; the port must impose its own NDSP budget.
6. **Single-threaded mode is an upstream-supported configuration**
   (`USE_SINGLE_THREAD`, `NullSynchronization`), and sound mixing is
   timer-handler based — both de-risk the ARM11 single-core story.
7. **Stereo projection adjustment already exists** (`Engine/Graphics/Stereo.cpp`).
8. **Ecc cross-build is upstream-supported** via `-DECC=<prebuilt>`.

---

## 10. Could not verify

1. **Tree-wide counts (total files / LOC per module, both repos).**
   Scripted counting/searching inside the cloned trees was barred by a
   system execution-risk notice on those tool results, despite Nate's
   relayed permission to grep locally; I used plain file reading only.
   Entity counts (§4) and the Gfx surface count (§2.2) were obtained by
   reading single authoritative files and are labelled as read-counts
   (±2 on the entity lists).
2. **Exhaustive asm census.** §5 lists every asm site reachable through
   the build system and the files read; without a tree-wide search I
   cannot certify there is no additional minor inline-asm site (e.g. in
   `Engine/Math` or `Engine/Base`). The build-level conclusion (all asm
   is optional, C fallbacks exist, non-x86 builds ship that way) is
   verified from CMake + the mixer sources.
3. **Per-level data facts**: portal/mirror counts per TFE/TSE level,
   shadow-casting entity counts, peak simultaneous enemies, texture
   bytes per level. These live in binary `.wld`/`.gro` data (not in the
   source trees) and need the converter/parser work the plan already
   schedules; nothing in the code alone yields them.
4. **Model LOD distance thresholds** for classic MDL models: the LOD
   mechanism and `MAX_MODELMIPS 32` are verified, but I did not extract
   the numeric mip-factor thresholds from `RenderModel*.cpp`.
5. **SKA bone counts in shipped content**: code imposes no hard limit
   (verified); actual per-character bone counts are model data.
6. **Divergence between tx's duplicated `SamTFE/Sources/Engine/` and
   `SamTSE/Sources/Engine/` copies** — needs a diff, which was outside
   the permitted operations. If they are identical, the one-binary
   restructure (§1.3) gets much cheaper; this is the single most valuable
   follow-up check when tree tooling is available.
7. **`CGame::SaveGame` wrapper layout** (session-properties block,
   difficulty, thumbnail embedding order) in `GameMP/Game.cpp` — the
   world-layer format (§8) is verified; the wrapper was identified but
   not read line-by-line.
8. **Network threading** inside `Engine/Network/` (thread creation for
   client/server) — out of scope for the port's Phase 0 and not read.
9. **Croteam-official tree internals** beyond its root/README structure:
   the official drop was verified at repo level (single `Sources/` tree,
   project list, `SE1_D3D` switch); file-level claims in this stream are
   from the tx tree, whose `Engine/` descends from it. Where the two
   might differ (e.g. tx's bundled `amp11lib` reimplementation is a
   tx-era addition, not Croteam's), the text says so.

---

## Appendix — key files for the port team (quick index)

- Seam: `Engine/Graphics/Gfx_wrapper.h`, `Gfx_wrapper.cpp`,
  `Gfx_wrapper_OpenGL.cpp`, `Gfx_wrapper_Direct3D.cpp`, `GfxLibrary.h`,
  `Gfx_OpenGL.cpp`, `Gfx_Direct3D.cpp`
- Submission: `Engine/Graphics/Vertex.h`, `DrawPort.h/.cpp`,
  `DrawPort_RenderScene.cpp`, `ViewPort.h`, `Raster.h`
- Textures/shaders: `Engine/Graphics/Texture.h`, `Shader.h/.cpp`,
  `Shaders/*.cpp`
- Features: `Engine/Graphics/ShadowMap.h`, `Engine/Light/LayerMaker.cpp`,
  `Engine/Brushes/BrushShadows.cpp`, `Engine/Rendering/Render.cpp`,
  `Engine/Graphics/DepthCheck.cpp`, `Engine/Graphics/Fog.h/.cpp`,
  `Engine/Graphics/Stereo.h/.cpp`, `Engine/Ska/RMRender.cpp`,
  `Engine/Ska/Skeleton.h`
- Build/Ecc: `CMakeLists.txt` (root + per-game), `Ecc/Main.cpp`,
  `Ecc/Parser.y`, `Ecc/Scanner.l`
- Sound: `Engine/Sound/SoundLibrary.h`, `SoundMixer.cpp`,
  `SoundObject.h`, `SoundDecoder.h`, `amp11lib/Interface.txt`
- Saves: `Engine/World/WorldIO.cpp`, `Engine/Base/Serial.h`,
  `GameMP/Game.h`
- Main loop: `SeriousSam/SeriousSam.cpp` (`SubMain`, `DoGame`),
  `Engine/Base/Timer.h`
