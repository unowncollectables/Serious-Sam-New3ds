# SERIOUS SAM — BUILD 43 AZAHAR VISUAL GATE REPORT

**Build:** sam3ds-BUILD43-178.cia — v1.43.0, title 0x00040000053A1300
(TMD parse-back verified; parser validated against B42's CIA first).
4,091,328 B, SHA1 64772ab6e366a8b26dcb4c462f5a5de04562f0fc.
**Gate:** phase2/build43/gate-ship/evidence-20261208-211708/ —
**the programme's first CIA-boot gate.** Claude's updated
tools/azahar-visual-gate.sh installed the CIA into the run's
emulated SD and booted the installed content
(.../title/00040000/053a1300/content/4ffabb14.app) with
is_new_3ds=true forced, so the exheader's 178 MB NewDev1 memory
mode applied — the configuration Nate's console runs.
**Spec:** phase2/build43/ppf-wedge-design.md; record:
phase2/patches/51-build43.md.

## The memory receipt — §6d's question, answered both ways

Engine log, at gfx-init:

```
SAM3DS B43 MEM heap=98304KB linear=73808KB linfree=69849KB vramfree=4794KB
```

linear = 73,808 KB (~72 MB): **the CIA memory mode applied.**
The gate did NOT run in the .3dsx's ~32 MB world. That settles
the mode question — and it falsifies §6d's hopeful prediction
("the failed requests total ~34 MB, which fits inside the
extra ~43 MB the CIA gets"):

- `C3D_TexInit ... failed` lines: **2,161** in this gate, vs
  **159** (B41) and **156** (B42) in the .3dsx gates — same
  counting pattern, same load.
- The 4 MEMFAIL receipts (the instrument's cap) print
  linfree = 4KB, 3KB, 2KB, 1KB: **the linear heap still ends
  exhausted** under the full grant. Failures include small
  textures (128x32) — the signature of a heap at ~0 free, not
  of size-specific rejection.

So the flat world is **not** a .3dsx gate artefact. Under the
memory configuration hardware uses, the level's texture demand
(RGBA8 + full mip chains, post-TSFIX) exceeds the 178 MB
profile's linear heap in Azahar. §6d's sober branch — real
exhaustion that will also hit hardware — is what the evidence
supports; the hardware run's own MEM/MEMFAIL lines are the
direct confirmation test. (Azahar's linear accounting is
libctru's own allocator under the same grant, so this reading
is expected to transfer; hardware remains the verdict.)

## Stage verdicts (frames inspected, cited by filename)

- **Selector — PASS.** shot-1-selector.png: TFE highlighted
  (gold border), TSE listed, "BOTH GAMES FOUND / A PLAY".
  Choice recorded on the first A press.
- **Menu — PASS.** shot-2-menu-a.png + shot-3-menu-b.png
  (60 s soak): identical and stable; gold logo, all eight
  items legible (SINGLE PLAYER, NETWORK, SPLIT SCREEN, DEMO,
  MODS, HIGH SCORES, OPTIONS, QUIT); bottom screen "IN MENU"
  + SEL:KB pill.
- **Load — PASS.** "LOAD state done / game on" after ~435 s
  of polling (shot-load-4…28).
- **In-game — FAIL (carried signature, re-based).**
  shot-5-inworld-60.png is the intro cinematic (textured,
  legible — not the player view, as in B39/B42).
  shot-5-inworld-150.png and shot-6-after-skip.png agree:
  textured pistol and legible location subtitle over flat
  slabs, streaks and untextured walls — the B39/B40 picture.
  Per the receipts above this is now attributable to genuine
  texture-allocation exhaustion, not to the gate's memory
  mode and not to anything B43 touched. NOT a B43 regression;
  it is the next rung, and it is a memory-budget rung.

## The park family — the gate's half of the falsifiers

- **FIRSTBEGIN lines: 0. B42 HEAL lines: 0.** The B41 gate
  and the B42 heal stayed silent all run — the queue settled
  on its own every time, as Azahar always does. G1's real
  venue is hardware (Azahar never reproduced the park); the
  gate claims only that B43's integration introduced no new
  boot-span behaviour.
- **colourK: absent** from engine and witness logs (the K1
  call is gone; its function remains, uncalled).
- **W31SHOTGX off: exactly 1**, at class=colourA — the shot
  thread's first and only GX attempt, refused. **W31XF: 0**
  lines: with the funnels refusing up front, no transfer is
  attempted, so no after-lines exist. (Design §6's witness
  expectation was written against the earlier draft that kept
  arms A/B; the final form — patch 50 item (2, final) —
  produces exactly this. Noted so the absence isn't misread.)
- Witness live states: FLOW 98 / LOAD 2024 / STILL 104
  samples; the stream ran the whole session.

## Harness note (for the next gate)

The first launch of this gate (evidence-20261208-211615)
failed in the script's new CIA block: it `cd`s into $OUT
before redirecting to $EVID and reading $ROM, so relative
--rom/--out paths break it. Re-run with absolute paths —
clean. The script should canonicalize both arguments; until
it does, **always pass absolute --rom and --out**.

## Delivery framing

The gate's in-game stage FAILS on the carried flat-world
signature — now understood as texture-memory exhaustion, a
named next rung, not a B43 defect. B43 exists to test the
pre-first-frame park fix (design falsifiers G1/G2/G3) and the
TouchKB edge fix (T1), and both can only be exercised on
hardware: Azahar never parked, and its input path masks the
edge theft. As with B40–B42, delivery is a diagnostic test on
Nate's explicit order, with the gate's full picture stated —
boot span, menu and load behave exactly as B42's gate; the
world question has a new, harder answer to take to hardware.
