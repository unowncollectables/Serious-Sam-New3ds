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
- Awaiting Nate's hardware verdict.
