/* Copyright (c) 2002-2012 Croteam Ltd. All rights reserved. */
/*
 * Gfx_CTR.h -- Serious Sam New 3DS: shared declarations for the citro3d
 * GFX backend (GAT_CTR), Phase 2.
 *
 * The backend is split in two translation units:
 *   - Gfx_wrapper_CTR.cpp (included by Gfx_wrapper.cpp): the 46 wrapper
 *     function pointers, the texture object table + upload, matrices,
 *     vertex staging and draw submission.
 *   - Gfx_CTR.cpp (own TU, PLATFORM_3DS only): the CGfxLibrary driver
 *     glue -- InitDriver_CTR / EndDriver_CTR / SetCurrentViewport_CTR,
 *     citro3d init/fini, frame begin/end, and the hardware clears used
 *     by CDrawPort::Fill / FillZBuffer.
 * This header is the seam between them (and the GfxLibrary / DrawPort /
 * Texture / Adapter patch sites). Everything in it is PLATFORM_3DS-only;
 * the header itself is inert on other platforms.
 */
#ifndef SE_INCL_GFX_CTR_H
#define SE_INCL_GFX_CTR_H
#ifdef PRAGMA_ONCE
  #pragma once
#endif

#ifdef PLATFORM_3DS

#include <3ds.h>
#include <citro3d.h>

class CTexParams;   // defined in Gfx_wrapper.h; not every includer has it

/* Texture format codes for the CTR backend. These are private to the
 * backend: TextureSettings (TS.ts_tf*) is filled with them by
 * DetermineSupportedTextureFormats() and only the backend interprets
 * them (via CTR_GetFormatPixRatio / UploadTexture_CTR). Build 3 maps
 * every engine format to GPU_RGBA8 (see Gfx_wrapper_CTR.cpp header). */
#define CTR_TF_RGBA8  0xC7000001UL
#define CTR_TF_RGB8   0xC7000002UL
#define CTR_TF_RGB5   0xC7000003UL
#define CTR_TF_RGBA4  0xC7000004UL
#define CTR_TF_RGB5A1 0xC7000005UL
#define CTR_TF_LA8    0xC7000006UL
#define CTR_TF_L8     0xC7000007UL

/* ---- shared backend state (defined in Gfx_CTR.cpp) ------------------ */
extern C3D_RenderTarget *CTR_pTarget;     // top-screen render target
extern C3D_RenderTarget *CTR_pTargetBottom; // bottom-screen target (Build 19 lane BAR)
extern shaderProgram_s   CTR_ShaderProg;  // the one vertex shader program
extern DVLB_s           *CTR_pDvlb;
extern int               CTR_iLocMVP;     // fvec location of "mvp"
extern int               CTR_iLocTexMtx;  // fvec location of "texmtx"
extern BOOL              CTR_bC3DInit;    // citro3d is up
extern BOOL              CTR_bInFrame;    // between FrameBegin/FrameEnd
extern BOOL              CTR_bFirstFrame; // until the first CTR_EndFrame (patch 10/F2 gating)
extern BOOL              CTR_bOwnsGfx;    // we called gfxInitDefault()

/* ---- frame / driver glue (Gfx_CTR.cpp) ------------------------------ */
// Begin a frame if none is active (called from SetCurrentViewport_CTR).
// Binds the top-screen target and clears it (black, far depth).
// Build 5: self-healing -- a stale open frame is ended first, so the
// queue-clearing C3D_FrameBegin provably runs (crash-analysis-build4).
void CTR_BeginFrame(void);
// Build 5 GX submission budget (crash-analysis-build4.md sections 4-5):
// the backend counts its own GX-queue submissions since the last
// successful C3D_FrameBegin; the queue panics at 32 and is only reset
// by C3D_FrameBegin. CTR_GxSubmit() books submissions;
// CTR_GxBudgetCheck() force-cycles the frame (End+Begin, no repaint)
// before the count can reach the guard, logging the event.
/* SAM3DS B35 (patch 42, vblank falsifier spec section 1 field 4):
 * every submission is booked with its CLASS, and CTR_GxSubmit
 * stamps the class into the witness cell's ulLastSubmitClass (one
 * volatile store), so the sampler's W31LIVE lsub= field names the
 * class of the most recent submission -- written at submit time,
 * it predates any park it describes. DRAW = per-draw submits,
 * clears, C3D_FrameSplit releases, budget force-cycle submits;
 * UPL = UploadTexture_CTR's per-mip submit; DISP = CTR_EndFrame's
 * CTR_GxSubmit(2) (command list + display transfer). */
#define CTR_GXSUB_DRAW 1
#define CTR_GXSUB_UPL  2
#define CTR_GXSUB_DISP 3
void CTR_GxSubmit( INDEX ctSubmissions, INDEX iClass);
void CTR_GxBudgetCheck( const char *strSite);
// Build 18 (patch 24, crash-analysis-build17.md): draws were invisible
// to the Build 5 budget -- ctr_DrawElements never booked a GX
// submission, so a draw flood filled the citro3d command buffer
// (gpuCmdBuf) unmeasured until GPUCMD_AddInternal's svcBreak guard
// fired on hardware at ~frame 7,500. CTR_GxBookDraw() is called once
// per ctr_DrawElements so the heartbeat can report the draw count,
// and CTR_GxBudgetCheck() now also watches gpuCmdBufOffset itself.
void CTR_GxBookDraw(void);
/* Build 19 (convergence, lane LOCK residual): re-open a frame after
 * the ring-sync timeout recovery WITHOUT the SYNCDRAW vblank wait --
 * C3D_FrameBegin(C3D_FRAME_NONBLOCK) returns FALSE instead of waiting
 * when the GPU is busy. Returns TRUE when a frame is open on return.
 * On FALSE the frame stays closed (the caller's draw is dropped);
 * the next CTR_BeginFrame() re-opens normally. Used ONLY by the
 * CTR_StageSyncBounded timeout recovery in Gfx_wrapper_CTR.cpp. */
BOOL CTR_ReopenFrameNonBlock(void);
// End the current frame (called from CGfxLibrary::SwapBuffers).
void CTR_EndFrame(void);
/* Build 19 class-44 fold-in (programme-support/audit-class44.md
 * section 1): exit-kind flag. SeriousSam.cpp captures it at the
 * quit path (aptMainLoop() false => parked) via CTR_SetExitParked;
 * EndDriver_CTR reads it: parked exits SKIP the unbounded
 * library teardown waits (RenderTargetDelete x2, C3D_Fini,
 * gfxExit) with flushed SKIPPED lines; voluntary exits keep the
 * full teardown, bracketed with flushed lines. */
void CTR_SetExitParked( BOOL bParked);
BOOL CTR_ExitParked(void);
// CPU-side-only backend shutdown for the parked exit: frees the
// staging ring (linear memory) and clears the texture table /
// bound pointers WITHOUT C3D_TexDelete (defined in
// Gfx_wrapper_CTR.cpp, beside CTR_ShutdownBackend).
void CTR_ShutdownBackendCPUSide(void);
// Patch 15 (Build 9) TESTQUAD probe, replaced in patch 17 (Build 11)
// by the ORIENT probe (defined in Gfx_wrapper_CTR.cpp, where the
// staging ring + texture table live): one procedural texture drawn by
// three quads that isolate the sampler / staging / engine-UV layers.
// CTR_EndFrame calls it BEFORE C3D_FrameEnd, i.e. after every engine
// draw of the frame has been submitted.
void CTR_OrientProbe(void);
/* SAM3DS B35 (patch 42, samplerchk-spec section 4): the
 * SAMPLERCHK readback completion, defined in
 * Gfx_wrapper_CTR.cpp. The witness shot thread executes the
 * framebuffer transfer under its out-of-frame discipline and
 * calls this with the RGBA8 staging pointer -- or NULL when the
 * bounded wait expired, in which case the probe prints its
 * result lines with got=(-1,-1,-1) verdict=NOREAD. */
void CTR_SamplerChkFinishReadback( const ULONG *pulRGBA8);
/* SAM3DS B35 (patch 42): the SAMPLERCHK probe pass itself,
 * called from CTR_EndFrame at the ORIENT seam. Inert until the
 * arm flag is set by the first deep bind after game-on (the
 * hook lives in CTR_EmitState beside DEEPCHK's). */
void CTR_SamplerChkProbe(void);
/* SAM3DS B38 diagnostic VISCHK: the visible sampler inquest --
 * draws the SAMPLERCHK synthetics + a captured world texture at
 * the EndFrame seam while sdmc:/sam3ds/vischk.txt exists, so a
 * screenshot is the sampler's answer sheet (SAMPLERCHK's own
 * readback is NOREAD in Azahar). Inert without the marker. */
void CTR_VisChkProbe(void);
/* SAM3DS B37 (patch 44, carried): settled-menu arming predicate
 * for SAMPLERCHK (defined in Gfx_CTR.cpp; see CTR_EmitState's
 * arm site in Gfx_wrapper_CTR.cpp). */
BOOL CTR_SamplerChkMenuWindow(void);
/* SAM3DS B36 (patch 43, C2 bars arm): authored colour bars drawn
 * at the EndFrame seam while armed by the witness shot thread.
 * Arm() starts a bounded draw window; Drawn() reports the bars
 * have been presented at least once; Release() ends the window
 * early (the window also expires on its own). */
void CTR_ColourBarsProbe(void);
void CTR_ColourBarsArm(void);
BOOL CTR_ColourBarsDrawn(void);
void CTR_ColourBarsRelease(void);
/* SAM3DS B36 (patch 43, M5): run the deferred first-bind chains
 * (UploadTexture_CTR's backstop) at frame end. */
void CTR_ProcessDeferredUploads(void);
// Patch 17 (Build 11): called by RenderScene (DrawPort_RenderScene.cpp)
// on its first-ever entry; the next 8 wrapper draws print WORLDCLIP
// lines (first-vertex clip position) for the level-load audit.
void CTR_ArmWorldClip(void);
// Patch 16 (Build 10): establish the wrapper backend's matrix defaults
// (per-unit texture matrices = identity, GL's default) at context
// creation. Called from InitDriver_CTR's state-reset block.
void CTR_InitMatrixState(void);
// Full-target hardware clears in GL terms (colour 0xRRGGBBAA as an SE
// COLOR; depth as a GL depth value 0..1). Used by CDrawPort::Fill /
// FillZBuffer CTR arms. No-ops when no frame is active.
void CTR_ClearColor( COLOR col);
void CTR_ClearDepth( FLOAT fDepth);
// Called at frame begin by Gfx_CTR.cpp: the wrapper backend's vertex
// staging ring can be rewound once the previous frame is submitted.
void CTR_ResetStaging(void);
// Called by EndDriver_CTR before C3D_Fini: delete every C3D texture and
// free the staging ring (the wrapper backend owns both).
void CTR_ShutdownBackend(void);

/* ---- bottom-screen loading bar (Build 19 lane BAR, Gfx_CTR.cpp) ----- */
// Shared load-progress counters. The hook (GameMP/LoadingHook.cpp) fills
// fCompleted + szDescription on every pump from CProgressHookInfo (the
// real fraction + stage description WorldIO publishes). iDone/iTotal are
// REAL work-unit counts that only the WorldIO entity loops know; they
// are written by the two convergence write-sites named in
// phase2/build19/lane-bar-notes.md. Until a loop writes them,
// bCountsValid stays FALSE and the bar draws NO counts -- it never
// derives counts from the fraction (that would be invented progress).
struct CTR_LoadCounts {
  FLOAT fCompleted;          // per-stage fraction [0..1], -1 = none yet
  INDEX iDone;               // work units completed in the current stage
  INDEX iTotal;              // work units in the current stage
  BOOL  bCountsValid;        // iDone/iTotal are live for the current stage
  INDEX iKind;               // SAM3DS B21: 0 = none, 1 = files, 2 = entities
  char  szDescription[64];   // stage label, verbatim from the hook
};
extern CTR_LoadCounts CTR_gLoadCounts;
// Draw the bottom-screen loading bar INSIDE the currently open citro3d
// frame (begins one via CTR_BeginFrame() if none is open; the caller's
// SwapBuffers still ends/presents it). fCompleted<0 draws a label-only
// frame with an EMPTY bar (boot phase -- no fraction exists yet, and
// none is faked). iDone<0 or iTotal<=0 draws no counts.
void CTR_DrawBottomLoading( const char *strDescription, FLOAT fCompleted,
                            INDEX iDone, INDEX iTotal);
// SAM3DS B21 (patch 28): selector -> game transition stage. Draws
// the bottom panel with a stage-count fraction (iStage/iStages --
// checkpoint counts, never a time estimate) and presents it in its
// own frame when the caller has none open, so boot checkpoints
// with no rendering loop still reach the screen. Used between the
// game selector's last frame and the loading hook's first frame,
// the stretch that previously showed a frozen selector frame.
void CTR_DrawBottomTransition( const char *strStage, INDEX iStage, INDEX iStages);

/* ---- bottom-screen UI primitives (SAM3DS TOUCHKB lane) --------------- */
// The loading bar's BUI machinery (own vertex buffer + 3x5 mini-font,
// tilt-fold pixel quads, drawn on the bottom target inside the shared
// citro3d frame) exposed for the touch keyboard/mouse overlay
// (SeriousSam/TouchKB3DS.cpp). Contract, same discipline as
// CTR_DrawBottomLoading: BottomUIBegin opens a frame via
// CTR_BeginFrame() if none is open and clears the bottom target;
// callers emit ALL quads first, then ALL text (two draw ranges, like
// the bar: solids with primary-colour REPLACE, then font-atlas text
// with MODULATE); BottomUIEnd flushes both ranges and restores the
// top target -- the caller's SwapBuffers still ends/presents the
// frame. All three are no-ops when the bottom target/font is absent.
// Coordinates are bottom-screen pixels (320x240, origin top-left,
// y down); text is white mini-font, scale 2 = 8px advance / 10px tall.
void CTR_BottomUIBegin( void);
void CTR_BottomUIQuad( FLOAT fX0, FLOAT fY0, FLOAT fX1, FLOAT fY1,
                       FLOAT fR, FLOAT fG, FLOAT fB, FLOAT fA);
void CTR_BottomUIText( const char *strText, FLOAT fX, FLOAT fY, FLOAT fScale);
void CTR_BottomUIEnd( void);

/* ---- staging-ring / ring-sync state (Build 19 lane LOCK) ---------- */
/* Defined in Gfx_wrapper_CTR.cpp; read by the CTR_EndFrame heartbeat
 * in Gfx_CTR.cpp. Plain getters, no side effects. */
INDEX  CTR_StageRewindCount(void);
size_t CTR_StageOffsetNow(void);
size_t CTR_StageTotalStaged(void);
INDEX  CTR_StageSyncCount(void);
INDEX  CTR_StageSyncTimeoutCount(void);
ULONG  CTR_StageSyncLastMs(void);
BOOL   CTR_StageSyncInFlight(void);
u64    CTR_StageSyncEnterTick(void);
/* SAM3DS B25 (patch 32, class 78 round 2): the ring-sync is now a
 * queue-drain FENCE (see Gfx_wrapper_CTR.cpp). These two counters
 * split its outcomes: fenced rewinds (GPU completion proven before
 * the ring was reused) vs forced rewinds (fence timed out; the B24
 * force-cycle recovery ran and the rewind proceeded unfenced, as
 * B24's always did). */
INDEX  CTR_StageFenceCount(void);
INDEX  CTR_StageFenceForcedCount(void);

/* ---- frame-event ring + watchdog state (SAM3DS B25, patch 32) ----- */
/* A 48-entry ring of the backend's recent frame events (engine
 * endframes, budget force-cycles, command-buffer splits, ring
 * rewinds, ring fences), each stamped in ms. The class-78 watchdog
 * dumps the tail of this ring when a stall episode OPENS, so a
 * frozen log tail narrates its own last seconds: which completion
 * last happened, how long ago, and what never happened again.
 * CTR_FrameEventNote is defined in Gfx_CTR.cpp and called from both
 * backend TUs; the note itself never logs (the dump does). */
#define CTR_FEVT_ENDFRAME     1   // a: engine frames ended, b: draws total
#define CTR_FEVT_BUDGETCYCLE  2   // a: gxsub at the reset
#define CTR_FEVT_FRAMESPLIT   3   // a: cmdbuf offset at the split
#define CTR_FEVT_RINGREWIND   4   // a: lifetime staged total after rewind
#define CTR_FEVT_STAGEFENCE   5   // a: 1 = fenced, 0 = forced; b: wait ms
void CTR_FrameEventNote( INDEX iKind, INDEX iA, INDEX iB);
/* Watchdog state for the heartbeat: duration (ms) of the most
 * recently CLOSED stall episode (-1 = none yet) and whether an
 * episode is open right now. Defined in Gfx_CTR.cpp. */
INDEX CTR_WatchdogLastStallMs(void);
BOOL  CTR_WatchdogEpisodeOpen(void);

/* ---- render sub-state trace (SAM3DS B26, patch 33) ----------------- */
/* Class 78 round 3: B25's fence DEMOTED the staging-race theory (it
 * fired three times inside the terminal flood with the GX queue at
 * 0-4/32 and the flood persisted), leaving a CPU-side busy-wait
 * render sub-state as the sole ranked mechanism: draws and budget
 * cycles continue, DEEPCHK binds still fire, but the engine never
 * re-enters the path that calls SwapBuffers. The trace below is a
 * push/pop census of exactly the render sub-states that can iterate
 * without reaching SwapBuffers (census: phase2/patches/33-build26.md):
 * entry counts per state, the currently-open state and its age, and
 * per-state max dwell. It is carried by the heartbeat (HB2 line) and
 * dumped in full by the watchdog when a stall episode OPENS, so the
 * state the engine is parked in is named by the log even when the
 * tail is cut. Push/pop are two counter writes and a stack slot --
 * no logging, no allocation -- safe at every draw-path call site. */
#define CTR_TRACE_TICK   1   // DoGame tick: GameMainLoop / GameInactive
#define CTR_TRACE_VIEW   2   // CGame::GameRedrawView
#define CTR_TRACE_SCENE  3   // CRenderer::Render (one view render)
#define CTR_TRACE_WALK   4   // RenderScene (the drawing walks)
#define CTR_TRACE_SHADOW 5   // CalculateNonDirectionalShadows pass
#define CTR_TRACE_MIRROR 6   // mirror recursion (nested CRenderer::Render)
#define CTR_TRACE_SWAP   7   // DoGame's SwapBuffers call
#define CTR_TRACE_NSTATES 7
void CTR_TracePush( INDEX iState);
void CTR_TracePop( INDEX iState);
/* Format the trace snapshot: "cur=<id> age=<ms> open=<n> ent=<7
 * counts> maxms=<7 dwells>". bFull=FALSE drops the maxms tail (the
 * heartbeat's HB2 companion line); the watchdog dump uses full. */
void CTR_TraceDescribe( char *pszBuf, int ctBuf, BOOL bFull);
/* B26 (verdict build25 section 9.1(b)): the watchdog episode OPEN is
 * also polled from the ring fence's entry (CTR_StageSyncBounded in
 * Gfx_wrapper_CTR.cpp) -- a call path B25 proved executes inside
 * flood tails, where the budget-check poll alone left the terminal
 * flood's OPEN unnarrated. Same check, same thresholds; the OPEN
 * line names which poll fired it. Defined in Gfx_CTR.cpp. */
void CTR_WatchdogFenceEntry(void);

/* ---- texture seam (Gfx_wrapper_CTR.cpp) ----------------------------- */
// Mirrors of the OGL backend's texture helpers, called from the shared
// dispatchers in Gfx_wrapper.cpp and from UpdateLODBias.
void  UploadTexture_CTR( ULONG *pulTexture, PIX pixWidth, PIX pixHeight, ULONG ulFormat, BOOL bNoDiscard);
void  CTR_SetTexture( ULONG ulTexObject, CTexParams &tpLocal);   // bind + params
void  MimicTexParams_CTR( CTexParams &tpLocal);
INDEX GetTexturePixRatio_CTR( ULONG ulTextureObject);
INDEX GetFormatPixRatio_CTR( ULONG ulTextureFormat);
SLONG GetTextureSize_CTR( ULONG ulTexObject);   // level-0 size in bytes
void  CTR_SetLODBias( FLOAT fBias);             // stored; applied at bind

#endif // PLATFORM_3DS
#endif // SE_INCL_GFX_CTR_H
