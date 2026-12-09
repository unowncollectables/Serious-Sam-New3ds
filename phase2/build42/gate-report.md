# SERIOUS SAM — BUILD 42 AZAHAR VISUAL GATE REPORT

Run: tools/azahar-visual-gate.sh, plain Azahar 2127.0.1, real user
path, display free (no contention). Evidence:
phase2/build42/gate-ship/evidence-20261208-190204/ (frames +
engine-tfe.log + witness-tfe.log retained there).

## Per-stage verdicts

- **Boot → selector: PASS** — shot-1-selector.png: TFE splash on
  top; bottom screen lists "SERIOUS SAM — THE FIRST ENCOUNTER"
  (highlighted) and "THE SECOND ENCOUNTER", footer "BOTH GAMES
  FOUND / A PLAY". Identical in shape to B41's gate selector frame.
- **Menu: PASS** — shot-2-menu-a.png and the 60 s soak
  shot-3-menu-b.png are identical and stable. Read off the frame:
  gold SERIOUS SAM logo and all eight items as words — SINGLE
  PLAYER (highlighted), NETWORK, SPLIT SCREEN, DEMO, MODS, HIGH
  SCORES, OPTIONS, QUIT. Bottom screen: wordmark, "IN MENU",
  SEL:KB pill.
- **Load: PASS** — shot-load-4…28 series shows the load
  progressing; the harness saw "LOAD state done / game on" after
  ~435 s of polling (B41's gate: ~540 s); CLASS77 count 0.
- **In-game: FAIL — on the carried B39/B40 fetch-span signature,
  pre-declared, NOT a B42 regression.** shot-5-inworld-90.png,
  shot-5-inworld-150.png and shot-6-after-skip.png agree:
  textured pistol and healed HUD (heart icon + "100" legible,
  weapon icon) over giant flat slabs, horizontal streaks, black
  voids — not a recognisable Hatshepsut. The scene is live
  (frames differ across the series). Bottom-UI text renders as
  solid tiles in-game — the pre-named HELD residue, unchanged.
  This is the open fetch-span question the design doc and patch
  50 §1 explicitly leave untouched by this build.

## The heal in the gate — silent, as pre-declared

- `B42 HEAL` lines in the gate engine log: **0**. FIRSTBEGIN
  "queue not settled" refusals: **0** — Azahar's queue settled on
  its own at every begin, so the heal's preconditions never
  arose. Per the design doc's gate honesty this is the expected
  outcome: Azahar delivers every GSP event, so the gate can prove
  the boot span only; **the heal path was not and cannot be
  exercised here. Its first true exercise is Nate's hardware
  run.** (Had a HEAL line fired in the gate, that would itself
  have been a finding; none did.)
- The carried B41 instrumentation printed end to end: the full
  INITSPAN bracket sequence in order — "driver up — first
  CTR_BeginFrame next" → "first CTR_BeginFrame returned
  inframe=1" → post-mode → M3 block entry → menu pre-upload done
  → lcd pre-upload done → main loop entry. The Witness stream
  ran live throughout (tail sample live=FLOW).

## Bottom line

The gate proves what it can prove: **B42 boots, reaches menu and
game exactly as B41's gate did, with Claude's heal integrated
and silent.** Delivery proceeds on Nate's explicit order — this
build is the heal's hardware test (the B40/B41 diagnostic
precedent); the in-game stage's failure is the pre-declared
carried signature, not a blocker for that test and not evidence
about the heal either way.
