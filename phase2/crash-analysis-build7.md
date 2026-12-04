# Build 7 analysis — the stable green: everything works except the clip fold

Nate's verdict (Dec 3, 2026): "still a green screen now no flicker i can
still hear the game faintly tho." The Build 7 fixes both HELD on
hardware — zero stale-frame lines in 997 log lines (frame pairing
fixed and hardware-proven), menu audible, frames presenting cleanly.
But the presented frames contain only the green Fill. Two parallel
lanes (Nate's bigger-crew order) worked the inquest.

## Lane B (draws + clip/depth) — ROOT CAUSE, proven by arithmetic

**The menu is hardware-clipped, all of it, by a sign error in the
depth fold in `CTR_UploadMatrices`** (Gfx_wrapper_CTR.cpp). The fold
conflates the inverted *depth-buffer value* at the near plane (1.0)
with the *clip-space coordinate* at the near plane (−1.0).

The chain:
1. Every 2D path in DrawPort.cpp hard-codes vertex z = 0 (PutTexture,
   PutText glyph quads, four-corner Fill).
2. `CDrawPort::SetOrtho` calls `gfxSetOrtho(..., 0.0f, -1.0f, TRUE)`
   — near = 0, far = −1 — and `gfxDepthRange(0,1)`. Textbook glOrtho
   in ctr_SetOrtho gives the z-row [0,0,2,−1], so a z=0 vertex lands
   at GL clip z = −1 (exactly on GL's near plane — the engine intends
   menu quads to be the nearest possible geometry).
3. Build 7's fold: `fA = −(max−min)/2 = −0.5`,
   `fB = 1 − (min+max)/2 = +0.5` → folded z-row [0,0,−1,+1] → the
   z=0 vertex exits at **clip z/w = +1.0**.
4. PICA200's clip volume is **−w ≤ z ≤ 0** (citro3d Mtx_PerspTilt
   maps near → −1, far → 0 — the JK layer's hardware-proven lesson,
   learned there as the identical symptom: perfect logs, stable clear
   colour, zero geometry). +1.0 is outside → clipped. The whole GL
   depth range maps outside except the far plane itself (→ 0,
   borderline).
5. The vertex shader is a straight dp4 chain — no z rescue in-shader.
6. GX clears bypass clipping, depth test, TEV and culling — which is
   why the green Fill is the only thing that has EVER reached the
   screen, in every build since the renderer landed.

The design doc's fold text ("1.0 at the near plane") states the bug
as if it were the intent: 1.0-at-near is the correct *depth-buffer*
value under inverted depth, but the fold feeds the *clip* coordinate.
Both fold constants are exactly sign-flipped from what clip space
needs. Corrected map: GL NDC [−1,+1] → PICA clip [−1,0], i.e.
`fA = +(max−min)/2`, `fB = (min+max)/2 − 1`. The depth-buffer
inversion is real and untouched: flipped compares
(CTR_DepthFuncFlipped) and far clear = 0 operate post-clip and
remain correct once clip z is in [−1,0].

Independently exonerated by Lane B, with evidence:
- **Draw submission**: ctr_DrawElements is a real path — staging ring
  expansion, cache flush, genuine C3D_DrawElements with nonzero
  counts for every logged draw.
- **Bind at draw time**: CTR_SetTexture resolves via CTR_FindTex at
  bind time into CTR_apBoundTex; EmitState binds that same object;
  zero "bind unresolved" lines in Build 7.
- **Depth test**: menu paths call gfxDisableDepthTest/
  gfxDisableDepthWrite before flushing (and would pass anyway against
  the 0-cleared buffer under the flipped funcs).
- **Fill/FillZ ordering**: clears are submitted before the draw burst
  and target disjoint buffers; nothing erases the menu after drawing.
- **TEV/blend/alpha**: MODULATE with PRIMARY_COLOR; no constant- or
  zero-alpha source; alpha test disabled on menu paths; blend factors
  map correctly.
- **Viewport/scissor**: axes swapped consistently with the tilt and
  the 240×400 target; a wrong swap rotates/crops, it cannot blank
  every fragment of every draw.
- **Culling**: SetOrtho sets GFX_NONE → GPU_CULL_NONE for menu draws;
  the tilt matrix [[0,1],[−1,0]] has determinant +1 (proper rotation,
  winding-preserving) for the 3D path too.

Named residual (Lane B suspect #2, *labelled speculation*, not
promoted): the CTR_MtxToC3D named-field copy vs C3D_FVec reversed
storage could in principle scramble the uniform upload; it cannot be
confirmed or cleared from code+log alone, and the CPU-side CLIPLOG
would not detect it. Promotion rule: if Build 8 logs z/w = −1000 and
the screen is still pure green, #2 becomes prime and the next probe
is a hard-coded identity-MVP test draw bypassing CTR_UploadMatrices.

## Lane A (uploads + GX budget) — uploads PROVEN; budget EXONERATED

- **Uploads genuinely succeeded.** Read_t's fix means td_pulFrames is
  non-NULL at upload; the upload path converts, swizzles (with the
  Build 4 size cross-check + canary — neither fired), and loads every
  level. The addendum closed the last caveat from citro3d's own
  source (toolchain tree): our textures are LINEAR memory
  (`onVram=false`), so `C3D_TexLoadImage` is a synchronous CPU memcpy
  — complete before it returns — and `C3D_TexFlush` (called at the end
  of every UploadTexture_CTR) is exactly the cache-coherence step.
  Pixel data was in place and GPU-visible.
- **The budget reset cannot explain the green — mechanistically
  impossible.** There is no DMA for a FrameEnd to lose and no GX
  queue entry for an upload to consume; FrameEnd with flags 0 flushes
  the ENTIRE linear heap, actively pushing texture bytes toward the
  GPU. The two "gx-budget reset at upload-level (gxsub was 20)"
  events in Build 7 are a one-off early-frame split; hundreds of
  clean frames followed, each re-submitting the full menu — still
  green. (And per Lane B, even frame 1's content was clipped, not
  lost.)
- **Correction worth keeping**: the Build 5 budget books each
  TexLoadImage as one GX submission; against this citro3d that
  accounting is factually wrong (an upload costs zero GX entries).
  The counting is harmless conservatism, but the in-loop check could
  split a mip chain across frames for no benefit. Build 8 removes
  the in-loop check (entry check + per-level counting kept).

## Build 8 (patch 14)

1. The z-fold sign fix in CTR_UploadMatrices (both constants), header
   + design-doc corrections. Nothing else in the depth apparatus.
2. CLIPLOG marker in ctr_DrawElements (first 32 draws): bound tex
   name/alloc/on, depth-test + cull state, first vertex raw xyz, and
   clip xyzw + z/w recomputed on CPU with the shipped fold, in
   milli-integers. Build 8 must show z/w = −1000 for menu vertices.
3. Upload-loop budget check removed (Lane A).
4. Identity: banner "SAM3DS BUILD 8 (z-fold clip fix + CLIPLOG)",
   engine log build8.log, Console.cpp first line Build 8, markers
   rebranded B8. Packaging: CTR-P-SAM9, UniqueId 0x53A09, title
   0x00040000053A0900, phase2/build8/packaging/.

## Expected healthy Build 8 signature

- boot.log first line "SAM3DS BUILD 8 (z-fold clip fix + CLIPLOG)".
- CLIPLOG lines (32) with z/w = -1000 (milli) for the menu's z=0
  vertices, x/y inside ±1000, tex names matching the uploads that
  precede the vtx4 draws, alloc=1 texon=1.
- No "gx-budget reset at upload-level" (the site no longer exists);
  no stale-frame lines; no bind unresolved; no upload dropped.
- On screen: THE MENU — background, logo, legible text; DOWN moves
  the selection with beeps; no flicker.
