# Patch 24 — Build 18: budget the resource that ran out (command-buffer fix + texture-verdict instrumentation)

Build 18 (UniqueId 0x53A13, CTR-P-SAM19, title
0x00040000053A1300). Input evidence, two documents:

1. `phase2/crash-analysis-build17.md` — the conviction.
   Build 17 died on HARDWARE at ~frame 7,500 to a deliberate
   `svcBreak(USERBREAK_PANIC)` from libctru
   `GPUCMD_AddInternal`'s guard (gpu.c:28): the citro3d
   command buffer (65,536 words) was within 2 words of full
   when `C3Di_EffectBind` tried a routine 2-word
   `GPUREG_DEPTHMAP_SCALE` write. Chain proven from the
   dump: `GPUCMD_Add ← C3Di_EffectBind ← C3Di_UpdateContext
   ← C3D_DrawElements ← ctr_DrawElements`. Root cause: the
   Build 5 GX budget counts GX *queue submissions*, and
   `ctr_DrawElements` never books one — a draw flood fills
   the command buffer invisibly (~80–150 words/draw; the
   fatal burst staged ≥42 MB through the ring, five full
   rewinds, ~450–800 draws). The five RING rewinds were the
   same flood seen from the staging side; the ring code is
   exonerated and is NOT touched by this patch.
2. `phase2/hardware-verdict-build17.md` — the full hardware
   verdict (enum fix confirmed on hardware; ~6,300–6,600
   in-world frames; regmiss=117 benign/closed; controls
   .ctl unverdictable from logs — the engine logs nothing
   about input, so only Nate's hands can verdict it).

Plus `phase2/night-shift/first-frame-texture-verdict.md`
§4 — the lavender spec; its Build 18 instrumentation
prescription is implemented verbatim in §3 below (the
hardware log proved blind: world textures 201–402 have no
logged size/CRC/content, and no photo was sent).

All Build 17 contents kept (enum fix, stream fixes,
FREEGUARD v5, memorystream fix, LAYOUT line). All markers
rebranded B17 → B18; banner "SAM3DS BUILD 18"; engine log
`build18.log`. One stale string also fixed: the console's
first line still said "Serious Sam 3DS Build 16" in Build
17's log (hardware-verdict housekeeping note) — it now
says Build 18.

## 1. The fix — CTR_GxBudgetCheck budgets command-buffer words (Gfx_CTR.cpp)

`CTR_GxBudgetCheck` is already called at every draw entry
(and at upload/clear entries). It now ALSO tests the
resource that ran out, before the queue test:

- `gpuCmdBufOffset` / `gpuCmdBufSize` are libctru's public
  globals (`3ds/gpu/gpu.h`) — the live fill of the citro3d
  command buffer the current frame is appending to. No
  wrapper indirection was needed; the wrapper reads them
  directly.
- High-water mark: 75% of the live buffer size — exactly
  the analysis's suggested 0xC000 of the stock 0x10000
  words; 0x30000 of this build's raised 0x40000 (see §2).
- On crossing: `C3D_FrameSplit(0)` — citro3d's intended
  mid-frame release valve (renderqueue.c:189): appends the
  flush/invalidate commands, `GPUCMD_Split`s and submits
  the accumulated list, and drawing continues in the SAME
  frame with the remainder of the buffer. No repaint, no
  clear, no FrameBegin/End pairing risk. A capped
  `SAM3DS B18 cmdsplit at %s (cmdbuf was %u/%u words,
  draws=%d)` line (200 prints) names each release.
- Call-site safety: every existing budget-check site
  (draw entry — before any staging; upload entry;
  clearcolor/cleardepth) already tolerates the far more
  invasive FrameEnd+FrameBegin force-cycle the queue guard
  performs at the same points. FrameSplit is strictly
  safer: it is a no-op outside a frame and when nothing
  has been drawn (`C3Di_SplitFrame` returns false at
  offset 0), it never ends the frame, and citro3d's own
  render queue calls it mid-frame internally. No site
  needed a guard. The existing queue force-cycle stays,
  unchanged, as the queue guard.
- The split books `CTR_GxSubmit(1)` (it submits one
  command list), so the queue gauge stays honest.

## 2. Headroom — C3D_Init buffer 0x40000 → 0x100000 bytes (Gfx_CTR.cpp)

Both `C3D_Init` calls in `InitDriver_CTR` now pass
0x100000 (256K words) instead of `C3D_DEFAULT_CMDBUF_SIZE`.
**This is headroom, not the fix** (crash analysis §9 item
4): it moves the cliff ~4× for 768 KB of linear heap, but
any fixed size loses to a big enough un-split burst —
§1's high-water split is what makes the buffer unable to
fill. Labelled as such in the code comment.

## 3. Booking — draws and command-buffer usage in the heartbeat (Gfx_CTR.cpp, Gfx_wrapper_CTR.cpp)

- `CTR_GxBookDraw()` (new, declared in Gfx_CTR.h) is
  called once per `ctr_DrawElements`, immediately after
  `C3D_DrawElements` — the booking the draw path never
  had. Lifetime draw count.
- The heartbeat line now reads:
  `SAM3DS HB frame=%d gxsub=%d rebegins=%d draws=%d
  cmdbuf=%u/%u splits=%d` — draws (lifetime), the ended
  frame's command-buffer fill, and the lifetime FrameSplit
  count. The cmdbuf numbers are snapshotted at
  `CTR_EndFrame` entry (`CTR_ulCmdBufAtEnd`), because
  `C3D_FrameEnd` zeroes the globals before the heartbeat
  prints; the snapshot is the frame that just ended.
  A future flood is now visible in the log *before* it is
  fatal — and a healthy run shows splits rising instead of
  a BREAK.
- Forensics (crash analysis §9 item 3): `__wrap_svcBreak`
  (BootMark3DS.cpp) now appends `cmdbuf=%p off=%u size=%u`
  (the three `gpuCmdBuf*` globals) to the BREAK line.
  Build 17's exact offset was clobbered before its dump
  and had to be proven by elimination; any future
  GPUCMD guard death now names its own fill level in the
  log.

## 4. Texture instrumentation — the §4 line, no more and no less (Gfx_wrapper_CTR.cpp)

Per `first-frame-texture-verdict.md` §4, extending the
existing WORLDCLIP print in `ctr_DrawElements` (same
8-draw budget, no new subsystem):

- **Upload-time capture** (`UploadTexture_CTR`, level 0):
  texel (0,0) and the centre texel are read from the
  pre-swizzle linear staging buffer (`pubLin`, bytes
  A,B,G,R → stored as r,g,b) and kept on the texture
  object (`CTRTexObj::ubSrc00/ubSrcCC/bHasSrcTexels`) —
  the generalisation of patch 17's ORIENT corner readback
  (which did exactly this for tex 1) to every texture.
  Two texel reads per upload; first-frame-only printing;
  **rendering behaviour unchanged.**
- **The extended WORLDCLIP line** now appends, per draw:
  `uv0=(s,t,r,q of staged vertex 0, milli)`,
  `texmtx3=(texture-matrix row 3, milli)`,
  `src00=(r,g,b)`, `srcCC=(r,g,b)` (−1s if the bound
  texture was never uploaded through this path).
  uv0 is read from the staged vertex buffer — the exact
  floats the shader samples through.

What it proves (the spec's decision table): uv0/q sane +
srcCC sandstone + screen lavender ⇒ sampling/LOD or
Azahar presentation; src00/srcCC already lavender at
upload ⇒ content/upload bug (fix direction: the upload
path); q large/constant or uv0 identical across draws ⇒
projective collapse (fix direction: the Tex4 contract);
srcCC correct + uv sane + the LAST pass's texture
lavender ⇒ the shade/reflection pass's blend/TEV
emission. One Azahar run or one hardware log settles
which — alongside the test card's game-on photo, which
remains the cheapest settling observation of all.

## 5. Verification

ELF: 48× `SAM3DS B18` strings, 0× `SAM3DS B17`; cmdsplit
/ extended WORLDCLIP / new HB / BREAK format strings
present; `C3D_FrameSplit` and `CTR_GxBookDraw` defined
(T) in the ELF; `gpuCmdBufOffset` referenced. CIA title
0x00040000053A1300 in-file, CTR-P-SAM19 present. CIA +
.3dsx in builds/. ELF preserved at
phase2/runs/ssam-tfe-BUILD18.elf. Azahar smoke result in
phase2/night-shift-1.md's Build 18 section.
