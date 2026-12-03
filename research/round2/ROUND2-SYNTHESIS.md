# Round 2 Synthesis — Serious Sam on New 3DS, hands-on

**For Nate. Dec 3, 2026.** Round 1 read about the code. Round 2 *built it, ran it, and measured it.* Files: `task1-desktop-build.md`, `task2-fork-decision.md`, `task3-gfx-seam-checklist.md`, `task4-entity-cost-model.md`, `task5-audio-mixer-note.md`, `task6-memory-mode-protocol.md`, `task7-round1-gap-hunt.md`; build/run logs in `logs/`; clones in `tx/` and `fgs/`.

---

## VERDICT — what touching the code changed

**Round 1's plan shape survives Round 2 as well — but three of Round 1's load-bearing beliefs were revised by contact with reality, and the single biggest change is that the port's riskiest *process* assumption (the toolchain grind) is dead, while its riskiest *design* assumption (fork tx) flipped:**

1. **The build is a non-event.** The full tx TFE tree — 663k LOC of 2001 C++, Ecc grammar and all — compiles **clean on GCC 13.3 with zero source modifications** (0 errors, 18 warnings, ~15 min on a throttled VM) and the Ecc host tool builds unmodified under bison 3.8.2. Round 1 and the plan both budgeted a "toolchain grind" phase. On the maintained line, there isn't one. What remains is only the *devkitARM-specific* unknown, which is a different and smaller thing.
2. **The desktop pre-check Round 1 invented is now DONE — and it reached the menu.** With the two free `.gro` packs combined (neither suffices alone — a fact in no repo's docs), the stock client boots through GFX and sound init, degrades gracefully over every optional missing file, fails its intro-level load, and **sits in the menu at ~132 MB RSS** (desktop). The wall map is exact: one fatal wall (`.ecl` class files, present only in fgs's `SE1_10.gro`), one systematic SP-vs-MP texture-path skew (28 of 30 HUD textures bridgeable from free content), and exactly **two** genuinely retail-only files in the whole startup path — two 4 KB TSE weapon icons. Build 0's premise is no longer "redesigned" (Round 1's word) — it is *empirically calibrated*.
3. **Decision D-A flips: fork fgs (psvita branch), not tx.** Measured, tx's duplication tax is not divergence (only 24 files differ between its trees) — it is that *every platform task is done twice*, and a console port is nothing but platform tasks. fgs already did the two structural jobs the port needs: a single tree with a tested `TFE` switch (the TSE-merge, D-D, pre-solved) and devkitPro console toolchains (Switch/Vita, maintained **2025-12-17**). tx stays the reference oracle. Details and the evidence table: Task 2.

**What did NOT change:** the horde-CPU question is still the #1 unknown and still hardware-shaped — but Round 2 finally priced its components from code (below), and Phase 0's spikes survive with better instruments.

---

## THE NEW FACTS THAT MATTER MOST

**From the build & run (Task 1):**
- Native code size, measured: **~7.3 MB total** (exe 440 KB + Engine 3.0 MB + Entities 3.3 MB + Game 332 KB + Shaders 52 KB + amp11 132 KB) — replaces the plan's guessed "12 MB code" budget line.
- Menu-state RSS **132 MB on desktop** (llvmpipe, 1024×768, x86-64) — the engine+menu+free data are not a memory emergency on a fatter platform; first real calibration point for the 124-vs-178 MB profile question (in-level RSS still needs a `.wld`; free content contains none — verified 0/2,265 entries across both free gros).
- Startup audio, measured from the running client: SDL opens **44100 Hz / 16-bit stereo, mix-ahead 0.2 s, 2×8192-byte buffers** — corroborates Task 5's code-derived cadence model exactly.

**From the GFX seam enumeration (Task 3):** the seam is **46 function pointers** (not "~50"): **19 trivial / 13 moderate / 6 hard / 8 deliberate no-ops** for a citro3d backend. The no-ops are real features (depth bias, dither, TruForm, clipping hints) that can be dropped *by design*. Two traps a spike would have hit cold: the seam is **two-tier** (11 texture/query functions are shared dispatchers that hard-branch on the API enum — a backend must add branches *inside* them, not just fill pointers), and there is **no init/frame/swap pointer in the table at all** — display lifecycle lives in `CGfxLibrary`/`CViewPort` and must be budgeted as separate work. The GAT_NONE "null backend" is not separate files: it's ~19 stubs inside the 853-line `Gfx_wrapper.cpp`, and copying it for Build 0 is now a spelled-out procedure.

**From the entity cost model (Task 4):** the horde's AI cost is *amortised by design* — `.es` procedures wake at **2–4 Hz** per enemy (base), so AI-think is far cheaper than the folklore feared; an idle enemy raycasts for spotting at **0.2 Hz**. At N=50 sustained, the model totals **~50 brush raycasts/sec** across the whole fight. The outliers are named: **Werebulls are the raycast budget** (~10 raycasts/s each while charging, vs ~1/s for a chaser), **Kamikaze are the cheapest unit in the game** (pure chaser + proximity fuse, no projectile), and Kleer's cost is *numbers × the per-entity physics/animation floor* — the floor every live entity pays per tick regardless of AI, which is the term Phase 0's Dunes spike must isolate. `MaintainGroup` spawners are confirmed in code as the active-count cap mechanism.

**From the audio work (Task 5):** Round 1's "no voice cap" is verified at the mixer loop (`MixSounds()` iterates every live `CSoundObject`; the only "32" nearby is a Win32 waveOut artifact — do not cite it as a cap). The corrected 3DS design: NDSP is a **single stereo sink**; the software mixer runs **time-sliced on core 0** by default (core 1's ~30% lent slice is rejected as too small/unpredictable; core 2 stays the render thread, with a shared-core-2 fallback kept as a `#define`-level move). Budget model at a 64-voice horde peak + music: **~47% of one core** (central estimates, Tremor at 5–10%), *bounded only if the port imposes its own voice cap* — which is now a named port decision, since the engine refuses to make it.

**From the memory-mode reconciliation (Task 6):** the 176-vs-178 discrepancy is **closed on the desktop side**: the kernel-level truth is **178 MB** (APPMEMTYPE 7's APPLICATION region, 0xB200000; libctru's own header and ioQuake3DS's shipping RSF line `SystemModeExt: 178MB` agree independently of 3dbrew). "176" is Copetti's figure and matches no primary source found. There are exactly **two** live New 3DS layouts — 124 MB (type 6) and 178 MB (type 7) — and type 7's extra 54 MB comes **out of the SYSTEM region (110→46 MB)**, which is the mechanism behind the HOME/applet cost: not a mystery, a budget transfer. libctru never sets the mode (it's exheader/RSF, decided before `main()`), so the remaining question is purely empirical and Task 6 §5 is the exact two-minute hardware protocol that settles it, with the decision table attached.

**From the gap hunt (Task 7):** of Round 1's 9 unverifiables — the **asm census and LOC are killed** (tx 1,326,021 LOC both trees; exactly **one** standalone `.asm` file per tree, inert off-x86; the clean no-asm build proves every asm site has a working portable fallback — the ARM11 question is which *fallback paths are hot*, and Tasks 4/5 name them: BSP tests and the mixer). Per-model/per-level data and all hardware-only numbers (PICA per-draw cost, SD throughput, port fps figures, the NEON split) remain open and are now a clean, short list with owners.

---

## WHAT PHASE 0 SHOULD NOW BE (delta from Round 1's version)

Round 1's revised Build 0 stands, with these Round 2 amendments:

1. **The desktop pre-check is complete — strike it from Phase 0.** Its outputs (wall map, free-scaffolding recipe = fgs `SE1_10.gro` + tx `SE1_10b.gro` + the 45-file interface shim, menu RSS) are inputs now, not tasks. One follow-up remains for when Nate's retail data is on a PC: re-run the same binary against his `.gro`s (predicted: the icon walls vanish — the free data is 1.00 to the code's 1.10) and take the first in-level RSS.
2. **Fork decision D-A: settle as fgs-psvita-branch** (Task 2's recommendation), pinned and vendored; tx tracked as oracle. Build 0's platform work then follows fgs's existing Switch/Vita toolchain pattern — including its documented host-Ecc-first dance, which Round 2 proved works (`-DECC=` verified in tx's CMake at lines 654–660; Ecc builds clean from source regardless).
3. **Build 0's stub GFX backend** is a copy of the in-tree GAT_NONE stubs per Task 3 §6, plus the two-tier dispatcher branches — now a checklist, not an exploration.
4. **Build 1 (Dunes) gains its measurement targets from Task 4**: report raycasts/sec and the physics-floor share separately from AI wakes; evaluate at N≈50 (modelled sustained) and N=100 (design ceiling); add Werebull-heavy composition as a named variant, since bulls — not Kleer — set the LOS budget.
5. **Audio joins Phase 0 as a measurement, not a design**: the mixer runs on core 0 in the reference design; Build 1's log gains mixer-CPU at peak voice counts, and the port's own voice cap (a new, small decision) gets set from that log.
6. **The memory-mode protocol (Task 6 §5) rides Build 0 unchanged** — it is now the *only* memory question left, and it is two minutes long.

## DECISIONS — delta for Nate

- **D-A (fork): Round 2 recommends fgs (psvita branch).** This reverses the plan's tx pick on measured structural evidence. Still Nate's call — but the burden of proof moved.
- **D-B (drop amp11lib):** unchanged recommendation (yes); Round 2 adds that the desktop build links it fine on Linux, so this is purely the 3DS LGPL/static-link hygiene call, not a build blocker.
- **D-C (memory mode):** the number is 178 (Task 6); the protocol is written; the decision is unchanged in form — accept the SYSTEM-region cost or stay at 124 MB — and Build 0 answers it.
- **NEW D-E (voice cap):** the engine has none; the port must choose one (Task 5's model suggests the cap is what makes the audio budget a budget). Decide at Build 1 exit, from its log.
- **Q1 (PC Classic vs Xbox edit), Q3 (the 30 gate), Q5–Q8:** untouched by Round 2. Q4 (shadows) stays deleted.

## WHAT ROUND 2 COULD NOT DO

- **No in-level anything**: free content contains zero `.wld` files (verified exhaustively), so no gameplay RSS, no encounter census from data, no mixer-under-load profile. All three unlock the day Nate's own `.gro`s sit next to the already-built desktop binary — the binary, the harness, and the wall map are waiting for the data, which is exactly where a BYO project should be.
- **No fps number for any existing port** was found or produced (Round 1 item 3 stands).
- The desktop figures (RSS, code size, build time) are **x86-64/llvmpipe calibrations**, cited as orders and shapes — never as 3DS predictions. The 3DS numbers still come from Nate's hardware or they don't come at all.

*Round 1 files were not modified. The plan and audit were not modified. Reconciliation is Ghost's.*

---

## ADDENDUM — refinements from the full worker texts

- **Audio (Task 5):** the design note additionally specifies running the mixer output at **NDSP's native 32,728 Hz** (zero bus resampling), and a recommended **port-side 64-voice priority cull in `UpdateSounds()`** as the concrete form of decision D-E. One tree difference Round 1 glossed: the *official* Croteam tree's `MixStereo` is **asm-only** (mixes nothing with asm off) — only the tx tree carries complete portable-C mixer fallbacks. This does not change the D-A recommendation (fgs for structure) but strengthens tx's role as the reference oracle for the audio backend specifically.
- **Entities (Task 4):** the Summoner's dynamic cap is a health-keyed wave table throttled by a "fuss" budget (score × (0.995 + 0.005·n^2.8) against `m_fMaxCurrentFuss`, 10k→60k) with a trickle-spawn floor of 6 — the boss-fight version of `MaintainGroup`. Also settled: the real A* (`FindPath`, O(N²) open list) runs only when a lost enemy reaches a nav marker — **effectively never in open-arena hordes**; per-enemy spotting is outsourced to a throttled `Watcher` (0.1 s point-blank → 5.0 s at ignore range, ≤1 raycast per watch).
- **Memory (Task 6):** the protocol is CIA-only by necessity (a `.3dsx` inherits its host title's memory mode, so it cannot test the mode), uses two builds from the same source (124 MB control / 178 MB test), and its decision table includes the invalid-test row ("B reports ~124 MB → fix AccessDesc and rerun"). The last genuinely unresolved source-level point is narrow: HOME *suspend* behaviour inside the big mode (dev-unit "no browser/Miiverse" vs Copetti's "no HOME Menu") — which is precisely what the protocol's HOME-press step measures.
