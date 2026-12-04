# Sam 3DS Phase 2 — GAT_CTR renderer design record

The citro3d backend behind the engine's Gfx wrapper seam. Code:
`Sources/Engine/Graphics/Gfx_wrapper_CTR.cpp` (the 46 pointers, textures,
staging, draw), `Gfx_CTR.cpp` (driver glue: citro3d init, frames, clears),
`Gfx_CTR.h` (the seam), `sam_vshader.v.pica` + `sam_vshader_data.h` (the
one vertex shader, picasso-compiled and embedded as data).

## Architecture choices

- **Wrapper globals stay the source of truth.** The `GFX_*` state globals
  in Gfx_wrapper.cpp are maintained with the OGL backend's exact cache
  behaviour; citro3d state is *emitted from them at draw time*. The ctr_*
  state functions are therefore flag writes, and a whole class of
  shadow-state drift bugs cannot exist.
- **One shader, CPU-composed MVP.** `mvp = projection x view` composed per
  draw; texture matrix separate (unit 0). Normals are accepted and dropped:
  SE1's CShader system lights on the CPU into colour arrays, GL lighting is
  never enabled by the wrapper. Fragment work is PICA TEV: stage 0 =
  texture0 x primary colour (MODULATE, optional 2x scale), or primary
  colour alone; stages 1–5 passthrough.
- **Vertex staging ring.** The engine reuses its arrays immediately after
  a draw call while the GPU reads asynchronously, so every draw expands
  the bound arrays into an interleaved linear-memory ring (pos float3 /
  tex float4 / colour float4; byte colours expanded to floats, removing
  the PICA U8-normalisation question), cache-flushed per block. Ring is
  8 MB, rewound at frame begin; on mid-frame overflow it flushes + syncs
  and rewinds (correct, slow, and far beyond menu workloads).
- **Single texture unit reported** (`gl_ctTextureUnits = 1`). The engine
  falls back to multi-pass rendering, its well-tested old-hardware path.
  PICA has 3 units; wiring unit 1 (lightmap/detail) is a later upgrade,
  not a correctness item.

## PICA convention folds (all in CTR_UploadMatrices / state emission)

Grounded in the JK gl-layer (same folds) and the Jak renderer (hardware:
libctru matrices + `GPU_GREATER` + clear depth 0):

1. **Framebuffer tilt**: the target is physically 240x400; clip rows are
   rotated: `x' = y, y' = -x`. (JK lists the sign as a hardware-verify
   item; if Build 3 comes up rotated, the fix is one line in
   CTR_UploadMatrices plus the viewport/scissor swap in LockDrawPort.)
2. **Depth handling (CORRECTED in Build 8 — the original text of this
   item was the Build 3–7 bug)**: two separate conventions were
   conflated. (a) **Clip fold**: `z' = a*z + b*w` with
   `a = (far-near)/2`, `b = (near+far)/2 - 1` from the engine's depth
   range — GL NDC z [-1,+1] maps into PICA's **clip** range [-1, 0]
   (near -> -1, far -> 0; citro3d's Mtx_PerspTilt convention, the JK
   layer's hardware-proven lesson). The original constants
   (`a = -(far-near)/2`, `b = 1-(near+far)/2`) delivered the inverted
   depth-BUFFER value (1.0 at near) as a clip coordinate, putting every
   vertex at clip z/w = +1.0 — outside the volume, hardware-clipped;
   only GX clears ever showed (Builds 3–7). (b) **Buffer inversion**:
   post-clip, PICA derives depth with near ~= 1, far = 0, so depth
   compares are emitted **flipped** (LESS->GREATER, LEQUAL->GEQUAL,
   GREATER->LESS, GEQUAL->LEQUAL; EQUAL/NEVER/ALWAYS unchanged) and
   far clears write 0. That part was always correct and is unchanged.
3. **Viewport/scissor**: axes swapped (JK's convention) in LockDrawPort.
4. **Texture layout**: per-level Morton (Z-order) swizzle into heap
   staging, uploaded with `C3D_TexLoadImage`. **Never** a CPU write into
   C3D_Tex memory (JK Build 4 crash: VRAM is CPU-read-only under the CIA
   RSF). Our textures live in linear memory regardless.
5. **RGBA8 byte order**: engine source is R,G,B,A bytes; PICA GPU_RGBA8
   texels are stored A,B,G,R (3dbrew). One-line flip if hardware shows
   red/blue swapped — Build 3's test card asks.
6. **Texture V orientation**: uploaded unflipped (GL order). If menu art
   is upside down on hardware, the fix is a row flip in UploadTexture_CTR
   — Build 3's test card asks this too.

## The 46 wrapper pointers — dispositions

REAL = full citro3d semantics. STATE = state tracked in the wrapper
globals and emitted at draw time (real rendering effect). RECORDED =
accepted and tracked, no hardware emission (documented gap). NOOP =
semantics do not exist on this hardware and nothing needs them.

| # | Pointer | Disposition |
|---|---------|-------------|
| 1–2 | Enable/DisableDepthWrite | STATE (write-mask word at draw) |
| 3–4 | Enable/DisableDepthBias | RECORDED — no polygon-offset API in citro3d (JK open item #1 too); decals may z-fight in world rendering |
| 5–6 | Enable/DisableDepthTest | STATE |
| 7–8 | Enable/DisableAlphaTest | STATE — fixed GEQUAL 0.5, the engine's own InitContext default (the wrapper has no alpha-func pointer) |
| 9–10 | Enable/DisableBlend | STATE |
| 11–12 | Enable/DisableDither | STATE flag only — PICA output is RGBA8 to an RGB8 framebuffer; no visible dither control exists or is needed |
| 13–14 | Enable/DisableTexture | STATE (per unit; only unit 0 feeds the TEV in Build 3) |
| 15–16 | Enable/DisableClipping | STATE flag only — frustum clipping is hardware-fixed-function |
| 17–18 | Enable/DisableClipPlane | RECORDED — PICA200 has no user clip planes (see hard items) |
| 19 | BlendFunc | STATE (factors emitted at draw; same factor for colour+alpha, like glBlendFunc) |
| 20 | DepthFunc | STATE (emitted flipped, see folds) |
| 21 | DepthRange | STATE (folded into the MVP z-row at upload) |
| 22 | SetColorMask | STATE (shares the GPU write-mask word with depth) |
| 23 | CullFace | STATE (combined with FrontFace into GPU_CULLMODE) |
| 24 | FrontFace | STATE |
| 25 | ClipPlane | RECORDED (plane stored, never emitted) |
| 26 | SetOrtho | REAL (matrix replicated exactly, incl. the GFX_fLast* cache) |
| 27 | SetFrustum | REAL (same, incl. the negated-cache convention) |
| 28 | SetViewMatrix | REAL (GL column-major converted on intake) |
| 29 | SetTextureMatrix | REAL (unit 0 emitted; units 1–3 stored) |
| 30 | PolygonMode | RECORDED — LINE/POINT degrade to FILL (PICA draws triangles only; DrawPort's own line/point calls are quad-expanded separately, so HUD lines still render) |
| 31 | SetTextureWrapping | REAL (written to _tpGlobal, applied at bind) |
| 32 | SetTextureModulation | STATE (TEV RGB scale 2x when set to 2) |
| 33 | GenerateTexture | REAL (name table, 1024 slots) |
| 34 | DeleteTexture | REAL (C3D_TexDelete + unbind) |
| 35 | SetVertexArray | REAL (records array; disables tex/colour/normal like OGL) |
| 36 | SetNormalArray | RECORDED (accepted, unused — CPU lighting, see above) |
| 37 | SetTexCoordArray | REAL (2- and 4-float forms; per unit) |
| 38 | SetColorArray | REAL |
| 39 | DrawElements | REAL (indexed triangles; NULL index = GL_QUADS expansion with the engine's own quad pattern) |
| 40 | SetConstantColor | REAL |
| 41–42 | Enable/DisableColorArray | STATE |
| 43 | Finish | APPROX — C3D_FrameSync (this citro3d exposes no bare flush; a sync is the closest glFinish equivalent) |
| 44 | LockArrays | NOOP (staging copies at draw; gfxUnlockArrays stays a no-op because _bCVAReallyLocked is never set) |
| 45–46 | Enable/DisableTruform | NOOP (no tessellation; gl_iMaxTessellationLevel = 0 keeps the engine from asking) |

Shared (non-pointer) dispatchers branched for GAT_CTR in Gfx_wrapper.cpp:
gfxSetTexture (bind + MimicTexParams_CTR), gfxUploadTexture
(UploadTexture_CTR), gfxGetTextureSize, gfxGetTexturePixRatio,
gfxGetFormatPixRatio, UpdateLODBias (stored, applied at bind).
gfxSetTextureUnit needs no branch (the wrapper already only caches the
unit for non-OGL APIs; our per-unit state is indexed by GFX_iActiveTexUnit).

## The hard 6 (from the Round 2 enumeration) — dispositions

1. **DrawElements / array path** — REAL via the staging ring (above).
2. **Texture upload with mip chains** — REAL: engine chain walked level
   by level, converted + swizzled + TexLoadImage per level. Chain length
   follows citro3d's own rule (smaller axis stops at 8 px); GL's
   non-square tail mips are not reproduced (slightly softer minification
   on extreme non-square textures — cosmetic).
3. **Projective texcoords (b4)** — APPROX: per-vertex w-divide in the
   vertex shader. Exact for the 2-float menu path (w=1); projective sets
   (lens flares, shadow projection) get the classic approximation until
   the texcoord0w hardware divide is wired.
4. **Clip planes** — RECORDED, not emitted. Used by world rendering for
   water/mirror clipping; the menu never enables them. A world-phase
   item (options: discard-via-TEV is not possible; likely accept or
   emulate with a second pass).
5. **Depth bias / polygon offset** — RECORDED, not emitted (no citro3d
   API; raw GPUREG depth-map writes are the known-risky route, JK open
   item #1). Decals may z-fight in world rendering.
6. **Display lifecycle (no pointer exists)** — REAL, in GfxLibrary:
   StartDisplayMode records GAT_CTR; init defers to the first
   SetCurrentViewport via GLF_INITONNEXTWINDOW (the OGL pattern);
   SwapBuffers ends the citro3d frame (FrameEnd performs the display
   transfer); StopDisplayMode tears down. Offscreen work canvases
   (shadow-map rasters) are NOT yet supported — LockRaster still targets
   the top screen for any viewport; shadow rendering is a world-phase
   item (C3D_RenderTargetCreateFromTex is the route).

## Deliberate Build 3 simplifications

- **All textures stored GPU_RGBA8** (pix ratio 4 everywhere). One
  conversion path, no 16-bit format byte-order risks (fonts included).
  Format fidelity (RGB565/RGBA5551/LA8) is a memory optimisation pass
  once the pipeline is proven on hardware.
- **Alpha test fixed at GEQUAL 0.5** (the engine default).
- **DrawPoint/DrawLine/DrawBorder** are quad-expanded in DrawPort CTR
  arms (pattern texcoords carried). DrawPoint3D/DrawLine3D remain
  no-ops, exactly as they were under GAT_NONE — no regression, listed
  here so it is not a silent gap.
- **Partial-rect FillZBuffer** uses a scissored hardware clear; if
  citro3d's clear ignores scissor it degrades to a full-depth clear
  (menu unaffected; world shadow paths would show it).
- **gfxFinish** maps to C3D_FrameSync (a wait, like glFinish).
- **Clear colour word** packed R<<24|G<<16|B<<8|A per citro3d examples;
  the frame-begin clear is black either way, so only coloured Fill()
  calls would expose a packing error (test card asks about menu colours
  generally).

## Boot/API selection

`StartNewMode` (SeriousSam.cpp) upgrades a GAT_NONE request to GAT_CTR
on PLATFORM_3DS — the compiled default and the value in Build 1/2-era
PersistentSymbols.ini both say -1, and the data folder is unchanged for
Build 3, so the upgrade has to happen in code. The recovery list keeps
its GAT_NONE row: if the CTR mode-set fails, the game still boots
invisible (Build 2 behaviour) instead of fatal-erroring. Video-options
menu untouched (don't touch it on hardware — known assert-adjacent area
from Phase 1).

## Files touched

New: Gfx_CTR.h, Gfx_CTR.cpp, Gfx_wrapper_CTR.cpp, sam_vshader.v.pica,
sam_vshader_data.h.
Patched (all SAM3DS/PLATFORM_3DS-guarded or additive): GfxLibrary.h
(enum GAT_CTR=2, gl_gaAPI[3], HasAPI, driver members), GfxLibrary.cpp
(mode/viewport/swap/lock branches), Gfx_wrapper.cpp (include, pointer
branch, 6 dispatcher branches), Texture.cpp (TS formats), Adapter.cpp
(CTR adapter + 400x240 mode), DrawPort.cpp (Fill/FillZBuffer clears,
4-corner Fill via arrays, point/line/border quads), SeriousSam.cpp
(StartNewMode upgrade, log name build3), BootMark3DS.cpp (BUILD 3
banner line in boot.log), CMakeLists.txt (Gfx_CTR.cpp TU, -lcitro3d).
