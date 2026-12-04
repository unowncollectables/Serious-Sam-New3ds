# Patch 13 — Build 7: texture load fix + idempotent frame begin

Executed as in-tree edits (the phase2 pattern: this file +
phase2/work-log.md + the regenerated cumulative fgs-working-tree.patch
are the record). Diagnosis: phase2/crash-analysis-build6.md.

## The two defects being fixed

1. **Textures invisible (two breaks).** (a) `CTextureData::Read_t`
   skips the FRMS chunk when `gl_ctRealTextureUnits==0`; all menu
   textures load (LCDInit/InitializeMenus) before StartNewMode and
   long before our deferred driver init, so every non-static texture
   kept `td_pulFrames==NULL` forever and every upload was dropped as
   "bad source (data=0x0)" — zero successful uploads in Build 6.
   (b) `ctr_DeleteTexture` didn't reset the caller's handle to NONE
   (ogl_DeleteTexture does; the engine's probe logic tests for it),
   so the deleted probe objects of TEX_CONSTANT textures were bound
   anyway — every even texture name "bind unresolved".
2. **Frame pairing.** DoMenu unlocks/relocks the shared raster twice
   per frame; each 0->1 lock called CTR_BeginFrame, whose Build 5
   stale-end presented the partial frame — 3 presents per engine
   frame (green / menu / text) = Nate's fast green flicker.

## Changes

1. **Texture.cpp — Read_t FRMS branch.** New `bLoadFrames` local;
   under PLATFORM_3DS it is forced TRUE with the reasoning in a
   comment. The end-of-Read_t upload-at-load stays gated on the real
   `bHasContext`. Other platforms untouched.
2. **Gfx_wrapper_CTR.cpp — ctr_DeleteTexture.** Registry free kept;
   the caller's handle is now always reset to NONE on exit, mirroring
   ogl_DeleteTexture, with the contract explained in a comment.
3. **Gfx_CTR.cpp — CTR_BeginFrame idempotent.** The stale-end block is
   replaced: a re-begin while `CTR_bInFrame` increments
   `CTR_ctRebegins`, re-asserts `C3D_FrameDrawOn(CTR_pTarget)`, and
   returns. Frames end only via SwapBuffers -> CTR_EndFrame (or the
   GX budget force-cycle, kept as the queue safety net; svcBreak
   death capture unchanged). Header comments updated (Build 7 note).
4. **Markers.** All backend marker strings rebranded B6 -> B7
   (beginframe-false, gx-budget, endframe, texgen, bind unresolved,
   upload dropped, canvas, menus started, swap skipped). Caps
   raised: endframe prints 60 -> 120 (heartbeat every 300 now also
   reports rebegins), texgen 10 -> 40, bind-unresolved 10 -> 40,
   upload-dropped 5 -> 20.
5. **Identity.** Banner "SAM3DS BUILD 7 (texture load fix +
   idempotent frame begin)" (boot.log), `_strLogFile = "build7"`,
   Sam3dsDeathLog -> build7.log, Console.cpp first line "Serious Sam
   3DS Build 7". Packaging: CTR-P-SAM8, UniqueId 0x53A08, title
   0x00040000053A0800, phase2/build7/packaging/.

Healthy Build 7 log signature: see crash-analysis-build6.md
("Expected healthy Build 7 signature").
