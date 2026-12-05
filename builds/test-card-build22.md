# SERIOUS SAM — Build 22 test card

**Build 22 (combined TFE+TSE, v1.22.0)** — `sam3ds-BUILD22-178.cia`
(frozen title 0x00040000053A1300 / CTR-P-SAM19 — installs over B20/B21).
Log to send back: `build22.log` from the game's SD folder
(`sdmc:/sam3ds/` or `sdmc:/sam3ds-tse/`), plus any crash dump number.

What B22 is: B21 crashed both games in the world-texture preload — the
conviction landed on the preload's own deferred-upload list (a stock
`Clear()` walking unwritten array slots). B22 replaces that list, adds a
per-element heap sanity bracket, fixes duplicate-dictionary handling,
rebuilds the core-affinity probe the Jak-B26 way (raw thread-create probes
— B21's probe misread the mask, so the parallel lane may never have run on
hardware), guarantees the pre-B21 serial load runs verbatim whenever no
worker core is proven, brackets the audio lifecycle for the dump-33
question, and integrates the gate-passed TouchKB (KEYS pill on the bottom
screen) with the NETRICSA cursor sync.

## Test 1 — TSE first: "In the last episode" load (the one B21 never finished)

1. Pick **The Second Encounter** at the selector.
2. Stopwatch: boot → TSE menu. (B21: **47.5 s**. B20 never launched TSE.)
3. Start the game ("In the last episode" / first level load) and let it
   run to **game on**. This load never completed in B21 — it died in the
   preload both runs. Reaching the world is the headline result.
4. Note roughly how long menu → game-on felt vs B20's TFE (below).

## Test 2 — TFE stopwatch

1. Pick **The First Encounter**, New Game → Hatshepsut.
2. Stopwatch points: boot → menu (**B21 TFE: 41.1 s**), menu → game-on
   (**B20 total boot→world: 475.3 s**, of which the texture preload was
   103.5 s).
   B22's preload should be visibly faster IF the affinity probe grants a
   core this time — the log's probe lines settle it either way.

## Test 3 — NETRICSA round 3 (still unexercised — B20/B21 never got an exit)

1. In game, walk into the Hatshepsut intro trigger — NETRICSA opens by
   script (proven B20/B21; entry is not input-driven).
2. **Exit test A (controller):** press **B** — round 3 polls the exit every
   frame (round 2's census saw zero inputs in ~5,400 frames; the poll
   logging shows what the poll sees).
3. **Skip test:** during the intro flyover/cutscene, press the skip input
   once — the skip-drain change should land you in game, NOT in NETRICSA.
   If NETRICSA opens anyway, that's the drain failing — say so.

## Test 4 — TouchKB rescue (new in B22)

1. Get NETRICSA open (Test 3).
2. Tap the **KEYS** pill on the bottom screen → touch keyboard/mouse
   surface appears.
3. Tap **ESC** on the touch keyboard → NETRICSA should close.
4. While it's open, also tap a NETRICSA category/tab — the cursor sync fix
   should make the click land where the cursor visibly is (B20's gate found
   clicks could land offset). Say whether the tab click hit.

## What the log answers on its own (no stopwatch needed)

- `PARLOAD probe core=1/2 … GRANTED/REFUSED` — did hardware grant a worker
  core this time?
- `PARLOAD end … byworkers=N` — did the parallel lane actually load?
- `PARLOAD SANITY … REJECTED` — any out-of-range element (would mean the
  B21 class is still alive somewhere).
- `AUDIOLIFE open/close` vs the PARLOAD window — the dump-33 separation.
- FREEGUARD counts at load — must be clean.

**One run per game is enough — no retests.** Whatever happens, send the
`build22.log`(s) and any dump numbers.
