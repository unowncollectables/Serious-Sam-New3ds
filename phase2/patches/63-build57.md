# Patch 63 · Build 57 (v1.57.0): busy-fight model detail, stutter line

Claude, Dec 19. Source only, not compiled.

## What 1.56.0's hardware log showed

Nate's 1.56.0 run (`build56-dotqa0.log`, 5,322 lines, loaded a save and
played into Alley of Sphinxes): loading perfect, "running goodish". The
300-frame PHASE / PHASE2 / RSPLIT lines give:

| | quiet play | big fights |
|---|---|---|
| mean frame | 10-16 ms | 28-46 ms |
| p95 / p99 | 15-24 / 20-35 ms | 40-56 / 50-68 ms |
| renderer total (RSPLIT all) | 3-8 ms | 15-31 ms |
| models (RSPLIT) | 0.2-3 ms | 10-25 ms |
| visibility (RSPLIT vis) | 2-3 ms | 2.5-6 ms |
| game logic (PHASE tick / 300) | 0.2-0.5 ms | 1-3.8 ms |
| GPU draw time | 4-6 ms | 4-8 ms |

The GPU is never the limit. The slow spots are CPU model drawing: every
model's vertices are unpacked and lerped on the CPU each frame
(RenderModel_View.cpp UnpackFrame), so the cost follows the vertex count
of the mip each enemy draws with. B49 had put model LOD back to stock
(mdl_fLODMul 1.0, from B46's 2.0) for full-detail enemies everywhere.

## The change

- **Render.cpp:** `Sam3DSAdaptLOD` measures this frame's model time
  (the RSPLIT models accumulator), smooths it over ~8 frames and turns
  it into a mip bias: 0 below 4 ms, up to `sam3ds_fAdaptiveLODMax` at
  10 ms, moving at most 0.02 a frame. The bias is published in
  `sam3ds_fModelMipBias` only while the main view (`re_iIndex==0`, not
  shadows) renders, and cleared at the end of `CRenderer::Render`.
  New line every 300 frames: `SAM3DS B57 LODBIAS`.
- **Model.cpp `CModelObject::GetMipModel`:** adds the bias to the mip
  factor before choosing the mip. `IsModelVisible` (the disappear test)
  is untouched, so nothing vanishes earlier; weapons render outside
  `CRenderer::Render` and see 0.
- **SeriousSam.cpp `Sam3DSApplyVideoPreset`:** sets the cap on every
  call (applied or kept): Speed 2.0, Normal 1.5, Quality 0 (off),
  Custom 1.5. Logs `SAM3DS B57 MODELDETAIL busy-fight cap=`.
- **Gfx_CTR.cpp:** `SAM3DS B57 SLOW` line for single slow frames
  (>= 45 ms and >= 2x the recent average, max one per 2 s, 400 per
  run, frames over 1.5 s skipped), with that frame's share of the PHASE
  buckets plus the last render and model times. Synchronous CPrintF as
  the 300-frame lines use; the B53 background writer stays out.

Untouched: everything on the load path (Memory, Texture, Stream, Unzip,
ParallelPreload, WorldIO, World, Network, SessionState).
`build57/Sources` is the complete overlay set, like build56.

## Not known yet

How much the lower mips save depends on the models' mip vertex counts,
which aren't in the repo (game data). The LODBIAS `lowered=` count and
the RSPLIT `models=` value in Ghost's Azahar run and Nate's hardware log
will show it. The steady ~5 ms "untraced" share of every frame (outside
the traced phases) is the next thing to split; the SLOW lines' `other`
field will show whether it is behind the stutters.
