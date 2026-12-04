# Patch 11 — Build 5: frame discipline + svcBreak capture

Executed as in-tree edits (the phase2 pattern: this file +
phase2/work-log.md + the regenerated cumulative fgs-working-tree.patch
are the record). Diagnosis: phase2/crash-analysis-build4.md.

## The death being fixed

Dump 22 (Build 4) symbolicated to the identical signature as dump 21
(Build 3): PC = libctru `svcBreak`, LR = `gxCmdQueueAdd`
(gxqueue.c:66, the `numEntries == maxEntries` guard), chain
submitGxCommand ← C3D_FrameBufClear ← CDrawPort::Fill in DoGame.
The GX queue counter (cap 32) resets ONLY inside C3D_FrameBegin.
Build 4's F0 fix (honour FrameBegin's return) removed the mode-set
desync, so Build 4 completed its first frame — Fill + the
PrintDisplayModeInfo text (104 verts / 156 indices = 26 glyph quads;
the menu itself never rendered in the logged window, bMenuRendering
was FALSE on frame 1) — then accumulated 32 GX submissions in an
open frame and died at a later Fill. The death-capture hooks did not
fire: libctru calls svcBreak directly, bypassing abort/__assert_func/
std::terminate. Build 4's markers (frame-1-only, draw/upload caps of
8) went blind long before the death, so the precise accumulation
path is not provable from the evidence — the fix therefore enforces
the invariant structurally instead of patching one suspected path.

## Changes

1. **Gfx_CTR.cpp — self-healing begin + submission budget.**
   CTR_OpenFrame (internal) wraps C3D_FrameBegin with the F0
   recovery retained; on success it restarts the submission counter.
   CTR_BeginFrame: if CTR_bInFrame is TRUE on entry, it ends the
   stale frame itself (C3D_FrameEnd) and logs
   `SAM3DS B5 stale-frame ended at begin` before opening the new
   frame. CTR_GxSubmit/CTR_GxBudgetCheck: the backend books its own
   GX submissions (begin-clear 1, each clear 1, each texture level 1,
   FrameEnd 2); at the entry of CTR_ClearColor / CTR_ClearDepth /
   UploadTexture_CTR / ctr_DrawElements, a count ≥ 20 force-cycles
   the frame (FrameEnd + FrameBegin + FrameDrawOn, NO repaint
   clear) and logs `SAM3DS B5 gx-budget reset at <site>`. CTR_EndFrame
   logs `SAM3DS B5 endframe N` for the first 60 frames and a
   `SAM3DS HB frame=N gxsub=M` heartbeat every 300 frames.
2. **Gfx_wrapper_CTR.cpp — counters + marker caps.** Per-level
   CTR_GxSubmit(1) + budget check inside the upload loop; budget
   checks at upload/draw entry; draw and upload marker caps raised
   8 → 200.
3. **BootMark3DS.cpp + CMakeLists — svcBreak capture.**
   `-Wl,--wrap=svcBreak` on the ssam target (N3DS only);
   `__wrap_svcBreak` writes `SAM3DS BREAK type=%d` to build5.log via
   Sam3dsDeathLog (gated on a ready flag set by the boot ctor) and
   calls `__real_svcBreak`. --wrap rather than a strong override
   because libctru's svc.o is monolithic. Verified in the Build 5
   ELF: gxCmdQueueAdd's panic path branches to __wrap_svcBreak
   (0x22E480); the real stub remains at 0x488B4C.
4. **Identity.** Banner "SAM3DS BUILD 5 (GAT_CTR renderer + B5 frame
   discipline)" (boot.log), `_strLogFile = "build5"`,
   Sam3dsDeathLog appends to build5.log. DoGame F1 markers extended
   frame 1 → first 60 frames (menu markers likewise 3 → 60).
   Packaging: CTR-P-SAM6, UniqueId 0x53A06, title
   0x00040000053A0600, phase2/build5/packaging/.

No menu-logic changes: the blocker was never the menu — it was the
frame discipline underneath it.
