# Phase 0 — Desktop + Real Retail Data Measurements

Date: Dec 3, 2026. Method: Round 2's tx desktop build (SeriousSam, TFE) staged
with Nate's own PC Classic TFE data (byte-verified .gro set + loose Levels/),
run headless under Xvfb/llvmpipe, `+level` direct loads, RSS sampled from
/proc every 0.5 s. Raw runs: `phase0/runs/{hatshepsut,dunes,pyramid}.*`.
Census: a measurement-only patch to `CWorld::Read_t` in a throwaway copy of
the tx tree (`phase0/census-build/`) dumps every Enemy Spawner's
group/total/type/template from the retail .wld files at load time
(`phase0/runs/census-*.log`). The census build is NOT the port and never ships.

## 1. In-level memory (desktop RSS — calibration shape, NOT a 3DS prediction)

| Level | Peak RSS | Settled RSS | Time to player-in-world |
|---|---|---|---|
| 01_Hatshepsut (L1) | 223,400 KB (~218 MiB) | 215,148 KB | 27 s |
| 07_Dunes | 219,448 KB (~214 MiB) | 217,140 KB | 21 s |
| 15_TheGreatPyramid | 212,824 KB (~208 MiB) | 210,596 KB | 43 s |

Notes:
- Desktop x86-64 RSS includes the llvmpipe GL driver, full-resolution
  textures and the desktop SDL/GL stack. The 3DS working set will be built
  from the converted texture set (256 MB device budget; plan §1.3.2 budgets
  ~64–110 MB in-level). These numbers exist to (a) prove the retail data
  path works end-to-end on the open-source engine, and (b) give the
  level-to-level shape: Dunes and The Great Pyramid are NOT heavier than L1
  at spawn — the horde cost is dynamic (spawns), which is what the census
  below measures.
- Load times are on a throttled shared VM (1.5 vCPU) and include full
  engine startup + texture reload; they are not 3DS load predictions.
  Relative ordering (Pyramid slowest) is the only takeaway.
- All three sessions started cleanly, added the player, and wrote a
  quicksave — the retail TFE data path works end-to-end (levels are loose
  .wld files in Nate's install, NOT inside 1_00c.gro — confirmed by listing
  the .gro: 2,267 entries, zero .wld).

## 2. Encounter census (from the retail .wld data itself) — MEASURED

Spawner semantics (EnemySpawner.es, TFE Entities class 0x0130, verified in
source): type 0 SIMPLE (groups chain on the group timer until total is
exhausted → simultaneous can approach `total`); 1 RESPAWNER / 5
RESPAWNERBYONE (keeps `group` alive until total is exhausted →
simultaneous ≈ `group`); 3 TRIGGERED (one group per trigger); 2
DESTROYABLE (none in these three levels); 4 TELEPORTER (moves an existing
enemy, spawns nothing).

| Level | Entities | Spawners | Σ total (all spawns, whole level) | Σ per-spawner simultaneous bound | Max group | Max total |
|---|---|---|---|---|---|
| 01_Hatshepsut | 1,585 | 71 (51 SIMPLE, 20 TELEPORTER) | 80 | 60 | 1 | 10 |
| 07_Dunes | 668 | 162 (119 SIMPLE, 37 RESPAWNER, 6 TRIGGERED) | 384 | 322 | 3 | 30 |
| 15_TheGreatPyramid | 2,455 | 105 (48 SIMPLE, 49 RESPAWNER, 8 RESPAWNERBYONE) | 671 | 427 | 10 | 60 |

Findings:
- **No single spawner in any of the three levels ever puts more than 30
  enemies on screen.** The biggest SIMPLE spawners are 30 (Werebulls and
  Bonemen at the Pyramid, group 10 × 3 waves; a 30-Woman spawner in
  Dunes). The biggest total, 60, is a RESPAWNERBYONE Werebull spawner at
  the Pyramid: **5 alive at a time**, 60 across the whole fight.
- The Σ-bound column (322 Dunes / 427 Pyramid) is the whole level's
  spawners summed — they are spread across the map and trigger chains, so
  it is NOT a simultaneous figure. Real simultaneous-alive in the famous
  arena fights is set by how many spawners one trigger chain fires
  together; with per-spawner bounds ≤30 and group sizes ≤10, the
  Round 2 mechanics estimate (~30–50 sustained, ~100 design ceiling)
  stands confirmed by the data rather than folklore. The crowd-cliff
  planning number for the port stays: **design for ~50 simultaneous,
  hard ceiling 100** — and now it's measured, not guessed.
- L1 is mostly theatre: 51 of 71 spawners are single-enemy ambushes
  (group 1, total 1) and 20 are teleporters moving placed enemies.
- Raw dumps: `phase0/runs/census-{hatshepsut,dunes,pyramid}.game.log`
  (one CENSUS-SPAWNER line per spawner: name, type, group, total,
  template class).

## 3. Software mixer under load — bounded result

Method: per-thread CPU accounting from /proc during a live Dunes session
(idle at spawn, music + ambient playing, 15 s window, `phase0/runs/`
method in work log).

- Whole process at Dunes spawn: ≈11–12% of one desktop core, of which
  llvmpipe software rendering is ≈8.7 points. The engine's main thread
  (which carries game logic + the SDL audio callback path on this build)
  is 2.9%.
- A true horde mix could NOT be staged in this pass: the desktop run has
  no scripted gameplay input path (no working cheat/teleport route via
  startup commands was found in the time available), so combat voice
  counts were never driven. The mixer's isolated share is not separable
  from the main thread with /proc accounting.
- What stands: Round 2's source-derived model (task5) — ≈64 KB code,
  ~47% of one ARM11 core at the 64-voice pathological peak, central
  estimates 15–25% in big fights — remains a MODEL, now with one hard
  anchor: at spawn the whole desktop process is ~12% of a much faster
  core, so the mixer at ambient load is small. The 3DS-side decision it
  feeds (D-E: impose a voice cap; 64-voice cull list recommended) does
  not change. A real horde profile needs either a scripted-input harness
  or the 3DS build itself; recorded as a Phase 1 measurement task, not
  silently dropped.
