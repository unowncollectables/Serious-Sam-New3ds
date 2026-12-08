# Patch 51 — Build 44 (v1.44.0): heap split + in-game freeze census

Status: **source only; Gfx_CTR.cpp and SeriousSam.cpp compile for ARM11 (not linked).** Verdict input: `phase2/hardware-verdict-build43.md`.

Delta vs build43 (4 source files):
1. `SeriousSam.cpp`: `extern "C" unsigned int __ctru_heap_size = 64 MiB` (PLATFORM_3DS). B43 ran out of linear (98 KB free, 113 TexInit failures) with app heap peak ~31 MB of 96. Linear becomes the rest of the 178 MB grant, about 104 MB.
2. `Gfx_CTR.cpp`: the witness sampler prints `W44CENSUS` + `W44SLOT` (read-only struct reads of citro3d's gx queue) once, at the first engine dwell of 2 s or more.
3. `Gfx_CTR.cpp` FONTGUARD: the bottom-screen font atlas is checked before every text draw (CPU cache invalidated first, so GPU/DMA writes are seen) against a pristine copy kept at build time, descriptor included. Any change is logged as `B44 FONTHEAL` (first diff offset, byte count, live vs expected bytes, linfree) and re-uploaded. Read on the B43 stills: every glyph is a solid block in shades of grey/white/dark, which a 1-bit atlas cannot produce unless the memory under it has changed.
4. VTXWIN (`Gfx_wrapper_CTR.cpp` + InitDriver): the vertex staging ring is allocated at driver init, before any texture, and `B44 VTXWIN` prints the physical range of the ring and the linear heap. citro3d's vertex/index offsets are 28 bits from physical 0x18000000, so they must end below 0x28000000; the bigger linear heap must not push the lazily allocated ring past that. Also: a zero-index draw is never submitted.
5. `Sam3DSBuild.h`: 44; packaging renamed.

**Falsifiers:**
- An out-of-memory/`svcBreak` at boot, or `B43 MEM` showing heap≠65536KB, means the override did not take.
- `MEMFAIL` lines still present during the Hatshepsut load means 104 MB is still short. Read `linfree` at each failure.
- The freeze recurring at the same point with `MEMFAIL` absent means memory is acquitted for the freeze; read the W44SLOT lines.

- `FONTHEAL` absent and text still blocks: the atlas data is acquitted; the text draw's GPU state is the culprit (next build: state census).
- `VTXWIN ring_ok=0`: the ring is outside the GPU window; expect broken geometry. Report it straight away.

**Not touched:** the 51 s in-tick stall (`tkmax=51149` recurred in B43), the TSE flavour.
