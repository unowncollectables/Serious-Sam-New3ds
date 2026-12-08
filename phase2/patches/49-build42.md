# Patch 49 — Build 42 (v1.42.0): pay the lost GX completion count

Status: **source only. Not compiled, not Azahar-gated, not run on hardware, no CIA built.** Design and falsifiers: `phase2/build42/gx-recovery-design.md`.

Input: Build 41 hardware logs (pend=1/32 permanent, 2,176 FIRSTBEGIN refusals, init completes, engframes=0).

Delta vs build41 (diff-verified, 2 source files): `CTR_GxPayLostCount()` in `Gfx_CTR.cpp` and its use in the `CTR_OpenFrame` first-begin gate; `SAM3DS_BUILD_NUMBER` 42; packaging renamed. The heal submits a 32-byte type-0 DMA directly with `gspSubmitGxCommand` (not through the queue, whose Add/Run cannot dispatch while `isRunning`) so one counted event retires the stuck entry. Prints `SAM3DS B42 HEAL attempt/result` including the stuck entry type.
