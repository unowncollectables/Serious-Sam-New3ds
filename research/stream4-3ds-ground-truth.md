# Stream 4 — 3DS-Side Ground Truth for the Serious Sam Classic → New 3DS Port

**Date:** Dec 3, 2026 · **Scope:** verify/correct the New 3DS platform claims the
port plan (`~/workspace/serious-sam-full-plan.md`, esp. §0.2, §2.2, §3.4, §6.2)
rests on, against primary/technical sources: 3dbrew, devkitPro libctru/citro3d
**source code** (cloned and read directly — see Downloads), Azahar/Citra GPU
register headers, DMP's published PICA200 figures, and measured homebrew
write-ups.

**Verdict tags:** CONFIRMED / CORRECTED (correction stated) / UNVERIFIED.

## Downloads (per Nate's explicit permission, this stream)

All under `~/workspace/research_notes/serious-sam-deep/downloads/`:

| Repo | Source | Used for |
|---|---|---|
| `citro3d` | https://github.com/devkitPro/citro3d (depth-1 clone) | TEV count, draw-call command cost, texture allocation, render targets, fog/effect/light APIs — read from source, not docs |
| `libctru` | https://github.com/devkitPro/libctru (depth-1 clone) | NDSP formats/interp/sample rate, VRAM/linear allocators, GPU format enums |
| `ioQuake3DS` | https://github.com/masterfeizz/ioQuake3DS (depth-1 clone) | FPS-port practice: stereo disabled, render thread on core 2 |
| `3ds-examples` | https://github.com/devkitPro/3ds-examples (depth-1 clone) | Stereo/geoshader/fragment-light example patterns |

(Other folders in `downloads/` were pulled by sibling research streams.)

---

## 1. PICA200 via citro3d — combiners, fog, tests, submission, lighting

### 1.1 Texture combiner (TEV) stage count — CONFIRMED, and better than the plan assumes

- **6 TEV stages**, not 5. citro3d's context holds `C3D_TexEnv texEnv[6]`
  (`citro3d/source/internal.h:49`); `C3D_GetTexEnv(id)` accepts `id < 6`
  (`citro3d/source/texenv.c`). The hardware register map has
  `GPUREG_TEXENV0_*` … `GPUREG_TEXENV5_*` (3dbrew GPU/Internal Registers).
  DMP's older marketing sheet says "5-stage TEV pipeline" — that figure is
  stale relative to the silicon as reverse-engineered; the register map and
  citro3d both expose 6 usable stages. (citro3d quirk worth knowing: stages
  4–5 are register-offset by +2 because the combiner-buffer/fog registers sit
  between them in the register space — `if (id >= 4) id += 2;` in texenv.c.)
- Each stage: 3 sources for RGB and 3 for alpha, chosen independently from
  texture units 0–2, primary (vertex/fragment-lit) colour, secondary fragment
  colour, previous stage, previous-buffer, per-stage constant colour;
  operands include colour/alpha/one-minus/×2/×4 shifts; combine functions
  REPLACE, MODULATE, ADD, ADDSIGNED, INTERPOLATE, SUBTRACT, DOT3 (RGB),
  MULTIPLY_ADD, ADD_MULTIPLY; output scale ×1/×2/×4. Sources: citro3d
  `include/c3d/texenv.h`, Azahar/Citra `pica.h` TevStageConfig.
- **Budget for SE1's bread-and-butter pass** (base texture × lightmap/detail
  + coloured lighting): a typical SE1 surface needs ≈ stage 0 = base tex ×
  primary colour, stage 1 = lightmap modulate/add, stage 2 = detail or
  specular/bump contribution. That leaves **2–3 stages spare** for effects
  (specular, environment, fade tricks). The plan's claim (§2.2) that
  "PICA texture combiners handle this class directly" is **CONFIRMED with
  headroom** — multitexture is not the tight resource; see §3 for what is.
- Only **3 real texture units** (0–2) feed the combiners; unit 3 is the
  procedural-texture unit. SE1's base+lightmap+detail fits exactly; a
  4-texture material would need a second pass. Plan does not assume 4 —
  no correction, but the seam inventory (§2.2 item 2.0) should record it.
- **Fog does NOT consume a TEV stage.** PICA has a dedicated fog unit after
  the combiners: `GPUREG_FOG_COLOR`, a 256-entry fog LUT, and a linear-fog
  mode (`f = clamp(slope·depth + offset)`, ~8-bit factor precision; alpha
  unchanged) — 3dbrew GPU/Internal Registers, GPUREG_FOG_* and
  GPUREG_TEXENV_UPDATE_BUFFER fog modes (0=off, 1=linear, 5=LUT fog; plus
  "gas" volumetric modes). citro3d exposes it as `C3D_FogColor`,
  `C3D_FogLutBind`, `C3D_FogGasMode` (`citro3d/include/c3d/fog.h`).
  Plan §2.2 "native fog" — **CONFIRMED**, and it's free of combiner budget.
  Caveat from practice: the F-Zero GX homebrew port found its source game's
  shade-alpha fog could *not* be expressed by the fog unit and burned a
  combiner stage instead, with the fog unit as fallback — SE1's fog is
  conventional distance fog, so this should not bite, but it is the known
  failure shape if a specific SE1 haze effect looks wrong.

### 1.2 Alpha test, blending, stencil, depth — CONFIRMED, with the exact limits

From `citro3d/include/c3d/effect.h` and 3dbrew registers:

- Alpha test: `C3D_AlphaTest(enable, GPU_TESTFUNC, ref)` — full comparison
  function set. **CONFIRMED.**
- Blending: separate RGB/alpha blend equations + constant blend colour,
  plus colour logic ops (`C3D_ColorLogicOp`). Standard GL-style. **CONFIRMED.**
- Stencil: `C3D_StencilTest(enable, func, ref, inputMask, writeMask)` and
  `C3D_StencilOp(sfail, dfail, pass)` — a real 8-bit stencil, but it is
  **packed with depth**: depth formats are DEPTH16, DEPTH24, and
  DEPTH24_STENCIL8 (3dbrew GPUREG framebuffer format table: "24-bit depth +
  8-bit stencil"). You only get stencil if you pay for the 32-bit/pixel
  depth+stencil buffer. **CONFIRMED with cost attached** (see §2.3 math).
- Early depth test exists (`C3D_EarlyDepthTest`) — usable for the
  overdraw-heavy arenas. Bonus, not in the plan.
- Scissor test exists. Polygon offset exists (DMP feature list).

### 1.3 Render-to-texture / portals & mirrors — CONFIRMED possible, plan's cost framing CORRECTED in emphasis

- RTT is a first-class citro3d path: `C3D_RenderTargetCreateFromTex()` renders
  into a texture (renderqueue.c:317); the official examples ship a
  render-to-texture demo. PICA renders straight into the texture's memory —
  there is no copy/resolve step for the render itself.
- **The real cost of a live mirror is not the RTT mechanics, it's rendering
  the scene a second time** (extra vertex submission + fill through the same
  CPU-bound pipeline), plus the target's VRAM (a 256×256 RGBA8 target +
  depth = 256 KiB + 256 KiB). At TFE/TSE's "rare" portal counts the plan's
  degrade decision (§2.2) stands, but the reason should be recorded as
  *scene re-render cost*, not "RTT is expensive on PICA" — a single small
  live mirror is affordable; several per frame are not.
- Display path note: getting a rendered target to the LCD goes through a GX
  DisplayTransfer (`C3D_SyncDisplayTransfer`, renderqueue.c) — a DMA, not a
  CPU copy.

### 1.4 Vertex submission model — CONFIRMED (command-buffer, GX-submitted), with a measured per-draw command count

- citro3d does **not** talk to the GPU per call. It appends register writes
  to a command buffer in linear memory; at frame end the buffer is handed to
  GSP via `GX_ProcessCommandList` (renderqueue.c:194). GPU commands are
  8-byte (parameter, header) pairs (3dbrew GPU/Internal Registers).
- **Per-draw cost, from source:** `C3D_DrawArrays` appends exactly **11
  command writes** (primitive config, restart, index-buffer config, vertex
  count, vertex offset, 2× geostage config, 2× draw-func, draw trigger,
  post-vertex-cache clear — `citro3d/source/drawArrays.c`). `DrawElements`
  is comparable. On top of that, `C3Di_UpdateContext()` runs before every
  draw and emits commands **only for dirty state** (framebuffer, viewport,
  scissor, program, attribs, uniforms, texenvs, lights, fog — dirty-flag
  gated, base.c). So the CPU cost model is: ~11 fixed writes/draw +
  state-change writes only when state actually changed. Batching by
  material/state is therefore worth real money; state churn is the enemy,
  exactly as the plan's §4.3 stereo notes assume.
- Vertex data itself lives in attribute buffers in linear memory or VRAM;
  the GPU fetches it — the CPU never touches vertices per frame unless the
  app rewrites the buffer. There is also an immediate mode
  (`citro3d/source/immediate.c`; 3dbrew "Immediate-Mode Vertex Submission")
  that inlines float4 vertices into the command buffer — for small/UI draws
  only, as 3dbrew warns.
- Plan §6.3's "Render — CPU submission ≤4 ms" line item is the right shape;
  §3 below gives the one public per-draw CPU measurement found.

### 1.5 Geometry shader — CONFIRMED present; relevance to SE1: ~none

- PICA's Primitive Engine is a geometry-shader unit using the same ISA as
  the vertex shaders; with it disabled it acts as a **fourth vertex
  processor** (otherwise 3 vertex processors) — 3dbrew Hardware page.
  citro3d/picasso support geometry shaders (`C3DiF_GshCode` path in base.c;
  3ds-examples ships `geoshader` and `loop_subdivision` examples).
- For a fixed-function GL1.x engine: no SE1 feature needs GS. The only
  relevance is negative/positive trivia — leave the Primitive Engine
  disabled so it works as a 4th vertex pipe. Plan makes no GS claim;
  **no correction**, recorded so Phase 0 doesn't go looking for one.

### 1.6 Fixed-function lighting — CONFIRMED: 8 lights, LUT-based per-fragment option

- citro3d `C3D_LightEnv` holds `C3D_Light* lights[8]` (light.h:57) —
  **max 8 simultaneous lights**, each with position/direction, two specular
  components, distance attenuation and spotlight control.
- Two lighting resolutions: classic per-vertex (primary colour from the
  vertex stage) and PICA's **fragment lighting**: the vertex shader outputs
  a per-vertex quaternion (surface-local frame), interpolated per fragment,
  with dot products used as indices into **programmable LUTs** (diffuse D0/D1,
  specular, Fresnel, reflection RGB, distance/spot) — 3dbrew Hardware;
  citro3d `lightlut.h`, `C3D_LightEnvLut`. This supports Blinn-Phong,
  Cook-Torrance, Ward-style models per 3dbrew.
- SE1's lighting (vertex-coloured + lightmaps doing most of the work) fits
  trivially inside this. **CONFIRMED.** The 8-light cap only matters if the
  backend tries to map SE1 dynamic lights 1:1 in a scene with >8 active —
  the seam inventory should note the cap; SE1's own era hardware had the
  same class of limit.

---

## 2. Texture formats, tiling, VRAM layout

### 2.1 Full native format list — CONFIRMED (14 formats)

From Azahar/Citra `pica.h` TextureFormat (mirrors 3dbrew GPU texture-format
registers) and citro3d/libctru GPU_TEXCOLOR:

| # | Format | bpp | Notes |
|---|---|---|---|
| 0 | RGBA8 | 32 | |
| 1 | RGB8 | 24 | |
| 2 | RGB5A1 (RGBA5551) | 16 | 1-bit alpha — cutout only |
| 3 | RGB565 | 16 | no alpha |
| 4 | RGBA4 (RGBA4444) | 16 | 4-bit alpha |
| 5 | IA8 (LA8) | 16 | luminance+alpha |
| 6 | RG8 / HILO8 | 16 | two-channel / height data |
| 7 | I8 (L8) | 8 | |
| 8 | A8 | 8 | |
| 9 | IA4 (LA4) | 8 | |
| 10 | I4 (L4) | 4 | |
| 11 | A4 | 4 | |
| 12 | **ETC1** | 4 | compressed RGB, **no alpha** |
| 13 | **ETC1A4** | 8 | ETC1 RGB + separate 4-bit alpha |

Plan §6.1's policy (ETC1 opaque / ETC1A4 alpha / RGBA5551+RGB565 escape
hatch) uses real formats correctly — **CONFIRMED**. One addition the plan
doesn't mention: RGBA4444 is often the better escape hatch than 5551 when
the texture needs *graded* alpha but not colour precision.

### 2.2 ETC1/ETC1A4 decode behaviour and artifacts — CONFIRMED risk, plan's escape hatch is the right answer

- ETC1 is decoded in hardware (it's a native format, sampled directly — no
  CPU decode, no expansion in memory; the 4 bpp is what sits in VRAM/FCRAM
  and what crosses the bus). ETC1A4 stores alpha as a separate 4-bit plane
  alongside the ETC1 blocks (8 bpp total).
- Artifact profile (format-inherent, documented in the ETC literature and
  encoder comparisons): ETC1 works on independent 4×4 blocks, each with two
  base colours and a per-pixel intensity table. Consequences: **smooth
  gradients band and show block-boundary striping** (horizontal striping is
  the classic tell), and high-frequency multi-hue detail within a block
  smears. The canonical demonstration: in an Android live-wallpaper ETC1 vs
  ETC2 comparison, ETC1 showed visible horizontal/vertical stripe artifacts
  and the authors kept their **sky uncompressed** specifically because
  "ETC1 introduces the most noticeable distortions in textures with smooth
  gradients"; PlayCanvas users report the same banding on ETC1 lightmaps.
- Applied to Sam: **skyboxes and sand/sky gradients are exactly the worst
  case** — large, smooth, low-frequency colour ramps filling half the
  screen in Dunes/Hatshepsut. The plan's converter error-metric escape hatch
  (§6.1) is therefore not a nicety; expect skybox faces and big gradient
  textures to trip it and land in RGB565 (2 bytes/px, 4× ETC1's footprint).
  The converter should special-case skyboxes by class, not wait for the
  error metric. **Plan claim CONFIRMED; emphasis CORRECTED** — budget VRAM
  assuming skies are RGB565.
- RGB565 trade-offs: 5/6/5 bits → visible banding on gradients too (worse in
  red/blue than green), but no block artifacts and no hue smearing; dithering
  at conversion time hides most of it at 400×240. RGBA5551: same colour
  depth as 565 minus one green bit, alpha is binary. RGBA4444: uniform
  4-bit channels — banding everywhere, but real alpha gradation.

### 2.3 Tiling, size limits, VRAM layout — CONFIRMED, with the framebuffer math the plan left vague

- **Morton (Z-order) tiling is mandatory** for GPU-sampled textures: data is
  organised in 8×8-pixel tiles with Morton-ordered pixels inside
  (tex3ds/converter's job — plan §6.1 already does this PC-side;
  **CONFIRMED**). Dimensions must be powers of two, **max 1024×1024**
  (citro3d texture validation).
- **VRAM is 6 MiB total, in two 3 MiB banks (A and B)**; libctru's
  allocator never lets an allocation cross a bank boundary
  (`vramAllocAt`, libctru changelog 2.1.0). citro3d's render-target creator
  deliberately puts a target's depth buffer in the *opposite* bank from its
  colour buffer when it can (renderqueue.c:289) — bank contention is a real
  layout concern, not trivia.
- Framebuffer math at the plan's targets (computed from the formats above):
  - Top screen, one eye, 400×240 = 96,000 px: RGBA8 colour = 375 KiB;
    DEPTH24_STENCIL8 = 375 KiB; RGB565 colour = 187.5 KiB.
  - Stereo top: 2× colour. citro3d stereo targets can **share one depth
    buffer** (linked targets, renderqueue.c) → stereo RGBA8 total =
    750 KiB colour + 375 KiB depth ≈ **1.10 MiB** (1.46 MiB if depth is
    per-eye).
  - Bottom screen 320×240 RGBA8 + depth ≈ 0.59 MiB (usually run without
    depth in this plan's design → 0.29 MiB).
  - **Total worst case ≈ 1.7–2.1 MiB of the 6 MiB**, leaving **≈ 3.9–4.3 MiB
    of VRAM** for VRAM-resident textures and portal targets. Plan §6.2 says
    "the working set fits with the framebuffers resident; exact split is a
    Build 2 measurement" — the split is now bounded: **~4 MiB is the
    VRAM texture budget, not ~6**. CORRECTED (tightened).
- **Correction to §6.2's texture-residency model:** textures do *not* have
  to live in VRAM. citro3d allocates a texture in VRAM only if asked
  (`p.onVram ? vramAlloc : linearAlloc`, texture.c:77); otherwise it sits in
  **linear FCRAM and the GPU samples it from there directly**. So the
  "24 MB FCRAM texture residency → upload to 6 MB VRAM working set" model
  in §6.2 is one possible policy, not the hardware's requirement. The real
  trade: VRAM-resident = no FCRAM-bus contention with CPU/display;
  FCRAM-resident = no VRAM cap, but texture fetches share the 6.4 GB/s bus.
  Uploads FCRAM→VRAM go by GX DMA (`GX_TextureCopy` /
  `C3D_SyncTextureCopy`, renderqueue.c:405) — the CPU only queues them.
  No public MB/s measurement of that DMA path was found (see §7).

### 2.4 The 6.4 GB/s bus figure — CONFIRMED as the New 3DS FCRAM peak

256 MB FCRAM @ 6.4 GB/s on New 3DS (vs 128 MB @ 3.2 GB/s on Old) — the
figure the audit/plan cite is the console's published FCRAM bandwidth
(Wikipedia's sourced spec table). It is a *peak shared* number: CPU, GPU
texture/vertex fetches, display scanout and DSP all draw from it.
**CONFIRMED as peak; treat as shared, not GPU-private.**

---

## 3. Measured throughput — what is actually published

### 3.1 Vendor peaks (DMP) — real but marketing-grade

DMP's PICA200 leaflet: **15.3 Mtriangles/s and 800 Mpixel/s at 200 MHz**.
Linear clock scaling to the 3DS's 268 MHz gives ≈ 20.5 Mtri/s and
≈ 1.07 Gpixel/s — an extrapolation, not a measurement. Other DMP-era
material quotes different geometry numbers (up to "40 Mtri/s @ 100 MHz"
in secondary write-ups), so DMP's own figures are internally inconsistent
across documents. Use the leaflet pair as an upper bound only.
At Sam-relevant rates: 20.5 Mtri/s ≈ 683k triangles per 30 fps frame —
far above anything SE1 submits; **geometry throughput is not the wall;
submission CPU and fill/overdraw are**, consistent with the plan's framing.

### 3.2 Homebrew measurements — the honest state of the literature

- **Per-draw CPU cost: one solid public measurement.** The F-Zero GX
  3DS port's postmortem (hypnotize.works, Old 3DS hardware probes) reports
  a calibrated **DrawProbe: 10.9 µs CPU per draw** on the **Old 3DS**
  (268 MHz, their interpreter path). That is *their* path's cost (display-list
  walk + citro3d), not citro3d's floor — citro3d's own floor is the
  ~11 command writes + dirty-state work of §1.4 — but it is the only
  published per-draw number found, and it prices the danger correctly:
  at 10.9 µs, 1,000 draws ≈ 10.9 ms of Old-3DS CPU. On the New 3DS
  (804 MHz, L2) the same work should cost roughly a third, but **no
  published New 3DS per-draw measurement was found** — Build 2 must
  produce it. UNVERIFIED for New 3DS specifically.
- **No public homebrew benchmark of raw PICA200 triangle throughput or
  fill rate on hardware was found** (no citro3d microbenchmark write-up;
  emulator docs describe behaviour, not rates). The F-Zero postmortem's
  frame breakdowns are the closest real data: e.g. Old 3DS race frame with
  GPU busy 3.6 ms against ~96 ms wall in the unoptimised build (CPU-bound,
  GPU nearly idle), and post-optimisation per-category CPU costs (track
  4.13→1.35 ms, machines 4.05→1.09 ms by moving transforms to the GPU and
  retaining meshes). The transferable lesson for Sam: **on this platform
  the CPU-side walk/submission is the cost; baking/retaining geometry and
  letting the GPU transform is where the wins were** — direct support for
  the plan's §4.2 direction.
- Azahar/Citra GPU docs (pica.h register model) corroborate all of §1–2
  structurally but publish no throughput numbers.

---

## 4. Stereo cost — measured accounts

- **Naive stereo = full double submission.** citro3d's own examples and
  the standard pattern render the scene twice (left target, right target),
  doubling draw calls and vertex submission — the plan's §2.2/§4.3 claim
  is **CONFIRMED as the default cost shape**.
- **But "more than doubles frame time" (the audit's kill line) is not what
  the one measured account shows.** The F-Zero port's stereo work
  (hypnotize.works postmortem, Old 3DS hardware):
  - Legacy double-submission stereo: race ≈ **19.8 ms vs 16.5 ms mono
    (+20%)**, with frame-begin GPU wait rising 3.3 → 6.6 ms — i.e. the
    second eye was substantially GPU/fill cost, not double CPU cost,
    because their CPU-side culling/state work was already shared by
    construction of their renderer.
  - Their shipped optimisation: emit the frame body **once** into the
    command buffer, then have the GPU jump to a short right-eye prologue
    (second command-buffer channel) and re-run the body with a per-eye
    uniform offset — **one CPU submission for both eyes**. Result: 3D
    races at 59.7–59.8 fps on Old 3DS (vs 56.4/59.3 baseline probes),
    3D menus 40.2 → 44.6 fps.
  - Their later ceiling probe concluded Old 3DS 3D was **CPU-bound, not
    GPU-bound** (idling the GPU first didn't cheapen the frame).
- **Shared culling in practice:** the visibility set at 3DS interaxial
  distances is nearly identical per eye — the plan's §4.3 judgement is
  corroborated by the F-Zero design (one cull/walk, two GPU passes over
  the same body). The catch: citro3d has **no built-in** "replay this
  command buffer with a different uniform" stereo API — the F-Zero trick
  required writing PICA command buffers below citro3d. In citro3d proper,
  the achievable version is: cull once, submit twice (draw calls ×2,
  culling ×1). Plan §4.3's pricing should assume **draw-call CPU ×2,
  everything else ×~1.2–1.5**, not frame time ×2 — and the Build 2 kill
  line ("stereo more than doubles frame time") is, on this evidence,
  **unlikely to trigger from stereo alone**; if it triggers, it will be
  because mono was already submission-saturated. CORRECTED (kill-line
  expectation recalibrated, not removed).
- ioQuake3DS (the closest FPS precedent) simply **disables stereo**
  (`glConfig.stereoEnabled = qfalse`, code/ctr/ctr_glimp.c) — evidence
  that at least one FPS port judged it not worth it, but it predates the
  shared-submission techniques above and offers no measurement.

---

## 5. NDSP audio

- **24 voices — CONFIRMED.** libctru NDSP exposes channels 0–23; the DSP
  firmware mixes them. (OpenDSP, the 2026 open-source DSP firmware,
  independently confirms "24 simultaneous audio voices" for the stock API
  surface.)
- **Mixing cost model — CONFIRMED as plan assumes (§3.4):** the DSP does
  sample decode, resampling/interpolation, per-channel filters (simple +
  biquad IIR), gains, aux buses (delay/reverb) and the final mix. The
  ARM11 CPU cost is only: fill wave buffers (which must live in **linear
  memory** — the DSP DMA-reads them by physical address), queue them
  (`ndspChnWaveBufAdd`), and respond to the per-buffer callback/interrupt.
  There is no per-sample CPU work. Plan's ≤1 ms audio CPU budget (§6.3)
  is realistic for the feed side.
- **Output rate: 32,728 Hz** — `NDSP_SAMPLE_RATE = SYSCLOCK_SOC/512`
  (libctru ndsp.h / os.h: 16,756,991/512 ≈ 32728.1). Not 32,000, not
  44,100. **Converter implication:** resample SFX/music to 32728 Hz (or a
  clean divisor relationship) at build time, or the DSP's resampler does
  it live per voice — it can, but polyphase quality costs DSP cycles.
- **Interpolation options — CONFIRMED:** `NDSP_INTERP_POLYPHASE` (best,
  most DSP cost), `NDSP_INTERP_LINEAR`, `NDSP_INTERP_NONE`
  (libctru channel.h). Per-channel selectable.
- **ADPCM — CORRECTED in format name, with a converter consequence:**
  NDSP's compressed format is **DSP-ADPCM — the GameCube format**
  (4 bits/sample, per-channel 16-coefficient predictor set via
  `ndspChnSetAdpcmCoefs`), *not* IMA-ADPCM. Plan §3.4 names "IMA-ADPCM WAV"
  as a candidate runtime format — **that exact format is not playable by
  NDSP**. The converter must encode to DSP-ADPCM (encoder must choose
  coefficients; tooling exists in the homebrew ecosystem) or ship PCM.
  Also supported natively: PCM8 and PCM16, mono and stereo.
- **Music decode — CORRECTED against plan §3.4's candidate list:** the
  stock DSP firmware decodes **no** Vorbis/MP3/Opus. "Low-bitrate Vorbis
  decoded on the DSP-side path" is not available on the stock stack —
  Vorbis would be decoded on the ARM11 CPU and fed as PCM (a real CPU
  line item the plan's §6.3 audio budget doesn't carry), or the music is
  transcoded to DSP-ADPCM/PCM and streamed (the plan's other candidate,
  and the right one). (The third-party OpenDSP firmware added DSP-side
  Vorbis/Opus/MP3 decode in 2026, but depending on a replacement DSP
  firmware is a new project risk, not a plan assumption.)
- **Streaming from SD — CONFIRMED practical:** the standard pattern
  (double/triple wave-buffer ring in linear memory, refill on callback
  from an SD read thread) is what every 3DS music player/port does;
  NDSP wave queues are built for it. SD throughput is the only soft spot
  (see §6.5) — at ADPCM rates (32728 Hz mono ≈ 16 KB/s) it is a non-issue;
  even stereo PCM16 at 32728 Hz is only 128 KiB/s.

---

## 6. Platform mechanics

### 6.1 The big-memory profile — CORRECTED number: 178 MB, and it's an exheader mode, not "APPMEMTYPE" alone

- 3dbrew's ExHeader page is authoritative: the New3DS system mode lives in
  Flag2 bits 0–3 of the exheader's ARM11 local capabilities:
  0 = Legacy, **1 = Prod (124 MB usable)**, **2 = Dev1 (178 MB usable)**,
  3 = Dev2 (124 MB). In RSF terms this is `SystemModeExt` (with
  `SystemMode` being the Old3DS field: Prod = 64 MB, Dev1 = 96 MB…).
  The plan's "176 MB profile" (§0.2, §6.2) is **2 MB off the documented
  figure: Dev1 gives 178 MB usable**. (The 176 figure circulates in
  secondary sources — e.g. Copetti's architecture write-up says "up to
  176 MB" — which is presumably where the plan got it; 3dbrew's exheader
  table and the dev-unit Config menu both say 178 for snake Dev1. The
  §6.2 budget table should be re-based to 178, or keep 176 as a
  self-imposed cap and say so.)
- **How it's requested:** RSF → makerom → exheader. For a CIA the
  AccessDesc (the signed limitation copy) must permit the value or
  Process9 rejects the exheader — for homebrew CIAs built with a custom
  RSF this is self-consistent; for **.3dsx homebrew the app inherits the
  host title's mode** (relevant to Phase 0's early iterations: a .3dsx run
  under a 124 MB host does not get 178 MB no matter what its code wants).
- **What it costs:** the extra memory comes out of the system/applet
  region. Dev-unit documentation for snake Dev1 notes **"No
  browser/Miiverse"** — library applets that need their own large
  allocations are unavailable/reduced in the big-memory modes, and
  switching modes costs a **system reboot into the mode** at launch
  (APPMEMTYPE mechanism: the console reboots and boots the title without
  the full HOME Menu memory footprint). HOME suspend still works, but
  the plan should not assume browser/applet multitasking alongside.
  New 3DS-only titles only — an Old 3DS ignores the field (its own cap
  is 96 MB Dev1), consistent with the plan's New-3DS-only stance.

### 6.2 804 MHz + L2 — CONFIRMED mechanism; one implementation gotcha in 3dbrew

- Exheader Flag1: bit 0 = `EnableL2Cache`, bit 1 = `cpuspeed_804MHz`
  (3dbrew ExHeader). RSF spellings: `CpuSpeed: 804MHz`,
  `EnableL2Cache: true`. The L2 is a 2 MB L2C-310 (3dbrew Memory layout).
- **Gotcha worth a Build 0 log line:** 3dbrew notes an NS bug/behaviour —
  when launching via APT, the value NS passes to
  `PTMSYSM:ConfigureNew3DSCPU` is derived **only from the cpuspeed field;
  the code to load/check the cache field "appears to be missing"**, and
  the sent value is always 0x0 or 0x3. Practical upshot: set **both**
  flags, and verify the actual clock/L2 state from the running app
  (timing loop / the L2C register bit 3dbrew documents) rather than
  trusting the RSF — exactly the kind of thing Nate's Build 0 log should
  assert. No thermal caveat is documented anywhere in 3dbrew/homebrew
  sources: 804 MHz is the silicon's designed New 3DS mode (HOME Menu
  itself runs at 804 MHz), the caveat in the wild is only *battery* and
  the fact that titles without the flag run app cores at 268 MHz.
  **No thermal throttling behaviour found — UNVERIFIED as a negative, but
  no source reports any.**

### 6.3 Cores — CORRECTED picture: 2 full app cores + gated extras, not "quad-core for the app"

- Old model: core 0 = appcore, core 1 = syscore (system). New 3DS adds
  cores 2 and 3. Per 3dbrew (CreateThread / kernel capabilities):
  - **Core 3 is never available** to a non-BASE (application) process —
    `processorid==3` returns an error; core 3 is the face-tracking/system
    core in practice.
  - **Core 2 requires the exheader kernel-flags bit 0x2000**
    ("Process has access to CPU core 2", ExHeader ARM11 kernel flags
    bit 13) — RSF: `CanAccessCore2: true`.
  - Core 1 (syscore) can lend ~30% of its time to app threads in the
    Horizon scheduler model, but it is not an app core.
- So a normal New 3DS app gets: **core 0 (100%), core 2 (100%, if the
  flag is set), and a slice of core 1**. "Quad-core 804 MHz" (plan §0.2's
  hardware shorthand, inherited from spec sheets) overstates what the
  process can schedule on. For the plan this is mostly good news: there
  *is* a real second full core for the §4.2 "bounded workload" (audio
  feed, texture upload, render submission) — and ioQuake3DS already does
  exactly this, creating its render thread on processor 2 on New 3DS
  (`threadCreate(..., isN3DS ? 2 : 1, ...)` in ctr_glimp.c, read from the
  clone). The plan's "engine is essentially single-threaded; threading is
  a scalpel" position is **CONFIRMED as the right default**, with core 2
  as the scalpel's handle. CORRECTED only in the spec-sheet framing.

### 6.4 devkitARM toolchain & 2001 C++ — CONFIRMED workable; plan's caution points verified, one softened

- Current devkitARM ships **GCC 15.2.0** (arm-none-eabi; evidenced by
  current devkitPro installs' `lib/gcc/arm-none-eabi/15.2.0` paths in
  2026 dev reports). That means full C++17 by default
  (`-std=gnu++17` is GCC 15's default dialect) and usable C++20/23 —
  the plan's strategy of **pinning `-std=gnu++98`-family per the
  community line's needs is available and wise**, since a modern default
  dialect *will* reinterpret/reject some 2001 idioms. CONFIRMED.
- Exceptions and RTTI: devkitPro's libstdc++ is complete — exceptions and
  RTTI **work** on 3DS (they are not disabled by the platform); many
  homebrew projects disable them for size/speed, but nothing forces it.
  Static initialisation runs through the normal crt/__init_array path.
  Plan §1.4's "no exceptions/RTTI assumptions beyond what the code uses"
  is safe either way. CONFIRMED (no hidden blocker).
- **Unaligned access — plan §1.4 CORRECTED (softened):** the plan says
  misaligned loads "are crashes here… found by hardware, one at a time."
  The ARM11 MPCore TRM says ARMv6 added **hardware unaligned word/halfword
  load/store support** (CP15 U bit), and the default configuration
  (U=1, A=0) makes ordinary unaligned scalar accesses *work*, at a
  performance cost. What still faults regardless: unaligned
  **LDM/STM, LDRD/STRD, LDREX/STREX, coprocessor (VFP) transfers**, and
  any unaligned access to Device/Strongly-ordered memory. So the real
  3DS failure shape is narrower than the plan fears: packed-struct scalar
  reads mostly survive (slowly); the crashes will come from unaligned
  64-bit/VFP/multi-register accesses — typically `memcpy`-into-struct and
  cast-pointer patterns in file-format code. Still a real tail (and GCC's
  own struct-packing choices matter), but Phase 0 should expect
  *fewer* alignment crashes than §1.4 budgets for, and more *silent
  slowdowns* from unaligned hot data. Also note VFP is **VFPv2** (no
  VFPv3/NEON extras) — consistent with the audit's no-NEON finding.
- Arch flags in the plan (`-march=armv6k -mtune=mpcore -mfloat-abi=hard
  -mtp=soft`) match what libctru/3ds projects actually use (confirmed in
  multiple independent 3DS build setups). CONFIRMED.

### 6.5 SD throughput — UNVERIFIED (no rigorous public benchmark)

- No controlled, published New 3DS SD sequential-read benchmark was found.
  What exists is anecdote: GBAtemp reports of the SD bus supporting "up
  to 25 MB/s" (theoretical bus figure, unsourced), FBI install rates
  around ~2 MiB/s (that path includes NAND writes + crypto, so it is not
  an SD-read number), and a recurring community claim of a ~3 MB/s
  practical cap. None of these is a measurement of raw `fs:USER` reads.
- For this plan the exposure is small: Sam loads whole levels at load
  time (even 3 MB/s loads a 10 MB level in ~3 s) and streams only music
  at ≤128 KiB/s. **Mark UNVERIFIED; recommend Build 0/1 log actual
  level-load MB/s** (the plan's §5.2 load-time work will produce this
  number anyway).

### 6.6 libctru allocators — CONFIRMED behaviours the plan should design around

- **Linear memory:** a physically-contiguous region where vaddr == paddr
  offset — required for anything the GPU or DSP DMA touches (vertex
  buffers, command buffers, NDSP wave buffers). libctru 2.0+ defaults:
  **32 MB of linear heap** reserved, with *all remaining APPLICATION
  memory given to the regular heap* (libctru changelog). Under the
  178 MB profile the linear carve-out does not grow automatically —
  GPU/DSP-visible allocations compete for that linear pool unless the
  app adjusts it. This is a real §6.2 budget item the plan's table
  doesn't currently have: vertex/command/texture staging all draw from
  linear, not from the headline 178.
- **VRAM allocator:** bank-aware (A/B, 3 MiB each, no cross-bank
  allocations, 0x80 alignment) — see §2.3.
- **Regular heap:** sized from the resource-limit SVCs at startup
  (libctru detects the actual APPMEMTYPE layout), so the same binary
  sees 124 vs 178 correctly. CONFIRMED.
- Fragmentation: both allocators are free-list/pool allocators
  (`mem_pool.cpp` in libctru source) with no compaction — the plan's
  16 MB "fragmentation slack" (§6.2) is justified; the F-Zero port's
  practice (reserve one arena at boot for retained geometry, never free
  per-level) is the proven pattern.

---

## 7. Could not verify

1. **New 3DS per-draw-call CPU cost in citro3d** — only the Old 3DS
   interpreter-path figure (10.9 µs/draw, F-Zero port) exists publicly.
   Build 2 must measure it.
2. **Raw PICA200 triangle/fill throughput measured on hardware** — only
   DMP vendor peaks (internally inconsistent across DMP documents).
3. **GX DMA (TextureCopy) FCRAM→VRAM bandwidth in MB/s** — mechanism
   confirmed from citro3d source; no published rate.
4. **New 3DS SD sequential read throughput** — anecdotes only (§6.5).
5. **Thermal behaviour at sustained 804 MHz** — no source reports
   throttling; absence of evidence, recorded as such.
6. **Whether citro3d stereo targets share depth by default in the
   canonical stereo example path** — linked-target sharing exists in
   renderqueue.c; the exact default in the shipped stereo examples was
   not exhaustively traced. The §2.3 math brackets both cases.
7. **DSP voice-stealing/polyphase cost ceiling** (how many of the 24
   voices can run polyphase + biquad simultaneously before the DSP
   saturates) — no published measurement; the DSP is closed firmware.
   Sam's voice counts are far below any plausible ceiling, but the
   number itself is UNVERIFIED.

## 8. Net effect on the plan (one paragraph)

The plan's 3DS claims survive contact with the sources unusually well:
6 TEV stages (not 5) with fog on its own unit, 8 LUT lights, real
stencil, RTT, 24 DSP voices with hardware mixing, and the 804 MHz + L2 +
core-2 flags are all real and RSF-settable. The corrections that matter:
**(a)** the big profile is **178 MB, not 176** (3dbrew exheader), and it
costs the browser/applets and a mode reboot; **(b)** VRAM texture budget
is **~4 MiB after framebuffers**, but textures may also live in FCRAM —
§6.2's residency model is a policy choice, not a constraint;
**(c)** NDSP's compressed format is **DSP-ADPCM (GameCube), not
IMA-ADPCM**, and stock DSP firmware decodes **no Vorbis** — §3.4's
candidate list needs those two edits; **(d)** stereo's kill line is
miscalibrated — measured homebrew stereo cost +20% frame time with
shared culling, and a single-submission technique exists below citro3d;
**(e)** unaligned-access crashes will be **rarer and narrower** than
§1.4 expects (multi-word/VFP cases), with silent slowdowns the bigger
risk; **(f)** "quad-core" overstates app access — plan on core 0 +
core 2 (flag-gated) + a slice of core 1. None of these change a phase
gate; (b), (c) and (f) change budget tables and converter choices.

## Sources

- 3dbrew — GPU/Internal Registers: https://www.3dbrew.org/wiki/GPU/Internal_Registers
- 3dbrew — GPU/Programming Guide: https://www.3dbrew.org/wiki/GPU/Programming_Guide
- 3dbrew — Hardware (PICA200, clocks, L2): https://www.3dbrew.org/wiki/Hardware
- 3dbrew — NCCH/Extended Header (system modes, Flag1/Flag2, core-2 kernel flag): https://www.3dbrew.org/wiki/ExHeader
- 3dbrew — Memory layout (VRAM 0x18000000 6 MiB, L2C-310): https://3dbrew.org/wiki/Memory_layout
- 3dbrew — Multi-threading / CreateThread (core availability rules): https://docs.mikage.app/Multi-threading/
- citro3d source (cloned): https://github.com/devkitPro/citro3d — `source/internal.h`, `source/texenv.c`, `source/drawArrays.c`, `source/base.c`, `source/texture.c`, `source/renderqueue.c`, `include/c3d/{texenv,fog,effect,light}.h`
- libctru source/docs (cloned): https://github.com/devkitPro/libctru — `include/3ds/ndsp/channel.h`, NDSP sample-rate define, Changelog (VRAM banks, heap/linear defaults); https://libctru.devkitpro.org/vram_8h.html
- Azahar/Citra PICA register header (texture formats, TEV sources): https://sillymon.ch/cgit/Citron/tree/src/video_core/pica.h
- DMP PICA200 published specs (15.3 Mtri/s, 800 Mpix/s @ 200 MHz; 24-bit depth, 8-bit stencil, RTT): https://en.wikipedia.org/wiki/PICA200
- F-Zero GX 3DS port postmortem (per-draw µs, stereo measurements, category costs): https://hypnotize.works/gdx-3ds/postmortem/native.html
- ioQuake3DS source (cloned): https://github.com/masterfeizz/ioQuake3DS — `code/ctr/ctr_glimp.c` (stereo disabled; render thread on core 2)
- OpenDSP (24 voices, PCM8/16 + DSP-ADPCM, interpolation modes): https://gbatemp.net/threads/release-opendsp-open-source-dsp-firmware-for-nintendo-3ds.685462/
- ETC1 gradient/sky artifacts: https://sudonull.com/post/124146-OpenGL-ES-30-in-Android-43-ETC2-texture-compression ; https://forum.playcanvas.com/t/etc1-and-lightmap-compression-banding-issues/8006.rss
- ARM11 MPCore TRM (ARMv6 unaligned support and its exceptions): https://support.arm.com/documentation/ddi0360/e/unaligned-and-mixed-endian-data-access-support/unaligned-access-support/armv6-extensions
- APPMEMTYPE / memory modes context: https://blink.copetti.org/writings/consoles/nintendo-3ds/operating-system/ ; dev-unit memory modes: https://www.3dbrew.org/w/index.php?title=3DS_Development_Unit_Software&oldid=17589
- New 3DS FCRAM bandwidth (256 MB @ 6.4 GB/s): https://en.wikipedia.org/wiki/Nintendo_3DS_XL
