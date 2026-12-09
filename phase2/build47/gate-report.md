# SERIOUS SAM — BUILD 47 Azahar visual gate (CIA boot)

**Build:** sam3ds-BUILD47-178.cia — 4,098,496 B, SHA1
1619332d64a3897a8f050f6fb2704aa846e68d70; TMD parse-back
(parser control-validated: B44 → 1728 = 1.44.0, B45 → 1744 =
1.45.0, B46 → 1760 = 1.46.0): title 0x00040000053A1300,
version raw 1776 = **1.47.0**.
**Gate:** tools/azahar-visual-gate.sh --rom <the .cia> --build 47
— the CIA was installed into the run's emulated SD and the
installed title booted (178 MB exheader mode), never the .3dsx.
Evidence: gate-ship/evidence-20261209-171624/ (frames + logs).
The gate is additive reporting under Nate's Claude hand-back
rule; it does not hold delivery. The pad-in-menus feel, the
quick-save hitch, NETRICSA behaviour and the FPS comparison are
hardware's — Azahar frame times are host numbers.

## Frames (inspected)
- **shot-1-selector — PASS.** Both games found, TFE highlighted,
  "BOTH GAMES FOUND / A PLAY" legible.
- **shot-2/3-menu — PASS.** TFE main menu legible (SINGLE
  PLAYER / NETWORK / SPLIT SCREEN / DEMO / MODS / HIGH SCORES /
  OPTIONS / QUIT); bottom screen "SERIOUS SAM / IN MENU" +
  SEL:KB pill, clean.
- **Load series — PASS.** Bottom screen carries the **B47**
  tag, text crisp: "LOADING ENTITIES" (TIME 2:44, 43%) with the
  parchment loading screen on top. 'LOAD state done / game on'
  after ~330 s of polling (host variance; B46's run was ~150 s).
- **In-world series — PASS.** Intro cinematic renders with the
  story text legible ("At the dawn of the 21st Century…");
  bottom screen "SERIOUS SAM / IN GAME" + SEL:KB pill, clean.
- **shot-6-after-skip — PASS.** The Hatshepsut approach in-game:
  textured temple causeway, revolver in hand, HUD at 100 health,
  location caption "Deyr el-Bahri, Egypt, 1378 B.C." legible.

## Log reads (engine-tfe.log, 3,767 lines)
- MEM receipt: heap=65536KB **linear=106,568 KB** (178 MB mode
  live, matching B44–B46), linfree=94,417 KB.
- **B47 LAYOUT fired: "console layout v47 applied: 8/8 actions
  matched"** — the v47 layout (X use, double-tap X NETRICSA,
  SELECT keyboard-only) applied on first boot, as his card
  names it.
- **B47 PERF fired:** mdl_bFineQuality=0 shd_iFiltering=0.
- **B47 RSPLIT ×10** — the per-frame CPU attribution is
  logging (first sample: n=300, particles the largest slice
  under emulation). Host timings, recorded not evidence.
- **B47 QSAVE fired once end-to-end in the gate:** QSAVE start
  → QuickSave000000.sav (dirscan=574 ms) → **QSAVE done
  total=3122 ms** — the buffered quick save completed without
  freezing the run, under emulation. The hardware hitch feel
  is Nate's read.
- VTXWIN ring_ok=1 linear_ok=1. FIRSTBEGIN 0, HEAL 0, MEMFAIL
  0, TexInit failures 0, W44CENSUS 0.
- Carried B45 draw validation present in the binary (strings:
  B45 BADIDX ×1) and silent in the gate (BADIDX/BADPOS/HEAVY
  0) — its proving ground remains the hardware path.
- Session totals: engframes 11,159, draws 551,085, live=FLOW.
  Final PHASE windows meaneng ~136–138 ms under emulation —
  recorded, not evidence; the meaneng comparison Claude's
  card names (B46 hardware median 39 ms) belongs to the
  hardware log.
- Witness streamed the run (W31HEAD build="Serious Sam 3DS
  Build 47"; discovery discrx=0, as ever).
