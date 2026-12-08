# Patch 50 — Build 43 (v1.43.0): remove the RAW_COPY known-answer transfer

Status: **source only. Not compiled, not gated, not run, no CIA.** Design: `phase2/build43/ppf-wedge-design.md`.

Conviction from B42's HEAL receipt: the stuck GX entry is `Sam3DSColourKnownAnswer` arm (1), a display transfer with `RAW_COPY(1)` (flags 0x8), 400x240 linear to linear. It never completes, the shot thread parks in `gspWaitForPPF`, and every later GX command queues behind it in the GSP module. Vblank counters at 59.8/s show the event thread and ring were alive throughout.

Delta vs build42 (2 source files): (1) the `Sam3DSColourKnownAnswer()` call is removed from `Sam3DSWitnessColourRun` (function kept, marked unused); `SAM3DS_BUILD_NUMBER` 43; packaging renamed.
(2) `Sam3DSShotGxAllowed()` gates both shot-thread capture funnels: no shot-thread GX after the first main-thread frame (citro3d is single-threaded; the shot thread's frame-closed check and its transfer race the main loop). Logs `W31SHOTGX off` once. Stills/video/bars/SAMPLERCHK pictures are lost after frame one; the text witness stream is unchanged.
(3) The sampler-thread park-probe kick is disabled (`if( FALSE && ...)`): another cross-thread GX submitter that cannot pay a lost count anyway.
