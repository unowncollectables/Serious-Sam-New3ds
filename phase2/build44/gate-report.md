# SERIOUS SAM — BUILD 44 AZAHAR VISUAL GATE REPORT (PARTIAL — harness killed mid-load)

**Build:** sam3ds-BUILD44-178.cia — v1.44.0, title
0x00040000053A1300 (TMD parse-back verified; reader validated
against B43's CIA first). 4,093,376 B, SHA1
e46e677ed502d43c37ec822af30f9b257b2a5528.
**Gate:** phase2/build44/gate-ship/evidence-20261208-234802/ —
CIA boot (installed content booted with the exheader's
178 MB memory mode, is_new_3ds=true), per the standing rule.
**Standing of this gate (Nate's hand-back rule):** additive
reporting alongside the delivery. It changes nothing in
Claude's code, triggers no fixes, and does not hold the
ship. The hardware run is the verdict.

## Harness note — why this report is partial

The gate process was killed by an external SIGTERM ~502 s
into the run, during the load-polling stage (poll 16). The
build did not crash; Azahar did not crash; the run was cut
off from outside. The script's final log-copy step never
ran, so the engine logs were recovered from the run's
emulated SD and placed in the evidence dir manually. All
receipts below are from the portion that ran: boot →
selector → menu → load in progress. The in-game stage was
not reached, so this gate says nothing about the world,
the in-game bottom text, or the intro-skip freeze — those
remain hardware questions, as pre-declared.

## The two receipts B44 exists for — both printed, both right

Engine log, at gfx-init:

```
SAM3DS B43 MEM heap=65536KB linear=106572KB linfree=94421KB vramfree=4794KB
SAM3DS B44 VTXWIN linear=20000000-26813000 ring=20314800-20b14800 window_end=28000000 ring_ok=1 linear_ok=1
```

- **The heap override TOOK.** heap = 65,536 KB (64 MiB,
  Claude's `__ctru_heap_size`) and linear = 106,572 KB
  (~104 MB, up from B43's 73,808 KB) — the split landed
  exactly as his test card predicts (`linear=~104000KB`).
- **The vertex ring is inside the GPU window.**
  ring 0x20314800–0x20B14800, entirely below the
  0x28000000 window end: `ring_ok=1`, `linear_ok=1`. The
  trap in the memory move (item 4) did not spring.

## Log reads (3,542-line engine log, up to the kill)

- `FIRSTBEGIN`: **0**. `B42 HEAL`: **0**. The park stays
  dead in the gate.
- `C3D_TexInit ... failed`: **0** so far; `MEMFAIL`: **0**
  (the load was still in its entity phase when cut; the
  texture-heavy tail of the load was not reached, so this
  is a so-far reading, not a load-complete count).
- `FONTHEAL`: **0**. `W44CENSUS`: **0** (no ≥2 s engine
  stall occurred in the portion that ran).

## Stage verdicts (frames inspected, cited by filename)

- **Selector — PASS.** shot-1-selector.png: TFE
  highlighted (gold border), TSE listed, "BOTH GAMES
  FOUND / A PLAY"; the bottom screen shows the bootstub
  selector legibly.
- **Menu — PASS.** shot-2-menu-a.png (shot-3-menu-b.png
  agrees): gold logo, all eight items legible (SINGLE
  PLAYER, NETWORK, SPLIT SCREEN, DEMO, MODS, HIGH
  SCORES, OPTIONS, QUIT); bottom screen "SERIOUS SAM" +
  "IN MENU" in crisp pixel text — not blocks — plus the
  SEL:KB pill.
- **Load — IN PROGRESS, healthy, when killed.**
  shot-load-16.png: Hatshepsut parchment up top; the
  bottom loading UI shows "B44" (build self-identification
  on screen), "LOADING ENTITIES", time 1:53, progress bar
  at 26%, all in legible pixel font. The engine log's
  tail agrees (entity 768/1585 and advancing). The
  load-complete line was never reached because the
  harness died, not the build.
- **In-game — NOT REACHED** (see harness note). No
  verdict claimed.

## Bottom line for the delivery

Nothing catastrophic appeared in the portion that ran —
the opposite: B44's two priced receipts (heap split,
vertex window) both read exactly as designed, the park
lines are zero, and the frames that exist are clean. The
gate's unfinished stages are a harness casualty, reported
as such; Nate's hardware run carries the real questions
(freeze recurrence, in-game bottom text, MEMFAIL count
across a full load).
