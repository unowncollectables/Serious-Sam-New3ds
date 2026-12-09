# SERIOUS SAM — BUILD 49 Azahar visual gate (CIA boot)

**Build:** sam3ds-BUILD49-178.cia — 4,100,544 B, SHA1
bd780eac11e9e214d1ed85e4dea29db86d267423; TMD parse-back
(parser control-validated against B47's CIA → raw 1776 =
1.47.0): title 0x00040000053A1300, version raw 1808 =
**1.49.0**.
**Gate:** tools/azahar-visual-gate.sh --rom <the .cia>
--build 49 — the CIA was installed into the run's emulated
SD and the installed title booted (178 MB exheader mode),
never the .3dsx. Evidence:
gate-ship/evidence-20261209-213356/ (frames + logs). The
gate is additive reporting under Nate's Claude hand-back
rule; it does not hold delivery. Aim-style feel, the
stopwatch load time and the level-2 transition are
hardware's — Azahar timings are host numbers.

## Frames (inspected)
- **shot-1-selector — PASS.** Both games found, TFE
  highlighted, "BOTH GAMES FOUND / A PLAY" legible.
- **Load series — PASS.** Bottom screen carries the **B49**
  tag, text crisp throughout: "LOADING BRUSHES" (TEX 404,
  TIME 0:41, 76%), then "PRECACHING" (TEX 789, TIME 3:39).
  **'LOAD state done / game on' after ~135 s of polling** —
  against B47's ~330 s and B46's ~150 s on this same gate
  (host variance applies, but the direction matches the
  build's one change to the read path: the zip refill fix).
- **In-world series — PASS.** Intro cinematic renders with
  the story text legible; bottom screen "SERIOUS SAM /
  IN GAME" plus the new aim surface: **"AIM: STYLUS
  (R HAND)"**, "L FIRE ZL JUMP D-PAD: USE/DUCK/WEAPONS",
  "DRAG HERE TO AIM", SEL:AIM pill — exactly the default
  style his test card names.
- **shot-6-after-skip — PASS.** Hatshepsut approach
  rendered textured, revolver in hand, HUD at 100,
  "Deyr el-Bahri, Egypt, 1378 B.C." caption legible.

## Log reads (engine-tfe.log, 3,640 lines)
- VTXWIN receipt present (178 MB mode live).
- **LAYOUT fired** — "console layout v47 applied: 8/8
  actions matched" (the layout bindings version did not
  bump in B48/B49; the aim styles ride on top).
- **B49 PERF fired** — "mdl_fLODMul=1.0 (full-detail
  enemies)": the stock-LOD restore is in the shipped binary.
- **B48 RSPLIT ×6, B48 FPSCR ×1** — the three-part vis
  split is live, e.g. "RSPLIT n=300 all=72.6 vis=13.0
  [init=9.5 portals=1.7(11/f) scan=1.8] models=5.0
  particles=3.5 flares=0.0 rest=51.1 ms/frame" (Azahar host
  numbers; the split's purpose is the hardware read).
- **INFLATESPLIT at state-done (cumulative, Azahar):**
  decode_ms=8949, refill_ms=11829 — refill is now the same
  order as decode; on B47 hardware the same counters read
  refill 45,513 ms against decode 4,827 ms (the waste
  B49's Unzip change removes). Environments differ; the
  stopwatch is the verdict.
- FIRSTBEGIN 0 / HEAL 0 / MEMFAIL 0 / TexInit failures 0 /
  W44CENSUS 0; BADIDX/BADPOS/HEAVY 0 in Azahar (carried
  B45 draw validation present in the binary, strings-proven).

## Hardware questions (Claude's card, builds/test-card-build49.md)
Everything on card 48 (level-end → level 2 loads instead of
closing; stylus aim on SELECT) plus card 49: SELECT cycles
aim styles (STYLUS R / STYLUS L / STICKS) with the bottom
screen naming the active one; drag-to-aim feel in both
stylus styles; **time the level-1 load with a stopwatch**
(B47 took ~70 s; Claude expects well under half); then
finish level 1, press B on the stats screen, and see how
far level 2's load gets — the one that stalled at 78% in
B45. Bring back build49.log, build49-witness.log, boot.log.
