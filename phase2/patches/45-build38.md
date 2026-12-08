# Build 38 — patch record (v1.38.0, INTERNAL — gate failed at the in-game stage, NOT delivered)

Lane: convict and fix the world-brush/HUD sampling failure (class 42)
that failed Build 37's visual gate; iterate in Azahar; deliver only
on a full visual-gate pass. Continuation of the lane cut by the
Dec 7 runtime restart; working record in
`phase2/build38/conviction-log.md`.

## Verdict up front

**One full conviction + fix landed and is proven. The gate still
fails in-game, so Build 38 is NOT delivered and there is no test
card.** The CIA in `builds/sam3ds-BUILD38-178.cia` is internal-only
(TMD parse-back verified v1.38.0). The remaining failure is
convicted by bracket to a single un-applied state — texture wrap —
with a one-line A/B specified as the next lane's first experiment.

## Conclusions spent (knowledge-spend rule)

1. **VISCHK acquittals (B38 lane, pre-restart)** — sampler, upload
   path, mip chain, descriptors, submission/staging, LOD family,
   prep-claim lane: all acquitted *against 1×1 brush textures*.
   Spent as far as they go; §"What changed" below records which of
   them this build's evidence voided and re-proved.
2. **BIGRING** (re-run, `gate-bigring/evidence-20261208-014653/`):
   ring landed at 24 MB (the 64 MB linearAlloc fails — itself a
   datum), rewinds=0, world still flat → mid-frame ring-rewind /
   staged-data recycling family ACQUITTED.
3. **PASSOFF** (re-run, `gate-passoff/evidence-20261208-020142/`):
   base pass only, world still flat → later-pass composite
   (SHD/TX) family ACQUITTED. Fault inside the base TX0 pass's own
   draw or its inputs.
4. **TEXARM / LOD extremes** — acquitted pre-restart; not
   re-litigated.
5. **Menu-text fix (B37 spend 1)** — held in B38's gate run 1:
   gold textured logo, all eight menu items legible as words.
6. **Gate-honesty standard** — applied throughout: every claim
   below cites frames or log lines by location; the gate script
   printed no verdict; delivery was held on failing frames.
7. **Evidence-in-workspace rule** — all runs under
   `phase2/build38/`; nothing verdict-bearing lived in /tmp.

## What the lane found

### Defect 1 — CONVICTED + FIXED: the zero-TS mip clamp

VISCHK v5/v6 census (`gate-census/`, `gate-census6/`) showed the
world's brush draws binding registry textures of **1×1 / 2×1 /
1×8 px, levels=1**, with brush-scale UVs — and TEXCHK at-capture
agreeing they had *uploaded* at 1×1, the single texel being the
texture's average colour. TEXCHK at-upload showed why:
`td_iFirstMipLevel = 9..16` on world textures (fonts 0, logos 2).

CLAMPDUMP (one instrumented run, `gate-clamp/`) named the guilty
input in a single load:

```
clamparea=0  normsize=0  animsize=0  texnorm=9  texanim=7  maxdim=8192  skip=5..9
```

`RemoveOversizedMipmaps` (Texture.cpp, called from every
`CTextureData::Load_t`) clamps against `TS.ts_pixNormSize /
ts_pixAnimSize`. `TS` (Texture.cpp:60) is zero-initialised and is
written **only** by `UpdateTextureSettings()`, whose only callers
are the `TexturesInfo` console report and `ReloadTextures()`. The
desktop backends call `ReloadTextures()` from their mode-set tails
(Gfx_OpenGL.cpp:461, Gfx_Direct3D.cpp:744); **the CTR mode path
never calls either**, so TS stayed `{0}` for every session the
port has ever run. With a clamp area of 0, `ClampTextureSize`
strips every non-`TEX_CONSTANT` texture to its deepest mip — a
1×1 average-colour texel — at load. `TEX_CONSTANT` textures
(fonts, logos, menu art; exempt via the 4096×4096 constant area)
survived — which is why menus, fonts and loading art always
rendered while the world never did.

**Fix** (`Sources/Engine/Graphics/Gfx_CTR.cpp`, end of
`InitDriver_CTR`, mirroring the desktop contract at the same
point in the flow): call `UpdateTextureSettings()`, then `Reload()`
exactly the stock textures the bad clamp marked `TEX_DISPOSED`
(Reload re-reads each from its file and re-clamps with valid
settings). Prints a `TSFIX` receipt. (`ReloadTextures()` itself
was not called: it also mutes sound, and `_pSound` may not exist
yet at the lazy first-viewport-lock init.)

**Proof in the ship binary's own gate run** (`gate-ship2/`):
`SAM3DS B38 TSFIX settings populated; 77 stripped textures
reloaded`; TEXCHK at-upload histogram across 128 uploads is all
healthy sizes (128×128 ×40, 256×256 ×19, 64×64 ×16, 256×128 ×4,
…) with **zero 1×1**; named world textures upload full-size with
real content (Brick02.tex 256×128, c00=(155,124,79) ≠
ccc=(218,209,195); Doors002.tex 512×512). The `firstmip=4..6`
still printed beside them is the mex/pix creation offset (mex
extents are world-space); upload dims = mex>>firstmip = the
file's true pixel dims (file sizes confirm full-res data:
Brick02.tex 98,400 B, Doors002.tex 786,528 B in the .gro).

### Defect 2 — CONVICTED BY BRACKET, fix not yet landed: brush wrap

The ship gate's in-game frames still fail (`gate-ship2/`
shot-5-inworld-60, shot-6-after-skip): flat orange/green/red
slabs, stretched "explosion" triangles, green/white HUD blocks.

The VISCHK re-run on the ship binary (`gate-vischk38/
evidence-20261208-035924/`) splits the fetch chain cleanly. In
the **same frames** where the world is garbage, the probe strip
re-draws the world's most-bound **full-size** brush textures
pixel-correct — stone tiles, brick courses, a sandstone panel, a
detailed framed door (shot-5-inworld-90, shot-6-after-skip,
middle band). Upload ✓, texture data ✓, binding/fetch ✓ — for
full-size brushes, at UV [0,1].

The census in the same run records what the world's own draws
stage: name=433, **dims=256×256, levels=6, vtx=988,
s=[-169006,169993], t=[-170806,184984] (milli)** — UVs spanning
**±170 texture units**, while small/model textures sit inside
[0,1] and render correctly. ±170 UVs are legitimate engine
values *only* under REPEAT wrapping; under CLAMP_TO_EDGE every
fragment outside [0,1] takes the edge texel — flat slabs in each
texture's edge colour, exactly the failing frames. VISCHK's
[0,1] re-draws cannot acquit the wrap state (clamp and repeat
agree inside [0,1]) — which is why the pre-restart acquittals,
all measured at [0,1] or against 1×1 textures, never saw this.

Prime suspect: the effective wrap at brush binds. The wrapper's
bind-time `C3D_TexSetWrap` (Gfx_wrapper_CTR.cpp:3598–3604)
sources `_tpGlobal[unit].tp_eWrapU/V`, maintained by
`ctr_SetTextureWrapping` from engine `gfxSetTextureWrapping`
calls; uploads default to REPEAT/REPEAT (:3190). Open link:
whether the engine's brush path raises `GFX_REPEAT` on this
backend, and whether the bind path brushes actually use applies
it.

**Next lane, first experiment (one-line A/B, specified, not
run):** force `GPU_REPEAT, GPU_REPEAT` at the bind seam
(Gfx_wrapper_CTR.cpp:3598–3604) and log `_tpGlobal` at brush
binds; re-run the standing visual gate. If the world snaps into
detail, the root fix is to source wrap correctly (engine state
or the texture's own flags) and the A/B line comes back out.
The "explosion" geometry is **not** separately convicted — the
A/B frames will show whether it was the same artifact or an
independent vertex-stream fault.

### Residual symptoms (named, not convicted)

- **HUD green blocks** — persist in all B38 in-game frames. HUD
  draws are [0,1]-UV 2D; wrap does not explain them. Their own
  A/B is still owed (candidates: the deferred-upload/F1 path,
  the HUD texture population's upload timing).
- **Bottom-screen text as blocks** — seen only on the ENGINE's
  maroon loading screen (gate-ship2 load shots); the port's own
  bottom UI renders text correctly in menu and in-game states
  (gate-ship run 1 menu frames; gate-vischk38 in-game frames).
  Downgraded from a bottom-UI defect to part of the engine-drawn
  presentation family.
- **Load presentation in Azahar** (texture-tile top screen +
  maroon bottom bar) differs from B37's parchment shots; noted,
  not verdict-bearing.

## Gate record (standing visual gate, ship binary)

- Run 1 (`gate-ship/evidence-20261208-031720/`): selector PASS,
  menu PASS (legible, logo textured), TSFIX receipt collected.
  Run then went deaf in the menu and the Azahar + script died
  mid-poll (~03:40) with no in-world frames. Harness cause,
  recorded for the next runner: multiple crews share the X
  displays; window ids collide across displays (2097163 existed
  on both :96 and :97) and the script's WID can go phantom
  mid-run. Not a build property — the same script navigated the
  diag builds and run 2 fine.
- Run 2 (`gate-ship2/evidence-20261208-034452/`): full path —
  selector → menu → NEW GAME → load (1,585 entities) → game on
  → MOVE. **In-game stage FAIL** (frames cited above).
- VISCHK diagnostic run (`gate-vischk38/`): full path again;
  frames cited above.

## HELD register

- **F2 (texture units)** — HELD, unchanged: not spent in B38;
  the lane's evidence never reached a unit-count question.
- **F3 (persistent geometry)** — HELD, unchanged: same reason.
- **GSP park-probe arm** — still DISABLED (unchanged from B37);
  re-activation remains hardware-first or Route B (libctru
  accessor).
- **E1 tick conviction** — still reserved for hardware.
- **Colour bars census** — still uncollected.
- **SAMPLERCHK NOREAD** — superseded by VISCHK (standing).
- **Deferred-upload `td_pulFrames` use-after-free** (found by
  this lane pre-restart: the deferred-upload completion re-reads
  `td_pulFrames` after `SetAsCurrent` may have freed them) —
  HELD as a named latent bug; not fixed in B38 (the lane's
  budget went to the two convictions above; the fix touches the
  upload completion path and deserves its own gate).
- **CLAMPDUMP / VISCHK / TEXCHK instruments** — remain compiled
  in the (undelivered) B38 binary; VISCHK is marker-gated,
  CLAMPDUMP/TEXCHK are capped log prints. A delivered build
  should re-audit them.
- **Wrap A/B** — specified above; not run (see Defect 2).
- **HUD A/B** — not run; owed.

## Files

- Fix: `phase2/build38/Sources/Engine/Graphics/Gfx_CTR.cpp`
  (TSFIX block + `Stock_CTextureData.h` include).
- Instruments: `Texture.cpp` (CLAMPDUMP), build number 38 in
  `Sources/Engine/Base/Sam3DSBuild.h`.
- Packaging: `phase2/build38/packaging/build-cia-build38.sh`;
  outputs `builds/sam3ds-BUILD38-178.cia` (4,087,232 B, TMD
  v1.38.0 verified) + `.3dsx` — INTERNAL ONLY.
- Evidence: `phase2/build38/{gate-bigring,gate-passoff,
  gate-census,gate-census6,gate-clamp,gate-ship,gate-ship2,
  gate-vischk38}/`; living record
  `phase2/build38/conviction-log.md`.
- No repo-push staging (not a delivery-track build). No test
  card (nothing to hand Nate).
