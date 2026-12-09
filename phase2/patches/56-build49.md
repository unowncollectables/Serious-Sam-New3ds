# Patch 56 — Build 49 (v1.49.0): aim styles for either hand

Status: **source only. SDLInput.cpp and TouchKB3DS.cpp compile for ARM11 (not linked).** Supersedes B48 for testing; it contains everything in patch 55. Nate on B48's stylus aim: with only the C-stick, "id have to play leftie... i need it to work the other way too".

1. **Aim styles.** SELECT in game cycles through three styles. The bottom screen names the current one; receipt `B49 AIMSTYLE n name`.
   - **0 STICKS:** layout v47, C-stick aims, no stylus.
   - **1 STYLUS (R hand)** (default): the left hand does everything. Circle pad moves, **L fires, ZL jumps, D-up uses, D-down crouches, D-left/right switch weapons.** The stylus aims.
   - **2 STYLUS (L hand):** the right hand does everything. **C-stick moves (×2), R fires, ZR jumps,** face buttons as v47. The stylus aims.
2. Implementation: `CInput::ScanJoystick` (the in-game poll only) rewrites physical buttons and axes into the v47 layout's logical ones. Saved bindings never change, and menus (SDL events) are unaffected. `_sam3ds_iAimStyle` lives in SDLInput.cpp; TouchKB3DS.cpp cycles it and draws it.
3. `Sam3DSBuild.h`: 49. Packaging renamed.

**Falsifiers:** a button in style 1 or 2 doing the wrong thing; C-stick movement backwards in style 2.

4. **Enemy LOD** (Nate: enemies stayed low-detail until he was in their faces). `mdl_fLODMul` goes back to stock 1.0; B46 had set it to 2.0. B47's RSPLIT put all model rendering at about 1.6 ms per frame, so the LOD cut saved almost nothing. Receipt `B49 PERF mdl_fLODMul=1.0`.

5. **Load time** (Unzip.cpp, new overlay copied from the B36 tree). Each zlib refill read a full 128 KB from the GRO, whatever the size of the entry being read. Level 1 opens about 1,500 entries, so the load read roughly 190 MB off the SD card and used a fraction of it. In B47 the refill reads took 45.5 s of the load; inflate itself took 4.8 s. Refills now read at most the entry's remaining compressed bytes (`ze_slCompressedSize - total_in`).
   - Expect `INFLATESPLIT refill_ms` to drop sharply. B47's was 45513 at `state-done`.
   - Falsifier: a texture or model that loads wrong, or a "zip" error, means the length is off. Revert this item.
