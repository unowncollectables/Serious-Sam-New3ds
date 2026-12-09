# Patch 54 — Build 47 (v1.47.0): menu pad, NETRICSA loop, quick save, FPS

Status: **source only. SDLInput.cpp, SeriousSam.cpp, Stream.cpp, Network.cpp, Game.cpp and Render.cpp compile for ARM11 (not linked).** Verdict input: `phase2/hardware-verdict-build46.md`. Delta vs build46. New overlay files: `Engine/Base/Stream.{h,cpp}`, `Engine/Network/Network.cpp`, `GameMP/Game.cpp`, `Engine/Rendering/Render.cpp`, each the B46 tree copy plus this patch. B37–B39 did not touch any of them (patch records 44–46).

1. **Pad in every menu** (`SDLInput.cpp`). Joystick events stay enabled permanently on 3DS, as the Vita port already does. `Enable/DisableInput` no longer toggle them. In-game polling is unchanged: it is still gated by `inp_bPollJoysticks`. This also stops SDL from losing button releases while a menu or NETRICSA is up.
2. **Layout v47** (`SeriousSam.cpp`, marker `Controls/sam3ds-layout-47.txt`, so it re-applies once over v46):
   - X is now "Use/Invoke NETRICSA", the PC's combined action. It is edge-based: tap = use, double-tap = NETRICSA. `PSF_COMPSINGLECLICK` is cleared for all players so a tap never opens it, and the players file is saved.
   - **SELECT has no game action.** It is the touch keyboard's toggle only.
   - "Use" and "Invoke NETRICSA" get no pad button.
   - Everything else is as v46.
   - Receipt: `SAM3DS B47 LAYOUT console layout v47 applied: 8/8 actions matched`.
3. **Quick save.**
   - `CNetworkLibrary::Save_t` uses `CM_BINARY_BUFFERED` on 3DS as on the Vita. The buffered stream code in Stream.h/.cpp is now enabled for `PLATFORM_3DS`. The whole session state is built in memory and written with one `fwrite` at Close, followed by the B36 fsync and atomic rename.
   - Receipts: `B47 QSAVE start` → `B47 QSAVE name=... dirscan=Nms` → `B47 SAVE begin` → `B47 SAVE written bytes=N build=Nms disk=Nms` → `Saved game:` → `B47 QSAVE done total=Nms`, then `B47 THUMB grab=Nms` on the next frame.
4. **FPS.**
   - `mdl_bFineQuality=0` (cheaper model vertex path) and `shd_iFiltering=0` (no CPU blur on each static shadow map as it is built). Receipt `SAM3DS B47 PERF`.
   - New `B47 RSPLIT` line every 300 main-view renders. It splits the 17–24 ms "scene" bucket into vis (sector/portal scan), models (with models per frame), particles, flares and rest, in ms per frame. B48's FPS work targets the largest.
5. `Sam3DSBuild.h`: 47. Packaging renamed (`build-cia-build47.sh`, `sam3ds-build47-178.rsf`).

**Falsifiers:**
- Pad does nothing in the pause menu → item 1 did not take. Look for `INPUT joy=` lines with `menu=1`.
- NETRICSA opens on its own, or on a single X tap → item 2. Check that the `B47 LAYOUT` line says v47 applied.
- Quick save still freezes: the last `B47 QSAVE`/`B47 SAVE` line names the step. A `written` line with a large `build=` means the session serializer itself is slow, not the SD card.
- Frame time: compare the `B28 PHASE` in-game median with B46's 39 ms.

**Not touched:** level-2 brush-load stall; texture 721 BADPOS draw (dropped safely).
