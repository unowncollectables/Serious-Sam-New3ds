# Patch 51 — Build 44 (v1.44.0): heap split + in-game freeze census

Status: **source only; Gfx_CTR.cpp and SeriousSam.cpp compile for ARM11 (not linked).** Verdict input: `phase2/hardware-verdict-build43.md`.

Delta vs build43 (3 source files):
1. `SeriousSam.cpp`: `extern "C" unsigned int __ctru_heap_size = 64 MiB` (PLATFORM_3DS). B43 ran out of linear (98 KB free, 113 TexInit failures) with app heap peak ~31 MB of 96. Linear becomes the rest of the 178 MB grant, about 104 MB.
2. `Gfx_CTR.cpp`: the witness sampler prints `W44CENSUS` + `W44SLOT` (read-only struct reads of citro3d's gx queue) once, at the first engine dwell of 2 s or more.
3. `Sam3DSBuild.h`: 44; packaging renamed.

**Falsifiers:**
- An out-of-memory/`svcBreak` at boot, or `B43 MEM` showing heap≠65536KB, means the override did not take.
- `MEMFAIL` lines still present during the Hatshepsut load means 104 MB is still short. Read `linfree` at each failure.
- The freeze recurring at the same point with `MEMFAIL` absent means memory is acquitted for the freeze; read the W44SLOT lines.

**Not touched:** the bottom-screen text blocks in-game (cause not convicted; state leak from world rendering into the BUI draw is the leading suspect), the 51 s in-tick stall (`tkmax=51149` recurred in B43), the TSE flavour.
