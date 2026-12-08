# Patch 50 — Build 43 (v1.43.0): remove the RAW_COPY known-answer transfer

Status: **source only. Not compiled, not gated, not run, no CIA.** Design: `phase2/build43/ppf-wedge-design.md`.

Conviction from B42's HEAL receipt: the stuck GX entry is `Sam3DSColourKnownAnswer` arm (1), a display transfer with `RAW_COPY(1)` (flags 0x8), 400x240 linear to linear. It never completes, the shot thread parks in `gspWaitForPPF`, and every later GX command queues behind it in the GSP module. Vblank counters at 59.8/s show the event thread and ring were alive throughout.

Delta vs build42 (2 source files): (1) the `Sam3DSColourKnownAnswer()` call is removed from `Sam3DSWitnessColourRun` (function kept, marked unused); `SAM3DS_BUILD_NUMBER` 43; packaging renamed.
(2) `Sam3DSShotGxAllowed()` gates both shot-thread capture funnels: no shot-thread GX after the first main-thread frame (citro3d is single-threaded; the shot thread's frame-closed check and its transfer race the main loop). Logs `W31SHOTGX off` once. Stills/video/bars/SAMPLERCHK pictures are lost after frame one; the text witness stream is unchanged.
(3) The sampler-thread park-probe kick is disabled (`if( FALSE && ...)`): another cross-thread GX submitter that cannot pay a lost count anyway.
(4) Memory receipt: `SAM3DS B43 MEM` at gfx-init (heap/linear sizes, linear and VRAM free) and `SAM3DS B43 MEMFAIL` on the first 4 `C3D_TexInit` failures (`Gfx_wrapper_CTR.cpp`, carried from build40 with only that edit). It tests whether the gate's flat world is the .3dsx running with a ~32 MB linear heap versus ~75 MB under the CIA.

(5) All witness linear buffers (shot stage, probe stage, video pair) are allocated in `Sam3DSWitnessInit` on the main thread, before the witness threads exist. libctru's linear allocator has no lock, and the shot thread used to allocate concurrently with the TSFIX `C3D_TexInit` burst.

(2, final) The shot-thread GX gate always refuses: only the main thread touches citro3d in B43, and the gfx-init colour arms are off too.
(6) `TouchKB3DS.cpp`: the per-frame `hidScanInput()` (B40) is removed. SELECT is edge-detected from `hidKeysHeld()` of SDL's own scan, so SDL's button edges are no longer stolen (lost presses and stuck buttons on hardware).

Compile check: `Gfx_CTR.cpp` and `Gfx_wrapper.cpp` (which includes `Gfx_wrapper_CTR.cpp`) and `SeriousSam.cpp`/`TouchKB3DS.cpp` (with ecc-generated entity headers) compile to ARM11 objects with arm-none-eabi-g++ 13.2 and current libctru/citro3d headers, on the fgs psvita tree + `fgs-working-tree.patch` + phase2 overlays. Two declarations from headers not in the repo snapshot were shimmed for the check only (`CTR_VisChkProbe`, `CTR_SamplerChkMenuWindow`). Not linked; devkitARM itself is not reachable from the cloud environment.
