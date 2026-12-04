# Sam Build 9 inquest — the discriminator's verdict (Build 10)

Hardware verdict: phase2/hardware-verdict-build9.md. Build 9's
TESTQUAD probe did exactly the job it was built for: one run split
the remaining fault space in half, and the follow-up audits (two,
independent) named the fault. This file is the convergence record;
the fix is patch 16 (phase2/patches/16-build10.md).

## What the photos proved

- **Magenta TESTQUAD: VISIBLE**, a clean solid rectangle — untextured
  submission, the identity MVP, and present at the EndFrame seam all
  work. Everything downstream of the uniforms is exonerated.
- **The black box is the textured TESTQUAD** (Lane A's
  identification, phase2/build10/lane-a-emitstate-audit.md): it
  sampled tex=19, which is the 256×128 font atlas
  `PrintDisplayModeInfo()` renders its text line with (created
  between the modeinfo/console markers; name 20 is its probe twin).
  It was simply the last texture bound on unit 0 at EndFrame. A font
  atlas is mostly (0,0,0,0) texels; MODULATE × white under ONE/ZERO
  blending renders those black and the glyph texels white — the
  photographed black rectangle with a white fragment, stacked
  directly below the magenta quad at the same width under the
  framebuffer tilt, exactly as the probe's clip layout predicts.
  **The textured path works fine — under the probe's identity
  texture matrix.**
- Photo 1's plain green + dark top band is the engine's own
  widescreen letterbox Fill (SeriousSam.cpp), not a viewport fault.

## The root cause (both audits, same answer)

The engine's texture matrix was the **zero matrix** for every draw
since the renderer first ran. `CTR_afTexMtx` is a static array —
zero-initialised — whose only writer is `ctr_SetTextureMatrix`;
the engine's only caller of `gfxSetTextureMatrix` in the tree is
TerrainRender, because on GL the texture matrix defaults to
identity and the engine relies on that default everywhere else.
`CTR_UploadMatrices` uploaded the zeros verbatim; the vertex
shader's projective divide (`rcp((texmtx*tc).w)` = rcp(0)) turned
every textured vertex's UVs into garbage. Untextured draws never
sample and were immune — which is why the visibility split across
Builds 6–9 correlated with texon exactly, why the one surviving
element was the menu batch's single untextured quad, and why every
prior exoneration (matrices, uniforms, TEV bytes, binds, uploads)
kept passing: they were all true, and none of them was the fault.
UNIFLOG read back the MVP only; the texmtx half of the uniform
store was never inspected until TEXMTXLOG (Build 10).

## Lane A's other dispositions (from the audit file)

- **P2 (proven, frame-1 only):** the GX budget force-cycled twice
  during the first frame's upload burst. Frames 6–12 ran clean and
  were still invisible — an artifact, not the cause. Left as-is.
- **PL1 (plausible amplifier):** menu blending SRC_ALPHA/
  INV_SRC_ALPHA vs the probe's ONE/ZERO — with garbage UVs the
  sampled alpha ≈ 0 made fragments vanish instead of merely
  mis-colouring. Correct behaviour once UVs are valid.
- **Exonerated with evidence:** TEV stages 1–5 + TexEnvBuf, bind
  identity/timing, BufInfo/attribute layout, culling, depth
  test/write mask, colour mask, alpha test, early-Z, viewport/
  scissor. Build 8's TEV byte-level exoneration stands.

## Build 10 (patch 16)

Identity-initialise the texture matrices at context creation
(`CTR_InitMatrixState`, called from InitDriver_CTR's reset block);
TEXMTXLOG read-back so the hardware log proves it; TESTQUAD's
textured half now binds through the registry (first allocated
entry) so the probe runs from the first frame a texture exists.
The forced-flat bisect was NOT needed and was not shipped — it
remains the pre-agreed follow-on if TEXMTXLOG reads identity and
the menu still does not appear.
