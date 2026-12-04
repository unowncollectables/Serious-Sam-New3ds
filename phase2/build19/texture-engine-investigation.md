# Build 19 — Texture-engine investigation: why is the engine's texture SOURCE buffer flat?

**Lane: TEXTURE-ENGINE, Build 19. READ-ONLY — no source edited, nothing built,
no emulator run.** Evidence: Build 18 verdict (`phase2/hardware-verdict-build18.md`
Q2), Build 18 Azahar log (`phase2/night-shift/azahar-run/user/sdmc/sam3ds/build18.log`),
engine tree `repo/fgs-psvita/Sources/Engine/`, and an offline parse of the actual
`.tex` payloads in `phase0/desktop-stage/1_00c.gro` (the gro the port runs).

---

## 0. Verdict up front

**Not convictable read-only — but the engine's `.tex` data path is EXONERATED,
line by line, for file-loaded textures.** Every step the task named —
FRMS parsing, frame creation, mip generation, mip-level/frame pointer
selection, static/animated handling, port `#ifdef`s, endianness, stride —
was read and checks out (§2). An offline re-implementation of the engine's
own `Read_t` layout over the real data reproduces rich, varied level-0
images for the exact Hatshepsut textures (§1): in the files, texel (0,0)
≠ texel (centre) for every single one, with thousands of distinct texels
each. So for a `.tex` texture, variation demonstrably survives from the
file to the exact buffer layout `td_pulFrames` holds.

**The decisive negative finding:** the eight sampled values —
(125,112,145), (123,123,123), (156,156,156), (13,8,18), (17,9,12),
(18,23,41), (11,13,28), (167,155,130) — match **no** Hatshepsut `.tex`
texture's corner texel, **no** Hatshepsut texture's centre texel, **no**
reflection/sky/galaxy texture's corner or centre, and (with one
irrelevant grey exception detailed in §1) no texture's level-0
average in `1_00c.gro` (1,189 textures parsed). Whatever
the WORLDCLIP capture read, it was not the level-0 image of the `.tex`
file the draw presumably intended. That moves the suspicion off the
`.tex` loader and onto *which buffer/object the capture actually
sampled* — see the ranked hypotheses in §3, each with the single
instrumentation line that settles it in one run (§4).

**Fix location, if the leading hypothesis holds:** NOT
`Engine/Graphics/Texture.cpp`. It lives either in the CTR wrapper's
capture/upload seam (`Engine/Graphics/Gfx_wrapper_CTR.cpp`) or in the
code that *generates* the non-`.tex` textures the first world draws bind
(lightmap/shadow/shade texture construction) — §3/H1–H2. Only if the
§4 checksum bracket fires *inside* `Read_t` does the fix land in
`Texture.cpp`, and §2 makes that the least likely branch.

---

## 1. Offline ground truth: the `.tex` payloads, parsed the engine's way

Parser: byte-exact re-implementation of `CTextureData::Read_t`
(`Engine/Graphics/Texture.cpp:697ff`): `TVER` + version, `TDAT`
(flags / mexW / mexH / ctFineMipLevels / iFirstMipLevel / ctFrames,
4-byte LE fields), `FRMS` payload = per frame `W*H*(3|4)` bytes,
`W = mexW >> iFirstMipLevel`. 1,189 of 1,228 `.tex` entries in
`1_00c.gro` parsed cleanly (the rest carry `ANIM`/effect chunks the
parser deliberately bails on). Spot results for the level's own set
(`Textures/Levels/Hatshepsut/*`, file order = R,G,B as the engine
interprets it):

| texture | size | texel (0,0) | texel (centre) | distinct texels |
|---|---|---|---|---|
| Floor1.tex | 512×512 | (215,207,196) | (216,209,198) | 45,199 |
| Wall01.tex | 512×256 | (106,102,96) | (183,172,154) | 11,178 |
| Wall03.tex | 256×256 | (157,126,83) | (193,149,120) | 34,672 |
| Brick01.tex | 256×128 | (157,126,83) | (80,65,49) | 20,508 |
| Pillar01.tex | 256×512 | (206,162,71) | (211,186,148) | 51,762 |
| Sealing03.tex | 256×256 | (108,95,82) | (88,74,56)  | 16,650 |
| BaseConcrete.tex | 256×256 | (210,198,180) | (199,186,166) | 3,572 |
| HatshepsutStart.tex | 256×256 | (91,74,67) | (216,179,132) | 30,218 |

Corner ≠ centre for **every** Hatshepsut texture; none of the eight
sampled values appears as any Hatshepsut corner or centre. Across the
whole gro, exactly one sampled value appears as any texture's corner —
`Textures/Levels/GreatPyramid/LiftRoad.tex` (123,123,123), whose centre
is (35,32,35) ≠ corner — i.e. even the one match is a texture whose own
data *disproves* flatness, from a different level. A full-gro scan for
any texture whose level-0 **average** equals a sampled value found
only two hits, both for the grey (123,123,123) and neither a world
texture: `Models/CutSequences/Bridge/BridgeBump2.tex` (a bump map —
an exactly-grey average is expected there) and
`Textures/Interface/AmElectricity.tex` (32×32 icon). Seven of the
eight sampled values are no texture's average at all, and (123,123,123)
is not the average of any Hatshepsut texture — so the "upload handed
the 1×1 last mip" variant still fails as a general mechanism (see
§2.4); a 1×1-mip upload of one grey texture could at most explain one
sample, not eight. Reflection/sky/galaxy textures
(`Purple01.tex` (0,0)=(115,97,141) centre (215,209,223), Galaxy01/14/26/
28/34, Storm01/Sky02) likewise match nothing sampled.

Natural corner==centre does occur in the data — 103–104 of ~1,189
textures (fonts on black, editor markers, flat effect textures) — so
two-point equality is not *per se* impossible; it is impossible as an
8-for-8 coincidence across unrelated world textures whose own files
don't exhibit it.

---

## 2. The engine path, step by step — what was checked and cleared

All citations are `Engine/Graphics/Texture.cpp` unless noted.

### 2.1 FRMS loading (`.tex` → `td_pulFrames`) — CLEARED

- `Read_t` TDAT chunk (:730–746): reads flags, mex dims,
  `td_ctFineMipLevels`, `td_iFirstMipLevel`, `td_ctFrames`; for
  version 4, `td_slFrameSize = GetMipmapOffset(15, GetPixWidth(),
  GetPixHeight()) * BYTES_PER_TEXEL` — the full mip-chain size, in
  texels, ×4. Correct against `GetMipmapOffset`
  (`Engine/Graphics/Graphics.cpp:56–68`).
- FRMS chunk (:749–822): allocates `td_slFrameSize * td_ctFrames`,
  then per frame reads exactly `W*H*4` (alpha) or `W*H*3` (opaque)
  bytes into `td_pulFrames + iFr * td_slFrameSize/4`. This is the
  exact layout §1's parser reproduces from the real files — the parse
  *is* the proof the chunk walk lands on the real payload.
- The one port-specific change here is the `PLATFORM_3DS` block
  (:754–768): it forces `bLoadFrames = TRUE` (stock code could skip
  FRMS when no GL context existed yet, leaving `td_pulFrames == NULL`).
  It only *adds* loading; it does not alter offsets, sizes, or content.
- Endianness: `PLATFORM_BIGENDIAN` is 0 on ARM
  (`Engine/Base/Types.h:57–64` — big-endian only for
  PPC/Alpha/SPARC), so the `#if PLATFORM_BIGENDIAN` byteswap loops at
  :793–796 and :807–810 are compiled out, correctly: the engine's
  in-memory texel convention is "memory bytes R,G,B,A" on little-endian
  (produced by `ByteSwap(RGBAToColor(...))`, `Color.h:149–152,204ff`),
  which is what the file stores and what the CTR conversion loop
  assumes (`Gfx_wrapper_CTR.cpp`, conversion loop, "Source pixels are
  ULONGs whose memory bytes are R,G,B,A").
- Opaque path: `AddAlphaChannel((UBYTE*)pulCurrentFrame,
  pulCurrentFrame, W*H)` (:815) expands 3→4 bytes **backwards**
  (`Graphics.cpp:88–99`, loop from last texel down), which is the safe
  direction for in-place expansion (write offset 4i always trails the
  unread source below 3i). It cannot smear one texel across the frame.
- The stream underneath is sound: `CTFileStream::Read_t`
  (`Engine/Base/Stream.cpp:1062–1083`) is a plain `fread` for loose
  files and a `memcpy` from the unzipped entry buffer (with a correctly
  advancing `fstrm_iZipLocation`) for gro entries. No block-repeat or
  stride behaviour exists to find.

### 2.2 Post-load processing — level 0 is never touched

After FRMS, `Read_t` (:948–1047) runs, per frame: transparency/gray
*tests* (read-only), optional saturation (`_slTexSaturation` defaults
to 256 = identity, `GfxLibrary.cpp:298`, and no `tex_*` override exists
in the run's `Scripts/PersistentSymbols.ini`), `MakeMipmaps` (:982–985),
`RemoveOversizedMipmaps` (:988), optional colorize/dither (cvars off by
default). `MakeMipmaps` (`Graphics.cpp:501–545`) writes only the mip
levels *below* level 0 (destination starts at
`pulMipmaps + W*H`); level 0 is modified only by `FilterBitmap`, gated
on `iTexFilter = tex_iFiltering`, which defaults to 0
(`GfxLibrary.cpp:139`). The ARM (non-x86-asm) `MakeOneMipmap` fallback
(`Graphics.cpp:200ff`, C path) is a straightforward 2×2 box/nearest
downsample — and in any case writes mips, not level 0.

### 2.3 The ordering hypothesis (upload-before-fill / placeholder frame) — DEAD for `.tex` textures

The task's ordering hypothesis does not survive the code:

- `Read_t` uploads only at its very end (:1045–1047:
  `if (!_bExport && bHasContext && !(td_ulFlags&TEX_STATIC))
  SetAsCurrent();`) — *after* FRMS is read, mipmaps are generated, and
  oversized mips removed. There is no upload at creation time with an
  empty frame anywhere in the `.tex` path; `CTextureData`'s ctor
  (:206–238) leaves `td_pulFrames = NULL` and uploads nothing.
- The lazy path is equally ordered: when context is absent at load
  (the 3DS lazy-context case the FRMS comment describes), the first
  `SetAsCurrent` at bind time generates the object and sets
  `bNeedUpload = TRUE` in the same call that uploads from the still
  resident `td_pulFrames` (:1389–1445 in the current tree's
  `SetAsCurrent`). Frames are freed only *after* that upload
  (:1442–1445, non-static textures), so no bind can precede the data.
- Effect textures are the one place a frame buffer is allocated empty
  (`CreateEffectTexture`, :~423–427, `td_pulFrames = NULL`), but their
  `SetAsCurrent` branch reallocates, calls `Animate()` + `Render()`
  to fill the buffer, and only then reaches the shared upload block —
  and they are not the world brush textures.

### 2.4 Mip-pointer / disposed-mip hypothesis — DEAD at CTR settings

- `SetAsCurrent` uploads `td_pulFrames` itself (single-frame) or
  `td_pulFrames + iFr * td_slFrameSize/4` per animation frame — frame
  0's base, i.e. level 0, in both cases. The probe-texture upload
  (:1434–1437) deliberately walks to a ≤16×16 mip via
  `GetMipmapOfSize`, but into the separate `td_ulProbeObject`.
- `RemoveOversizedMipmaps` (:580–627) is the only code that re-bases
  `td_pulFrames` onto a smaller mip (and bumps `td_iFirstMipLevel`,
  keeping `GetPixWidth()` consistent). It is a **no-op for every
  Hatshepsut texture at this port's settings**:
  `gl_pixMaxTextureDimension = 2048` on CTR (`Gfx_CTR.cpp:712`), and
  the area clamp `TS.ts_pixNormSize = 1<<(tex_iNormalSize*2)` with
  `tex_iNormalSize = 9` (`GfxLibrary.cpp:129`) is 262,144 texels —
  ≥ every Hatshepsut texture's area (max 512×512 = 262,144, not
  greater). `ClampTextureSize` therefore returns 0 skips. (Verified:
  no `tex_iNormalSize` override in the run's persistent symbols.)
- The 1×1-mip variant is additionally disproved empirically (§1):
  seven of the eight sampled values are no texture's level-0 average
  at all, and the eighth, (123,123,123), is the average only of a
  bump map and a 32×32 icon — no Hatshepsut/world texture. The
  bilinear cascade's 1×1 texel would sit within ±1 of that average
  for these POT textures, so a disposed-to-1×1 upload cannot produce
  the other seven samples.

### 2.5 Animated / static frame selection — CLEARED

World brush textures in this data set are single-frame
(`td_ctFrames = 1` for the whole Hatshepsut set per §1's parse), so
the multi-frame upload loop and `iFrameNo` selection cannot be in
play for them. `TEX_STATIC` affects only whether frames are freed
after upload (§2.3), never which bytes are uploaded.

### 2.6 The CTR seam, as far as this lane owns it — capture is last-upload-wins, per object

`UploadTexture_CTR` (`Gfx_wrapper_CTR.cpp`, conversion + capture at
:1577–1601 in the current tree) converts the bound object's source
into a fresh linear buffer and stores texels (0,0) and (centre) into
`CTRTexObj::ubSrc00/ubSrcCC` (:722–744 for the struct). The object
table itself is sound: per-name entries, `CTR_FindTex` /
`CTR_CreateTexEntry` (:1060–1080), generate/delete mirror the OGL
contract (:1393–1435). Two properties matter for §3:

1. **The capture is overwritten by EVERY upload into that object** —
   main upload, probe upload, or any other `gfxUploadTexture` call
   that lands while that object is bound. WORLDCLIP reads the stored
   pair at draw time, i.e. it reports the object's *last* upload, not
   provably its `.tex` level-0 upload.
2. The other in-engine uploaders each bind their own object first
   (shadow map `ShadowMap.cpp:626,638`; fog `Fog.cpp:334–335`; haze
   `Fog.cpp:435–436`), so no *named* second uploader obviously lands
   on a world texture's object — but see H2.

Cross-reference for the fetch lane (not this lane's question, noted
because the verdict characterised the ORIENT probe as simply
"passing"): in the Build 18 log (lines 98–99) the ORIENT **staged**
corners are a permutation of the source corners —
src TL/TR/BL/BR = red/green/blue/white, stg = blue/white/red/green,
i.e. stg TL = src BL, stg TR = src BR, stg BL = src TL, stg BR = src
TR. Distinct, yes; identically placed, no. That is a V-flip-class
discrepancy between the swizzle write and the readback's Morton/tile
addressing, and it belongs to the downstream fetch investigation.

---

## 3. Ranked hypotheses for what the capture actually sampled

### H1 — The first world draws bind generated, non-`.tex` textures, and *those* buffers are flat at the sampled points (MOST LIKELY)

The first five WORLDCLIP draws share one vertex/clip with five
different texture names — the documented signature of SE's multi-pass
brush rendering (diffuse + shade/blend + reflection layers + shadow
pass; night-shift `first-frame-texture-verdict.md` §1.1). Only the
diffuse layer is a `.tex` file. The shade, lightmap, and shadow-map
textures are **built in code** (world lightmap/shadow construction,
`ShadowMap.cpp` uploads at :626/:638 from an offset pointer into the
shadow cache, `pulShadowMap += sm_slMemoryUsed/4 -
GetMipmapOffset(...)`), and their content is per-face lighting data —
smooth, low-entropy, and plausibly constant at two distant sample
points for an unlit/atlas-corner region, in muted colours that match
nothing in the `.tex` set (§1's negative finding is *expected* under
H1, not anomalous). The two grey samples (123,123,123) and
(156,156,156) — R=G=B exactly — look like lighting/shade data, not
diffuse art; diffuse sandstone is never exactly grey in this data set.
*Fix location if H1 holds:* the lightmap/shadow/shade texture
construction and upload seam (world loading / `ShadowMap.cpp` /
`Gfx_wrapper_CTR.cpp`), not `Texture.cpp`.

### H2 — Capture-overwrite: the stored pair belongs to a later, smaller upload into the same object

`ubSrc00/ubSrcCC` are last-upload-wins (§2.6). Any re-upload of the
same object with a different source — a probe upload mis-bound, a
sub-image/shadow upload, a re-upload after `Unbind`/context reset
from a re-based pointer (`ShadowMap`-style offset arithmetic exists
in-tree) — silently replaces the evidence WORLDCLIP prints, while the
object's GPU image may equally have been replaced. This fits
"values match no `.tex` corner/centre (and essentially no average)"
and "values differ per
object" (each object's last upload was its own small buffer). It is
ranked below H1 only because every *named* second uploader in-tree
binds its own object first (§2.6) — H2 needs an un-named or mis-bound
call, which is exactly what the §4 line detects.
*Fix location if H2 holds:* `Gfx_wrapper_CTR.cpp` (capture/binding
seam), not `Texture.cpp`.

### H3 — The two-point sample is unrepresentative of genuinely near-flat regions in the specific (unidentified) textures bound

103–104 of 1,189 gro textures naturally have corner == centre (§1).
If the eight sampled objects happened to be drawn from that population
(e.g. the first draws are background/gradient/flat layers), the
capture could be honest and the "upstream flatness" a sampling
artifact of the probe design. Ranked third: 8-for-8 from a ~9%
population is a ~10⁻⁸ coincidence *unless* the first-draw population
is biased toward flat textures — which, under H1's multi-pass
reading, it plausibly is. H3 is really H1's benign variant; the §4
checksum separates them (H3: checksum matches the `.tex` file's
level-0 checksum; H1: it matches a generated buffer instead).
*Fix location if H3 holds:* none in the engine — the defect is
entirely downstream (draw-time fetch), and this lane's question
dissolves.

### Excluded (do not re-litigate)

Ordering/placeholder upload (§2.3), disposed-mip pointer (§2.4),
1×1-mip upload (§§1, 2.4), FRMS mis-parse / stride / palette misread
(§§1, 2.1 — the payload is a direct RGB(A) texel array and the parse
reproduces it), endianness/byteswap (§2.1), `AddAlphaChannel`
smearing (§2.1), mip generation touching level 0 (§2.2), animated
frame selection (§2.5), texture-object table aliasing (§2.6 —
per-name entries, OGL-mirrored delete contract).

---

## 4. The discriminating instrumentation (one run, three prints, no new subsystem)

A single FNV-1a (or CRC32) checksum of frame 0, printed at three
existing seams, brackets the exact point where variation dies — or
proves it never does — and names the texture, which no Build 18 line
does for world textures:

1. **`Texture.cpp`, end of FRMS handling in `Read_t`** (after
   :822): `TEXCHK post-frms name=%s ptr=%p framesize=%d chk=%08x
   c00=(%d,%d,%d) ccc=(%d,%d,%d)` — checksum over
   `GetPixWidth()*GetPixHeight()*4` bytes of `td_pulFrames`.
2. **`Texture.cpp`, in `SetAsCurrent` immediately before the
   `gfxUploadTexture` calls** (:1428 single-frame / :1423 animated):
   same line, tag `at-upload`, with `td_iFirstMipLevel` and
   `td_ulFlags`. A pointer or checksum change between (1) and (2)
   convicts an in-engine transform/rebase; identity clears
   `Texture.cpp` permanently.
3. **`Gfx_wrapper_CTR.cpp`, in `UploadTexture_CTR` at the existing
   capture** (:1594–1601): extend the stored capture to the same
   checksum over the *source* buffer (`pulTexture`, level-0 bytes)
   plus the object name and dims, and print it (capped). A checksum
   at (3) that differs from (2) convicts the wrapper seam / a
   mis-bound upload (H2); equality everywhere + a checksum that
   matches the offline `.tex` level-0 checksum (computable from §1's
   parser for any named texture) convicts H1/H3 and closes the
   engine lane — the remaining defect is the generated-texture
   content (H1) or purely downstream fetch (H3).

That is the whole ask: one checksum, three seams, one run. Every
hypothesis above maps to a distinct outcome pattern of those three
prints, and the follow-up implementation lane can be briefed from
whichever pattern fires — `Texture.cpp` only in the (1)→(2) mismatch
case, which §2 makes the least likely.

---

## 5. Bottom line for the parent lane

- The `.tex` → `td_pulFrames` → `gfxUploadTexture` path in
  `Engine/Graphics/Texture.cpp` is **correct as written** for
  file-loaded textures; do not brief a fix there on current evidence.
- The sampled flat texels most likely never were a `.tex` diffuse
  image: the first world draws are multi-pass layers, and the
  captured values match no `.tex` corner or centre in the game's
  data, and no relevant texture's average (§1).
- Run the §4 checksum bracket in Build 19; it converts this lane's
  ranked hypotheses into a conviction in a single run, and names the
  file the fix belongs in.
