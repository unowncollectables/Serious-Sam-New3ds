# Task 3 — Serious Engine 1 GFX Seam: Complete Implementation Checklist for a Phase 0 citro3d Renderer Spike

**Purpose.** This is the standalone worklist a Phase 0 citro3d/PICA200 backend spike works from, line by line. Every entry in the Serious Engine 1 graphics function-pointer table is enumerated with its exact signature, the state it touches, a concrete citro3d/PICA200 mapping (or an explicit "no equivalent — plan B"), and a difficulty rating.

**Difficulty key**

| Rating | Meaning |
|---|---|
| **trivial** | Direct citro3d call, a cached-flag flip, or a safe no-op re-emit. < ~20 lines. |
| **moderate** | Real translation layer needed (cached-state re-emission, matrix/uniform plumbing, handle table, index narrowing, TEV programming), but no new pipeline architecture. |
| **hard** | Needs a shader feature, a CPU emulation pass, or a pipeline redesign for this one function. |
| **no-equivalent** | PICA200 has no such hardware feature at all. The correct implementation is a deliberate no-op / feature drop, named as such — not a fake emulation. |

---

## 0. Sources read, and which tree is canonical

All line references below were read directly in this session.

| Shorthand | Path (under `~/workspace/research_notes/serious-sam-deep/downloads/`) |
|---|---|
| **TFE** (canonical) | `tx00100xt_SeriousSamClassic/SamTFE/Sources/Engine/Graphics/` |
| TSE | `tx00100xt_SeriousSamClassic/SamTSE/Sources/Engine/Graphics/` |
| OFFICIAL | `Croteam-official_Serious-Engine/Sources/Engine/Graphics/` |
| C3D | `citro3d/include/c3d/` (citro3d headers, the spike's target API) |
| GPU enums | `libctru/libctru/include/3ds/gpu/enums.h` |

Tree agreement (verified by `diff`):

- `SamTFE/.../Gfx_wrapper.h` vs `SamTSE/.../Gfx_wrapper.h`: **identical** (empty diff). One checklist serves both games.
- TFE `Gfx_wrapper.h` (318 lines) vs OFFICIAL `Gfx_wrapper.h` (307 lines): substantively identical table. Differences are only: include-guard style (`Gfx_wrapper.h:16-20` vs `#pragma once`), whitespace in `CTexParams::IsEqual`, the `SE1_D3D` guard around `D3D_CheckError`, and **one real signature difference** — `gfxDrawElements` takes `INDEX_T *pidx` in TFE (`Gfx_wrapper.h:240`) but `INDEX *pidx` in OFFICIAL (`Gfx_wrapper.h:236`). Harmless: in TFE, `INDEX_T` is `#define INDEX_T INDEX` (`SamTFE/Sources/Engine/StdH.h:30`).
- `Gfx_wrapper_OpenGL.cpp` (1,172 lines) and `Gfx_wrapper_Direct3D.cpp` (1,316 lines) are **byte-identical line counts in TFE and OFFICIAL**; `Gfx_wrapper.cpp` differs slightly (TFE 853 lines, OFFICIAL 885 lines). `Gfx_OpenGL.cpp` differs more (TFE 521 lines, OFFICIAL 931 lines) — that file is display/context init, **outside** this seam (see §1.3).
- **Use the TFE tree for the spike.** It is the actively maintained Classic port and its signatures are the ones quoted below.

Primary files:

| File | Lines (`wc -l`) | Role |
|---|---|---|
| TFE `Gfx_wrapper.h` | 318 | The seam declaration: enums, 46 function pointers, shared (non-pointer) functions, texture structs. |
| TFE `Gfx_wrapper.cpp` | 853 | Pointer storage + state caches + shared dispatchers + helpers + the `GAT_NONE` null backend + `GFX_SetFunctionPointers()`. `#include`s the two backends at `Gfx_wrapper.cpp:670-671`. |
| TFE `Gfx_wrapper_OpenGL.cpp` | 1,172 | The OpenGL backend: all `ogl_*` functions. Included, not separately compiled. **This is the reference implementation to port from.** |
| TFE `Gfx_OpenGL_Textures.cpp` | 330 | `MimicTexParams_OGL`, `UploadTexture_OGL`, pix-ratio helpers — called by the shared dispatchers in `Gfx_wrapper.cpp`, *not* via pointers. |
| TFE `Gfx_wrapper_Direct3D.cpp` | 1,316 | The D3D8 backend (`d3d_*`), compiled only under `SE1_D3D`. Ignore for the spike except as a second worked example of the cache contract. |
| TFE `Vertex.h` | — | Vertex layouts: `GFXVertex4` (`Vertex.h:125-155`), `GFXNormal4` (`Vertex.h:157-162`), `GFXTexCoord` (2 floats, `Vertex.h:44-51`), `GFXTexCoord4` (`Vertex.h:53-57`), `GFXColor` (4 bytes RGBA, `Vertex.h:59-124`). |
| TFE `GfxLibrary.h` | — | `GfxAPIType` enum and API-validity gate (`GfxLibrary.h:63-80`), `GFX_MAXTEXUNITS (4)` (`GfxLibrary.h:47`), common draw arrays (`GfxLibrary.h:33-37`). |

---

## 1. Seam anatomy — read this before the table

### 1.1 There are exactly **46 function pointers**

Counted from the header: `grep -c 'extern void (\*gfx' Gfx_wrapper.h` = **46**, declared at `Gfx_wrapper.h:81-298`, stored/initialised to `NULL` at `Gfx_wrapper.cpp:95-140`, and assigned per-API in `GFX_SetFunctionPointers()` at `Gfx_wrapper.cpp:699-853`.

### 1.2 There is **no init/shutdown group in the table** — do not invent one

The task grouping "init/shutdown" maps to exactly one function, and it is not a pointer:

```cpp
// Gfx_wrapper.h:77
extern void GFX_SetFunctionPointers( INDEX iAPI);
```

`GFX_SetFunctionPointers(INDEX iAPI)` (`Gfx_wrapper.cpp:699`) is a three-way if/else: `GAT_OGL` branch (`Gfx_wrapper.cpp:702-748`), `GAT_D3D` branch under `#ifdef SE1_D3D` (`Gfx_wrapper.cpp:751-801`), `NONE` else-branch (`Gfx_wrapper.cpp:803-852`). A citro3d backend adds a **fourth branch** here and nothing else at this level. There is no per-backend `Init`/`Shutdown`/`BeginFrame`/`EndFrame`/`SwapBuffers` pointer to implement — see §1.3 for where that work actually lives.

### 1.3 What is **outside** the seam (the spike must stub or replace it separately)

Display creation, context creation, frame begin/end, buffer swap, vsync, and adapter/display-mode enumeration live in `CGfxLibrary` (`GfxLibrary.h` / `GfxLibrary.cpp`), `CViewPort`, and `CRaster` — none of it passes through `Gfx_wrapper.h`. On 3DS that layer becomes: `gfxInitDefault()` / `C3D_Init()` (`citro3d/include/c3d/base.h`: `bool C3D_Init(size_t cmdBufSize)`, `void C3D_Fini(void)`), one `C3D_RenderTarget` per eye/screen, `C3D_FrameBegin(C3D_FRAME_SYNCDRAW)` / `C3D_FrameEnd(0)`, and `C3D_FrameBufTransfer` (`citro3d/include/c3d/framebuffer.h`). **Budget this as separate spike work; it is not in the 46.**

### 1.4 A new API value is required, and the validity gate will reject it until edited

```cpp
// GfxLibrary.h:63-71
enum GfxAPIType
{
  GAT_NONE = -1,     // no gfx API (gfx functions are disabled)
  GAT_OGL  =  0,     // OpenGL
  GAT_D3D  =  1,     // Direct3D (only #ifdef SE1_D3D)
  GAT_CURRENT = 9,   // current API
};
```

```cpp
// GfxLibrary.h:74-80 — in a non-D3D build:
__forceinline bool GfxValidApi(GfxAPIType eAPI)
{
  return(eAPI==GAT_OGL || eAPI==GAT_NONE);
}
```

Checklist items outside `Gfx_wrapper.*`: add e.g. `GAT_C3D = 2`, extend `GfxValidApi()` to accept it, and make every shared dispatcher that asserts `GfxValidApi(eAPI)` (list in §4) take the new branch. Several dispatchers also `ASSERT(eAPI==GAT_OGL || eAPI==GAT_NONE)` in their error-check path (`Gfx_wrapper.cpp:160-167`, `OGL_CheckError`) — a debug 3DS build trips those until they are taught about the new API.

### 1.5 Not everything texture-related is a pointer — the seam is two-tier

Nine texture/query functions in the header are **plain functions implemented once in `Gfx_wrapper.cpp`, branching on the current API internally** (§4.2). A backend does **not** get to implement them by filling a pointer; it must add a `GAT_C3D` branch inside each one, plus provide `MimicTexParams_C3D` / `UploadTexture_C3D` / pix-ratio analogues of the `_OGL` helpers in `Gfx_OpenGL_Textures.cpp`. This is the single most under-estimated part of the seam — see §4.

### 1.6 Enums the backend must translate (all in `Gfx_wrapper.h`)

- `GfxBlend` (`Gfx_wrapper.h:23-33`): `GFX_ONE=21, GFX_ZERO=22, GFX_SRC_COLOR=23, GFX_INV_SRC_COLOR=24, GFX_DST_COLOR=25, GFX_INV_DST_COLOR=26, GFX_SRC_ALPHA=27, GFX_INV_SRC_ALPHA=28`.
- `GfxComp` (`Gfx_wrapper.h:36-46`): `GFX_NEVER=41 … GFX_ALWAYS=48` (LESS, LESS_EQUAL, EQUAL, NOT_EQUAL, GREATER_EQUAL, GREATER).
- `GfxFace` (`Gfx_wrapper.h:49-56`): `GFX_NONE=61, GFX_FRONT=62, GFX_BACK=63, GFX_CW=64, GFX_CCW=65`.
- `GfxWrap` (`Gfx_wrapper.h:66-70`): `GFX_REPEAT=81, GFX_CLAMP=82`.
- `GfxPolyMode` (`Gfx_wrapper.h:73-78`): `GFX_FILL=91, GFX_LINE=92, GFX_POINT=93`.
- `GfxMatrixType` (`Gfx_wrapper.h:59-63`) is declared but **unused by any pointer signature** — dead enum, ignore.

---

## 2. The complete function-pointer table (46 entries)

Signatures are copied verbatim from TFE `Gfx_wrapper.h`; the line cited is the declaration line. "State touched" names the shared cache global in `Gfx_wrapper.cpp` (declared at `Gfx_wrapper.cpp:42-75`, see §5) or backend-private state. citro3d references are to `citro3d/include/c3d/*.h` and GPU enums to `libctru/libctru/include/3ds/gpu/enums.h`.

### 2A. Init / shutdown

| # | Signature (verbatim) | Ref |
|---|---|---|
| — | `extern void GFX_SetFunctionPointers( INDEX iAPI);` — **not a pointer**; the only init entry. No shutdown pointer exists. Add a `GAT_C3D` branch assigning all 46 pointers below (`Gfx_wrapper.cpp:699-853` is the template). Shutdown = release the backend's own `C3D_Tex` pool / shader programs, called from the §1.3 library layer, not from here. | `Gfx_wrapper.h:77` |

### 2B. State — enable/disable pairs (18 pointers)

All 18 are `extern void (*gfx…)(void);` (`Gfx_wrapper.h:81-100`). The OpenGL implementations all follow one pattern — debug-assert hardware == cache, then `if (cache && gap_bOptimizeStateChanges) return; cache = X; glEnable/glDisable(...)` — e.g. `ogl_EnableDepthTest`/`ogl_DisableDepthTest` in `Gfx_wrapper_OpenGL.cpp`. A citro3d backend follows the same pattern minus the hardware read-back assert (PICA state cannot be cheaply read back; trust the cache, §5).

| # | Pointer | State touched | PICA200 / citro3d mapping | Difficulty |
|---|---|---|---|---|
| 1 | `gfxEnableDepthWrite` (`Gfx_wrapper.h:81`) | `GFX_bDepthWrite` (`Gfx_wrapper.cpp:43`) | No standalone call. Depth-write is one bit of the writemask in `C3D_DepthTest(bool enable, GPU_TESTFUNC function, GPU_WRITEMASK writemask)` (`c3d/effect.h`). Backend caches (depth-test on/off, func, colour mask, depth-write) and re-emits one combined `C3D_DepthTest(...)` with `GPU_WRITE_DEPTH` (`gpu/enums.h:228`) set. | **trivial** — one cached re-emit. |
| 2 | `gfxDisableDepthWrite` (`Gfx_wrapper.h:92`) | `GFX_bDepthWrite` | Same combined re-emit with `GPU_WRITE_DEPTH` cleared. | **trivial** — mirror of #1. |
| 3 | `gfxEnableDepthTest` (`Gfx_wrapper.h:83`) | `GFX_bDepthTest` (`Gfx_wrapper.cpp:42`) | `C3D_DepthTest(true, cachedFunc, cachedMask)` (`c3d/effect.h`). | **trivial** — direct call. |
| 4 | `gfxDisableDepthTest` (`Gfx_wrapper.h:94`) | `GFX_bDepthTest` | `C3D_DepthTest(false, GPU_ALWAYS, cachedMask)`. | **trivial** — direct call. |
| 5 | `gfxEnableAlphaTest` (`Gfx_wrapper.h:84`) | `GFX_bAlphaTest` (`Gfx_wrapper.cpp:44`) | `C3D_AlphaTest(true, GPU_GREATER, ref)` (`c3d/effect.h`). Caveat: this seam carries **no func/ref parameter** — in the GL backend enable is a bare `glEnable(GL_ALPHA_TEST)` and the func/ref are set elsewhere by direct GL calls in the shader layer. The 3DS backend must own a default/cached (func, ref) pair and expose it to that same shader layer. | **trivial** — direct call, but backend must own the func/ref the seam doesn't carry. |
| 6 | `gfxDisableAlphaTest` (`Gfx_wrapper.h:95`) | `GFX_bAlphaTest` | `C3D_AlphaTest(false, GPU_ALWAYS, 0)`. | **trivial** — direct call. |
| 7 | `gfxEnableBlend` (`Gfx_wrapper.h:85`) | `GFX_bBlending` (`Gfx_wrapper.cpp:46`); GL version also re-derives dithering from `gap_iDithering` | citro3d has no blend enable bit: blending is implied by `C3D_AlphaBlend(...)` factors vs. logic-op mode (`C3D_ColorLogicOp`, `C3D_FragOpMode(GPU_FRAGOPMODE_GL)`, `c3d/effect.h`). Emulate "enable" = re-emit cached `C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, src, dst, src, dst)`. Drop the GL version's dither side-effect (see #11). | **trivial** — factor re-emit; no enable bit exists to set. |
| 8 | `gfxDisableBlend` (`Gfx_wrapper.h:96`) | `GFX_bBlending` | Emulate "disable" = `C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO)` (copy source). | **trivial** — factor re-emit. |
| 9 | `gfxEnableTexture` (`Gfx_wrapper.h:87`) | `GFX_abTexture[GFX_iActiveTexUnit]` (`Gfx_wrapper.cpp:53`, array of 4) | **No global texture enable in a shader GPU.** PICA samples whatever the bound TEV stage references. Plan: per-unit flag only; when disabled, the TEV setup for that unit (`C3D_GetTexEnv(unit)` / `C3D_TexEnvSrc/Fun
...[truncated 19679 chars]