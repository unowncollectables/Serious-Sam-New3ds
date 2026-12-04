# Patch 14 — Build 8: z-fold clip fix + CLIPLOG + upload-loop budget removal

Executed as in-tree edits (the phase2 pattern: this file +
phase2/work-log.md + the regenerated cumulative fgs-working-tree.patch
are the record). Diagnosis: phase2/crash-analysis-build7.md (two
parallel lanes: A uploads/budget, B draws/clip).

## The defects being fixed

1. **All geometry hardware-clipped (the stable green).**
   `CTR_UploadMatrices`' depth fold used the inverted depth-BUFFER
   value (1.0 at near) as the CLIP coordinate. PICA200 clips z to
   [−w, 0]; every vertex landed at clip z/w = +1.0 (GL near) and was
   discarded. GX clears bypass clipping, so only the green Fill ever
   showed — in every renderer build, masked until now by the pairing
   and texture bugs in front of it.
2. **GX-budget check inside the texture upload level loop** could
   force-cycle a frame mid-mip-chain. Exonerated as a cause (Lane A:
   linear-memory TexLoadImage is a CPU memcpy, zero GX entries;
   FrameEnd flushes the linear heap), removed as pointless risk.

## Changes

1. **Gfx_wrapper_CTR.cpp — CTR_UploadMatrices.** Fold constants
   flipped: `fA = +(fMaxDepthRange − fMinDepthRange) * 0.5`,
   `fB = (fMinDepthRange + fMaxDepthRange) * 0.5 − 1`. GL NDC
   [−1,+1] → PICA clip [−1,0] (near → −1, far → 0). Depth-func flip
   table and far clear of 0 NOT touched (post-clip buffer inversion,
   still correct). File-header fold description corrected to match.
2. **Gfx_wrapper_CTR.cpp — CLIPLOG marker** in ctr_DrawElements,
   after the F1 draw marker, capped at 32 draws: bound texture
   name/allocated/texture-on, depth-test flag, cull mode, first
   vertex raw (x,y,z), and clip (x,y,z,w) + z/w recomputed on CPU
   with the shipped fold — all as milli-integers. Closes the case on
   hardware: Build 8 must log z/w = −1000 for the menu's z=0
   vertices (Build 7's value was +1000 by the same arithmetic).
3. **Gfx_wrapper_CTR.cpp — UploadTexture_CTR.** The
   `CTR_GxBudgetCheck("upload-level")` call inside the mip-level loop
   is deleted, with the citro3d evidence recorded in the comment.
   Entry check ("upload") and per-level CTR_GxSubmit bookkeeping
   kept.
4. **renderer-design.md** — fold item 2 rewritten as the corrected
   two-convention account (clip fold vs buffer inversion), marked as
   the Build 3–7 bug so the record keeps the history.
5. **Identity.** Banner "SAM3DS BUILD 8 (z-fold clip fix +
   CLIPLOG)", `_strLogFile = "build8"`, death capture → build8.log,
   Console.cpp first line "Serious Sam 3DS Build 8", backend markers
   rebranded B7 → B8 (texgen, upload dropped, bind unresolved,
   beginframe-false, gx-budget, endframe, swap skipped, menus
   started, canvas). Packaging: CTR-P-SAM9, UniqueId 0x53A09, title
   0x00040000053A0900, phase2/build8/packaging/.

Healthy Build 8 log signature: see crash-analysis-build7.md
("Expected healthy Build 8 signature").
