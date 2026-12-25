# Serious Sam New 3DS — Phase 2 work log (the citro3d renderer, GAT_CTR)

Goal: **Build 3** — engine booting to a VISIBLE main menu on Nate's New 3DS
(background, logo, legible text, HID-navigable), via a real citro3d backend
behind the engine's Gfx wrapper seam. Build 2 proved the engine boots fully
under the GAT_NONE null backend; Phase 2 makes it visible.

Design record: `renderer-design.md` (this folder) — wrapper disposition table
for all 46 function pointers, the PICA convention folds (tilt / depth /
texture tiling), and the hard-6 dispositions.

Key cross-project ground truth used (all Nate's own projects, hardware-run):
- JK gl-layer (jedi-knight-3ds-port/phase2): MVP fold (tilt x'=y, y'=-x;
  depth z-row remap a=-(far-near)/2, b=1-(near+far)/2; depth funcs flipped),
  Morton swizzle + heap staging + C3D_TexLoadImage (NEVER CPU-write VRAM
  texture memory — their Build 4 crash), viewport/scissor axis swap.
- Jak spike2-b4: libctru Mtx_PerspTilt + GPU_GREATER + clear depth 0 —
  confirms the inverted-depth convention on real hardware.

## Log

- Phase 2 opened. Recon complete (wrapper seam, DrawPort, GfxLibrary
  lifecycle, texture flow, boot API selection). Writing the backend.
- Backend written: Gfx_CTR.h / Gfx_CTR.cpp (driver glue, frame lifecycle),
  Gfx_wrapper_CTR.cpp (all 46 wrapper pointers + texture table + vertex
  staging ring), sam_vshader.v.pica (one shader: MVP + texmatrix uniforms,
  in-shader projective w-divide). GAT_CTR=2 wired through GfxLibrary,
  Adapter, Texture format probe, DrawPort (Fill/FillZBuffer/DrawPoint/
  DrawLine/DrawBorder CTR arms), and SeriousSam::StartNewMode (GAT_NONE
  auto-upgrades to GAT_CTR on PLATFORM_3DS; the GAT_NONE recovery row
  stays as the fallback).
- Build iterations (all in the phase1/build2 configured tree):
  1. CTexParams undeclared via DrawPort.cpp include order → forward
     declaration in Gfx_CTR.h.
  2. CPrintF/TRANS not in scope in the wrapper TU → Console.h /
     Translation.h includes in Gfx_wrapper_CTR.cpp.
  3. GPU_UNSIGNED_SHORT → this citro3d names it C3D_UNSIGNED_SHORT
     (matches Jak spike usage).
  4. shaderProgramInit takes one argument in this libctru (DVLB binds
     via shaderProgramSetVsh) → dropped the second argument.
- **BUILD 3 COMPILED + LINKED** (Dec 4, 2026): ssam-tfe ELF 12,389,032 B,
  banner string "SAM3DS BUILD 3 (GAT_CTR citro3d renderer)" and CTR
  symbols verified in the binary. Packaged:
  builds/sam3ds-BUILD3-178.cia (2,782,144 B, CTR-P-SAM4, UniqueId
  0x53A04, 178 MB profile) + .3dsx. Test card:
  builds/test-card-build3.md — the questions are about what Nate SEES
  (menu visible? text legible? orientation? red/blue swap?) because the
  tilt sign, the RGBA8 texel order and the V-flip are the three
  conventions only hardware can settle; each is a one-line fix.
- Build 3 hardware verdict: CRASHED on the first menu frame
  (crash_dump_00000021.dmp) — see hardware-build3-crash.md and
  crash-analysis-build3.md (PC = libctru svcBreak, USERBREAK_PANIC).
- **BUILD 4 EXECUTED** (Dec 3, 2026, on Nate's explicit approval) —
  patches 09+10 per phase2/patches/09-10-build4.md, executed as
  in-tree edits (the phase2 pattern: this log + the regenerated
  cumulative fgs-working-tree.patch are the record):
  - Step 0 symbolication (dump 21 vs the backed-up Build 3 ELF,
    phase2/runs/ssam-tfe-BUILD3.elf): LR = **gxCmdQueueAdd,
    gxqueue.c:66 — the full-queue guard** (citro3d queue maxEntries
    = 32, reset only inside C3D_FrameBegin); caller chain
    submitGxCommand ← GX_MemoryFill ← C3D_FrameBufClear ←
    CDrawPort::Fill at DoGame+0xf0 (disasm-proven: the first
    menu-frame Fill, right after pdp->Lock()). Ranked cause #1
    confirmed in kind; the remaining stack words are data, not
    frames. Full addendum appended to crash-analysis-build3.md.
  - Step-0 fix (new patch-10 item **F0**): CTR_BeginFrame used to
    discard C3D_FrameBegin's return value — on FALSE (citro3d still
    in-frame) our CTR_bInFrame desynced from citro3d's inFrame, the
    queue never got its per-frame clear, and submissions accumulated
    to the guard. Now: log `SAM3DS F1 beginframe-false`, force
    C3D_FrameEnd + one retry, and only claim a frame on success.
  - Patch 09: F1 markers (init-return, dogame, lock, fill, fillz,
    menu-in/out ×3 frames, modeinfo, console, swap, frame2 in
    SeriousSam.cpp; upload/draw markers ×8 in Gfx_wrapper_CTR.cpp)
    + death capture in BootMark3DS.cpp: strong `__assert_func`
    override and a `std::set_terminate` hook (installed at M1) that
    write `SAM3DS ASSERT file:line func: expr` / `SAM3DS TERMINATE
    ...` into build4.log before aborting. **Verified in the ELF**:
    __assert_func is a single T symbol whose disassembly is our
    implementation (snprintf → Sam3dsDeathLog → abort) — the
    override won, no --wrap fallback needed.
  - Patch 10: F1 swizzle hardening (citro3d-vs-staging level-size
    cross-check with level-0-only degradation, 64 B 0xA5 tail canary
    verified post-swizzle, both malloc-failure exits now log), F2
    first-frame C3D_FrameSync after the first upload batch and the
    first draw (gated on CTR_bFirstFrame, cleared at CTR_EndFrame),
    F3 try/catch(char*) around DoMenu + PrintDisplayModeInfo in
    DoGame (logs the error, menu degrades to the Fill background).
  - Identity: banner "SAM3DS BUILD 4 (GAT_CTR citro3d renderer +
    F1 markers)", log line 1 "Serious Sam 3DS Build 4", engine log
    build4.log. ELF 12,381,736 B, all F1/fix strings verified in
    the binary. Packaged: builds/sam3ds-BUILD4-178.cia (2,778,048 B,
    **CTR-P-SAM5, UniqueId 0x53A05, title ID 0x00040000053A0500
    verified in-file** — BE in TMD region, LE + product code in
    NCCH region, SAM4 ID absent) + .3dsx (4,632,888 B). Test card:
    builds/test-card-build4.md.
- Awaiting Nate's hardware verdict on Build 4.
- **BUILD 5 EXECUTED** (Dec 3, 2026) — Build 4 verdict analysis +
  frame-discipline fix (phase2/crash-analysis-build4.md, patch spec
  phase2/patches/11-build5.md):
  - Dump 22 symbolicated against the preserved Build 4 ELF
    (phase2/runs/ssam-tfe-BUILD4.elf): PC = libctru `svcBreak`,
    LR = **gxCmdQueueAdd, gxqueue.c:66 — the SAME full-queue guard
    as Build 3**, chain submitGxCommand ← C3D_FrameBufClear ←
    CDrawPort::Fill in DoGame (disasm-proven return after the Fill
    call). Build 4's achievement stands: frame 1 COMPLETED (lock →
    fill → modeinfo → draw → console → swap → frame2); the repeating
    104v/156i draw is PrintDisplayModeInfo's text (26 glyph quads),
    NOT the menu (bMenuRendering was FALSE on frame 1). The
    death-capture hooks did not fire — libctru calls svcBreak
    directly, bypassing abort/__assert_func/terminate — and the
    frame-1-only markers + 8-print caps left the dying frames
    unobserved, so the exact accumulation path is recorded as NOT
    provable; ranked: (1) frame pairing broke after the logged
    window (CTR_bInFrame stuck, clears/uploads accumulating in one
    open citro3d frame), (2) the first menu frame's texture-upload
    burst as accelerant.
  - Fix (mechanism-level): CTR_BeginFrame is self-healing (ends a
    stale open frame itself, logged); a backend GX submission
    budget (count since last begin; force-cycle End+Begin without
    repaint at 20, guard is 32) checked at clears, uploads (per
    level) and draws; death capture extended to the svcBreak class
    via -Wl,--wrap=svcBreak (libctru's svc.o is monolithic, so no
    strong override) — **verified in the Build 5 ELF:
    gxCmdQueueAdd's panic path branches to __wrap_svcBreak**;
    markers extended to the first 60 frames + endframe markers +
    300-frame heartbeat; draw/upload caps 8 → 200.
  - Identity: banner "SAM3DS BUILD 5 (GAT_CTR renderer + B5 frame
    discipline)", engine log build5.log. ELF 12,386,812 B.
    Packaged: builds/sam3ds-BUILD5-178.cia (2,779,072 B,
    **CTR-P-SAM6, UniqueId 0x53A06, title ID 0x00040000053A0600
    verified in-file** — BE in TMD region, LE + product code in
    NCCH region, SAM5 absent) + .3dsx (4,633,996 B). Test card:
    builds/test-card-build5.md.
- Awaiting Nate's hardware verdict on Build 5.
- **BUILD 6 EXECUTED** (Dec 3, 2026) — Build 5 verdict analysis +
  pairing/menu-gate fix (phase2/crash-analysis-build5.md, patch spec
  phase2/patches/12-build6.md):
  - Build 5 did NOT crash — the B5 discipline converted the
    queue-guard death into a pure presentation defect, and the log
    (3,856 stale-frame lines, gxsub 1–3, ZERO endframe lines, zero
    budget resets) pinned it: **CTR_EndFrame never runs**. Root
    cause, source-verified end to end: StartNewMode upgrades
    GAT_NONE → GAT_CTR *before* TryToSetDisplayMode, whose
    PLATFORM_3DS window-reopen only fired for GAT_OGL/GAT_NONE —
    so after CloseMainWindow() the SDL window was never reopened,
    _hwndMain stayed NULL, the canvas viewport's vp_hWnd was NULL,
    and CViewPort::SwapBuffers() early-returned every frame. Frames
    presented only via the next begin's stale-end, one frame late,
    splittable mid-draw — Nate's flicker. Retrospectively this is
    also the Builds 3/4 queue-fill mechanism.
  - **Menu gate, also root-caused**: the bMenuForced → StartMenus()
    check lives inside SubMain's PeekMessage pump; the SDL shim
    returns only for real input events and the 3DS generates none
    spontaneously, so the menu never started at boot. The Build 5
    log changes character exactly once (line ~2568: single
    mode-info text draw → repeating ~21-draw menu burst, gxsub
    2 → 3 as FillZBuffer joins) — the moment Nate's first D-pad
    press pumped a message and the gate fired. Input was never
    broken; the menu was up and navigating from that press, drawn
    untextured through the broken pairing.
  - **Finding 3 (open, instrumented)**: zero texture uploads in
    Builds 4 AND 5 despite text/menu geometry submitting. Static
    analysis exonerated the bind/generate registry, the dispatch
    branches and probing; Build 6 carries capped markers at
    texgen / bind-unresolved / upload-dropped so the next log
    names the break.
  - Fix (patch 12): GAT_CTR added to both TryToSetDisplayMode
    window-reopen conditions + a canvas handle log line; a
    PLATFORM_3DS per-frame evaluation of the stock bMenuForced
    gate after the pump in SubMain (stock condition, stock
    StartMenus — no state skipped); one-shot swap-skip log in
    CGfxLibrary::SwapBuffers; texture-chain markers; B5 strings
    rebranded B6; B5 self-heal + GX budget + svcBreak capture kept
    as a safety net that should never fire. Identity: banner
    "SAM3DS BUILD 6 (window reopen + per-frame menu gate)",
    engine log build6.log, Console.cpp first line corrected to
    Build 6 (it still said Build 4 — a Build 5 identity miss).
    All B6 strings + CTR_EndFrame verified in the compiled ELF
    (12,387,408 B; preserved as phase2/runs/ssam-tfe-BUILD6.elf).
  - Packaged: builds/sam3ds-BUILD6-178.cia (CTR-P-SAM7, UniqueId
    0x53A07, title 0x00040000053A0700) + .3dsx. Test card:
    builds/test-card-build6.md — key questions: menu at boot
    WITHOUT touching controls? text legible or blocks? DOWN
    navigation with the flicker gone?
- Awaiting Nate's hardware verdict on Build 6.
- **BUILD 7 EXECUTED** (Dec 3, 2026) — Build 6 verdict analysis +
  menu-visibility fix (phase2/crash-analysis-build6.md, patch spec
  phase2/patches/13-build7.md):
  - Build 6's menu was alive (beeps, input, real canvas handles) but
    invisible for TWO root-caused reasons. (1) Textures: every menu
    texture loads before the deferred CTR driver init, and
    CTextureData::Read_t skips the FRMS chunk while
    gl_ctRealTextureUnits==0 — so all non-static textures kept
    td_pulFrames==NULL forever and every upload dropped as "bad
    source (data=0x0)" (ZERO successful uploads in 3,410 log lines).
    Compounding it, ctr_DeleteTexture never reset the caller's handle
    to NONE (ogl_DeleteTexture does; SetAsCurrent's probe logic tests
    for it), so the deleted probe objects of TEX_CONSTANT textures —
    i.e. all menu/LCD/font textures — were bound anyway: "bind
    unresolved" on every even texture name. (2) Pairing: exactly 2
    stale-ends per endframe (600 stale lines between heartbeats
    300/600, nothing else) — DoMenu unlocks/relocks the shared raster
    twice per frame (Menu.cpp:2556-58, 2792-93), each 0->1 lock
    reaching CTR_BeginFrame via SetCurrentViewport, and the Build 5
    stale-end presented each partial frame: 3 presents per engine
    frame (green fill / menu / mode-info text) = Nate's fast green
    flicker.
  - Fix (patch 13): Read_t FRMS branch always loads frames on
    PLATFORM_3DS (upload-at-load stays context-gated);
    ctr_DeleteTexture mirrors ogl_DeleteTexture (handle -> NONE);
    CTR_BeginFrame is idempotent within an engine frame (re-begin
    re-asserts FrameDrawOn and returns; absorbed rebegins counted,
    reported in the 300-frame heartbeat). GX budget force-cycle +
    svcBreak death capture kept as safety nets. Markers rebranded
    B7, caps raised (endframe 60->120, texgen/bind 10->40,
    upload-dropped 5->20). Identity: banner "SAM3DS BUILD 7
    (texture load fix + idempotent frame begin)", engine log
    build7.log, Console.cpp first line Build 7. Verified in the
    compiled ELF (all B7 strings present; the "stale-frame" string
    no longer exists in the binary). ELF 12,387,388 B, preserved as
    phase2/runs/ssam-tfe-BUILD7.elf.
  - Packaged: builds/sam3ds-BUILD7-178.cia (CTR-P-SAM8, UniqueId
    0x53A08, title 0x00040000053A0800 verified in-file, SAM7 absent)
    + .3dsx. Test card: builds/test-card-build7.md — key questions:
    menu visible at boot untouched? flicker gone? text legible?
    DOWN selection visibly moving?
- Awaiting Nate's hardware verdict on Build 7.
- Build 7 hardware verdict (Nate): STABLE GREEN, flicker GONE (zero
  stale-frame lines; pairing fix hardware-proven), menu audible,
  frames present cleanly but contain only the Fill.
  (phase2/hardware-verdict-build7.md.)
- Build 8 inquest (patch 14, phase2/crash-analysis-build7.md): two
  parallel lanes. Lane B PROVED the root cause by arithmetic: the
  depth fold in CTR_UploadMatrices delivered the inverted
  depth-BUFFER value (1.0 at near) as the CLIP coordinate — every
  vertex landed at clip z/w = +1.0, outside PICA's [-w, 0] volume,
  and was hardware-clipped; GX clears bypass clipping, so only the
  green Fill has ever reached the screen. Lane A PROVED the uploads
  genuine (linear-memory TexLoadImage = synchronous memcpy +
  TexFlush; FrameEnd flushes the whole linear heap) and exonerated
  the GX budget mechanistically (an upload costs zero GX entries).
  Draw submission, bind-at-draw, depth test, clear ordering, TEV,
  viewport, culling all exonerated with evidence.
  - Fix (patch 14): fold constants sign-flipped (GL NDC [-1,+1] ->
    PICA clip [-1,0]; depth-func flip + far clear 0 untouched);
    CLIPLOG marker (first 32 draws: bound tex + CPU-recomputed clip
    xyzw/z/w in milli) added to ctr_DrawElements; the in-loop
    "upload-level" budget check deleted (entry check + counting
    kept). renderer-design.md fold item corrected (marked as the
    Build 3-7 bug). Markers rebranded B8. Identity: banner "SAM3DS
    BUILD 8 (z-fold clip fix + CLIPLOG)", engine log build8.log,
    Console.cpp first line Build 8. Verified in the compiled ELF
    (CLIPLOG + B8 strings present; "upload-level"/B7 strings absent).
    ELF 12,387,560 B, preserved as phase2/runs/ssam-tfe-BUILD8.elf.
  - Packaged: builds/sam3ds-BUILD8-178.cia (CTR-P-SAM9, UniqueId
    0x53A09, title 0x00040000053A0900 verified in-file, SAM8 absent)
    + .3dsx. Test card: builds/test-card-build8.md — key questions:
    menu visible at boot untouched? text legible? DOWN selection
    visibly moving? CLIPLOG z/w must read -1000.
- Awaiting Nate's hardware verdict on Build 8.
- **BUILD 9 EXECUTED** (Dec 3, 2026, Lane B) — TESTQUAD identity-MVP
  probe + UNIFLOG (patch spec phase2/patches/15-build9.md):
  - Context: Build 8's CLIPLOG proved the CPU clip math correct, yet
    hardware shows green Fill + one small dark state-responsive
    artifact top-left. The agreed discriminator is a hard-coded
    identity-MVP test draw bypassing everything upstream.
  - Probe (patch 15): `CTR_TestQuad()` in Gfx_wrapper_CTR.cpp, called
    from `CTR_EndFrame` (Gfx_CTR.cpp) BEFORE `C3D_FrameEnd` — the
    only seam after ALL engine draws of the frame (a hook inside
    ctr_DrawElements would be overwritten by the next draw's
    uniforms/BufInfo). First 120 frames: an untextured MAGENTA quad
    (clip x [0.1,0.8], y [-0.3,0.4], z=-0.5, centre-right, clear of
    the artifact) + a TEXTURED quad (clip x [-0.8,-0.1], bound menu
    texture or name 1, TEV MODULATE; skipped+logged if no allocated
    texture object). Fully self-contained state (TEV, blend
    ONE/ZERO, depth off, cull none, identity MVP+texmtx via named
    C3D_Mtx fields), staged through the normal CTR_StageAlloc ring +
    BufInfo path. No state restored — verified every touched item is
    re-emitted per draw by CTR_EmitState/CTR_UploadMatrices (the one
    exception, the texture bind on untextured draws, is inert: that
    TEV never samples texture 0).
  - UNIFLOG: first 8 CTR_UploadMatrices uploads read the MVP back
    from citro3d's uniform store (C3D_FVUnif[GPU_VERTEX_SHADER]
    [CTR_iLocMVP..+3], named FVec fields, milli) — 1:1 comparable
    against CLIPLOG's CPU fold for the same draw. CLIPLOG kept.
  - Identity: banner "SAM3DS BUILD 9 (TESTQUAD probe + UNIFLOG)",
    engine log build9.log, Console.cpp first line Build 9, markers
    rebranded B8 -> B9. Verified in the compiled ELF (TESTQUAD /
    UNIFLOG / B9 CLIPLOG strings present; ZERO B8 strings). ELF
    12,388,452 B, preserved as phase2/runs/ssam-tfe-BUILD9.elf.
  - Packaged: builds/sam3ds-BUILD9-178.cia (CTR-P-SAM10, UniqueId
    0x53A0A, title 0x00040000053A0A00 verified in-file, SAM9 absent)
    + .3dsx. Test card: builds/test-card-build9.md — key questions:
    magenta rectangle right-of-centre? textured rectangle
    left-of-centre (menu art or garbage?)? menu/text/DOWN usuals?
    top-left artifact still there?
- Awaiting Nate's hardware verdict on Build 9.
- Awaiting Nate's hardware verdict on Build 9.
- **BUILD 9 VERDICT** (Dec 3, 2026): magenta TESTQUAD VISIBLE in
  Nate's photo; the black box below it is the textured TESTQUAD
  sampling tex=19 (the PrintDisplayModeInfo font atlas -- Lane A
  identification). Full record: hardware-verdict-build9.md.
- **BUILD 10 EXECUTED** (Dec 3, 2026) — the EmitState bisect
  converged BEFORE the bisect was needed: Lane A's field-by-field
  audit (phase2/build10/lane-a-emitstate-audit.md) and an
  independent coordinator source read named the same PROVEN root
  cause (crash-analysis-build9.md): CTR_afTexMtx was never
  identity-initialised -- a zero-initialised static whose only
  writer (ctr_SetTextureMatrix) is only ever called by terrain
  code, because GL defaults the texture matrix to identity and the
  engine relies on it. The shader's projective divide turned every
  textured draw's UVs into garbage (rcp(0)); untextured draws were
  immune, which is the whole Builds 6-9 visibility split.
  - Fix (patch 16): CTR_InitMatrixState() identities all texture
    matrices, called from InitDriver_CTR's state-reset block;
    TEXMTXLOG read-back (first 8 uploads) so the hardware log
    proves the fix; TESTQUAD's textured half now binds the first
    ALLOCATED registry entry instead of falling back to name 1
    (which doesn't exist in the first frames). Forced-flat bisect
    NOT shipped -- pre-agreed follow-on only if TEXMTXLOG reads
    identity and the menu still doesn't appear. Lane A's P2
    (frame-1 GX budget cycles) and PL1 (menu blend as amplifier)
    documented, deliberately untouched.
  - Identity: banner "SAM3DS BUILD 10 (texmtx identity fix)",
    engine log build10.log, Console.cpp first line Build 10,
    markers rebranded B9 -> B10 (15 strings). Verified in the
    compiled ELF (16 B10 strings, TEXMTXLOG + banner present, ZERO
    B9/build9 strings). ELF 12,388,556 B, preserved as
    phase2/runs/ssam-tfe-BUILD10.elf.
  - Packaged: builds/sam3ds-BUILD10-178.cia (CTR-P-SAM11, UniqueId
    0x53A0B, title 0x00040000053A0B00 verified in-file, SAM10
    absent) + .3dsx. Test card: builds/test-card-build10.md --
    key questions: menu visible at boot untouched? text legible?
    DOWN visibly moves selection? TEXMTXLOG must read identity.
- Awaiting Nate's hardware verdict on Build 10.

- Build 11 (Dec 4, 2026): ORIENT probe + swizzle row reversal +
  level-load path opened. Lane A inquest (build11/lane-a-mirror-
  inquest.md): no s-axis defect provable from source -- glyphs are
  the CORRECT glyphs mirrored per element, so no global s-flip was
  shipped (it would break atlas text); the one PROVEN gap is the
  PICA tiled row order (t axis): CTR_SwizzleLevel now reverses the
  source row at both granularities (tile row + within-tile row).
  The s axis is convicted by the ORIENT probe instead: one
  procedural 64x64 texture (quadrants + arrow + F, CRC32 5bce0915)
  drawn three ways (Q1 sampler-only, Q2 wrapper staging, Q3
  PutTexture UV assignment + 0.25px inset) for the first 120
  frames, with ORIENT src/stg corner readout in the log proving
  the upload transform in numbers. Lane B level audit
  (build11/lane-b-level-audit.md): B1 RenderScene's API gate
  rejected GAT_CTR outright -- the world pipeline had NEVER run;
  gate now admits CTR. B2 staging-ring split-alloc reserve
  (combined vertex+index footprint via CTR_StageEnsure, RING
  rewind telemetry). B3 GX budget check moved ahead of staging.
  B4 (terrain's raw pgl* texture-matrix pointers) deferred --
  Hatshepsut is brush-only. LOAD brackets in CWorld::Load_t,
  WORLDCLIP armed by the first RenderScene, FRUSTUM one-shot.
  Identity: banner "Serious Sam 3DS Build 11", engine log
  build11.log, markers rebranded B10 -> B11. ELF preserved as
  phase2/runs/ssam-tfe-BUILD11.elf. Packaged:
  builds/sam3ds-BUILD11-178.cia (CTR-P-SAM12, UniqueId 0x53A0C,
  title 0x00040000053A0C00 verified in-file, Build 10 title
  absent) + .3dsx. Test card: builds/test-card-build11.md --
  ORIENT photo (three identical squares: TL red/TR green/BL blue/
  BR white, arrow right, F upright), menu readable?, then NEW
  GAME -> Tourist -> Hatshepsut with spawn + 180-degree photos.
  Do NOT open Video options; do NOT quicksave.
- Awaiting Nate's hardware verdict on Build 11.
- Build 11 verdict (Dec 4, 2026): menu fully legible and
  UNMIRRORED on video (mirror closed). New Game first failed on the
  missing loose `Levels` folder (our SD-layout omission); with it
  copied in, the retry showed the Hatshepsut intro parchment, then
  CRASHED in the entity-state phase (dump 26). Analysis:
  crash-analysis-build11.md + hardware-verdict-build11.md. Two
  findings: (1) 315 C3D_TexInit failures -- citro3d requires both
  axes POT and >= 8 (proven from the function's own disassembly in
  the Build 11 ELF); SE level sets are full of sub-8 textures, all
  silently dropped. (2) The crash itself: _free_r walking a garbage
  chunk chain from a CTString free inside ReadProperties_t (freed
  chunk "size" 0x3C0000, next-chunk size 0x85D911EC, fault at
  0x8EAE41E8). The texture path is EXONERATED for the crash (failed
  inits return before any write; every consumer is bAllocated-
  guarded; zero canary stomps / size mismatches / malloc failures
  in the log). The sprayer is NOT convicted -- stated plainly.
- BUILD 12 EXECUTED (Dec 4, 2026) — patch 18: (a) texpad:
  UploadTexture_CTR raises any padded axis below 8 to 8
  (edge-clamped staging keeps 0..1 UV sampling exact on degenerate
  axes), capped texpad log lines; (b) FREEGUARD: FreeMemory
  validates the dlmalloc chunk header (window + alignment checked
  before any dereference; not-mmapped, masked size in [16, 256MB],
  next-chunk address in-window) and SKIPS an insane free with a
  named log line (pointer, size field, caller) -- the crash becomes
  evidence and the load survives it; (c) ReadState_new_t state
  progress markers (begin + every 128 entities) so a recurrence
  names its neighbourhood. LOAD brackets kept. Identity: banner
  "Serious Sam 3DS Build 12" / "SAM3DS BUILD 12 (texpad min-axis +
  freeguard)" (the BootMark banner had lagged at BUILD 10; fixed),
  engine log build12.log, markers rebranded B11 -> B12 (32 B12
  strings in the ELF, zero B11/build11). ELF 12,398,812 B preserved
  as phase2/runs/ssam-tfe-BUILD12.elf. Packaged:
  builds/sam3ds-BUILD12-178.cia (CTR-P-SAM13, UniqueId 0x53A0D,
  title 0x00040000053A0D00 verified in-file x5, Build 11 title
  absent) + .3dsx. Test card: builds/test-card-build12.md --
  success = LOAD state done / game on + the Hatshepsut spawn view,
  zero TexInit failures; a FREEGUARD line + survival is the
  second-best outcome. Do NOT open Video options; do NOT quicksave.
- Awaiting Nate's hardware verdict on Build 12.
- BUILD 12 HARDWARE VERDICT (Dec 4, 2026) — Nate: "ALMOST THERE".
  Log: LOAD brushes done -> LOAD state begin entities=1585 ->
  markers for entities 0 and 128 -> death before the 256 marker.
  texpad WORKED (zero C3D_TexInit failures, vs 315 in Build 11).
  NO FREEGUARD line. Dump 27 (crash_dump_00000027.dmp) +
  crash-analysis-build12.md: same _free_r death as dump 26
  (pc _free_r+0x3C, `ldr r3,[r4,#4]`, FAR 0x11DD589C), same chain
  FreeMemory <- operator>>(CTString) <- ReadProperties_t <-
  ReadState_new_t, in-flight chunk IDs DTRS/PRPS again. The freed
  chunk's size field was 0x08EEABA0 -- pointer-shaped garbage
  (~142.9 MiB, 8-aligned, flags clear) that PASSED all three
  window-relative FREEGUARD checks; the computed next chunk
  0x11DD5898 was in-window but unmapped. Lane DUMP ground truth:
  dlmalloc top chunk 0x091CF430 -> only 3,032,888 B of heap above
  the freed chunk; the claimed size is ~49x the remaining heap.
- WLD FORENSICS (Dec 4, 2026) — phase2/build13/wld-entity-window.md
  + wldparse/wldparse.py: the offline parser walks the retail
  01_Hatshepsut.wld state stream in exact lockstep with the
  engine's reader; 1585/1585 entities, zero desyncs, lands exactly
  on the ENOR chunk. The file is PERFECT. Crashing entity CONFIRMED
  from the file side: #141 (Trigger, uid 2216; dump 26's was #103,
  Trigger, uid 1515). In both builds the dying read is prop[21]
  CTrigger.m_strMessage (EPT_STRINGTRANS): a DTRS chunk with length
  0 -- a 12-byte read that allocates 1 byte and reads zero payload.
  Entity #78 (1st Trigger) has a byte-identical DTRS read and
  survived both builds. DTRS census: 111 in file, 103 of them
  len 0, max STRING length anywhere 61. CONCLUSION: the file
  supplies nothing corrupt; the freed chunk's header was garbage
  BEFORE the read began -- pre-existing heap corruption written
  earlier (brush/preload/creation phase or earlier state reads),
  merely DETECTED at the first DTRS free that walks into it, which
  is why the detection point moved 103 -> 141 between builds on an
  identical file. The file-content branch is CLOSED; the sprayer
  is engine/port-side.
- BUILD 13 EXECUTED (Dec 4, 2026) — patch 19: FREEGUARD gains
  heap-break-relative bounds (heap base from dlmalloc's own
  __malloc_sbrk_base; break from sbrk(0); a chunk must satisfy
  chunk >= base, chunk < break, masked size <= break - chunk;
  break value printed in the log line; cap raised to 25; no
  next-header dereference anywhere). Dump 27's free fails the new
  size test by ~49x before any dereference. State markers every
  32 entities for 0-511, every 128 thereafter. Markers rebranded
  B12 -> B13 (32 B13 strings in the ELF, zero B12); banner
  "SAM3DS BUILD 13 (freeguard break-bounds + state markers/32)",
  engine log build13.log. ELF preserved as
  phase2/runs/ssam-tfe-BUILD13.elf. Packaged:
  builds/sam3ds-BUILD13-178.cia (CTR-P-SAM14, UniqueId 0x53A0E,
  title 0x00040000053A0E00 verified in-file, Build 12 title
  absent) + .3dsx. Test card: builds/test-card-build13.md.
  Prediction (Lane WLD): with insane frees skipped, the load
  should sail past #141 and finish -- every later entity parses
  cleanly offline. A B13 FREEGUARD line naming mem/size/caller/
  break followed by LOAD state done is the expected-best outcome;
  if it still dies in the loop, the marker index will likely move
  again (more evidence the sprayer writes during the loop itself).
- Awaiting Nate's hardware verdict on Build 13.
- Build 13 verdict (Nate's run, dump 28): FREEGUARD fired 25
  times (log cap; skip unconditional -- protection never
  disarmed) and the load survived #141, reaching the 1024
  marker before dying at entity #1145 (proven: index slots
  0x479, uid slot 1590 = #1145's en_ulID; a Trigger, prop[21]
  m_strMessage, empty DTRS -- third identical detection
  point). Death: _free_r+0x88 backward consolidation through
  prev_size=0x13, fd/bk sprayed 0x11000000/0x12000000, write
  fault FAR 0x1100000C. The header (size field 0x14) passed
  the guard because the guard masked ~7 (legal-looking 16)
  while _free_r masks ~1 (20, not 8-aligned), flag bit 2
  (NON_MAIN_ARENA, set in 0x14) was untested, and prev_size
  was never examined. Catches were NOT uniform: 24 via
  operator>> (CTString.cpp:320), 1 via CTString::operator+;
  size fields span zeroes, ASCII 'aaa' runs, 0xffffff-tailed
  words, bit patterns; several freed pointers in 0x100
  strides. Analysis: crash-analysis-build13.md (Lane A-verify
  independently re-derived the trace, zero refutations, and
  found realloc() via GrowMemory/ResizeMemory -- CTString
  .cpp:91/:560, Stream.cpp:1202 -- as an unguarded in-path
  evasion). Lane B: build14/lane-b-pattern-hunt.md.
- Build 14 (patch 20): FREEGUARD v3 (Sam3DSHeaderInsane --
  size judged as _free_r sees it: bit-0 mask, 8-aligned,
  [16,256MB], break-bounded; flag bits 1+2 both clear;
  prev_size legality when PREV_INUSE clear; prevsize printed;
  cap 64; every skip counted, total in the state-done line).
  Allocation registry over the whole Load_t window
  (Sam3DSRegWindow in WorldIO Load_t): AllocMemory tags
  (field-as-written, requested size, caller) in a static
  65536-entry side table; FreeMemory cross-checks -- a
  changed size field is proof of an after-allocation
  overwrite (REGSIZE line names both fields + both callers,
  free skipped); misses fall back to header checks (REGMISS
  counted). REGROW: ResizeMemory never hands realloc() an
  insane/mismatched block -- fresh buffer + registered
  payload copy + leak + log. REGWINDOW close prints
  live/peak/hit/miss/mismatch/regrow/overflow. Markers
  rebranded B13 -> B14 (39 B14 strings in the ELF, zero
  B13/build13); banner "SAM3DS BUILD 14 (freeguard v3 +
  alloc registry + state markers/32)", engine log
  build14.log. ELF preserved as phase2/runs/ssam-tfe-BUILD14
  .elf. Packaged: builds/sam3ds-BUILD14-178.cia (CTR-P-SAM15,
  UniqueId 0x53A0F, title 0x00040000053A0F00 verified
  in-file x5, Build 13 title absent) + .3dsx. Test card:
  builds/test-card-build14.md. NOTE: the cumulative
  phase2/fgs-working-tree.patch was NOT regenerated for
  Build 14 -- the engine tree's git checkout failed an
  execution-risk check, and no git commands were run in it;
  regeneration is pending Nate's approval. The Build 14
  source changes are fully described by patch 20.
- Awaiting Nate's hardware verdict on Build 14.
- Nate UX feedback (Dec 4): startup loading bar / progress
  indication during long loads instead of black screens. For
  Sam this binds only the harness boot path (launch -> menu);
  level loads already show the engine's parchment. Scoped in
  phase2/build15/boot-progress-scope.md: the black stretch is
  launch -> M12-gfxinit (heavy part: .gro archive mount at
  M7-M8, before any framebuffer path exists); proposed design
  is an early single-context display bring-up after C0 with a
  marker-driven bar (12 boot markers + archive count,
  milestones only, no fake fill) and adoption -- not
  recreation -- of the context at M12. Flagged risk: Builds
  3-7's GX-desync / window-reopen fight was this same
  machinery; handover prototype first. NOT implemented in
  Build 14 (already shipped when the request landed; sprayer
  hunt keeps priority per Nate). Also gated, like all Sam
  code work, on Nate's approval to work in the engine tree
  (execution-risk hold, see the Build 14 entry above).
- Build 15 (night shift 1, Lane D; patch 21): TEXHIT +
  FREEGUARD v4 neighbour guard + read ctx, on Build 14.
  Inputs: crash-analysis-build14.md (dump 29: killer free
  passed v3 + registry, own header legal 0x29; the fake was
  the NEXT chunk -- fd = CModelDestruction vtable+8 in .data,
  bk = 5; death at entity #401, ModelHolder2 STRING read)
  and build15/sprayer-source-audit.md (Lane B: the 256-B
  records are texture pixel data -- CTR 8x8 RGBA8 tiles,
  pubLin/pubStage staging, td_pulFrames rows; uploads fire
  during the state read). TEXHIT: texture pixel buffers
  tagged in a static 4096-entry table while the registry
  window is open (td_pulFrames at Texture.cpp:788/915/1294,
  labels frames:/frames-fx: + texture file name; pubLin /
  pubStage at Gfx_wrapper_CTR.cpp:1430/1474, labels
  lin:/stage: + GL name); untagged on free (FreeMemory
  normal path, wrapper raw-free sites, tag moved across
  ResizeMemory realloc); window close marks survivors
  stale; overflow counts + TEXFULL once, never breaks.
  Every guard catch line (FREEGUARD/REGSIZE/REGMISS/
  NEIGHBOUR) gains TEXHIT=<label>+0x<off> off%256=<n> (or
  none) and CTX. Read ctx: ReadProperties_t found-branch
  STRING (EntityProperties.cpp:301) and STRINGTRANS (:313)
  record class name (dec_strName), property name
  (ep_strName) and destination address (entity base +
  ep_slOffset) into plain globals; ReadState_new_t resets
  the entity ordinal at entry (WorldIO.cpp:576) and sets it
  per pass-2 iteration (:677). FREEGUARD v4
  (Memory.cpp:441 Sam3DSNeighbourInsane): after v3 +
  registry pass, walk _free_r's forward-consolidation path
  with bounds checks before every dereference past the
  size words (next+8 <= break, after-next in window; top
  chunk skipped); if consolidation would engage, next
  chunk's fd/bk must be 8-aligned and inside [heap base,
  break) -- dump 29's fake fails both. Failure: free
  skipped, counted with the other skips, logged FREEGUARD
  NEIGHBOUR (64 printed). Same check in ResizeMemory
  (REGROW bypass instead of realloc). Known cost: a legit
  free chunk at a bin head/tail has one fd/bk at the
  __malloc_av_ sentinel (.bss, outside the heap window) and
  also trips v4 -- bounded leak, accepted for this
  diagnostic build, measured by the NEIGHBOUR count.
  Markers rebranded B14 -> B15 (42 SAM3DS B15 strings in
  the ELF, zero B14); banner "SAM3DS BUILD 15 (texhit +
  neighbour guard + read ctx)", engine log build15.log.
  Build: MAKEEXIT=0, zero errors (engine-build15.log).
  ELF preserved as phase2/runs/ssam-tfe-BUILD15.elf.
  Packaged: builds/sam3ds-BUILD15-178.cia (CTR-P-SAM16,
  UniqueId 0x53A10, title 0x00040000053A1000 verified
  in-file x5, Build 14 title absent) + .3dsx. Test card:
  builds/test-card-build15.md. The cumulative
  phase2/fgs-working-tree.patch WAS regenerated this time
  (git diff HEAD in the engine tree ran clean; 33 files,
  adds Memory.h + EntityProperties.cpp vs the Build 13-era
  patch) -- closing the Build 14 note's pending item.
- Awaiting Nate's hardware verdict on Build 15.
- Build 16 (night shift 1, convergence build; patch 22):
  ROOT-CAUSE FIX + stream fix + FREEGUARD v5 + terrain B4,
  on Build 15. Inputs: night-shift/trigger-message-audit.md
  (Lane J: the "sprayer" CONVICTED -- short enums. The N3DS
  CMake branch never set -fno-short-enums, so CTrigger's ten
  EventEType fields were 1 byte each; ReadProperties_t's
  4-byte INDEX store for m_eetEvent10 @289 zeroed the low
  byte of m_strMessage's buffer pointer @292, and the
  Message read freed ptr & ~0xFF -- every Build 11-15
  signature explained), night-shift/booktex-stream-audit.md
  (Lane I: Build 15's post-"game on" Azahar death was the
  SDL timer thread's CTSTREAM_END clearing the process-wide
  plain-global THREADLOCAL stream flag; next CTMemoryStream
  ctor called FatalError), night-shift/terrain-texmtx-audit
  .md (Lane F: B4 fix spec). Changes: (1) CMakeLists.txt
  N3DS branch gains add_compile_options(-fno-short-enums),
  mirroring the Vita branch; FULL rebuild (make clean;
  flags verified in Entities/Game/ssam flags.make). Layout
  probe with exact Entities flags: sizeof(EventEType) 1->4,
  offsetof(CTrigger, m_strMessage) 292->320, sizeof(CTrigger)
  356->384, CLight/CDoorController offsets unchanged --
  Lane J's numbers exactly. Pre-flight greps clean (no
  enum sizeof/serialization outside the property system, no
  entity classes in precompiled libs). (2) Network.cpp
  HandleTimer CTSTREAM bracket neutralised under
  PLATFORM_3DS (guard widened with SINGLE_THREADED), comment
  citing the ThreadLocalStorage.h plain-global compromise;
  other platforms unchanged. (3) Read-ctx hygiene:
  Sam3DSSetReadEntity now clears class/prop/dst at entity
  start; ReadProperties_t resets ctx to this entity at
  entry and its FILENAME case records ctx; CTFileName
  operator>> (FileName.cpp) self-identifies via new
  Sam3DSNoteFileNameRead -- Build 15's stale Light/Name line
  cannot recur. (4) Boot layout line: CTrigger::
  Sam3DSLayoutProbe in Trigger.es (functions: + call at top
  of Main()) prints once at first Trigger init:
  "SAM3DS B16 LAYOUT sizeof(EventEType)=%d offsetof(
  CTrigger,m_strMessage)=%d sizeof(CTrigger)=%d". NOTE:
  Trigger.cpp/.h/_tables.h are ECC-generated from the .es;
  the first attempt (hook in generated CTrigger_New) was
  silently overwritten by ECC regeneration and caught only
  by the ELF string check -- the .es is the durable site.
  (5) FREEGUARD v5 (Memory.cpp/h): per-class UNcapped
  counters (insane/regsize/regmiss/neighbour, process
  lifetime) printed by Sam3DSPrintGuardCounts at LOAD state
  done (WorldIO Load_t) and at exit (SeriousSam SubMain,
  before End()); NEIGHBOUR check exempts fd/bk inside
  [&__malloc_av_, +0x800) -- the dlmalloc bin sentinel,
  identified via the dlmalloc data symbol next to
  __malloc_sbrk_base, killing v4's bin-head/tail false
  positives; all v3/v4 protections otherwise unchanged.
  (6) Terrain B4: gfxSetTextureMatrix2 (TerrainRender.cpp)
  body replaced with gfxSetTextureMatrix(NULL)/(mgl16) via
  CreateOpenGLMatrix per Lane F's exactness argument;
  engine-side only; patch comment flags the dead-code twin
  RenderPatches_View. (7) Rebrand B15->B16 (44 SAM3DS B16
  strings in the ELF, zero SAM3DS B15 / build15; the only
  "B15" strings left are SDL's ARGB1555 pixel-format
  names). Build: MAKEEXIT=0 full rebuild (353 objects;
  bison/flex had to be apt-installed mid-shift -- make
  clean removed the generated Parser.cpp/Scanner.cpp and
  the toolchain lacked them; noted for future full
  rebuilds). ELF preserved as phase2/runs/ssam-tfe-BUILD16
  .elf. Packaged: builds/sam3ds-BUILD16-178.cia (CTR-P-
  SAM17, UniqueId 0x53A11, title 0x00040000053A1100
  verified in-file x5, Build 15 title absent) + .3dsx.
  Test card: builds/test-card-build16.md (includes the
  sd-controls Controls0.ctl copy step so the first
  hardware load doubles as the first controls test).
  Cumulative phase2/fgs-working-tree.patch regenerated
  (37 files). PUSH STAGED ONLY: repo-push/sam-build16
  .paths (10 paths) copied into repo-push/sam/; NOT
  pushed -- Build 15's push is still gated on Nate's tap
  and Build 16 joins the same morning queue. No push
  attempted, sync record not advanced.
- Awaiting Nate's hardware verdict on Build 16.
- Build 17 (patch 23, night shift): game-on OOM forensics +
  convicted fix. Audit (night-shift/gameon-alloc-audit.md):
  the unsized "Not enough memory!" is the C++ new-handler's
  string (Memory.cpp:70) -- the failing allocation went
  through operator new, not AllocMemory. Instrumentation:
  operator new/new[] interposed in Memory.cpp (weak-symbol
  override, verified T in ELF), ALLOCFAIL report (size,
  caller, sbrk watermark, mallinfo, REGWINDOW live, big-
  alloc ring) at all failure sites, Sam3DSStage markers
  S0/S1/S3/S4/S5/S6 across the game-on path. First
  instrumented Azahar run named it in one shot: operator
  new[] size=134217728 (128 MiB) caller=CTMemoryStream::
  CTMemoryStream, stage S3->S4, Azahar heap arena only
  25.4 MB. Root cause: _ulMaxLenghtOfSavingFile (Stream
  .cpp:49) -- every CTMemoryStream pre-allocates 128 MiB;
  first post-load creator is FinishCRCGather's CRC stream
  (Network.cpp:2524). FIX (same build): 3DS initial
  capacity 256 KB + Write_t grows by doubling (stock
  Write_t is an unchecked memcpy; the class was documented
  as dynamically resizing but never resized). Verification
  Azahar run (evidence-20261204-100534): full stage ladder,
  WORLDCLIP armed, FIRST RENDERED WORLD FRAMES, zero
  ALLOCFAIL, alive at heartbeat frame 3000+; shot-2 shows
  in-world view + HUD (flat-purple textures in Azahar --
  render correctness is the next queue item). All Build 16
  fixes kept, FREEGUARD v5 unchanged. ELF preserved
  phase2/runs/ssam-tfe-BUILD17.elf (47 B17 strings, 0 B16).
  Packaged builds/sam3ds-BUILD17-178.cia (CTR-P-SAM18,
  UniqueId 0x53A12, title 0x00040000053A1200 x5) + .3dsx.
  Test card builds/test-card-build17.md. Cumulative
  fgs-working-tree.patch regenerated (39 files). PUSH
  STAGED ONLY (repo-push/sam-build17.paths, 10 paths);
  not pushed -- Nate's gated queue with Builds 15/16.
  Awaiting Nate's hardware verdict (first hardware world
  view + controls test + stream-growth under play).
- Build 18 (patch 24, Day 2): command-buffer budget fix +
  texture-verdict instrumentation. Input: Build 17's
  hardware run + dump 30 (crash-analysis-build17.md,
  hardware-verdict-build17.md): Build 17 played ~6,300-
  6,600 in-world frames on hardware, then died at ~frame
  7,500 to libctru GPUCMD_AddInternal's svcBreak guard
  (gpu.c:28) -- the 65,536-word citro3d command buffer was
  within 2 words of full on a routine DEPTHMAP_SCALE
  write. Chain: GPUCMD_Add <- C3Di_EffectBind <-
  C3Di_UpdateContext <- C3D_DrawElements <-
  ctr_DrawElements. Root cause: the Build 5 GX budget
  counts queue submissions; ctr_DrawElements never books
  one, so a ~450-800-draw flood filled the buffer
  invisibly (the five RING rewinds were the same flood
  from the staging side; ring exonerated, untouched).
  FIX (Gfx_CTR.cpp CTR_GxBudgetCheck, already called at
  every draw entry): test libctru's public gpuCmdBufOffset
  against a 75% high-water (0xC000 of stock 0x10000 words)
  and C3D_FrameSplit(0) mid-frame -- citro3d's intended
  release valve; no repaint/clear/pairing risk, strictly
  safer than the queue force-cycle (kept), safe at all
  existing sites, no site guard needed. HEADROOM ONLY
  (labelled): C3D_Init buffer 0x40000 -> 0x100000 bytes.
  BOOKING: CTR_GxBookDraw() per ctr_DrawElements;
  heartbeat gains draws= cmdbuf=<ended-frame fill>/<size>
  splits= (fill snapshotted at CTR_EndFrame entry --
  FrameEnd zeroes the globals first). __wrap_svcBreak
  BREAK line now carries cmdbuf=%p off=%u size=%u
  (analysis 9.3). TEXTURE INSTRUMENTATION (texture-
  verdict spec section 4, verbatim): UploadTexture_CTR
  captures level-0 (0,0) + centre texels from the
  pre-swizzle staging buffer onto CTRTexObj (ORIENT
  readback generalised); WORLDCLIP line (same 8-draw
  budget) appends uv0= texmtx3= src00= srcCC=. No
  rendering change. All Build 17 fixes kept; rebrand
  B17->B18 (48 B18 strings, 0 B17; stale console line
  "Build 16" fixed to Build 18); log build18.log.
  Azahar smoke (evidence-20261204-145642): full ladder,
  clean load (regmiss=117 deterministic, LAYOUT exact),
  alive at HB frame 6000 (harness-ended), zero BREAK/
  ALLOCFAIL/cmdsplit; gauges live and bounded (draws=
  141,289 by frame 6000; per-frame cmdbuf 2,620-4,860 of
  262,144 words). HONEST WEIGHT: Azahar's scripted run
  never reproduces the hardware flood burst, so not
  breaking there is weak evidence -- the gauge existing,
  booked and bounded is the strong part; hardware past
  frame 7,500 is the proof. First texture data: no
  src00/srcCC lavender, uv0 sane, texmtx3 identity row --
  weakens content-collapse, no verdict (one run, vertex
  0 only; photo + hardware log still settle it). ELF
  preserved phase2/runs/ssam-tfe-BUILD18.elf (C3D_
  FrameSplit + CTR_GxBookDraw T in ELF). Packaged
  builds/sam3ds-BUILD18-178.cia (CTR-P-SAM19, UniqueId
  0x53A13, title 0x00040000053A1300 verified in-file x5
  word-swapped / x2 BE, SAM18 absent) + .3dsx. Test card
  builds/test-card-build18.md. Cumulative fgs-working-
  tree.patch regenerated (39 files). PUSH LANDED:
  staged (repo-push/sam-build18.paths, 10 paths) into
  repo-push/sam/ and pushed -- commit
  6fc8de7eb517ad950fa36b734611d0c8497f40de on main,
  sync record advanced (19 entries). This outcome line
  postdates the pushed log copies; staged copies carry
  it for the next push.
  Awaiting Nate's hardware verdict (photo at game-on =
  lavender money shot; play past frame 7,500; first
  hands verdict on the Controls0.ctl preset).
- Build 19 (patch 25, CONVERGENCE): three lanes integrated
  (LOCK bounded ring sync, LOAD timers + guard wins, BAR
  bottom loading bar) + all deferred seams wired at
  convergence (gfx-init/menu LOADTIMER marks, heartbeat
  ring fields, BAR entity-count write-sites in WorldIO --
  texture stage honestly counts-invalid, no invented
  total) + LOCK recovery hardened (NONBLOCK re-open via
  CTR_ReopenFrameNonBlock; ctr_Finish + the two patch-10
  first-frame syncs left unbounded as documented
  residuals). TEXTURE: mip clamp (LOD maxLevel clamped
  to last written level on a mismatch break, MIPCLAMP
  logged once per texture), ORIENT stale-bind restore,
  FNV-1a checksum bracket at post-frms / at-upload /
  at-capture (all capped 128; Azahar: at-upload ==
  at-capture checksums matched, post-frms deterministic
  across runs), fetch discriminators (EMITSTATE bind
  identity x8, WORLDCLIP2 uv1/uv2 + texmod + blend +
  chk). CLASS-44 FOLD-IN (audit-class44.md S1): exit-kind
  capture (QuitGame / WM_QUIT / End; aptMainLoop false =
  parked), parked EndDriver skips RenderTargetDelete x2
  + C3D_Fini + own gfxExit with flushed SKIPPED lines
  (CPU-side frees only, new CTR_ShutdownBackendCPUSide),
  voluntary teardown bracketed, S5 (SDL N3DS_VideoQuit
  gfxExit) not skippable without editing SDL -- named by
  a flushed pre-SDL_Quit line instead, S6 (SDL threadJoin
  U64_MAX) documented residual, and Sam's first
  clean-exit marker at the end of End(). All EXIT lines
  are CPrintF (console fflushes per line). SMOKE CATCHES
  (all fixed in-build): post-frms TEXCHK name was empty
  (stock assigns GetName after Read_t) -> stream
  description used; the extended WORLDCLIP line was
  silently truncated by CTString::VPrintF's static
  buffer (grows only on MSVC-style -1 returns; newlib
  vsnprintf returns needed length) -> new fields split
  onto WORLDCLIP2. TOOL BUG: vendored makerom's
  version.h VER_MAJOR/VER_MINOR macros collide with its
  title-version enum indices (minor write lands at
  titleVersion[19]) so stock makerom can only emit
  x.0.0 -- packed with a macro-renamed makerom build
  kept at phase2/build19/makerom-b19/. Rebrand B18->B19
  (79 B19 strings in ELF, 0 B18). Azahar smokes
  (evidence-20261204-180724 / -182116 / -184044, the
  last on the shipped binary: WORLDCLIP2 x8 complete
  with chk values, game-on reached):
  full ladder, clean load (regmiss=117, LAYOUT exact,
  skipped=0), game-on reached, LOADTIMER ladder sane,
  TEXCHK/EMITSTATE/WORLDCLIP(2) firing, bottom bar
  DRAWING in Azahar (presents rotated in Azahar's
  window -- the hardware photo settles orientation, as
  the BAR lane flagged). HONEST WEIGHT: Azahar proves
  boot/load/instrumentation; the lock, mip and exit
  fixes are hardware verdicts. ELF preserved
  phase2/runs/ssam-tfe-BUILD19.elf. Packaged
  builds/sam3ds-BUILD19-178.cia (FROZEN identity:
  CTR-P-SAM19, UniqueId 0x53A13, title
  0x00040000053A1300, version 1.19.0 -- verified in-file:
  TMD title + version raw 1328, SAM19 present, SAM18
  absent; installs OVER Build 18 as an update) + .3dsx.
  Test card builds/test-card-build19.md. Cumulative
  fgs-working-tree.patch regenerated (40 files). PUSH
  STAGED (repo-push/sam-build19.paths, 12 paths) into
  repo-push/sam/; push attempt follows the staged
  record. Awaiting Nate's hardware verdict (bottom-bar
  photo + orientation, game-on photo, play past the old
  lock point, HOME + voluntary exit tests).

BUILD 20 (combined) HARDWARE VERDICT (filed
phase2/hardware-verdict-build20.md; sources
build20.log 2,007 lines + boot-44bf47ba.log +
Nate's report, Dec 4, 2026). SELECTOR EYES PASS
(Nate: "the menu worked for the sam loader");
boot log: detect tfe=1 tse=1 last=none ->
choice=tfe ui=1 root=sdmc:/sam3ds/ -- he picked
TFE (default highlight), so TSE HAS NO HARDWARE
CONTACT YET (Azahar-gate-only) and the LAZY SCAN
WAS NEVER EXERCISED (zero SCAN/slow-file lines:
the New Game path hits no level-list reader, and
the TSE root holding the Warped trio never
launched); both fold into the next Sam card, TSE
first, no retest ask. TFE session clean:
1,585/1,585 entities, game-on, FREEGUARD clean
(insane/regsize/neighbour/skipped all 0,
regmiss=117 benign), LAYOUT exact (EventEType=4,
m_strMessage@320 -- enum fix, 4th straight
build), quicksave written, heartbeats to frame
7,200. LOADTIMER vs B19: archives 16,981 (B19
1,671 -- bracket difference: B20's clock spans
the selector dwell + one extra archive, not a
mount regression), gfx-init 37,092 (B19 38,501),
menu t=54,356 (B19 40,446), preload-textures
103,463 (B19 73,433 -- +30 s, recorded not
convicted; TEXCHK/IOTIMER ride the stage;
UPLOADTIMER only 3,618 ms of it), preload-
brushes 27,293, state-preload 65,034,
entities-created 6,584, boot->game-on t=475,312.
STREAMTIMER hardware-proven: inflate_ms=337,789
= 71% of boot-to-world wall time (opens=1,442,
slurp 107.7 MB) -- the core-parallel lane's
Exhibit A. Heap telemetry proven: hw=23,996,888
at load-end and game-on. cmdbuf peak
11,708/262,144 (= B19), splits=0; ring 1 rewind,
bounded sync fired once, synclastms=11,
timeouts=0. MIPCLAMP zero again (486 uploads);
TEXCHK at-upload==at-capture on the sampled
set; Nate gave NO texture eyes this run -- the
B18 flat-colour question stays EYES-OPEN.
CONTROLS, the headline: Nate stuck in NETRICSA
again, and B20's INPUT logging settles what
B19 could not. Full session census = 18 INPUT
lines (A x5, D-Up x3, D-Down x1 + releases);
NO X, NO B, NO START EVER DELIVERED. Entry
CONVICTED AS SCRIPTED, correcting the B19
verdict: X (the only invoke-capable binding;
SELECT=Use cannot invoke, bComputer unbound)
was never pressed, yet STATE computer-on fired
at log line 1987, shortly after the camera
skip, inside heartbeat window 1500-1800 -- the
Hatshepsut intro's own machinery (start-marker
m_bStartInComputer / PAA_STARTCOMPUTER, both
setting cmp_bInitialStart; timing favours the
PAA marker: release-player -> start-computer is
the retail intro ending). B19's "entered by X"
attribution is WITHDRAWN. Fix 3 (camera skip)
PROVEN on hardware: A down mode=1 -> SKIP x3
(trigger was bMoveUp/Jump, hence buttons=0x0
in the printout; OnBreak branch doesn't null
m_penCamera so it re-fires per tick until the
stop lands -- cosmetic wart, working fix).
EXIT: fix 4 NEVER EXERCISED -- netricsa-exit
lines 0, INPUT lines during the ~5,400-frame
computer-on window 0 of any button; the pump
was alive at the end (WM_QUIT -> EXIT
kind=parked capture, second straight build, no
SKIPPED lines after it -- APT kill window,
class-44 status unchanged from B19). Proven:
no press reached the message layer while CS_ON.
Not provable from this log: whether his
presses never became SDL events or were
touch/stick only (both handled silently in the
computer branch; no computer-off line, so no
tap hit the exit box either). Named-not-
convicted suspect: SE_SDL_InputEventPoll's
TryToLock returns "no event" while the input
lock is held -- the logger lives at the layer
the presses never reached. ROUND-3 FIX SHAPE
(in the verdict): (1) polled B/START exit in
the computer's own tick/render path calling
ExitRequested directly, logged as
netricsa-exit-polled -- off the message layer
entirely; (2) polled edge + touch/axis logging
while CS_ON; (3) pad-skipping the intro watch
also drains the pending scripted invoke, so
skip means the whole intro; (4) next card
tests the exit from the scripted open
specifically. Nate's other B20 asks recorded
in the verdict for the B21 crew: loading
indicator on the selector->game leg (pick->
menu measured 54.4 s, uncovered; menu->world
421 s has the bar), a more informative bottom
bar + log presentation moved to the bottom
screen, and a bottom-screen touch
keyboard/mouse testing aid for stuck states.
- Build 21 (patch 28): core-parallel loading. The two dictionary
  preloads (world textures, state) fan their per-object Load_t
  across cores 1+2 + main; uploads stay on the main thread in
  dictionary order via deferred texture upload. RSF AffinityMask
  1 -> 7 with a granted-vs-declared PARLOAD probe (no silent
  fallbacks). Locks: stock (recursive, never across Load_t),
  stream list + zip slots (LightLock; inflate itself unlocked),
  memory registry (try-lock only, contention counted as
  B21SUB lockskip). Presentation: selector transition indicator
  (0/3 -> 1/3 PREPARING GAME -> 2/3 LOADING MENU), richer bottom
  bar (kind-labelled counts + percentage), quiet screens
  (ConsolePrintLastLines compiled out on 3DS; B19 log: 1,901
  lines/95,473 chars boot->game-on fed it). NETRICSA round 3:
  polled B/START exit off raw HID in ComputerRender
  (netricsa-exit-polled) + NETRICSA-POLL edge/touch logging +
  intro skip drains the scripted PAA_STARTCOMPUTER invoke
  (sam3ds_tmDisarmComputer). Log-identity strings caught and
  fixed (engine log stem, engine banner, boot banner all say
  21). Azahar gate + numbers: phase2/build21/rules-compliance.md
  and phase2/patches/28-build21.md.

- Build 22 (Dec 4/5, 2026): fix-forward from the B21 hardware verdict
  (classes 73/74). Conviction: the dump-32 crash was the consumer's
  aDeferred CDynamicStackArray -- stock Clear() iterates ALLOCATED
  CAPACITY (256 slots) calling CTextureData::Clear()->Unbind() on every
  slot; only 1 slot was ever written, slot garbage 0x2da38 faulted at
  FAR 0x2da6c. Replaced with SParPtrList (borrowed pointers, Reset frees
  only the array) + ParPtrSane heap-range bracket per element before
  any use (logs SANITY REJECTED, truncates, never aborts). Phase-1 vs
  Obtain_t audit: bookkeeping matches line by line; one secondary
  divergence fixed -- duplicate dictionary entries are now state-5
  aliases resolved from the primary's outcome (was: dangling
  fnm_pserPreloaded into Release on primary failure). Fallback: serial
  body extracted VERBATIM from B20 (diff-verified, two parameter
  renames only) into Sam3DSDictionaryPreloadSerial; driver returns
  FALSE before touching stock state when no core is proven / all
  creates fail, so workers=0 runs B20's code path by construction.
  Affinity: Jak-B26 raw svcCreateThread probes per core with logged
  Results (mask read logged as record-only, never interpreted again);
  workers only on proven cores, gated on _bParGo until phase 1 done.
  Dump 33: AUDIOLIFE open/close bracket on the PARLOAD clock, no audio
  behaviour change. TouchKB integrated (five SAM3DS TOUCHKB
  touch-points) + _vpixMouse/_vpixExternMouse sync to SDL absolute on
  NETRICSA entry. Frozen identity v1.22.0 verified by TMD parse-back.
  Azahar gate: TFE/TSE picks + TSE auto-detect pass; two full PARLOAD
  windows complete in emulation (loaded=77 and 186, failed=0, zero
  SANITY rejections; probes GRANTED both cores in Azahar). Full detail:
  phase2/patches/29-build22.md. Card: builds/test-card-build22.md.
  Gate addendum (load mode): Hatshepsut load in Azahar passed menu +
  window 1 (77/77), brushes, and died at consume i=127 of the level
  window (items=270) on ALLOCFAIL -- heapspan 14,450,688 = the .3dsx
  heap Azahar models, not the CIA's 178 MB grant. Parallel peak is
  genuinely higher than serial (multiple 349,524 B decode buffers in
  flight); B20 serial completed in the same model. PARLOAD end-to-end
  completion evidence stands from the TFE-pick gate (77/77, 186/186,
  failed=0). FREEGUARD counts never print in Azahar runs -- not claimed
  from the gate; hardware log decides. Detail in 29-build22.md.

## Build 23 (patch 30) — class 76 flavour-scoped resolution, class 75
## exit-press swallow, quiet menus, decidable skip-drain, readahead

  Fix-forward from hardware-verdict-build22.md. (1) Class 76: every
  name-based library resolution now flavour-FIRST at the single
  choke point (FakeDynamicLoader::DoOpen) + once-per-package LIBRES
  log. (2) Class 75: the polled NETRICSA exit arms a CGame swallow
  marker; JoyMenuEvent consumes the press's late SDL copy; DoGame
  logs the frontend branch predicate on computer-state changes.
  (3) Menu.cpp's ConsolePrintLastLines compiled out (the HB line);
  call-site re-audit in the patch doc. (4) The camera-skip disarm
  machinery ported to Entities/Player.es (it existed only in
  EntitiesMP's — why B22's TFE skips still opened NETRICSA) + B23
  INVOKE/DISARM lines at every site in both players. (5) Readahead
  pipeline: Unzip.cpp published-buffer cache + ParallelPreload
  producer (unclaimed-only fills, priming, settled pass-over,
  bracket <=24 buffers / <=clamp(free/3, 2 MB, 32 MB)); LOADSTATE
  sub-stage timers (pass2-read + precache are the 201 s stage's
  giants; measure only). Frozen identity v1.23.0 verified by TMD
  parse-back. Azahar gate: TSE menu LIBRES proof (Entities->
  EntitiesMP, Game->GameMP); TSE "In the last episode" reached GAME
  ON in emulation (B22 hardware died on its entity-class throw;
  zero "not found in entity class package" in the log); TFE
  Hatshepsut game-on with RA windows fills=43/hits=31 and
  fills=103/hits=77 (9.7 MB served from cache under the emulator's
  2 MB bracket floor). Full detail: phase2/patches/30-build23.md.
  Card: builds/test-card-build23.md.

## Build 24 (patch 31) — class 77 convicted + fixed, class 78
## instrumented, readahead bracket, class-42 discriminator

Scoped by hardware-verdict-build23.md §10. (1) Class 77 (TSE
NewGame destroy crash, dump 35) CONVICTED at host: CEntity::Destroy
tail-jumps through vtable D0 (vptr+0x44); census found all 366
SAMMP_ D0/D1/D2 symbols weak-undefined in the B23 ELF — the prefix
script never renamed the destructor COMDAT group signatures
(keyed by the D5/D1 symbol, not a defined global, so never in the
nm harvest), and final-link COMDAT dedup discarded the MP copies.
Fix in sam3ds-prefix-combined.sh (rename any D<digit>Ev signature
whose class has a renamed destructor form; post-objcopy re-scan)
+ sam3ds-check-dtors.py POST_BUILD gate. Shipped ELF: check OK,
vtable census 0 zero D0 slots. World.cpp: FILTER destroy logging
by class + null-dispatch guard (log-and-skip). Gate changed to
drive TSE New Game to FIRST TICK (tsenew mode). (2) Class 78
(TFE transition flood): instruments only — GX queue depth in the
heartbeat (queue read off __C3D_Context+0, measured on the B23
ELF), frame-completion watchdog in CTR_GxBudgetCheck naming the
frontend state via Sam3DSWatchdogDescribe + the CWorld PAA trail
(last action / drains / invokes, written by both Player.es
flavours), 5 s PAA step trace after a drain. INVOKE audit
RESOLVED: all five setters per flavour ARE instrumented; B23's
zero INVOKE lines were correct (the drain pre-empted the setter);
the missing consumption witness added at Computer.cpp's pickup
edge. (3) Readahead bracket from grant headroom (186,646,528 −
Sam3DSHeapHighWater())/4 clamped [2 MB, 32 MB]; fills switched to
malloc + Sam3DSRANoteOOM adaptive halving (AllocMemory fatals on
OOM — the catch(...) never protected a fill). (4) Class 42:
host .tex averages (all warm beiges; photo wedges cyan/white/
yellow match none under any permutation — deepest-level-of-
correct-texture disfavoured) + in-build DEEPCHK deepest-level
readback and the sam_iTexMaxLevel0 A/B arm (JK clamp pattern).
Frozen identity v1.24.0 verified by TMD parse-back (title
0x00040000053A1300, raw 1408; CIA md5 8c91cbb95da19bf13ea2fc6ad4213497).
Azahar gate: tsenew attempted ×3, all lost to cross-crew emulator
window contention (X BadWindow); partial logs gave the bracket at
the 32 MB ceiling in both flavours and DEEPCHK readback==staged
10/10. Full detail: phase2/patches/31-build24.md.
Card: builds/test-card-build24.md.

## Build 25 (patch 32) — class 78 round 2: watchdog episodes +
## frame-event ring, cross-port staging audit (mid-frame rewind
## fence convicted + fixed), readahead depth 12 -> 48

Scoped by hardware-verdict-build24.md §9 items 1–3. (1a) The B24
watchdog's silence is explained in its own code: it watched
CTR_ctFramesEnded, which the GX-budget force-cycle also
increments — during a flood, budget resets masqueraded as frame
completions. B25 watches an engine-only counter (CTR_EndFrame
solely), logs stall episodes OPEN (state payload + 48-entry
frame-event ring dump naming the last completion event and its
age) and CLOSE, and carries wdlast=/wdopen= in the heartbeat.
(1b) Cross-port audit vs JK's convicted staging-lifetime race:
Sam's per-draw rewrite ACQUITTED (append discipline, patch 17
combined reserve), frame-begin rewind ACQUITTED (C3D_FrameBegin
= vblank sync + gxCmdQueueWait(-1) queue drain, renderqueue.c),
mid-frame rewind CONVICTED — CTR_StageSyncBounded polled
citro3d's vblank frame counters (VBlank-callback bumps only),
a display tick that proves nothing about GPU completion, while
pending cmdbuf commands and FrameSplit-submitted lists still
referenced the ring bytes; the timeout arm rewound with no
fence at all. Fix: submit pending (C3D_FrameSplit) + bounded
500 ms gxCmdQueueWait drain; timeouts run B24's recovery but
count/log as FORCED rewinds (RINGFENCE lines). Bottom-UI buffer
audited, benign semantics, untouched. (2) PAR_RA_LOOKAHEAD
12 -> 48, MAXBUFFERS 48, RA slots 64; arithmetic in the code
comment (B24 mean entry ~0.36 MB -> ~17 MB projected peak vs
the 32 MB bracket; bytes stay the hard bound). (3) TEXARM vista
pair folds into the card in passing; no code change.
Frozen identity v1.25.0 verified by TMD parse-back (title
0x00040000053A1300, raw 1424; CIA md5
32563624ddd18734c4615e4d0d1c3969). POST_BUILD dtors check OK.
Azahar gates (display :97, seeded config): load — "LOAD state
done / game on" reached (~315 s polling), preload-textures
dt=13,973 ms emulator-relative, RA window peakbuffers=48 (cap
reached) peakbytes=12,264,200 fills=76/hits=75, RINGFENCE
fences live with 0 timeouts, no watchdog episode; tsenew —
"S5 first-tick" seen (~195 s), class 77 holds in the B25
binary, 0 fence timeouts. (GATE_EXIT=1 on the load run is the
script tail's missing-TSE-log artifact, not a failure.) Full
detail: phase2/patches/32-build25.md.
Card: builds/test-card-build25.md.

## Build 26 (Dec 5, 2026) — class 78 round 3: §9 instruments + sub-state trace

Verdict build25 §9 executed in full. (1) PAA trail in the
heartbeat (new HB2 companion line: paa/paaage/drains/invokes/
chain + the trace snapshot, t=-stamped); every-marker dispatch
logging through the opening phase in both Player.es flavours
(first 160 dispatches named via PlayerAutoAction_enum, printed
BEFORE the branch chain suspends; chain-end line on completion)
— the intro's next marker after STARTCOMPUTER will be named by
the next hardware log for the first time. (2) Watchdog OPEN
hooked into the fence entry (CTR_WatchdogFenceEntry, first
statement of CTR_StageSyncBounded; budget poll kept, shared
episode state, OPEN names its poll). (3) OPEN truncation fixed:
describe split (WDSTATE / WDTRAIL), OPEN as five short lines.
(4) t= stamps on budget resets, cmdsplit, RINGFENCE enter/
timeout, RING rewind, OPEN/CLOSE, HB2.
Item 2 census (patches/33-build26.md §3): every render-half wait
audited — frame-begin and the fence demonstrably fire during
floods, the rest are count-bounded; the only unbounded iteration
that also DRAWS is RenderScene's group-chain walk (a data
hazard, viewpoint-dependent, fits all three doors) — NOT
convicted from source, so no speculative fix; the 7-state
push/pop trace (TICK/VIEW/SCENE/WALK/SHADOW/MIRROR/SWAP) ships
to name it on the next flood. State-preload regression noted in
the patch doc (depth-48 lookahead is global; window 2's
fill/consume order disagreement is amplified by it) — not
chased. B25 carried whole otherwise.
Frozen identity v1.26.0 verified by TMD parse-back (title
0x00040000053A1300, raw 1440; CIA 4,037,568 B, md5
dcbb49cc394b45d8fc79121f7500d596). POST_BUILD dtors check OK.
Build note: the census ecc SIGILLs on this VM's current vCPU
(fails on the unmodified B25 Player.es too — host fault, not
source); ecc rebuilt from Sources/Ecc with host g++ at
phase2/build26/tools/ecc-build/ (regeneration of the unmodified
.es diffs 6 lines from the shipped .cpp after normalisation).
Azahar gates (display :97, seeded config): load — "LOAD state
done / game on" (~345 s polling), readahead peakbuffers=48 /
peakbytes=12,264,200 (byte-identical to B25's gate), HB2 +
dispatch log live (intro chain named through the skip cycle);
tsenew — "S5 first-tick" (~105 s), LIBRES flavour routing
holds, FILTER ran with zero CLASS77 lines, 0 fence timeouts.
Full detail: phase2/patches/33-build26.md.
Card: builds/test-card-build26.md.

## Build 27 (Dec 6, 2026) — class 79: the ObtainMapData NULL guard (B26 carried whole)

B26's only hardware run died in the Hatshepsut load, before
either flood test could execute: the loading hook rendered the
NETRICSA map page and ObtainMapData force-loaded BOTH
encounters' map icons, dereferencing NULL on the SE set that
doesn't exist in a TFE session's root (dump 36: PC =
CTextureData::Force entry, FAR 0x60). B27 is B26 plus the one
guard: all 37 Force sites in ObtainMapData (13 SE icons +
path dot + 4 SE backgrounds, 15 FE icons + 4 FE backgrounds)
now route through Sam3DSForceMapIcon — NULL-check GetData(),
skip + log once per icon per root ("SAM3DS B27 MAPICON
missing <name> (root=<tfe|tse>) - Force skipped"), retail
call unchanged when the data exists. Sibling audit: the 37
sites are the body's only GetData() uses; RenderMap's one
other unchecked deref iterates only the ACTIVE encounter's
(present) set — audited, not changed. Class 79 registered
(combined-build asset-presence assumption; JK/Jak OPEN-check
entries). B26 carried whole otherwise (HB2/WDTRACE, dispatch
log, fence, depth-48); the B26 card is re-issued unchanged —
a first execution, not a retest.
Frozen identity v1.27.0 verified by TMD parse-back (title
0x00040000053A1300, raw 1456; the same read on B26's CIA
returns 1440). CIA 4,039,104 B, md5
bd28105e349b2e209509952faa7e932a. POST_BUILD dtors check OK.
Build notes: the path retarget forced a full engine rebuild;
a runtime restart killed the first make mid-run (two
truncated objects + both entity archives corrupt — scanned
with objdump, exactly two bad objects, rebuilt clean);
flex/bison are absent from this VM's PATH and make deleted
six generated sources on failed regeneration — their inputs
are byte-identical to B26's, so B26's outputs were restored
(tree diff vs B26: exactly those six).
Azahar gates (seeded config): load (display :97) — "LOAD
state done / game on" (~105 s polling), PARLOAD 77/77 +
186/186 failed=0, readahead peakbuffers=48 /
peakbytes=12,264,200 (byte-identical to B25/B26 gates);
tsenew (display :98, second attempt — the first mis-drove
the selector and booted TFE) — "S5 first-tick" (~270 s
polling), LIBRES Entities->EntitiesMP / Game->GameMP under
flavour=tse, FILTER ran with zero CLASS77 lines, 0 fence
timeouts. MAPICON lines appear in NEITHER gate log: the
Azahar load never reaches the hook's map render (proven by
B26's gate completing the same load unguarded) — the
guard's first true exercise is the hardware card's Test 1,
whose load is the one that killed B26. Full detail:
phase2/patches/34-build27.md. Card: builds/test-card-build27.md.

## Build 28 (Dec 6, 2026) — class 78 round 4: the narration fix + log self-stamp + CPU phase pricing (B27 carried whole)

Scoped by B27 verdict §9 plus Nate's B27-run read ("crazyy
slow... running off cpu and 1 core"). Item 1, the
narration defect, diagnosed from the source: the poll's
arithmetic and both candidate flag theories acquitted
(the budget force-cycle refreshes the FRAME counter, not
the engine-frame counter the poll ages against; B27's
episodes 1-2 CLOSEd on the record). Convicted: the
narration's shape — single-shot, threshold-late (>2 s),
emitted once through the same buffered log path whose
tail loss every flood verdict documents, with the episode
flag latching BEFORE the first print; B27's timeline puts
the threshold crossing ~0.5 s before the file cut, so the
OPEN was in all likelihood emitted once into the
unflushed window and no path ever narrated again, and no
surviving tail line carried the live stall age to decide
"not yet crossed" vs "crossed and lost". Fix: a
repeating WDSTALL snapshot (WDSTALL line + full WDTRACE,
at most 1/second, from the budget site AND the fence
entry via=fence) for as long as no engine frame completes
past the threshold, plus `engstall=%dms` on every
budget-reset line. Episode machinery untouched inside.
Item 2: the build number is now a single definition
(Sources/Engine/Base/Sam3DSBuild.h, SAM3DS_BUILD_NUMBER
28) feeding the log header banner, the log filename,
the boot banner + death-log path, and the packaging
script's makerom -ver (= 1024 + 16*28 = 1472). Item 4:
per-phase TOTAL dwell accumulators credited in
CTR_TracePop, emitted as a PHASE line in the heartbeat
block every ~300 completed engine frames; patch 35 §3
also records the thread census from source — gameplay
runs entirely on the main thread (core 0 in substance;
RSF IdealProcessor 0 / AffinityMask 7, nothing moves
it), the preload workers are joined+freed before
Sam3DSParPreload_t returns and do not exist during
play, audio rides SDL's own backend thread(s). Pricing
first; no optimization in this build. B27 carried whole
otherwise (class-79 guard, fence, depth-48, HB2/WDTRACE,
dispatch log). Source delta vs B27: exactly 4 files +
the new header (tree diff-verified).
Frozen identity v1.28.0 verified by TMD parse-back
(title 0x00040000053A1300, raw 1472; parser calibrated
on B27's CIA = 1456). CIA 4,039,616 B, md5
aa0cb8e11156b2e9698b2a26c855ca5c. POST_BUILD dtors
check OK. ELF strings carry the Build 28 banner, the
WDSTALL/PHASE formats and the build28 log name.
Azahar gates (display :97): TFE load — game-on after
~285 s polling, PARLOAD 77/77 + 186/186 failed=0,
readahead peaks byte-identical to B25-B27; a deeper
first run of the same binary played in-world (67 PHASE
lines; deepest window walk=32,312 ms of 42,452 —
emulator-relative, but the walk dominates the split,
consistent with the flood suspect). TSE tsenew —
first-tick t=295,347 ms on the fourth attempt (two
selector mis-drives to TFE + one runtime-restart kill,
the documented gate flakiness), PARLOAD 53/53 + 109/109
failed=0, zero CLASS77. Zero WDSTALL/episodes across
all gate legs — no >2 s stall occurs in the emulator;
the snapshot is validated by construction and by its
healthy silence. Its first true exercise, like
MAPICON's (the card's manual NETRICSA map exercise),
is the hardware run. Full detail:
phase2/patches/35-build28.md. Card:
builds/test-card-build28.md.

## Dec 15 — Build 53 (patch 59, v1.53.0): async SD logging + SPIKE lines (Claude, source only)

Nate on 1.52.0: smooth except an odd stutter and some low-fps spots. Lead
cause: the 300-frame heartbeat burst flushes 7–9 lines to SD on the main
thread. B53 moves log writes to a writer thread on a spare core (marker
synclog.txt restores per-line flush), drains on FatalError/exit/OOM, adds a
SPIKE line per hitch and a FRAME heartbeat line, and an fxlow.txt marker
to halve effect-texture resolution. Not compiled here (no toolchain, no
upstream checkout); ring logic host-tested. Record:
phase2/patches/59-build53.md. Card: builds/test-card-build53.md.

## Dec 16 — Build 54 (patch 60, v1.54.0): pad menus, NETRICSA pad, network sockets (Claude, source only)

Nate: keep going past B53 in order fps, pad menus, multiplayer/TSE. Fps:
no change (no Azahar or game data in the cloud, no in-level log yet).
Menus: R applies in the option lists (mgVarApply had no pad route);
NETRICSA D-pad left/right = message, L/R = category. Multiplayer: soc:U was
only ever started by the witness net client, now compiled out; B54 starts
it lazily on entering NETWORK. TSE: combined-build paths checked by
reading. devkitARM now runs in the cloud via Docker, but the upstream
engine is out of reach, so not compiled; the socket function compiled
alone. Record: phase2/patches/60-build54.md. Card:
builds/test-card-build54.md.

## Dec 17 — Build 55 (patch 61, v1.55.0): level load fix (Claude, source only)

1.54.0 (Ghost's compile of cefc823) passed Azahar but on Nate's New 3DS a
level load slowed brush by brush (11.3 s for a 2 KB brush at 357/449)
and never finished. The five files Ghost added to build52 are
byte-identical to 1.52.0's build51 copies, and packaging is unchanged, so
the only runtime change since 1.52.0 that runs during a load is B53's
async log writer thread. B55 backs out every B53 engine change (Console,
Memory, Texture, Gfx_CTR SPIKE/FRAME) to the 1.52.0 copies and keeps B54's
pad menus, NETRICSA pad and lazy sockets. No-rebuild check: 1.54.0 with
sdmc:/sam3ds/synclog.txt. Record: phase2/patches/61-build55.md. Card:
builds/test-card-build55.md.
Same build, added on Nate's ask (use the game's own detail settings):
tex_iEffectSize=6, tex_iEffectFiltering=0, shd_iStaticSize=7,
wld_iDetailRemovingBias=5, set in SeriousSam.cpp's startup PERF block;
none is read during a level load.

- Dec 17 (later): Nate asked for the detail settings in the menus. Added
  Options > DETAIL AND SPEED (7 pad rows, applies at once, saved to
  `Scripts/Sam3DSDetail.ini`, loaded at boot after the defaults). B46-B55
  boot values are now first-run defaults only. Patch 61 and the 1.55.0
  test card updated. Not compiled.

- Dec 17 (later still): Nate wanted the original menus to work, not a new
  one. DETAIL AND SPEED removed. Video Options PREFERENCES now applies a
  3DS Speed/Normal/Quality preset (the PC GLSettings presets never matched
  citro3d); the boot-forced B46-B55 values became the Normal preset,
  applied once; PersistentSymbols.ini is saved on every Options apply.

## Dec 18 — Build 56 (patch 62, v1.56.0): 1.52.0 load path back in the binary (Claude, source only)

1.55.0 on hardware: Hatshepsut loads and plays, Sand Canyon stops on
ALLOCFAIL (786528 B, one texture). The 1.54.0 and 1.55.0 logs lack two lines
every 1.52.0 binary prints (`ZIPINDEX`, `SAVE fsync`) and ran a 10 MB
read-ahead bracket on the level change that only the original ec4f69a
ParallelPreload.cpp produces. So those CIAs were compiled with the pre-Dot
Build 51 files, without Dot's level-change memory handling. build56/Sources
is the complete overlay set (newest copy of every file), packaging refuses
an ELF without the 1.52.0 stamps, and BUILDING.md has fresh-clone steps.
Record: phase2/patches/62-build56.md. Card: builds/test-card-build56.md.

## Dec 19 — Build 57 (patch 63, v1.57.0): busy-fight model detail, stutter line (Claude, source only)

1.56.0 on hardware: loading perfect, "goodish". Its log puts quiet play at
10-16 ms a frame and the slow spots at 28-46 ms, all big fights, with model
drawing 10-25 ms of it (GPU 4-8 ms, never the limit). B57 lowers model mips
only while model drawing is heavy (adaptive bias in GetMipModel, main view
only, cap by preset: Speed 2.0, Normal 1.5, Quality off) and logs single
slow frames as `SAM3DS B57 SLOW` lines. Load path untouched; build57/Sources
complete. Record: phase2/patches/63-build57.md. Card: builds/test-card-build57.md.
