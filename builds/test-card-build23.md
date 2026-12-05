# SERIOUS SAM — Build 23 test card

**Build 23 (combined TFE+TSE, v1.23.0)** — `sam3ds-BUILD23-178.cia`
(frozen title 0x00040000053A1300 / CTR-P-SAM19 — installs over B22).
Log to send back: `build23.log` from the game's SD folder
(`sdmc:/sam3ds/` or `sdmc:/sam3ds-tse/`), plus any crash dump number.

What B23 is: B22 fixed the preload crash and got TSE to its menu and
part-way into its first level — where the load died on
`Class 'CEnvironmentParticlesHolder' not found in entity class package
file 'Entities'`. That was a combined-build naming trap: TSE's entity
package is *named* "Entities" but built from the MP sources, and name
resolution found TFE's library first. B23 makes every name-based
library resolution flavour-first (TSE names resolve to the MP set
first), logs each package's resolution once, and also: suppresses the
NETRICSA exit press's second life as a menu-latching Escape (B22's
green screen), compiles the console tail out of the menu path too
(the heartbeat line across your TSE menu photo), ports the
camera-skip invoke drain to TFE's player (it only existed in MP's —
that's why B22's TFE skips still ended in NETRICSA) with full
invoke/disarm logging, and attacks the load time: a readahead
pipeline inflates upcoming textures on the worker cores ahead of the
ordered consume, and the 201-second LOAD-state stage now logs its
internal breakdown.

## Test 1 — TSE first: "In the last episode" to game-on (the headline)

1. Pick **The Second Encounter** at the selector.
2. Stopwatch: boot → TSE menu. (B22 TSE: **51.6 s** to menu.)
3. Start "In the last episode" and let it run to **game on**. B22 died
   in this load at the entity-class resolution above; reaching the
   world is the headline result. Note menu → game-on time if you can.
4. While you're in the menus: visit the **level list** once (Single
   Player → level select, then back out) — the lazy archive scan has
   never been exercised on hardware; this finally runs it.
5. Eyes, in passing: the menu should have **no heartbeat/console text
   line** across it this time (B22's photo had one).

## Test 2 — TFE stopwatch

1. Pick **The First Encounter**, New Game → Hatshepsut.
2. Stopwatch points: boot → menu (B22: **42.6 s**), boot → game-on
   (**B22 total: 466.2 s**, of which texture preload 101.2 s and the
   LOAD-state stage 201.2 s). B23's readahead targets the preload;
   the LOAD-state stage is only instrumented this build (its named
   breakdown is in the log either way).

## Test 3 — NETRICSA: the view must come BACK

1. In game (TFE Hatshepsut is the proven trigger), let the scripted
   intro open NETRICSA.
2. **Skip test first:** on a fresh run, skip the intro camera watch
   with the pad — with the drain now in TFE's player too, the skip
   should land you in game, NOT in NETRICSA. If NETRICSA opens
   anyway, that's the drain failing again — say so (the log now
   names every invoke and disarm, so it's decidable either way).
3. **Exit test:** with NETRICSA open, press **B** — it should close,
   and **the game view must come back** (B22 came back to a solid
   green screen with the music playing). Green again = say so.
4. **TouchKB rescue (still unexercised):** with NETRICSA open, tap
   the **KEYS** pill on the bottom screen, then tap **ESC** on the
   touch keyboard → NETRICSA should close. A tab click while you're
   there is still welcome too.

## Test 4 — flat-colour eyes (in passing, either game)

If you're in a world and any large surfaces still render as flat
single-colour polygons, a photo settles a long-open question. No
special setup — only if you happen to see it.

## What the log answers on its own

- `LIBRES name=Entities resolved=EntitiesMP flavour=tse` (and
  `Game→GameMP`) — the class-76 routing, proven per package.
- `PARLOAD readahead fills/hits/peakbytes` + the stage times — did
  the readahead actually serve the preload, and what did the
  preload stage cost this time?
- `LOADSTATE sub=pass2-read/post-read/prepare-world/precache` —
  the 201 s stage's named breakdown.
- `netricsa-exit-swallow` — the swallowed second copy of the exit
  press (the green screen's mechanism, caught in the act).
- `INVOKE source=` / `DISARM …` — every computer-open's source and
  every disarm's fate.
- FREEGUARD counts at load — must be clean.

**One run per game is enough — no retests.** Whatever happens, send
the `build23.log`(s) and any dump numbers.
