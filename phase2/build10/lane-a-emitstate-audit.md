# Lane A — Build 10 EmitState audit: CTR_EmitState vs CTR_TestQuad, field by field

Read-only audit, Dec 3, 2026. Sources: `Gfx_wrapper_CTR.cpp` (1265 lines),
`Gfx_CTR.cpp`, `Gfx_CTR.h`, `sam_vshader.v.pica`, Build 9 hardware log
(`build9-b141ae00.log`), `crash-analysis-build8.md`, patch 15 spec,
`hardware-verdict-build9.md`.

**Headline: the Build 8 "TEV exonerated" verdict survives — stage-0 TEV
programming in `CTR_EmitState` is byte-identical to the probe's. The
divergence that kills every textured engine draw is one level up, in a
uniform Build 8's Lane A never audited because UNIFLOG only read the MVP
back: the texture matrix. Engine draws upload an all-zero texmtx;
TESTQUAD uploads identity. In the vertex shader that turns every
texcoord into 0 × rcp(0).**

---

## PROVEN divergences

### P1 — PRIME SUSPECT: texmtx is an all-zero matrix for every engine draw

- `CTR_afTexMtx` is a plain static array, **zero-initialised and never
  identity-initialised**: `Gfx_wrapper_CTR.cpp:54`
  (`static FLOAT CTR_afTexMtx[GFX_MAXTEXUNITS][16];`). No code anywhere
  calls `CTR_MtxIdentity` on it at startup; `InitDriver_CTR`
  (`Gfx_CTR.cpp`) resets many `GFX_*` globals but never touches it.
- The only writer is `ctr_SetTextureMatrix` (`Gfx_wrapper_CTR.cpp:375-379`),
  reached via `gfxSetTextureMatrix`. A tree-wide search shows the
  engine's only caller of that pointer is **TerrainRender**
  (`Engine/Terrain/TerrainRender.cpp:1040,1103`). The menu / DrawPort 2D
  path **never calls it** — on GL it doesn't need to, because GL's
  texture matrix defaults to identity. The CTR backend silently
  substitutes a zero matrix for GL's identity default.
- `CTR_UploadMatrices` uploads that zero matrix to the shader on every
  engine draw: `Gfx_wrapper_CTR.cpp:143-144`.
- TESTQUAD, by contrast, writes a hard-coded **identity** matrix into
  the same uniform: `Gfx_wrapper_CTR.cpp:856`
  (`C3D_FVUnifMtx4x4( GPU_VERTEX_SHADER, CTR_iLocTexMtx, &mtxIdent)`).
- Kill mechanism, from the shader itself (`sam_vshader.v.pica`, main):
  `r1 = texmtx * intex` → with a zero texmtx, `r1 = (0,0,0,0)`;
  then `rcp r2.x, r1.w` computes rcp(0), and
  `outtc0.x/y = r1.x/y * r2.x` = 0 × rcp(0) — undefined/NaN texcoords
  on every vertex of every textured draw. The fragment stage samples
  garbage coordinates; combined with the menu's SRC_ALPHA blending
  (see PL1) the sampled alpha is routinely 0 and the fragment
  contributes nothing.
- This predicts the exact Build 8/9 symptom split, which Build 8's
  Lane A already observed but attributed generically to "the textured
  fragment path": **visibility correlates with texon, nothing else.**
  The one visible engine element (Build 8's dark smudge) is the single
  `texon=0` draw (CLIPLOG `tex=13 texon=0`, a REPLACE/PRIMARY_COLOR
  quad — it never samples, so its texcoords are irrelevant). The
  magenta TESTQUAD is likewise untextured. Every textured draw —
  fullscreen background (tex=1), menu strips (tex=3/5/7/9/11), font
  glyphs (tex=13/15) — goes through the zero texmtx and dies.
- UNIFLOG cannot contradict this: it reads back only the MVP
  (`Gfx_wrapper_CTR.cpp`, UNIFLOG block in `CTR_UploadMatrices`), never
  the texmtx. The MVP agreement UNIFLOG proved is real and beside the
  point.

**Exact fix:** make the backend's texture matrices start at identity,
matching the GL default the engine assumes. In `Gfx_wrapper_CTR.cpp`,
identity-initialise all units once at backend start — e.g. add to
`CTR_UploadMatrices`' first call (or a small `CTR_InitTexMatrices()`
invoked from `InitDriver_CTR` via the `Gfx_CTR.h` seam):

```cpp
for( INDEX iUnit=0; iUnit<GFX_MAXTEXUNITS; iUnit++)
  CTR_MtxIdentity( CTR_afTexMtx[iUnit]);
```

One-time, ~4 lines. No other change needed: `ctr_SetTextureMatrix`
already writes identity when passed NULL, so any future engine call
behaves correctly once the initial state is right. (Worth also adding
texmtx rows to UNIFLOG for one build to watch it land.)

### P2 — GX budget force-cycle splits frame 1's menu batch across presented sub-frames (real, but frame-1 only)

- `ctr_DrawElements` calls `CTR_GxBudgetCheck("draw")` before submitting
  (`Gfx_wrapper_CTR.cpp:744`); the budget is 20 submissions
  (`Gfx_CTR.cpp:94,168-171`) and a breach does
  `C3D_FrameEnd(0)` + reopen **without clear** — i.e. it *presents* the
  partial frame and starts a new citro3d frame mid-engine-frame.
- Uploads book 1 submission **per mip level** (`CTR_GxSubmit(1)` in the
  `UploadTexture_CTR` level loop), so frame 1's upload burst
  (5 textures × lv4–lv6 in the menu batch) burns the budget fast. The
  Build 9 log shows it firing twice inside the first menu frame
  (`gx-budget reset at draw (gxsub was 23)`, then `was 20`), both
  *before* `menu-out`.
- Consequence: in frame 1 the menu batch is presented in pieces and
  only the post-reset tail + TESTQUADs occupy the final presented
  frame. This is a genuine EmitState-path-only divergence (TESTQUAD
  runs at EndFrame, after the last reset).
- **Scope limit:** frames 6–12 of the same log submit the full menu
  batch with *no* budget resets (no uploads left; heartbeat shows
  `gxsub=7`) and the menu is still absent in the photos. P2 corrupts
  frame 1; it cannot be the standing cause. Fix after P1 (raise the
  budget, stop booking linear-memory uploads as GX submissions — the
  Build 8 audit already established TexLoadImage is a CPU memcpy with
  zero queue entries — or move the check out of the draw path).

---

## PLAUSIBLE (contributing / unproven)

### PL1 — Blend mode: menu draws emit SRC_ALPHA / INV_SRC_ALPHA; TESTQUAD forces ONE/ZERO (amplifier, not root)

- `CTR_EmitState` (`Gfx_wrapper_CTR.cpp:620-627`): if `GFX_bBlending`,
  it emits `C3D_AlphaBlend(ADD, ADD, eSrc, eDst, eSrc, eDst)` from
  `GFX_eBlendSrc/Dst`; only the blending-off branch matches TESTQUAD's
  `GPU_ONE/GPU_ZERO` (`Gfx_wrapper_CTR.cpp:869`).
- What the globals hold during menu rendering: DrawPort's textured
  helpers call `gfxEnableBlend()` + `gfxBlendFunc(GFX_SRC_ALPHA,
  GFX_INV_SRC_ALPHA)` pervasively (`Engine/Graphics/DrawPort.cpp:457-458`
  and ~10 sibling sites: 526, 569, 658, 700, 878, 1191, …). So menu
  text/rect draws run with blending **on**, SRC_ALPHA/INV_SRC_ALPHA.
- On GL that state is correct and intended — with valid UVs the sampled
  alpha is the glyph/picture alpha and everything shows. With P1's
  undefined texcoords, sampled alpha is garbage/often 0, and
  SRC_ALPHA scaling zeroes the RGB contribution: P1 makes the sample
  wrong, PL1 makes wrong-alpha mean *invisible* instead of *wrong
  colour*. Fixing P1 should make PL1 moot; if a forced-flat bisect is
  run, note it also bypasses this (REPLACE TEV still honours blend —
  a flat bisect should additionally force ONE/ZERO to fully isolate).

### PL2 — Constant colour alpha is an unlogged data gap (unchanged from Build 8)

Draws without a colour array use `CTR_afConstColor`
(set by `ctr_SetConstantColor`). Nothing logs it per draw. Build 8
verified the COLOR→float alpha extraction is correct, and the visible
untextured smudge shares this path, so a global alpha-0 is structurally
excluded; a per-draw alpha anomaly on specific menu draws remains
formally open but has no supporting evidence. Low priority.

### PL3 — TEV scale on modulation == 2

`CTR_EmitState` adds `C3D_TexEnvScale(RGB, 2)` when
`GFX_iTexModulation[0]==2` (`Gfx_wrapper_CTR.cpp:638`); TESTQUAD never
scales. Init default is 1 (`Gfx_CTR.cpp`, InitDriver state reset) and
nothing in the menu path is known to set 2. Even if set, a 2× RGB
scale brightens, never hides. Not a suspect; listed for completeness.

---

## tex=19 identification

Log sequence (Build 9 log, frame 1): after `F1 menu-out` comes
`F1 modeinfo`, then `texgen name=19` / `name=20`, then
`upload 256x128 lv5`, then one draw `vtx96 idx144` with
`CLIPLOG tex=19 … v0=(20000,204000,0)`.

- The marker brackets `PrintDisplayModeInfo()` in
  `SeriousSam/SeriousSam.cpp:1049-1055` (modeinfo → console). So tex=19
  is the texture created lazily **by PrintDisplayModeInfo** — in
  practice the small font atlas that call renders its display-mode
  text line with (256×128 is a classic SE font-atlas size; 96 verts =
  24 glyph quads = one short text string, drawn once, immediately
  after creation). Name 20 is its probe twin (the generate/probe pair
  pattern seen for every texture: odd = real, even = probe).
- It is **not** the menu background, logo, or main menu font (those are
  tex=1…17, created inside DoMenu). It is the last texture bound on
  unit 0 at end-of-frame, which is why TESTQUAD's
  `CTR_apBoundTex[0]` fallback picked it up from frame 6 onward
  (`TESTQUAD drawn (… textured tex=19)`).

**Does the black-box-with-white-fragment match the textured TESTQUAD
sampling tex=19? Yes — plausibly and specifically.** A font atlas is
mostly transparent texels; this backend stores/uploads them as
(0,0,0,0). TESTQUAD's textured branch uses MODULATE with a white
primary colour and blend ONE/ZERO (`Gfx_wrapper_CTR.cpp:887-889,869`),
so alpha is ignored and transparent texels render **black**, glyph
texels render **white** — a black rectangle bearing white glyph
fragments is exactly what a full-quad stretch of a font atlas looks
like. Position also fits: the textured quad sits at clip
x ∈ [−0.8,−0.1] vs the magenta quad's x ∈ [0.1,0.8] (same y range) —
clip-x neighbours; under the framebuffer tilt (x′=y, y′=−x) equal-y /
adjacent-x quads stack **vertically** on the physical screen, which is
where the photo puts the black box: directly below the magenta one, same
width. Confidence: PLAUSIBLE-strong. It also double-confirms the probe
result: with identity texmtx the textured path *works* — sampling,
bind, upload and TEV all deliver recognisable content.

---

## EXONERATED (field-by-field, EmitState vs TestQuad)

- **TEV stage 0 configuration.** Identical calls in both paths:
  textured = `TexEnvSrc(Both, TEXTURE0, PRIMARY_COLOR, PRIMARY_COLOR)`
  + `TexEnvFunc(Both, MODULATE)` (EmitState `Gfx_wrapper_CTR.cpp:636-637`;
  probe `:888-889`); untextured = REPLACE on PRIMARY_COLOR
  (EmitState `:640-641`; probe `:891-892`). Build 8's byte-level
  exoneration stands.
- **TEV stages 1–5.** Programmed once at init to REPLACE(PREVIOUS)
  passthrough (`Gfx_CTR.cpp:297-302`); neither EmitState nor the probe
  re-emits them, so both paths inherit identical state.
- **C3D_TexEnvBuf / TEV buffer.** No `C3D_TexEnvBuf*` call exists
  anywhere in the backend, and no TEV stage sources `GPU_TEV_BUFFER`;
  buffer state is inert for both paths.
- **Texture bind at draw time.** EmitState binds exactly the object
  CLIPLOG reports — both read `CTR_apBoundTex[0]` inside the same
  `ctr_DrawElements` call (bind at `Gfx_wrapper_CTR.cpp:635`, CLIPLOG
  reads the same pointer). Bind precedes `C3D_DrawElements` in the same
  call and citro3d latches state at draw; the probe binds the same way
  (`:887`). Stale bind on untextured draws is inert (REPLACE never
  samples). Bind timing/identity: clean.
- **Vertex format / BufInfo.** Byte-identical submission setup:
  `BufInfo_Add(pBuf, stage, sizeof(CTRVtx), 3, 0x210)` in both
  `ctr_DrawElements` (`:705`) and `CTR_TestQuadDraw` (`:898`); same
  staging struct, same AttrInfo loaders set once at init
  (`Gfx_CTR.cpp`, InitDriver). The engine path does **not** disable any
  attribute the probe uses, nor enable one the probe lacks — the
  difference is not in the attributes, it is in the texmtx uniform
  applied to them (P1). (Engine fallback texcoords when no array is
  set are (0,0,0,1) — same as the magenta quad's — and harmless.)
- **Culling.** CLIPLOG's `cull=61` is `GFX_NONE` (enum values 61/62/63
  in `Gfx_wrapper.h:49-51`), so EmitState emits `GPU_CULL_NONE`
  (`Gfx_wrapper_CTR.cpp:598-605`) — identical to the probe's explicit
  `GPU_CULL_NONE` (`:865`).
- **Depth test / write mask for the 2D path.** Every CLIPLOG menu draw
  has `dtest=0`; EmitState therefore calls
  `C3D_DepthTest(false, …, colour-mask-only)` (`:614` — depth-write bit
  requires test && write), functionally identical to the probe's
  `C3D_DepthTest(false, GPU_ALWAYS, RGBA)` (`:866-867`). The flipped
  depth-func table is unreachable while the test is disabled.
- **Colour mask.** `_ulCurrentColorMask` defaults to all four channels
  (`Gfx_wrapper.cpp:80`) and EmitState maps it to
  WRITE_RED|GREEN|BLUE|ALPHA (`Gfx_wrapper_CTR.cpp:608-613`) — same
  effective mask the probe hard-codes. No menu call re-masks.
- **Alpha test.** EmitState emits `AlphaTest(true, GEQUAL, 128)` only
  if `GFX_bAlphaTest` (`:617-618`). Tree search: `gfxEnableAlphaTest`
  callers are particles / scene rendering / shader path only — none in
  the menu or DrawPort 2D path — and InitDriver defaults it FALSE. For
  menu draws EmitState emits the probe's exact setting
  (`false, ALWAYS, 0`). (Caveat: the flag is not in CLIPLOG; this is a
  code-traced exoneration, not a logged one.)
- **Early-Z / fragment ops.** Neither path calls `C3D_EarlyDepthTest`,
  `C3D_FragOpMode`, or any frag-op setter (grep: none in the backend);
  both inherit citro3d's init defaults, and Build 8 already showed
  `C3D_Init` itself sets FragOpMode(GL). Shared state cannot explain a
  split where the probe renders and engine draws don't.
- **Viewport / scissor.** Neither EmitState nor the probe touches them;
  both inherit the rect set by `LockDrawPort`'s CTR arm
  (`GfxLibrary.cpp:1616-1617`, viewport + scissor from the drawport
  scissor rect, axes swapped for the tilt). The probe — drawn at
  EndFrame under the *same* inherited viewport/scissor — lands at its
  specified size and position, which hardware-proves that state for
  the frame. The dark band at the top of photo 1 is not a viewport
  fault: it is the engine's own widescreen letterbox — after the
  console render, `SeriousSam.cpp` (~:1063-1072) Fills black bars on
  the normal drawport when the wide drawport is active. Expected
  behaviour, present on GL too.

## Side observation (not a state divergence)

From endframe 14 onward the Build 9 log shows `menu-in`/`menu-out`
with **zero** engine draws at all — the menu stops submitting, so the
photos necessarily capture the frames ≤12 window. Worth a look from
the engine side (why DoMenu goes quiet), but it is upstream of every
state question above and does not affect the P1 verdict for the frames
that do draw.

## Bottom line

1. **P1 (PROVEN, prime): zero texmtx uploaded for all engine draws** —
  identity-init `CTR_afTexMtx`. This alone explains textured-invisible
  + untextured-visible, in both Build 8 and Build 9.
2. P2 (PROVEN, frame-1 only): GX budget force-cycle presents partial
  frames during the upload burst.
3. PL1 (PLAUSIBLE amplifier): SRC_ALPHA blending turns P1's garbage
  alpha into invisibility rather than wrong colours.
4. Everything else on the checklist — TEV 0–5, TexEnvBuf, bind, BufInfo,
  cull, depth, colour mask, alpha test, early-z/frag-op, viewport,
  scissor — is identical between the two paths or proven by the probe.
