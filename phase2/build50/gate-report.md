# SERIOUS SAM — BUILD 50 Azahar visual gate (CIA boot)

**Build:** sam3ds-BUILD50-178.cia — 4,104,128 B, SHA1
7f07982ecc3317d987ecd8348bbdf34a825e49ba; TMD parse-back
(parser control-validated against B47's CIA → raw 1776 =
1.47.0): title 0x00040000053A1300, version raw 1824 =
**1.50.0**.
**Gate:** tools/azahar-visual-gate.sh --rom <the .cia>
--build 50 — the CIA was installed into the run's emulated
SD and the installed title booted (178 MB exheader mode),
never the .3dsx. Evidence:
gate-ship/evidence-20261209-225936/ (frames + logs). The
gate is additive reporting under Nate's Claude hand-back
rule; it does not hold delivery. The level-2 load time,
the stylus feel and the stopwatch numbers are hardware's —
Azahar timings are host numbers.

## Frames (inspected)
- **shot-1-selector — PASS.** Both games found, TFE
  highlighted, "BOTH GAMES FOUND / A PLAY" legible.
- **shot-3-menu-b — PASS.** Main menu legible after the
  soak (SINGLE PLAYER / NETWORK / SPLIT SCREEN / DEMO /
  MODS / HIGH SCORES / OPTIONS / QUIT); bottom screen
  "SERIOUS SAM / IN MENU", SEL:KB pill.
- **Load series — PASS.** Bottom screen carries the
  **B50** tag, text crisp throughout: "LOADING ENTITIES"
  (TIME 1:57, 48%) among the stages. **'LOAD state done /
  game on' after ~315 s of polling** — against B49's
  ~135 s and B47's ~330 s on this same gate. Host variance
  on this VM spans that whole range (B46 read ~150 s), so
  the gate load number is recorded, not read as a
  direction; the hardware stopwatch is the verdict.
  LOADTIMER (engine time, Azahar): archives dt=42,076;
  preload-textures dt=15,851; preload-brushes dt=26,187;
  state-preload dt=13,265; entities-created dt=9,612;
  state-done dt=123,731 (the long tail stage in Azahar).
- **In-world series — PASS.** Intro cinematic renders
  with the story text legible; bottom screen "SERIOUS SAM
  / IN GAME" plus the aim surface: **"AIM: STYLUS
  (R HAND)"**, "DRAG HERE TO AIM", SEL:AIM pill.
- **shot-6-after-skip — PASS.** Hatshepsut approach
  rendered textured, revolver in hand, HUD at 100,
  "Deyr el-Bahri, Egypt, 1378 B.C." caption legible.

## Log reads (build50.log, 3,971 lines)
- VTXWIN receipt present (178 MB mode live).
- **LAYOUT fired** — "console layout v47 applied: 8/8
  actions matched" (the layout bindings version did not
  bump in B50; sharp turning and the aim styles ride on
  top).
- **B50 POOL ×11** — a receipt at every LOADTIMER mark.
  Final (state-done): chunks=13 slabs=200
  live=11,787,104 allocs=735,887 frees=625,571.
  **Safety counters zero on every one of the 11 lines:
  fallback=0 chunkfail=0 bad=0 double=0 cut=0** — the
  pool served every small allocation of the gate's load
  and never once fell back, refused a chunk, or caught a
  bad/double/corrupted free. (Claude's falsifier: high
  bad/double/cut or a free/malloc crash would convict
  pool mixing — none seen in Azahar.)
- **B50 BRUSHLOAD done** — brushes=335 ms=25,275 slow=1
  max_ms=2,802 max_brush=1; the one slow line names it:
  brush=1/335 ms=2,802 bytes=675,644 (Azahar host
  numbers; the hardware L2 read is what these receipts
  exist for).
- **B50 SHARPTURN fired** — "on (8 profiles switched)
  inp_bAllowPrescan=1".
- **B50 RSPLIT2 ×12** — the sector split is live, e.g.
  "RSPLIT2 n=300 sectors=1/f sector_geo=0.1
  sector_ents=0.1 bg=0.0 ms/frame" (Azahar numbers; the
  split's purpose is the hardware read).
- **INFLATESPLIT at state-done (cumulative, Azahar):**
  decode_ms=9,084, refill_ms=11,943 — same order as
  B49's gate (8,949 / 11,829); the B49 refill fix holds.
- FIRSTBEGIN 0 / HEAL 0 / MEMFAIL 0 / TexInit failures 0
  / W44CENSUS 0; BADIDX/BADPOS/HEAVY 0 in Azahar
  (carried B45 draw validation present in the binary,
  strings-proven).

## Hardware questions (Claude's card, builds/test-card-build50.md in the PR)
Everything on card 49, plus: **time the level-2 load**
(Sand Canyon) from the stats screen to gameplay — if it
sticks, wait 3 minutes before quitting and note the bar's
percentage (B49 stuck at 90%, B45 at 79%); the B50 POOL
and BRUSHLOAD lines in the returned log convict or clear
the allocator theory. Stylus drag: the view should follow
in the same frame, no drift or snap-back; say whether the
speed is right. C-stick turning should feel more
immediate (sharp turning). Time the level-1 load from
NEW GAME (B49 took ~125 s in the log). Bring back
build50.log, build50-witness.log, boot.log.
