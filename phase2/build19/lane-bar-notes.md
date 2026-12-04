# Build 19 — Lane BAR: bottom-screen loading bar

Pristine copies of every edited file are in `phase2/build19/pristine/bar/`
(Gfx_CTR.cpp, Gfx_CTR.h, LoadingHook.cpp), taken before any edit.

## Decision: no new TU

The spec allowed a new `Gfx_CTR_BottomUI.cpp/.h` pair "if cleaner". It is
not, here: the build does **not** glob — `Sources/CMakeLists.txt:280` lists
`Engine/Graphics/Gfx_CTR.cpp` explicitly in `ADDITIONAL_ENGINE_SRCS`, and
CMakeLists.txt is outside this lane's file domain. The bottom UI is
frontend-owned state that lives naturally beside the target/shader it uses,
so it is implemented inside `Gfx_CTR.cpp` with declarations in `Gfx_CTR.h`.
If a later lane wants the split, the only build change needed is one line
beside CMakeLists.txt:280:
`list(APPEND ADDITIONAL_ENGINE_SRCS Engine/Graphics/Gfx_CTR_BottomUI.cpp)`.

## Changes

### Engine/Graphics/Gfx_CTR.h
- `:46` — `extern C3D_RenderTarget *CTR_pTargetBottom;`
- `:106-130` — `struct CTR_LoadCounts` (fCompleted, iDone, iTotal,
  bCountsValid, szDescription[64]), `extern CTR_LoadCounts CTR_gLoadCounts;`,
  and the `CTR_DrawBottomLoading(desc, frac, done, total)` declaration.
  Contract documented in the header: counts are never derived from the
  fraction; `fCompleted<0` = label-only frame with an empty bar.

### Engine/Graphics/Gfx_CTR.cpp
- `:40-41` — `CTR_pTargetBottom` and `CTR_gLoadCounts` definitions.
- `:666-672` (InitDriver_CTR, beside the top target) — bottom target:
  `C3D_RenderTargetCreate(240, 320, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8)`
  + `C3D_RenderTargetSetOutput(..., GFX_BOTTOM, GFX_LEFT,
  CTR_DISPLAY_TRANSFER_FLAGS)` — the same transfer flags as the top.
  Failure is non-fatal (bar disabled, top unaffected).
- `:757-768` (InitDriver_CTR) — dedicated bar vertex buffer:
  one-time `linearAlloc(1024 × 44 B ≈ 45 KB)`, then font atlas build.
- `:785-797` (EndDriver_CTR, beside the top target's delete) — bottom
  target delete, font `C3D_TexDelete`, vertex buffer `linearFree`.
- `:187-197` (CTR_BeginFrame) — boot phase: on the first frame only,
  `CTR_DrawBottomLoading("archives", -1, -1, -1)` (label-only, empty bar).
- `:300-620` — the lane BAR block:
  - `CTRBUIVtx` (position f3 / texcoord f4 / colour f4 — identical layout
    to the wrapper's CTRVtx, AttrInfo permutation 0x210).
  - 3×5 mini-font, 45 glyphs (A–Z, 0–9, `/ . - : % ( ) + '`), as 5-row
    string bitmaps; lowercase maps to uppercase (the hook strupr()s too).
  - `CTR_BuildFontTexture` (:418) — 128×32 RGBA8 atlas generated at init,
    following the ORIENT pattern (`CTR_BuildOrientTexture`,
    Gfx_wrapper_CTR.cpp ~:1060-1165): procedural texels → Morton swizzle
    with the wrapper's full row reversal (CTR_SwizzleLevel's convention)
    → `C3D_TexLoadImage` (synchronous CPU memcpy into linear texture
    memory, no GX entries, no frame needed) → flush. Texel bytes are
    A,B,G,R order; atlas texels are all-255 / all-0 so byte order is moot.
  - `CTR_DrawBottomLoading` (:510) — builds the whole bar into the
    dedicated buffer on the CPU (solid range: border/track/per-stage
    fill; glyph range: "SERIOUS SAM" header, stage label verbatim,
    right-aligned `done/total` when valid), flushes its data cache,
    then draws: `C3D_FrameDrawOn(bottom)` → clear → state set explicitly
    (TESTQUAD set: cull none, depth off/GPU_ALWAYS, alpha test off,
    identity MVP + identity texmtx via named C3D_Mtx fields) →
    `C3D_DrawArrays` solid (TEV REPLACE) → `C3D_DrawArrays` glyphs
    (font bound, TEV MODULATE, real alpha blend) →
    **`C3D_FrameDrawOn(CTR_pTarget)` restore**. Books its draws through
    the normal entry points (`CTR_GxBookDraw` + `CTR_GxSubmit`, 3
    submissions total including the clear).
  - Pixel→clip mapping follows ORIENT Q1: the uv-(0,0) vertex sits at the
    smaller clip y, so `cx = px/160-1`, `cy = py/120-1` over the 320×240
    bottom screen. **Hardware-verdict item:** if the bottom photo comes
    back mirrored/flipped, the one-line fix is in `CTR_BUI_EmitQuad`.

### GameMP/LoadingHook.cpp
- `:22-38` — PLATFORM_3DS seam declarations. Deliberately **not**
  `#include <Engine/Graphics/Gfx_CTR.h>`: that header pulls `<3ds.h>`,
  whose `PrintConsole` typedef collides with the `PrintConsole()`
  function declared by EntitiesMP/Common/Common.h in this TU (verified:
  including it fails the compile with exactly that clash). The struct is
  duplicated layout-for-layout with a keep-in-sync comment.
- `:124-157` — in `LoadingHook_t`, immediately after the existing 0.2 s
  REFRESHTIME throttle (so the ~5 pumps/s cap is inherited unchanged),
  the PLATFORM_3DS arm: publishes `phi_fCompleted` +
  `phi_strDescription` (verbatim) into `CTR_gLoadCounts`, calls
  `CTR_DrawBottomLoading(...)` with the struct's counts if valid, then
  presents through the **same** viewport `SwapBuffers()` the existing
  branches use, updates `tvLast`, and returns — bypassing the top-screen
  RenderMap branch and the top-screen bar branch entirely on 3DS.
  Non-3DS paths are byte-identical to pristine.

## Frame-discipline argument

- The bar never calls `C3D_FrameBegin`/`C3D_FrameEnd`. It draws inside
  the frame the loading drawport's lock already opened via
  SetCurrentViewport → CTR_BeginFrame (or opens one via CTR_BeginFrame
  itself if none is open — the backend's own idempotent entry, not a
  private pair). The hook's SwapBuffers → CTR_EndFrame ends and presents
  that one frame, both screens together. This is the exact seam the
  ORIENT probe already uses safely (draw-after-engine-draws, before
  FrameEnd).
- The draw-target restore (`C3D_FrameDrawOn(CTR_pTarget)`) is mandatory
  and present: FrameDrawOn is frame state the engine does **not**
  re-assert per draw, unlike cull/depth/TEV/uniforms/BufInfo, which the
  next engine draw re-emits (CTR_EmitState / CTR_UploadMatrices /
  ctr_DrawElements — the ORIENT probe's verified argument, reused).
- The bar cannot trigger a staging-ring rewind, a `C3D_FrameSync()`, or
  a budget reset: its vertices live in its own one-time linearAlloc
  buffer (never CTR_StageAlloc), its texture is uploaded once at init,
  and `CTR_GxBudgetCheck` is deliberately not called on this path. Total
  GX cost per pump: 1 clear + ≤2 draws.

## Memory cost

- Bottom render target: 240×320×4 (RGBA8 colour) + 240×320×4
  (DEPTH24_STENCIL8) = **614,400 B ≈ 600 KiB**.
- Bar vertex buffer: 1024 verts × 44 B = 45,056 B linear heap (one-time).
- Font atlas: 128×32×4 = 16 KiB VRAM texture + 32 KiB transient malloc
  during init build (freed).

## Convergence write-sites needed (outside this lane's domain)

1. **WorldIO entity counts** — `Engine/World/WorldIO.cpp`, in
   `CWorld::ReadEntities_t`, beside the existing
   `CallProgressHook_t(FLOAT(iEntity)/ctEntities)` markers:
   - "creating entities" loop (SetProgressDescription at WorldIO.cpp:668;
     the loop whose body ends with the CallProgressHook_t after
     `CreateEntity_t`): before the loop write
     `CTR_gLoadCounts.iTotal = ctEntities; CTR_gLoadCounts.iDone = 0;
     CTR_gLoadCounts.bCountsValid = TRUE;` and inside the loop beside the
     hook call write `CTR_gLoadCounts.iDone = iEntity;`. After the loop's
     `CallProgressHook_t(1.0f)`, set `bCountsValid = FALSE` (or let the
     next stage's writer overwrite — but clearing prevents stale counts
     showing under a non-entity stage label).
   - "loading entities" loop (SetProgressDescription at WorldIO.cpp:694;
     body calls `wo_cenAllEntities[iEntity].Read_t(istr)` then the hook):
     same four writes (`iDone = iEntity` beside the existing
     `Sam3DSSetReadEntity(iEntity)` stamp is the natural spot).
   WorldIO.cpp will need the CTR_LoadCounts extern visible — Gfx_CTR.h
   cannot be included there blindly either if the TU has the same
   PrintConsole clash (WorldIO is Engine-side and already includes
   Engine.h; check at convergence — the LoadingHook local-declaration
   pattern is the fallback).
2. **Texture-stage counter** — the "loading world textures" stage
   (WorldIO.cpp:240) has no per-unit loop on this side; its real work
   units are texture uploads. Another lane is adding an upload
   accumulator in `UploadTexture_CTR` (Gfx_wrapper_CTR.cpp). Integration
   point: that accumulator should publish `iDone` (uploads so far) into
   `CTR_gLoadCounts` and WorldIO's texture stage should set `iTotal`
   (texture count) + `bCountsValid` — or, if the total is unknowable
   before the stage runs, leave `bCountsValid` FALSE for that stage and
   the bar honestly shows label + fraction only. This lane did not edit
   the wrapper.
3. **Boot fraction (optional, only if wanted)** — the boot bar is
   label-only by design. A real boot fraction needs the group-file /
   archive-mount loop count from engine startup code (outside this
   domain); the write pattern would be the same struct fields updated
   per archive, plus a `CTR_DrawBottomLoading("archives", frac, done,
   total)` pump from that loop. Do not fake it from elapsed time.

## Verification done in-lane

- Both edited TUs pass `arm-none-eabi-g++ -fsyntax-only` with the
  project's own defines/includes/flags (from
  phase1/build2/engine-build/CMakeFiles/Game.dir/flags.make), zero
  errors. (First attempt caught the PrintConsole clash above — that is
  how the local-declaration seam was chosen.)
- All citro3d/libctru API names used (C3D_DrawArrays, C3D_TexInit,
  GPU_CLAMP_TO_EDGE, GFX_BOTTOM, linearAlloc/linearFree) verified
  against the installed headers in /opt/devkitpro/libctru/include.
- No full build was run (convergence owns the B19 build); no other
  files were touched — Gfx_wrapper_CTR.cpp, Memory.cpp, WorldIO.cpp
  untouched, per domain.
