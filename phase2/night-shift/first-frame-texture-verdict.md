# First-frame texture verdict — Build 17, Hatshepsut in Azahar

**Lane: first-frame verdict, night shift, Dec 4, 2026. READ-ONLY — no source
edited, nothing built, no emulator run.**
Evidence: `azahar-run/evidence-20261204-100534/` (build17.log, shot-2.png),
contrast `evidence-20261204-083922/` (Build 15 menu shot-1.png), CTR wrapper
source `repo/fgs-psvita/Sources/Engine/Graphics/Gfx_wrapper_CTR.cpp` +
`sam_vshader.v.pica`, `phase2/renderer-design.md`,
`night-shift/terrain-texmtx-audit.md`, JK Azahar record
(`~/workspace/jedi-knight-3ds-port/phase2/night-shift-azahar.md`), and the
`.tex` payloads inside `~/workspace/user-data/sam-tfe/1_00c.gro`.

---

## 1. Failure characterisation — constant source × per-face shade

### 1.1 What the log actually establishes (and what it does not)

- WORLDCLIP (first 8 draws after the first `RenderScene`,
  build17.log:1913–1924) binds **tex 87, 96, 94, 97, 95** — five draws with
  *identical* v0 `(43712,32000,11712)` and identical clip values — then
  tex 227 and tex 225, then tex 288 with `texon=0`. All textured world
  draws show `alloc=1 texon=1 dtest=1`. Textures are bound, allocated, and
  texture-mapping is on. This is not an untextured/REPLACE-colour path.
- The first five draws sharing one vertex/clip with five different textures
  is the signature of Serious Engine's **multi-pass brush rendering**:
  `DrawPort_RenderScene.cpp` draws a scene polygon as up to 3 texture
  layers (`spo_aptoTextures[0..2]`, incl. `STXF_BLEND_SHADE` and
  `STXF_REFLECTION` layers) plus a shadow-map pass, sequentially on
  texture unit 0 (renderer-design.md: the engine falls back to multi-pass;
  the CTR wrapper implements exactly one TEV stage — stage 0
  MODULATE texture0 × primary colour, or REPLACE colour — and binds only
  unit 0, `CTR_EmitState`).
- **The log does NOT record the world textures' sizes or contents.** The
  texgen marker is capped at 40 prints (`ctr_GenerateTexture`,
  `ctB7GenLogged<40`) and the F1 upload marker at 200
  (`ctF1Uploads<200`); both caps are exhausted long before RenderScene.
  Tex 87/96/94/97/95/225/227 have no logged size, CRC, or upload line.
  Any claim tonight about "the world textures uploaded correctly" is
  therefore *unproven by this log*, in either direction. No
  `upload dropped`, `level size mismatch`, `canary stomped`, or
  `C3D_TexInit failed` line appears anywhere in build17.log — the upload
  path reported no error it knows how to detect.

### 1.2 Pixel evidence (shot-2.png, measured, not eyeballed)

The Azahar window is 1280×1024; the emulated top screen is the
440×240-ish region around x 430–850, y 240–480. Cropping exactly that
region:

- **18 unique colours in the entire world view.** ~13 of them are the
  purple facets; the rest are black / near-black (the text bars) and
  Azahar UI spill.
- Facet colours (exact RGB, pixel counts): (183,162,209), (173,151,197),
  (197,155,203), (166,138,184), (169,147,190), (179,159,217),
  (204,168,216), (187,165,227), (176,150,211), (183,163,224),
  (184,156,221), (214,179,228)… Purple mean ≈ **(181,156,205)**,
  per-channel σ ≈ 13.
- **Channel ratios are near-constant across facets:** R/G ≈ 1.12–1.27,
  B/G ≈ 1.27–1.42. The facets are one hue family at ~13 different
  brightnesses — i.e. **one source colour multiplied by a per-face shade
  scalar** (the primary/vertex colour, which is exactly what TEV stage 0
  multiplies the texel by). Each facet is a *single exact colour* over
  thousands of pixels: the sampled texel does not vary across a facet.

### 1.3 The source-texture comparison kills the naive collapse theory

Level-0 averages computed from the `.tex` payloads in `1_00c.gro`
(FRMS chunk, RGB(A) texels; parser validated on sizes/headers, treat
individual values as ±few):

- The Egypt/Hatshepsut set is overwhelmingly **warm**: Amon (148,115,42),
  Neith (130,65,36), Ptah (179,160,127), Osiris (188,177,143),
  Pattern11 (144,125,102), Doors03 (156–184, 151–179, 145–173),
  stone/wood/sand averages all with **R ≥ G ≥ B** (R/G up to ~2.8,
  B/G ≈ 0.3–1.0). Texel (0,0) values are likewise browns, greys, black,
  or white — not lavender.
- The shot's hue (B > R > G, B/G ≈ 1.33) matches **no** Egypt texture's
  average and no Egypt texture's (0,0) texel. Across ~800 `.tex` files
  in the .gro, the only lavender average found is
  `Models/ReflectionTextures/Purple01.tex` ≈ (168,156,185) — a
  *reflection/environment* texture, not a brush diffuse texture.

**Verdict on characterisation:** this is **NOT** "each facet ≈ its own
texture's average / texel (0,0)" (per-texture collapse). The averages and
corner texels of the actual level textures are the wrong hue, facet by
facet. It is also **NOT** a literal constant/fog override painted over
everything: the per-face shade variation is real geometry shading, and
the CTR wrapper implements **no fog at all** (grep: no fog code in
`Gfx_wrapper_CTR.cpp` / `Gfx_CTR.cpp`) and only one TEV stage, so there
is no fog colour or second TEV stage in this backend that could supply
a lavender constant.

What remains, and what the pixels prove: **the texture sample itself is
effectively constant — the same lavender texel (or near-identical
texels) for every world surface — and the only variation left in the
pipeline, the primary colour, is what shades the facets.** Two
sub-variants cannot be separated from the screenshot alone:

- **(A) Sampling collapse:** UV/LOD state on the 3D path drives every
  lookup to one point of each texture — but then the constants should
  differ per texture in hue (they don't, §1.3), so this variant survives
  only if the visible frame is dominated by 1–2 textures.
- **(B) Content collapse:** what is actually in GPU texture memory for
  the world textures is (nearly) the same lavender data regardless of
  which texture object is bound — an upload/aliasing failure on the
  load-time upload path.

The black HUD/NETRICSA bars are the same signature in 2D *inside the
world frame*: lines of text rendered as solid black bars = texture
sample constant across each glyph quad. The same font/text path renders
correctly in menu frames (Build 15 shot-1: logo, art, and text all
proper; Build 17 shot-1 boot text shows varied correct colours). So the
corruption is specific to the world frame / world state, not to the
font texture or the 2D path in general.

Excluded by evidence: terrain texmtx (Hatshepsut's `.wld` has no `TRAR`
chunk — terrain-texmtx-audit §2.3 — and the in-tree TerrainRender
already routes through the wrapper); texmtx identity (proven for the
menu draws by TEXMTXLOG, and the ORIENT probe's src/stg corner readback
at build17.log:98–99 shows the swizzle/V-flip behaving exactly as
designed for a boot-uploaded texture); channel permutation (menu
colours are correct through the same A,B,G,R conversion).

---

## 2. Ranked candidate mechanisms (menu 2D correct vs world 3D purple)

### #1 — Load-time texture upload content failure (variant B) — most likely

Menu textures are generated and uploaded at boot, around the first
frame (the upload path even carries a first-frame `C3D_FrameSync`
serialisation, patch 10/F2). World textures are generated and uploaded
**during the LOAD-state read** — hundreds of uploads interleaved with
entity loading (build17.log shows the F1 upload stream running through
the load, incl. the sub-8px `texpad` burst at names 14–40), i.e. under
completely different frame/heap conditions. The wrapper's own comment
states the visibility contract: `C3D_TexLoadImage` is a synchronous CPU
memcpy into **linear memory**, and GPU visibility depends on
`C3D_TexFlush` + the FrameEnd linear-heap flush. A burst of ~250 texture
allocations/uploads with no frame boundary inside the load is exactly
the pattern that could leave Azahar's (or the heap's) view of texture
memory aliased/stale — every C3D_Tex object reading overlapping or
last-written data. One shared lavender buffer would produce precisely
§1.2: same texel everywhere, shade from primary colour.
*For:* explains menu-vs-world split by upload timing alone; explains
cross-texture hue identity; no error lines because the wrapper cannot
detect it (no readback exists for non-ORIENT textures).
*Against:* HUD font textures were boot-uploaded yet render as black
bars in the world frame — upload timing alone doesn't explain that;
it requires the bars to be a separate symptom (e.g. NETRICSA quads
drawn as part of the 3D scene pass, not the menu-style 2D path).

### #2 — Projective / 4-component texcoord mishandling on the scene path (variant A)

The menu path uses plain 2-float texcoords expanded to (s,t,0,1) —
divide exact. `RenderScene` is the first and only path that can feed
**4-component texcoords** (reflection and shadow layers are projective
in SE) through `CTR_abTex4[0]` / `GFXTexCoord4` reinterpretation in
`ctr_DrawElements`, and the shader does a per-vertex projective divide
(`rcp r1.w; mul outtc0, r1, r2`). If the Tex4 flag or stride disagrees
with what RenderScene actually set, s/t/q are read from wrong floats
and a large or near-constant q collapses every fragment's UV to ~one
point — flat facets, texture-independent if the collapse point lands
in a similar region of each texture, with shade still from the primary
colour. WORLDCLIP logs position/clip only — **no world draw's uv or q
has ever been logged**, so this is neither proven nor excluded tonight.
*For:* 3D-only, first-frame-of-3D failure; texmtx for world draws is
likewise unlogged (TEXMTXLOG's 8 prints are all menu draws).
*Against:* base diffuse layers in SE are ordinary 2-float sets; the
flag would have to be wrong for every layer of every polygon, and
§1.3 says a per-texture collapse point should still show per-texture
hues unless the frame is dominated by one texture.

### #3 — A multi-pass SHADE / shadow / reflection pass overwriting instead of modulating

The first five world draws are layered passes over one polygon
(tex 87/96/94/97/95, identical v0). On GL these passes combine via
blend factors (`STXF_BLEND_SHADE`, shadow pass with flat colour,
reflection layer). The CTR backend re-creates all of that with a
single TEV stage (MODULATE or REPLACE) plus `C3D_AlphaBlend` from the
wrapper globals. If one late pass — shadow-map flat shade, or a
reflection layer sampling an env texture — is emitted with REPLACE
semantics or a wrong blend, the visible colour becomes that pass's
near-constant colour × shade, hiding the correct diffuse detail
underneath. It is circumstantially striking that the one lavender
average in the entire data set is a **reflection** texture
(Purple01 ≈ (168,156,185) vs shot mean (181,156,205) — same hue
family, shot brighter, consistent with a shade scalar > Purple01's
mean texel or a different texel of the same texture).
*For:* the identical-v0 five-texture cluster is in the log; hue match
to the reflection set is the only source-side lavender found.
*Against:* facets show clean per-polygon shade steps with no residual
diffuse detail — a mis-blended multiply pass would usually still show
texture variation; and this doesn't explain the black text bars.

**Not candidates:** fog (not implemented in this backend), TEV stage
misconfiguration beyond stage 0 (stages 1–5 are passthrough and the
engine is in multi-pass mode), texmtx (identity where logged; terrain
path not present in this level), texture-unit ≥1 usage (the wrapper
binds unit 0 only; the engine's multi-unit flow is already reduced to
sequential unit-0 passes).

---

## 3. Azahar artifact vs port bug

**Split: ~75% port bug / ~25% Azahar artifact.**

Why not higher for Azahar: the same Azahar build renders the menu
fully textured through the *same* citro3d → PICA → OpenGL presentation
pipeline in the same run, and JK's port renders its world textured in
this same Azahar setup (JK night-shift-azahar.md: world renders,
characters placed, no static corruption) — Azahar's texture sampling
per se works, including for a 3D world. The failure is specific to
*this* port's world path: its load-time upload burst, its projective
scene texcoords, or its multi-pass blend reconstruction — all
port-side code that hardware has never yet verdict-tested.

Why not 100% port: the upload-visibility contract the wrapper relies
on (TexLoadImage into linear memory + TexFlush + FrameEnd heap flush)
is exactly the kind of legal-but-unusual citro3d usage where an
emulator's linear-heap/texture-cache emulation can diverge from real
PICA hardware. Mechanism #1 could be a port pattern that is correct
on hardware and wrong only under Azahar.

**The single cheapest settling observation (rides Nate's Build 17
hardware test):** one phone photo of the real 3DS top screen at the
same moment — Hatshepsut game-on, intro/NETRICSA text on screen.
Sandstone-textured world on hardware ⇒ Azahar artifact (mechanism #1
as an emulator-divergence). Same lavender facets + black bars on
hardware ⇒ port bug, full stop. No log, no settings change, one photo.

---

## 4. Provability and the Build 18 instrumentation line

**No single mechanism is provable from tonight's log alone** — the log
never records a world texture's size, content, UV, or q (§1.1). What
*is* proven from the evidence alone is the characterisation in §1:
constant sampled colour × per-face shade, per-texture-average collapse
and fog/constant-override both excluded.

**Build 18 should carry one instrumentation line** (extend the existing
WORLDCLIP print in `ctr_DrawElements`, same 8-draw budget, no new
subsystem): for each of the first 8 world draws, append

```
uv0=(s,t,r,q of vertex 0, milli) texmtx3=(row 3, milli)
src00=(r,g,b of bound texture's level-0 texel (0,0))
srcCC=(r,g,b of bound texture's level-0 centre texel)
```

with `src00/srcCC` captured once per texture at upload time in
`UploadTexture_CTR` (read from the pre-swizzle linear staging buffer —
the ORIENT corner readback at patch 17 already does exactly this for
tex 1; generalise the two stored texels to every texture, capped
prints at bind). This one line discriminates all three mechanisms in a
single Azahar run:

- uv0/q sane and varying, srcCC = sandstone, screen = lavender ⇒
  sampling/LOD or Azahar presentation (mechanism #1-as-artifact / #2
  excluded) — go to the hardware photo already in flight.
- src00/srcCC already lavender at upload ⇒ content/upload bug
  (mechanism #1-as-port-bug): fix direction is the upload path
  (upload-at-first-bind instead of during state read, or a FrameSync
  after the load-time upload burst), not the shader or TEV.
- q large/constant or uv0 identical across vertices/textures ⇒
  projective collapse (mechanism #2): fix direction is the Tex4
  flag/stride contract between RenderScene and `ctr_DrawElements`.
- srcCC correct, uv sane, but the *last* pass's texture is the
  lavender one ⇒ mechanism #3: fix direction is that pass's blend/TEV
  emission in `CTR_EmitState`.

If a fix must be specced blind before Build 18, the cheapest
speculative change matching mechanism #1 is: **defer world-texture
uploads out of the LOAD-state read — mark textures dirty at load and
upload on first bind inside a frame** (the menu path's proven
conditions). It is a one-seam change at the `SetAsCurrent` → 
`UploadTexture_CTR` boundary. Do not ship it as a diagnosis: it is
indistinguishable from an Azahar workaround until the §3 hardware
photo and the §4 line have spoken.
