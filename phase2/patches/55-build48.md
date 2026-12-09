# Patch 55 — Build 48 (v1.48.0): level-end quit fix, stylus aim, FPS

Status: **source only. SeriousSam.cpp, TouchKB3DS.cpp, Game.cpp and Render.cpp (with RendASER.cpp) compile for ARM11 (not linked).** Verdict input: `phase2/hardware-verdict-build47.md`. Delta vs build47. New overlay file: `Engine/Rendering/RendASER.cpp` (B46 tree copy plus this patch).

1. **Level end closed the game** (SeriousSam.cpp). `JoyMenuEvent` now marks a consumed press with `SAM3DS_WM_CONSUMED` (0xFFFE). It used `WM_NULL`, which equals `WM_CLOSE` in the SDL shim, so the main loop quit. This affected both the B21 NETRICSA pad exit and the B23 swallow. The stock `WM_NULL` uses later in the loop come after the quit test and are untouched.
2. **FPS measurement.**
   - `B48 RSPLIT` fixes B47's ×1000 units.
   - It splits vis into `init` (Initialize + AddInitialSectors), `portals` (PassPortal: adding the sectors a portal reveals, with portals per frame) and `scan` (the per-scanline edge walk).
   - Vis is ~16 of ~23 ms of render CPU, and the next optimization targets whichever of these three dominates.
3. **FPS: VFP RunFast.** At the top of `main()`, FPSCR gets FZ (flush-to-zero) and DN (default NaN). The ARM11 VFP traps every denormal operand to kernel support code, which is very slow. The rounding mode is unchanged. Receipt: `B48 FPSCR boot=... now=...`. If boot already had bits 24 and 25 set, this item changed nothing.
4. **Stylus aim** (TouchKB3DS.cpp, Game.cpp).
   - In game, with the keyboard hidden, dragging on the bottom screen turns and looks like a mouse, at `sam3ds_fTouchAimSpeed` degrees per pixel (default 0.35, a console variable).
   - The C-stick works alongside it.
   - SELECT in game toggles stylus aim on and off (default on). Outside the game, SELECT still toggles the keyboard.
   - The bottom screen shows `STYLUS AIM: ON/OFF`. Receipt `B48 TOUCHAIM on|off`.
   - The first touch frame and any jump over 64 px are ignored, so the view does not jump when the stylus lands.
5. `Sam3DSBuild.h`: 48. Packaging renamed (`build-cia-build48.sh`, `sam3ds-build48-178.rsf`).

**Falsifiers:**
- Game still closes at level end → find the line before `EXIT ... WM_QUIT`.
- Stylus turns the wrong way, or too fast or slow → say which. The speed can also be set in the console, e.g. `sam3ds_fTouchAimSpeed=0.5`.
- Garbled geometry or NaN artifacts that B47 didn't have → revert item 3.

**Not touched:** level-2 brush-load stall (B45: 51.7 s single op at 78%). This is now the next thing Nate will hit after the level-1 fix.
