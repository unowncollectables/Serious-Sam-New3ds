# Patch 15 — Build 9: TESTQUAD identity-MVP probe + UNIFLOG

Executed as in-tree edits (the phase2 pattern: this file +
phase2/work-log.md + the regenerated cumulative fgs-working-tree.patch
are the record). Context: Build 8 fixed the z-fold and its CLIPLOG
proved the CPU-side clip math correct (z/w = −1000 for the menu's
z=0 vertices), yet on hardware the menu screen is the green Fill +
one small dark state-responsive artifact top-left. The agreed
discriminator (promotion rule) is a hard-coded identity-MVP test
draw that bypasses everything upstream of the GPU. A parallel Lane A
audits the uniform path; this lane builds the probe regardless.

## The seam (and why)

The probe must run AFTER all engine draws of the frame have been
submitted. A hook at the end of `ctr_DrawElements` cannot guarantee
that (the next engine draw would overwrite its uniforms/BufInfo —
both are per-draw state). The seam is **`CTR_EndFrame` in
Gfx_CTR.cpp, called from SwapBuffers after all draws, invoking the
new `CTR_TestQuad()` (defined in Gfx_wrapper_CTR.cpp, where the
staging ring and texture table live) BEFORE `C3D_FrameEnd(0)`**.

## Changes

1. **Gfx_wrapper_CTR.cpp — CTR_TestQuad() + CTR_TestQuadDraw()**
   (declared in Gfx_CTR.h). Runs once per frame for the first 120
   frames. Fully self-contained — saves nothing, sets everything it
   depends on, per quad:
   - TEV stage 0: REPLACE on GPU_PRIMARY_COLOR (untextured quad) or
     MODULATE TEXTURE0 × PRIMARY_COLOR with `C3D_TexBind` (textured).
   - Blending fixed `AlphaBlend(GPU_ONE, GPU_ZERO)`, alpha test off,
     depth test off (write mask = colour only), cull none.
   - IDENTITY matrix written directly into BOTH the MVP and texmtx
     uniforms via `C3D_FVUnifMtx4x4`, built as a `C3D_Mtx` with named
     fields (unit rows). Vertices are given directly in PICA clip
     convention (x,y ∈ [−1,1], z = −0.5 — mid-range of PICA clip
     z ∈ [−1,0], w=1).
   - Quad 1 (untextured): clip x ∈ [0.1, 0.8], y ∈ [−0.3, 0.4] —
     centre-right, clearly distinct from the top-left artifact —
     colour bright MAGENTA (1,0,1,1) via the colour attribute,
     texcoords zero.
   - Quad 2 (textured): clip x ∈ [−0.8, −0.1], y ∈ [−0.3, 0.4],
     full 0..1 texcoords, white primary colour. Texture source: the
     texture bound on unit 0 at end-of-frame (`CTR_apBoundTex[0]`
     if allocated), else texture name 1's object via `CTR_FindTex`.
     If neither resolves to an allocated object, the quad is skipped
     and the log line says why.
   - Vertices/indices staged through the same `CTR_StageAlloc` ring +
     `BufInfo_Add` path as normal draws (that path is part of what
     is being tested); submitted with
     `C3D_DrawElements(GPU_TRIANGLES, 6, C3D_UNSIGNED_SHORT, …)`;
     booked via `CTR_GxSubmit(1)`.
   - Log, first 10 frames only:
     `SAM3DS B9 TESTQUAD drawn (magenta untextured + textured tex=N)`
     or `… + textured-skipped: <reason>`.
   - **No restore, verified safe**: every state item the probe
     touches is re-emitted by the next engine draw —
     `CTR_EmitState()` re-issues cull face, depth test + write mask,
     alpha test, alpha blend and TEV stage 0; `CTR_UploadMatrices()`
     re-writes both uniforms; `ctr_DrawElements` re-inits BufInfo.
     The single non-re-emitted item is the texture *bind* on an
     untextured draw (CTR_EmitState only binds when textured) — but
     an untextured draw's TEV is REPLACE on GPU_PRIMARY_COLOR, which
     never samples texture 0, so the probe's bind is inert there;
     a textured draw rebinds its own texture. Nothing else needed
     restoring, so nothing is restored.
2. **Gfx_wrapper_CTR.cpp — UNIFLOG in CTR_UploadMatrices.** For the
   first 8 uploads, after the two FVUnif calls, the MVP's four rows
   are read back from citro3d's uniform store
   (`extern C3D_FVec C3D_FVUnif[2][96]`, `<c3d/uniforms.h>`, at
   `C3D_FVUnif[GPU_VERTEX_SHADER][CTR_iLocMVP .. +3]`) and logged via
   NAMED FVec fields as milli-integers:
   `SAM3DS B9 UNIFLOG mvp[0]=(x,y,z,w) …`. This is what citro3d will
   flush at the next draw — comparable 1:1 against CLIPLOG's CPU
   fold for the same draw. CLIPLOG kept, rebranded B9.
3. **Gfx_CTR.cpp — CTR_EndFrame** calls `CTR_TestQuad()` before
   `C3D_FrameEnd(0)` (comment records the seam reasoning).
4. **Identity.** Banner "SAM3DS BUILD 9 (TESTQUAD probe + UNIFLOG)",
   engine log build9.log, death capture → build9.log, Console.cpp
   first line "Serious Sam 3DS Build 9", all backend markers
   rebranded B8 → B9 (CLIPLOG, texgen, upload dropped, bind
   unresolved, beginframe-false, gx-budget, endframe, swap skipped,
   menus started, canvas). Packaging: CTR-P-SAM10, UniqueId 0x53A0A,
   title 0x00040000053A0A00, phase2/build9/packaging/.

## What each outcome proves

- **Magenta present + menu still absent** → the fault is in the
  uniform/matrix *content* path: identity reaches the screen, the
  engine's folded MVP does not (cross-check UNIFLOG vs CLIPLOG).
- **Magenta absent too** → the fault is downstream of the uniforms
  entirely: draw submission, TEV, framebuffer/present — the probe
  shares only those with the engine path.
- **Magenta present but misplaced** (wrong quadrant / rotated /
  mirrored) → the tilt/viewport convention is wrong: clip (x,y)
  does not map to the physical screen the way the fold assumes.
- **Textured quad placed but garbage** → geometry + uniforms +
  submission all work; the texture *data* path (swizzle / upload /
  bind) is the broken link.
- **Textured quad shows recognisable menu art** → textures are fine
  too, and suspicion collapses back onto the engine draws' own
  state/matrices.

Healthy Build 9 log signature: TESTQUAD lines ×10, UNIFLOG ×8,
CLIPLOG z/w = −1000, zero "upload dropped", zero "bind unresolved".
