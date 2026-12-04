# Patch 16 — Build 10: texture-matrix identity default (the green-screen fix)

Executed as in-tree edits (the phase2 pattern: this file +
phase2/work-log.md + the regenerated cumulative fgs-working-tree.patch
are the record). Context: Build 9's TESTQUAD discriminator split the
fault space — magenta visible, menu absent — and pointed at the
engine draws' own state (crash-analysis-build9.md). Two independent
audits (Lane A's field-by-field EmitState audit,
phase2/build10/lane-a-emitstate-audit.md, and the coordinator's
source read) converged on the same proven root cause.

## Root cause (PROVEN, code-cited)

`CTR_afTexMtx` (Gfx_wrapper_CTR.cpp) is a zero-initialised static
that was never identity-initialised. Its only writer is
`ctr_SetTextureMatrix`, and the engine's only caller of
`gfxSetTextureMatrix` in the whole tree is TerrainRender — the
menu/2D path never calls it, because on GL the texture matrix
defaults to identity and the engine relies on that default. The CTR
backend silently substituted zeros for GL's identity default, and
`CTR_UploadMatrices` uploaded the zero matrix for every draw.

The shader finishes the kill (sam_vshader.v.pica): `r1 = texmtx *
intex` = (0,0,0,0), then `outtc = r1.xy * rcp(r1.w)` — undefined
texcoords on every textured vertex. TESTQUAD worked because it
writes a hard-coded identity into the same uniform. The one visible
engine element across Builds 6–9 (the dark, selection-responsive
top-left artifact) is the menu batch's single untextured (texon=0)
draw — it never samples, so it never met the bug. UNIFLOG never
contradicted any of this: it read back the MVP only, never texmtx.

## Changes

1. **Gfx_wrapper_CTR.cpp — `CTR_InitMatrixState()`** (new): loops
   `CTR_MtxIdentity` over all `GFX_MAXTEXUNITS` texture matrices.
   A comment at the `CTR_afTexMtx` declaration records the GL
   identity default, the engine's reliance on it, and the Builds
   3–9 failure mode, so the default can never silently regress.
2. **Gfx_CTR.cpp — InitDriver_CTR** calls `CTR_InitMatrixState()`
   inside its existing state-reset block (the block that already
   establishes the InitContext_OGL defaults for the GFX_* globals),
   before `CTR_bC3DInit = TRUE`. Declared in Gfx_CTR.h.
3. **Gfx_wrapper_CTR.cpp — TEXMTXLOG**: the UNIFLOG read-back block
   in `CTR_UploadMatrices` now also reads the texture matrix back
   from citro3d's uniform store (`CTR_iLocTexMtx`) for the first 8
   uploads. Build 10's hardware log proves the fix iff those rows
   read as identity (1000 on the diagonal); Build 9's would have
   read all zeros.
4. **Gfx_wrapper_CTR.cpp — TESTQUAD registry binding** (Lane B's
   second item): the textured probe's texture source is now the
   bound unit-0 texture if allocated, else the FIRST ALLOCATED
   entry found by scanning the backend registry (`CTR_aTex`)
   explicitly — replacing the Build 9 fallback to texture name 1,
   which does not exist in the first frames (the probe was skipped
   exactly while the menu's first textures were being created, and
   later sampled whatever was bound last — tex=19, the
   PrintDisplayModeInfo font atlas, per Lane A's identification).
   Skip reason strings updated to match reality.
5. **Identity.** Banner "SAM3DS BUILD 10 (texmtx identity fix)",
   engine log build10.log, death capture → build10.log, Console.cpp
   first line "Serious Sam 3DS Build 10", all backend markers
   rebranded B9 → B10 (15 strings). Packaging: CTR-P-SAM11,
   UniqueId 0x53A0B, title 0x00040000053A0B00,
   phase2/build10/packaging/.

## Deliberately NOT in this build

- **The graduated forced-flat bisect** (Lane B step 1/2): not
  needed — Lane A proved the fix, so Build 10 ships the fix, not a
  bisect. The pre-agreed follow-on if Build 10's TEXMTXLOG reads
  identity and the menu STILL does not appear: force the menu draws
  through TESTQUAD's exact minimal state (flat TEV, ONE/ZERO blend)
  in graduated steps.
- **GX budget frame-1 force-cycles** (Lane A finding P2): the
  budget force-cycled twice during Build 9's first-frame upload
  burst (uploads book one submission per mip level). It corrupts
  frame 1 only — frames 6–12 submitted full batches with no resets
  and were still invisible for the texmtx reason — so it is a known
  frame-1 artifact, not the standing cause, and stays as the safety
  net it was designed as.
- **Menu blend state** (Lane A PL1): menu draws blend
  SRC_ALPHA/INV_SRC_ALPHA, TESTQUAD forces ONE/ZERO. Correct GL
  behaviour with valid UVs; it was an amplifier of the texmtx bug
  (garbage UVs sampled alpha ≈ 0), not a cause. Untouched.

## Verification (pre-hardware)

- Clean incremental build (engine-build10.log, EXIT=0).
- ELF verified: 16 "SAM3DS B10" strings, TEXMTXLOG + BUILD 10
  banner present, ZERO "SAM3DS B9"/"build9" strings. ELF preserved
  as phase2/runs/ssam-tfe-BUILD10.elf (12,388,556 B).
- CIA verified in-file: title LE+BE 0x00040000053A0B00 present,
  CTR-P-SAM11 present, SAM10 + old title absent.
- Healthy-log signature is on the test card (TEXMTXLOG identity
  rows are the hardware proof of this fix).
