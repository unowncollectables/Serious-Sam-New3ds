# Test card — Build 43 (v1.43.0)

**Before the console:** build the CIA, then run the Azahar gate. In the gate's engine log, read the `SAM3DS B43 MEM` line:
- `linear` near 32 MB means the gate runs under the .3dsx's small grant, so its flat-world frames say nothing about hardware (design §6d).
- `linear` near 75 MB kills that explanation (falsifier M1).

**On the console (one run, as always):**
1. Boot, pick TFE in the selector. **Look:** does the main menu appear on the top screen? (B39–B42 never got past the select screen.)
2. Menu text legible? Bottom screen status UI crisp?
3. NEW GAME → let it load → first person. **Look:** is the world textured, or flat slabs?
4. Play ~1 minute, then exit via HOME.

**Bring back:** `build43.log`, `build43-witness.log`, `boot.log`, plus what you saw.

**Read the logs for:**
- `FIRSTBEGIN` or `B42 HEAL` lines: there should be **none**. Any line means B43's conviction is wrong; the HEAL line names the next culprit (G1/G2).
- Witness `engframes>0`. One `W31SHOTGX off` line, and **no** `W31XF`/`W31COLOUR` lines (the shot thread is GX-free in B43).
- In the menu, press SELECT once: the touch keyboard overlay should toggle. Do d-pad and A presses all register? (B40–B42 could drop button presses.)
- `B43 MEM` (the hardware heap split) and any `B43 MEMFAIL` lines (real texture-memory exhaustion on the console).
