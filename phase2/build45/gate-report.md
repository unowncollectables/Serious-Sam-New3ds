# SERIOUS SAM — Build 45 AZAHAR VISUAL GATE (CIA boot, additive reporting)
## REBUILD RUN — corrected tree (Claude's PR #1 @ 420d755c, verified byte-for-byte)

Gate run: Dec 9, 2026 (evidence-20261209-025303). The gate does not
hold delivery under Nate's Claude hand-back rule; it is reported
alongside. Booted the shipped REBUILT CIA
(builds/sam3ds-BUILD45-178.cia, SHA1
d18a6070b0abf7fe9a29bc95436ef357282b6adc) installed into the run's
emulated SD — the 178 MB memory mode applies. This report
supersedes the stale-fetch run's report (evidence-20261209-023123;
preserved at phase2/build45/superseded/gate-report-STALE-FETCH.md),
which gated a CIA built without Claude's draw validation.

## Frames (inspected, cited by filename)

- **Selector PASS** — `shot-1-selector.png`: TFE highlighted, TSE
  listed, "BOTH GAMES FOUND / A PLAY".
- **Menu PASS, soak pair present** — `shot-2-menu-a.png` and
  `shot-3-menu-b.png` (~60 s apart): the full main menu legible
  (SINGLE PLAYER / NETWORK / SPLIT SCREEN / DEMO / MODS / HIGH
  SCORES / OPTIONS / QUIT), identical and stable across the pair;
  bottom screen "SERIOUS SAM / IN MENU" + SEL:KB pill legible.
  (The stale run captured no menu frame; this run has both.)
- **Load PASS** — `shot-load-*.png` series: `shot-load-36.png`
  shows "LOADING ENTITIES", bottom UI with the **B45** tag, TIME
  4:30, 91% bar, text crisp. "LOAD state done / game on" seen
  after ~600 s of polling (Azahar pacing varies run to run; the
  stale run took ~195 s — emulator timing, not a build signal).
- **In-game** — `shot-5-inworld-0.png` caught "STARTING SESSION"
  at 100%; the timed series (`shot-5-inworld-20…150.png`) and
  `shot-6-after-skip.png` show the Hatshepsut approach rendered:
  textured temple, ramp and pillars, pistol in hand, healed HUD
  (heart + "100" legible), location caption "Dayr el-Bahri,
  Egypt, 1378 B.C." after the skip. Bottom screen "SERIOUS SAM /
  IN GAME" legible, no garble. The world's true verdict remains
  hardware's, as ever; the gate claims nothing new about it.

## Log reads (engine-tfe.log / witness-tfe.log / boot.log from the run)

- `SAM3DS B43 MEM heap=65536KB linear=106572KB linfree=94421KB
  vramfree=4794KB` — the B44 heap rebalance carried.
- FIRSTBEGIN refusals: **0**. B42 HEAL lines: **0**. FONTHEAL:
  **0**. MEMFAIL / TexInit-failure lines: **0**.
- **W44CENSUS: fired exactly 3× — the refire fix EXERCISED.**
  Each fire shows `cur=0 num=2 last=0` (queue work genuinely
  pending: two type-2 entries, dumped by 6 W44SLOT lines),
  dwells 3255 / 3506 / 9522 ms, and the game recovered every
  time — no park, frames ran on to the end of the run. That is
  B45's census behaving per its new rule (fire only while work
  is pending, at most 3 times), where B44's spent its single
  fire on an empty-queue load dwell. (The stale-fetch run fired
  0×; this run's Azahar stalls gave it real work to name.)
- **B45 BADIDX / BADPOS / HEAVY: 0 in the gate.** The draw
  validation IS in this binary (strings proof on the shipped
  .3dsx: each marker present ×1; see patch record 53 §2) — it
  simply never triggered on the gate's Azahar path: no
  out-of-range draw crossed the wrapper in these minutes. Its
  proving ground is the hardware intro where B44 blew up.
- Witness: engframes reached **7,997** (stale run: 896 — this
  run polled longer and ran the full in-world series),
  live=FLOW present throughout, fbtimo=0.

## Not exercised

- The intro un-skipped to B44's blow-up point and the in-game
  freeze are hardware questions (Claude's B45 test card); the
  BADIDX / BADPOS / HEAVY lines are expected to be readable
  there if the exploding draws recur — the census (3 fires
  max) and the draw validation are independent nets.
