# SERIOUS SAM — BUILD 46 Azahar visual gate (CIA boot)

**Build:** sam3ds-BUILD46-178.cia — 4,095,936 B, SHA1
83c5ecd5f1fe58f0976ad9590dc284ab8500ccd8; TMD parse-back
(parser control-validated: B44 → 1728 = 1.44.0, B45 → 1744 =
1.45.0): title 0x00040000053A1300, version raw 1760 = **1.46.0**.
**Gate:** tools/azahar-visual-gate.sh --rom <the .cia> --build 46
— the CIA was installed into the run's emulated SD and the
installed title booted (178 MB exheader mode), never the .3dsx.
Evidence: gate-ship/evidence-20261209-140418/ (frames + logs).
The gate is additive reporting under Nate's Claude hand-back
rule; it does not hold delivery. The FPS / feel / stick questions
are hardware's — Azahar frame times are host numbers.

## Frames (inspected)
- **shot-1-selector — PASS.** Both games found, TFE highlighted,
  "BOTH GAMES FOUND / A PLAY" legible.
- **Load series — PASS.** Bottom screen carries the **B46** tag,
  text crisp throughout: "LOADING BRUSHES" (TEX 404, TIME 0:34,
  52%) → "LOADING ENTITIES" (TIME 1:34, 18%). Top screen shows
  the parchment loading screen.
- **In-world series — PASS.** Intro cinematic renders with the
  story text legible ("At the dawn of the 21st Century…");
  bottom screen "SERIOUS SAM / IN GAME" + SEL:KB pill, clean.
- **shot-6-after-skip — PASS.** The Hatshepsut approach in-game:
  textured temple causeway, revolver in hand, HUD at 100 health,
  location caption "Deir el-Bahri, Egypt, 1378 B.C." legible.

## Log reads (engine-tfe.log, 3,626 lines)
- MEM receipt: heap=65536KB **linear=106,568 KB** (178 MB mode
  live, matching B44/B45's rebalance), linfree=94,417 KB.
- **B46 LAYOUT fired: "console layout v46 applied: 9/9 actions
  matched"** — the first-boot layout application works.
- **B46 PERF fired:** shd_iAllowDynamic=0 mdl_bRenderSpecular=0
  mdl_bRenderReflection=0 mdl_bRenderDetail=0 mdl_fLODMul=2.0 —
  the render budget applied.
- VTXWIN ring_ok=1 linear_ok=1. FIRSTBEGIN 0, HEAL 0, MEMFAIL 0,
  TexInit failures 0, W44CENSUS 0.
- Carried B45 draw validation present in the binary (strings:
  B45 BADIDX ×1) and silent in the gate (BADIDX/BADPOS/HEAVY 0) —
  its proving ground remains the hardware path.
- Final PHASE window meaneng=105 ms under emulation (heavy
  in-world stretch on the host) — recorded, not evidence; the
  meaneng comparison Claude's card names belongs to the
  hardware log.
- Witness streamed the run (W31HEAD build="Serious Sam 3DS
  Build 46"; discovery discrx=0, as ever).
