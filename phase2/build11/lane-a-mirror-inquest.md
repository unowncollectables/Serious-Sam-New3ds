# Lane A — Build 11 mirror inquest: the per-texture horizontal flip

Read-only audit, Dec 4, 2026. Sources: `Gfx_wrapper_CTR.cpp` (1312 lines),
`Gfx_CTR.cpp`, `Gfx_wrapper.cpp`, `Gfx_OpenGL_Textures.cpp`, `DrawPort.cpp`,
`Font.cpp`, `Texture.cpp`, `ImageInfo.cpp`, `Vertex.h`, `sam_vshader.v.pica` +
`sam_vshader_data.h`, JK reference (`jedi-knight-3ds-port/phase2/gl-layer/src/
gl_texture.c`, `gl_core.c`, `shader/vshader.pica`), citro3d source
(`research_notes/serious-sam-deep/downloads/citro3d/source/{texture,buffers,
attribs}.c`), Nate's two Build 10 photos, `hardware-verdict-build10.md`,
`patches/16-build10.md`, `renderer-design.md`.

**Headline: no single code defect that produces a pure s-axis flip is
provable from the armchair — every Sam-specific link in the sampling path
audits clean, several of them now empirically, not just by reading. Exactly
one real convention gap between this backend and the hardware is proven
(the PICA tiled-layout row order, §3), but it acts on the t axis, which
contradicts the dominant horizontal-mirror reading of the photos. The
photo discriminator (§5) says the flip acts per sampled element with
element order preserved — i.e. inside the sampling of each quad/atlas
cell, not as a global UV remap. Build 11 should therefore ship (i) the
one proven fix (§3, it is needed regardless of the s mystery), and
(ii) the ORIENT probe (§6), which discriminates every remaining axis/path
combination in ONE hardware run, with ORIENTLOG (§7) so the log — not
just the photo — proves the orientation state in numbers.**

---

## 1. What is NOT the cause (audited this pass, with citations)

### 1a. JK diff — upload, swizzle, bind, params (task suspect (a))

JK's `swizzleLevel` (`gl_texture.c`) and Sam's `CTR_SwizzleLevel`
(`Gfx_wrapper_CTR.cpp:793-818`) are **functionally identical**: tiles
iterated row-major (`ty` outer, `tx` inner in JK; linear `t` with
`tx = t % ctTilesX`, `ty = t / ctTilesX` in Sam — same order), texels
within a tile placed by the same Morton formula
(`((x&1)<<0)|((y&1)<<1)|((x&2)<<1)|((y&2)<<2)|((x&4)<<2)|((y&4)<<3)` —
verified bit-for-bit against Citra/Azahar's `tileOrder[64]` table:
memory 2 ↔ texel (0,1), memory 4 ↔ (2,0), memory 8 ↔ (0,2) in both).
JK's `mortonIndex` is character-identical to `CTR_MortonIndex`
(`Gfx_wrapper_CTR.cpp:784-788`).

- **Byte order**: JK converts to R,G,B,A linear and swizzles; Sam
  converts to A,B,G,R while building its linear buffer
  (`Gfx_wrapper_CTR.cpp`, upload conversion loop: `pubDst[0]=pubPx[3]`
  (A), `[1]=pubPx[2]` (B), `[2]=pubPx[1]` (G), `[3]=pubPx[0]` (R)).
  A channel permutation cannot mirror an image; colours in the photos
  are correct (yellow logo, green text), so this is doubly excluded.
- **Wrap defaults**: JK defaults `GL_REPEAT/GL_REPEAT`, applied via
  `texApplyParams` (with a real `GPU_MIRRORED_REPEAT` mapping only when
  the app asks for it). Sam defaults `GPU_REPEAT/GPU_REPEAT` at alloc
  (`UploadTexture_CTR`, `C3D_TexSetWrap(&ptx->tex, GPU_REPEAT,
  GPU_REPEAT)`) and `MimicTexParams_CTR` maps only
  `GFX_REPEAT → GPU_REPEAT`, else `GPU_CLAMP_TO_EDGE` — **no code path
  in the CTR backend can emit `GPU_MIRRORED_REPEAT`** (grep-verified:
  the token appears nowhere in `Gfx_wrapper_CTR.cpp` / `Gfx_CTR.cpp`).
  Task suspect (c)'s wrap hypothesis is dead on this evidence alone;
  §4 buries it properly.
- **Bind/TEV**: both bind via `C3D_TexBind(0, …)` and program stage 0
  as MODULATE(TEXTURE0, PRIMARY) / REPLACE when untextured. Sam's
  `CTR_EmitState` matches JK's `tevStage` GL_MODULATE case.
- **TexLoadImage**: citro3d source (`texture.c:112-120`) — for linear
  textures it is a plain `memcpy(out, data, size)`. No hidden flip,
  no GX texture-copy flags. Whatever we stage is what the GPU holds.
- **AttrInfo/BufInfo**: citro3d `attribs.c:11-24` builds the shader
  permutation as `regId << (id*4)` per loader in add order — Sam's
  loaders (0:pos3, 1:tex4, 2:col4, `Gfx_CTR.cpp:290-294`) yield
  0x210, exactly the constant Sam passes to `BufInfo_Add`
  (`ctr_DrawElements`), and JK's four loaders yield its 0x3210 the
  same way. The two permutations are different registers (shader-input
  vs buffer layout) that happen to share the encoding; both are
  correct, and Build 9's textured TESTQUAD sampled a coherent
  font-atlas fragment through the same 0x210 path, which a permutation
  error would have scrambled, not mirrored.

### 1b. The compiled shader is not stale (new check this pass)

`sam_vshader_data.h` is a hand-embedded picasso output ("regenerate
with picasso … and re-embed the .shbin bytes"). Regenerated this pass:
`/opt/devkitpro/tools/bin/picasso -o` on the in-tree
`sam_vshader.v.pica` produces a 336-byte shbin **byte-identical** to
the embedded array. The shader that runs is the shader that reads
`outtc = texmtx * intex` with the projective divide. Closed.

### 1c. Engine UV generation is GL-standard (task suspect (b))

- `CDrawPort::PutTexture` (`DrawPort.cpp:1652-1655`): v0=(fU0,fV0) at
  screen top-left, v1=(fU0,fV1) bottom-left, v2=(fU1,fV1)
  bottom-right, v3=(fU1,fV0) top-right; indices from
  `AddQuadElements`/`_aiCommonQuads` are {0,1,2, 2,3,0} — the same
  pattern TESTQUAD uses. `CDrawPort::PutText` (`DrawPort.cpp:
  1471-1480`) assigns glyph cells identically
  (`fU0 = pixCharX*fCorrectionU`, `fV0 = pixCharY*fCorrectionV`, …).
  `GFXTexCoord`'s union (`Vertex.h:44-50`) has `u==s` first,
  `v==t` second — `ctr_DrawElements`' `dv.s = uv.u; dv.t = uv.v`
  reads what the engine wrote.
- **No pre-flip exists for GL to bypass or for CTR to double-apply.**
  `UploadTexture_OGL` (`Gfx_OpenGL_Textures.cpp:125-160`) is a verbatim
  `glTexImage2D(GL_RGBA, GL_UNSIGNED_BYTE, pulTexture+pixOffset)` per
  mip; no `glPixelStorei`/UNPACK state anywhere in the tree
  (grep-verified). `CTextureData::Upload_t` (`Texture.cpp:1403-1410`)
  hands `td_pulFrames` to `gfxUploadTexture` unchanged on every
  backend. The `PLATFORM_3DS` patches inside `Texture.cpp` (lines 25,
  71-83, 752-766) touch format codes and load gating only — no pixel
  is moved. `ImageInfo::LoadTGA` normalises every TGA to SE's internal
  convention (descriptor origin → `FlipBitmap` type 1/2/3,
  `ImageInfo.cpp:431-440`; `SaveTGA_t` flips back symmetrically), so
  the source buffer's row 0 is the image's **top** row on all
  backends, and SE pairs it with t=0 at the screen-top vertex. That
  self-consistent "t grows downward" convention is the load-bearing
  fact for §3.
- Font atlas geometry (`Font.cpp`, `SetVariableWidth`): glyph offsets
  are `fcd_pixXOffset = column * fd_pixCharWidth`,
  `fcd_pixYOffset = line * fd_pixCharHeight` measured in the same
  top-first bitmap space. No axis trickery.

### 1d. Texture object config (task suspect (c))

`C3D_TexInitParams` in `UploadTexture_CTR` is
`{pixPW, pixPH, levels-1, GPU_RGBA8, GPU_TEX_2D, false}` — width and
height in the documented order (citro3d `texture.h:52`,
`C3D_TexInitWithParams` stores `tex->width = p.width`,
`tex->height = p.height`). A W/H swap here would distort aspect and
transpose, not mirror, and the menu's aspect is correct in the photos.
Filters are LINEAR/LINEAR defaults, then `MimicTexParams_CTR`'s
filter/wrap application (§1a). Nothing in the object config can
reflect an axis.

---

## 2. The transform the photos actually show

Established by the lead and re-verified here: quad **positions** are
correct (logo halves, corner logos at `Menu.cpp:2625/2637` placements),
so the defect is inside each sampled element, not in the MVP, the
viewport (`GfxLibrary.cpp:1616`, tilted `C3D_SetViewport(SJ, SI, …)` —
positions prove it), or the display transfer
(`GX_TRANSFER_FLIP_VERT(0)`, same as JK).

Per-element analysis (enlarged crops of both photos, cross-checked
with visual grounding for letter positions):

- Logo half A ("SERIOUS"): screen glyphs are Ƨ Ǝ Я I O U Ƨ — the
  **correct letters in the correct order**, each horizontally
  mirrored. E→Ǝ (spine right), R→Я (bowl stays top), U→U (cup stays
  up) jointly exclude a vertical flip and a 180° rotation for this
  texture: V-flip would leave E's spine on the left; rot180 would
  put ∩ (rotated U) second and Ǝ sixth — grounding places an E-form
  second (x≈200/1880) and a U-form sixth (x≈479/1880), i.e. order is
  preserved, not reversed.
- Logo half B (bomb + "SAM"): bomb face upright (eyes top), S→Ƨ as
  in half A. The A and M forms read as ∀ / W — a **vertical**
  component — at photo resolution. This is the one photo datum no
  single-axis transform explains (see §5); it is flagged, not hidden.
- Corner logos (Croteam bottom-left, ODI bottom-right): upright,
  horizontally mirrored only (the red mark's apex points up).
- Menu text (§5): correct strings' lengths, glyph order preserved,
  glyphs not cleanly readable as mirrored capitals — they carry a
  vertical distortion the logo mostly does not. The small version
  text above the logo shows digit-like forms consistent with
  mirrored digits.

So: the s axis is reversed **within each sampled element** while
element order and (mostly) vertical orientation survive. That is the
signature of s running backwards across each quad/cell at sampling
time — *not* of a global UV remap (§5) and *not* of any data-layout
error at tile granularity (an 8×8-tile-order error would block-scramble
the 256px logo, whose letters span many tiles and flip continuously).

---

## 3. The one PROVEN convention gap: PICA tiled row order (t axis)

**Hardware fact.** PICA200 textures are not sampled in GL's row
order. Citra's founding rasterizer commit is literally "Textures
seem to be laid out flipped vertically" (Tony Wasserka, 2014-12-31),
and an independent production 3DS backend documents the operational
rule: *"Tiled row 0 is sampled at v = 1, so the source is flipped
vertically while it is tiled and DrawList UVs then pass through
unchanged."* I.e. the sampler reaches tiled-memory row 0 at the
**far** end of the t axis; a top-first source must be row-reversed
during tiling, or every texture samples upside-down in texture space.

**Sam's exposure.** `CTR_SwizzleLevel` (`Gfx_wrapper_CTR.cpp:
793-818`) copies source row `ty*8+y` into tile row `ty`, row `y` —
verbatim, no reversal (the design doc even parks this:
`renderer-design.md:66-67`, "Texture V orientation: uploaded
unflipped (GL order). If menu art is upside down on hardware, the
fix is a row flip in UploadTexture_CTR"). SE1's source is top-first
(§1c), so on PICA the backend is missing exactly one row reversal.

**Why JK does not convict or acquit this.** JK's swizzle is identical
(§1a) — but JK's *source* is not SE's source. id Tech 3's image
loaders deliver GL-convention buffers (row 0 = image bottom, t=0 at
the bottom, the convention PICA's layout was built around), so the
same verbatim swizzle is correct there. The swizzle is not the
invariant; the invariant is *source row order × swizzle = hardware
row order*, and only Sam's pairing is wrong. (JK's world textures
would in any case make a t-flip nearly invisible; SE's text and logos
make it obvious. JK remains a proven reference for upload/submission
mechanics, not for orientation with top-first data.)

**Why this cannot be the whole story.** A missing row reversal flips
**t only**. It predicts an upside-down logo (bomb face inverted,
U→∩) — contradicted by §2 for the logo and corner marks. It *does*
predict the menu glyphs' vertical distortion and half B's ∀/W forms.
Conclusion: the t-gap is **real and must be fixed**, and there is
additionally an s-axis effect that no code read this pass could
convict. Both are isolated by the §6 probe in one run.

**Exact fix for the proven half** (for the convergence pass;
`Gfx_wrapper_CTR.cpp`, `CTR_SwizzleLevel`, ~line 800): reverse the
source row at both granularities — tile row and within-tile row —
which is a full row reversal of the level:

```cpp
// was: const PIX ty = (PIX)(t / ctTilesX);
//      ... pubSrcLin + ((ty*8+y)*pixStageW + (tx*8+x))*4
const PIX ctTilesY = pixStageH/8;
const PIX ty = (PIX)(t / ctTilesX);
const PIX sty = ctTilesY-1 - ty;              // tile rows bottom-up
...
memcpy( pubTile + CTR_MortonIndex(x, y)*4,
        pubSrcLin + ((sty*8 + (7-y))*pixStageW + (tx*8+x))*4, 4);
```

Equivalent one-line form: sample source row `(pixStageH-1) -
(ty*8+y)`. Apply per mip level (the function already runs per level;
`pixStageH` is that level's staging height). Do **not** compensate in
UVs — engine UVs are correct (§1c); the fix belongs in the upload
layout, exactly where JK-vs-Sam source conventions diverge.

---

## 4. Wrap / mirrored-repeat: formally excluded

Task (c) asks whether `GPU_MIRRORED_REPEAT` or a texface quirk could
mirror within the base tile. Three independent reasons it cannot:

1. The backend never emits it (§1a, grep-verified). Menu draws run
   `GPU_REPEAT` (set by `PutTexture`/`PutText` via
   `gfxSetTextureWrapping(GFX_REPEAT, GFX_REPEAT)` →
   `MimicTexParams_CTR`).
2. Even if it were emitted, mirrored-repeat mirrors only **odd**
   tiles (s ∈ [1,2], [3,4], …). Menu UVs live inside [0,1] (full
   textures get the ±0.25px inset at `DrawPort.cpp:1636-1639`;
   glyph cells are strict subrects), where mirrored-repeat is
   identical to repeat. It cannot touch the base tile.
3. `GPU_TEXFACE_2D` is the only face used (`C3D_TexLoadImage(…,
   GPU_TEXFACE_2D, iLevel)`); there is no cube/negative-face path in
   the backend to quirk.

---

## 5. Font-glyph discriminator (task (d)): CORRECT glyphs, per-element flip

**Question:** are the menu glyphs (i) the correct glyphs mirrored —
flip applied per quad at interpolation, s running backwards across
each glyph cell — or (ii) wrong glyphs mirrored — a global
s′ = 1−s remap that makes each glyph quad sample the atlas cell
mirror-symmetric to its own (an unrelated letter, itself mirrored)?

**Evidence for (i):**

- **String lengths and order survive.** The menu items are known
  (`Menu.cpp`, `CMainMenu::Initialize_t`): SINGLE PLAYER, NETWORK,
  SPLIT SCREEN, DEMO, MODS, HIGH SCORES, OPTIONS, QUIT, in that
  order, top to bottom, centred. The photos show centred lines in
  that order with matching relative lengths (long, short, long,
  short, short, long, mid, short). Under (ii) lengths would also
  survive (each quad still draws *a* glyph), so this is necessary
  but not sufficient — the next two are the discriminators.
- **The logo is a controlled experiment for (ii)'s mechanism.** A
  global s′ = 1−s remap applied to a full-texture quad (logo halves,
  UV ≈ [0,1]²) reverses the image *including element order*: half A
  would read (right-to-left) S U O I R E S-transformed. It reads
  S E R I O U S-transformed (§2, two independent reads + grounding
  coordinates). So whatever flips s does **not** act as a global
  remap across a whole texture; it acts within each element. For
  text, the elements are the per-character quads — under (i) each
  glyph is its own correct letter, mirrored in place, in the correct
  sequence. Under (ii) the glyphs would be atlas strangers.
- **Glyph identities are recognisable as the correct letters.**
  In the version line and the logo-adjacent text, digit/letter forms
  are the expected characters mirrored (Ƨ/Ǝ/Я family), not unrelated
  atlas cells. In the menu items proper, individual glyphs are
  badly distorted (the unresolved vertical component, §2/§3), but
  the first line's glyph count (13 cells ≈ SINGLE PLAYER incl.
  space) and the I-form second glyph match (i)'s prediction for
  S**I**NGLE; under (ii), glyph 2 would be whatever letter sits at
  the atlas-mirror of 'I''s cell, with no reason to be a bare
  vertical bar.

**Conclusion: (i) — correct glyphs, flip applied per sampled element
(s runs backwards across each quad/cell). Confidence ≈ 70%.** The
residual 30% is the vertical anomaly: menu glyphs (and logo half B's
A/M) carry a t-component that (i) alone does not predict and the
proven §3 gap *does* — the likeliest full picture is **both axes
reversed in texture space, with the s reversal acting per element**,
but no armchair evidence cleanly separates "per-quad s+t reversal"
from "s reversal + §3 t reversal", and the two have different fix
sites. That separation is exactly what the §6 probe is built to do;
do not let the convergence pass guess between them.

**Fix-site consequence the lead asked for:** because the glyphs are
the correct ones, the fix does **not** go in the font/atlas/UV
generation (`DrawPort.cpp`/`Font.cpp` are exonerated, §1c) and does
**not** go in a global UV transform (a global s′ = 1−s in the
texture matrix or shader would *create* failure mode (ii) for atlas
text while fixing full-texture quads — the TEXMTXLOG-proven identity
must stay identity). The fix goes where the probe convicts: data
layout in `UploadTexture_CTR`/`CTR_SwizzleLevel` (per-axis flips
there act per texture, preserving element order in exactly the way
§2 observes for multi-element textures drawn as many quads, and the
§3 fix is already specified in that form) — or, if the probe's Q1
(§6) comes back clean, in the staging/shader step it isolates.

---

## 6. Build 11 probe design — ORIENT: one run, every axis convicted or cleared

Replace TESTQUAD's textured half with a three-quad orientation rig
at the same EndFrame seam (`CTR_TestQuad`, `Gfx_wrapper_CTR.cpp`),
frames 1–120 as now. All three quads sample **one procedural
texture**, so a single photo + ORIENTLOG closes the question.

**The texture (built once at backend init, in code, no engine data):**
64×64 RGBA8, four 32×32 quadrants of distinct colours — TL red,
TR green, BL blue, BR white — overdrawn with two asymmetric marks in
opaque black/white: a right-pointing arrow `→` in the top half and
the letter `F` in the bottom half. (Arrow + F are each asymmetric
under H-flip, V-flip, and rot180, and rot180(→)=← pointing *down*-
left vs H-flip's ← — the four outcomes are mutually distinguishable
at a glance.) Upload it **through the production seam**:
`gfxGenerateTexture` + `gfxSetTexture` + `gfxUploadTexture(
pulData, 64, 64, TS.ts_tfRGBA8, FALSE)` with the pixel buffer in
SE's own ULONG layout (memory bytes R,G,B,A, row 0 = top), so it
traverses the identical conversion + swizzle + TexLoadImage path as
every engine texture. Log its registry name as `ORIENT tex=%u`.

**The three quads** (non-overlapping, left→right across the screen,
each ~0.5 clip units wide, same texture, MODULATE × white, ONE/ZERO
blend, depth off — TESTQUAD's existing explicit state):

- **Q1 — sampler-only.** Direct C3D, identity MVP + identity texmtx
  written straight to the uniforms (existing `CTR_TestQuadDraw`
  path), hard-coded UVs in TESTQUAD's existing vertex order:
  (0,0), (1,0), (1,1), (0,1) around the quad. Bypasses engine arrays,
  engine matrices, engine UV generation. *Tests: upload conversion +
  swizzle + TexLoadImage + hardware sampler, nothing else.*
- **Q2 — staging.** Same texture, same hard-coded UVs, but submitted
  through the wrapper arrays into `ctr_DrawElements` (GFXVertex4/
  GFXTexCoord/GFXColor common arrays + `gfxFlushQuads`) under the
  engine's current menu ortho MVP. *Adds: staging copy, BufInfo/
  AttrInfo consumption, shader under engine-uploaded uniforms.*
- **Q3 — full engine path.** Same texture bound as a
  `CTextureObject` and drawn with `CDrawPort::PutTexture` (full
  texture box) at a known drawport rect. *Adds: engine UV generation
  incl. the 0.25px inset, SetAsCurrent bind/upload flow.*

**Outcome → conviction table** (read each quad's arrow/F/quadrants
independently; H and V are scored separately per quad):

| Q1 | Q2 | Q3 | Convicted | Fix |
|---|---|---|---|---|
| correct | correct | correct | engine **texture data** path for real textures only (`.tex` load/mipmap chain — the one path the procedural texture bypasses) | audit `CTextureData::Read_t`/`MakeMipmaps` output buffer on 3DS; ORIENTLOG's texel readout (§7) names the first wrong texel |
| H-flipped | = Q1 | = Q1 | upload/swizzle/sampler **s axis** (data layout) | column reversal in `CTR_SwizzleLevel`: tile columns `ctTilesX-1-tx` and within-tile `7-x` (full column reversal, mirroring §3's row fix) |
| V-flipped | = Q1 | = Q1 | the §3 row-order gap, alone | §3 fix as specified; the photos' H reading was the stylised-font artefact |
| rot180 | = Q1 | = Q1 | data layout, both axes | §3 row reversal + column reversal in `CTR_SwizzleLevel` |
| correct | flipped | = Q2 | staging/uniform step (`ctr_DrawElements` copy or `CTR_UploadMatrices`) | fix at the step ORIENTLOG's staged-vertex dump (§7) shows diverging |
| correct | correct | flipped | engine UV generation for CTR draws | CTR-only UV correction at the `PutTexture` seam — **not** a global texmtx change (§5) |

Any mixed H/V pattern across quads is still decisive: score the two
axes independently per quad and apply the two rows that match each
axis. There is no outcome in which the probe fails to name a fix
site — that is the point of building the texture in code (it removes
"the asset/data was already like that" from the space, the ambiguity
that consumed this inquest's photo analysis).

---

## 7. ORIENTLOG marker spec (what the convergence pass must print)

All lines prefixed `SAM3DS B11`, milli-integer floats as per
UNIFLOG/TEXMTXLOG house style, each capped and one-shot as noted.
Build 11's log **proves** orientation iff items 1–4 are present and
item 5's numbers match the drawn result in the photo.

1. **Once, at probe texture creation:**
   `ORIENT tex=%u size=64x64 crc=%08x` — CRC32 of the 64×64 source
   buffer *before* conversion (the convergence pass publishes the
   expected CRC in the patch file; a mismatch means the procedural
   texture wasn't built as specified).
2. **Once, at first upload of the probe texture** (hook in
   `UploadTexture_CTR` when the bound name == ORIENT tex): the
   four source corner texels and the four *staged* (post-swizzle,
   pre-TexLoadImage) corner texels, decoded back through
   `CTR_MortonIndex` + tile addressing:
   `ORIENT src TL=(r,g,b,a) TR=… BL=… BR=…` /
   `ORIENT stg TL=… TR=… BL=… BR=…` (channel values 0–255).
   This pair alone proves, in numbers, what the upload+swizzle did
   to the image's orientation, without waiting for a photo.
3. **For the first 4 draws of each probe quad** (tag `q=1|2|3`):
   the four staged `CTRVtx` in submission order —
   `ORIENTDRAW q=%d v%d pos=(%d,%d,%d) uv=(%d,%d)` (milli) — plus
   bound tex name and the texmtx row read-back for that draw
   (extend the existing TEXMTXLOG block rather than duplicating it).
   Proves what UVs actually reached the GPU per path.
4. **Once per frame for the probe's 120 frames:**
   `ORIENT frame=%d quads=3 tex=%u` heartbeat, so a missing quad in
   the photo is distinguishable from a missing draw in the log.
5. **Acceptance values (state these in the Build 11 test card):**
   with the texture as specified in §6, a correct pipeline yields
   `stg TL == src TL` etc. in item 2 (any permutation of the four
   staged corners *is* the data-layout transform, named in numbers),
   Q1's photo quadrants read TL red / TR green / BL blue / BR white
   with the arrow pointing right in the top half and F upright in
   the bottom half.

---

## 8. Ranked suspects (for the record)

1. **PICA tiled row order (t axis) — PROVEN gap, proven fix (§3).**
   Ship the fix in Build 11 alongside the probe; the probe's Q1
   V-score confirms it landed.
2. **Data-layout s axis (column order in swizzle)** — no code
   evidence *for* it (Sam's column handling is JK-identical and
   Morton-canonical), but it is the only remaining site whose
   failure mode matches §2/§5 exactly (per-element s reversal,
   order preserved, positions untouched). Convicted or cleared by
   Q1's H-score.
3. **Staging s/t assignment** — audited verbatim-clean
   (`ctr_DrawElements`: `dv.s = uv.u`, `dv.t = uv.v`); kept on the
   list only because Q2 exists to prove it on hardware, not on
   paper.
4. **Engine UV generation** — audited GL-standard (§1c); Q3 is its
   hardware proof.
5. **Wrap/texface/object config** — excluded (§1a, §1d, §4).
6. **MVP tilt / texmtx / shader / BufInfo / TEV / bind** —
   exonerated by ground truth, TEXMTXLOG, Build 9's TESTQUAD, and
   this pass's byte-identical shader regeneration (§1a, §1b).

**Bottom line for the convergence pass:** apply §3's row reversal,
build the §6 rig, print §7's markers, and let one hardware run name
the s-axis fix site from the table — do not ship a speculative
s-flip (in texmtx, shader, or UVs) ahead of that run: §5 shows a
global s transform would break atlas text in a new way while
appearing to fix the logo.

---

## Addendum (post-delivery, same day): the actual logo assets, extracted

After the main audit, the game data was located on disk
(`phase0/desktop-stage/SE1_10.gro`, a zip-format .gro) and the two
logo textures were extracted and decoded (256×64 RGBA, level 0 =
final 65536 bytes of each 65632-byte .tex). Hard facts:

- The halves are **pixel-halves of one 512×64 image**, not two
  word-strips: A = "SERIOU" + the left fragment of the final S
  (cut at its right edge); B = that S's remainder + bomb + "SAM".
- The asset itself is **completely normal**: bomb face upright,
  A apex-up with a low crossbar, M with a deep middle V reaching
  near the baseline. There is no asset-side rotation or flip to
  inherit, and half B's ∀/W photo forms (§2) are **not in the
  data** — in this font, a mirrored A (slanted leg, low bar) and a
  mirrored deep-V M are easy to misread as ∀/W at photo resolution.
  This weakens the "second-axis component in half B" reading and
  strengthens §5's conclusion (correct glyphs, per-element H-mirror)
  — the residual vertical evidence is now essentially the menu
  glyphs alone, which is what the proven §3 t-gap predicts.
- Build 10's hardware log (`user/files/build10.log`) corroborates
  the upload inventory assumed above: two `F1 upload 256x64 lv4`
  (the logo halves), one `256x128 lv5` (the font atlas), and
  TEXMTXLOG present ×8.

Simulated per-half H/V/rot180 transforms of the extracted asset
were compared against the photo crop by correlation; the photo's
perspective/blur makes that comparison non-decisive (all candidates
0.15–0.32), so it changes no conclusion — the §6 probe remains the
discriminator of record.
