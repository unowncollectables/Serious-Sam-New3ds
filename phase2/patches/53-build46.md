# Patch 53 — Build 46 (v1.46.0): controls, nub sensitivity, FPS

Status: **source only; SDLInput.cpp, SeriousSam.cpp and Gfx_wrapper.cpp (with Gfx_wrapper_CTR.cpp) compile for ARM11 (not linked).** Verdict input: `phase2/hardware-verdict-build45.md` (first full level on hardware). Delta vs build45 (new overlay file: `Engine/Base/SDL/SDLInput.cpp`, stock + this patch):

1. **Controls (Nate: "inverted").** SDL's n3ds driver reports up as negative. With the shipped Controls0.ctl (all NotInverted) and stock Game.cpp signs (forward = −z = `-value`, left = `-value`, look up = `+value`), that meant: circle-pad up walked backward, right strafed left, and C-stick up looked down. C-stick X (turn) was already right. Fix in `SDLInput.cpp` joystick read (PLATFORM_3DS): negate axes 0, 1, 3.
2. **Nub ×2** (Nate's ask): C-stick axes 2 and 3 (Z/R) scaled ×2 at the same point.
3. **FPS, draw path.** One cache flush per draw by direct `svcFlushProcessDataCache`, replacing two `GSPGPU_FlushDataCache` IPC round trips to the GSP module (~800 per heavy frame in B45). Vertices and indices are contiguous in the ring, so one span covers both.
4. **FPS, uniforms.** MVP/texmtx uploads are skipped when citro3d's uniform store (`C3D_FVUnif`) already holds the value.
5. **FPS, render budget** (SeriousSam.cpp after InitGLSettings; GLSettings.lst is absent, so no preset ever applied): `shd_iAllowDynamic=0`, `mdl_bRenderSpecular=0`, `mdl_bRenderReflection=0`, `mdl_bRenderDetail=0`, `mdl_fLODMul=2.0`. Receipt `SAM3DS B46 PERF`.
6. **Console layout** (Nate: "map it properly, for a console"). `Sam3DSApplyConsoleLayout()` runs right after `_pGame->Initialize` (controls loaded). It drops every pad binding of all 8 player control sets (keyboard keys stay), binds the layout below, sets the four stick axes (relative, 50, dead zone 15, not inverted), saves `Controls/ControlsN.ctl`, and writes the marker `Controls/sam3ds-layout-46.txt` so later menu changes persist. Receipt: `SAM3DS B46 LAYOUT console layout v46 applied: 9/9 actions matched`.
   - R / ZR: Fire. A / L: Jump. B / ZL: Crouch. X: Use. Y / D-Right: Next weapon. D-Left: Previous weapon. D-Down: Reload. D-Up: Flip weapon. SELECT: NETRICSA. START: menu.
   - Circle pad: move/strafe. C-stick: turn/look.
7. `Sam3DSBuild.h`: 46; packaging renamed.

**Falsifiers:**
- Nate's hands: any axis still wrong. Name which one; the per-axis Inverted toggle in Options > Controls is also there.
- Garbage or flickering geometry that B45 didn't have means the flush change missed a span. Revert item 3 first.
- B28 PHASE window means compared to B45 over the same level-1 stretch: median 49 ms, p90 94 ms.

**Not touched:** level-2 brush-load stall (51.7 s single op, ~90× L1's per-item cost); texture 721 BADPOS draw (dropped safely, ≥768×).
