#define SAM_SUBMIT_SAMPLE_MODE 0
/* Copyright (c) 2002-2012 Croteam Ltd. All rights reserved. */
/*
 * Gfx_CTR.cpp -- Serious Sam New 3DS (PLATFORM_3DS), Phase 2.
 *
 * Driver glue for the citro3d GFX backend (GAT_CTR): citro3d init/fini,
 * the top-screen render target, frame begin/end, hardware clears, and
 * the CGfxLibrary driver entry points (InitDriver_CTR / EndDriver_CTR /
 * SetCurrentViewport_CTR), mirroring the roles of Gfx_OpenGL.cpp +
 * SDL/SDLOpenGL.cpp for the OGL backend. The wrapper function pointers
 * themselves live in Gfx_wrapper_CTR.cpp.
 *
 * Init is DEFERRED to the first SetCurrentViewport via the engine's own
 * GLF_INITONNEXTWINDOW mechanism, exactly like OpenGL: StartDisplayMode
 * only records GAT_CTR; the first viewport lock brings citro3d up. If
 * citro3d init fails there, the viewport lock fails cleanly and the
 * game's recovery path can still fall back to GAT_NONE (invisible but
 * alive -- the Build 2 behaviour) instead of dying.
 */
#include <Engine/Engine.h>

#ifdef PLATFORM_3DS

#include <Engine/Graphics/Gfx_CTR.h>
#include <Engine/Templates/Stock_CTextureData.h>   // SAM3DS B38: _pTextureStock for the TSFIX recovery walk
#include <Engine/Graphics/TexPrep_CTR.h>   // SAM3DS B29 (patch 36): PREP receipts
#include <Engine/Graphics/Witness_CTR.h>   // SAM3DS B31 (patch 38): the flood witness
#include <Engine/Base/Sam3DSBuild.h>       // SAM3DS B31: SAM3DS_BUILD_LOGNAME / SAM3DS_STR for the witness
#include <Engine/Base/ParallelPreload.h>   // SAM3DS B31: Sam3DSParCoreGranted (witness thread core)
#if SAM3DS_WITNESS && SAM3DS_WITNESS_NET
  // SAM3DS B31: the witness's live UDP channel -- the port's first
  // socInit (registry class 47), logging only. POSIX socket headers
  // come from newlib; socInit/socExit come via <3ds.h> (Gfx_CTR.h).
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <fcntl.h>
  #include <errno.h>
  #include <unistd.h>   // close()
  #include <malloc.h>   // memalign for the soc:U context buffer
#endif
#include <Engine/Graphics/sam_vshader_data.h>

// wrapper-state globals owned by Gfx_wrapper.cpp (mirrors the externs
// used by Gfx_OpenGL.cpp's InitContext_OGL)
extern BOOL  GFX_bDithering, GFX_bBlending, GFX_bDepthTest;
extern BOOL  GFX_bAlphaTest, GFX_bClipPlane, GFX_bFrontFace, GFX_bDepthWrite;
extern BOOL  GFX_bColorArray, GFX_bTruform, GFX_bClipping, GFX_bViewMatrix;
extern INDEX GFX_eCullFace, GFX_eDepthFunc, GFX_eBlendSrc, GFX_eBlendDst;
extern FLOAT GFX_fMinDepthRange, GFX_fMaxDepthRange;
extern BOOL  GFX_abTexture[GFX_MAXTEXUNITS];
extern INDEX GFX_iTexModulation[GFX_MAXTEXUNITS];
extern INDEX GFX_iActiveTexUnit;
extern FLOAT GFX_fLastL, GFX_fLastR, GFX_fLastT, GFX_fLastB, GFX_fLastN, GFX_fLastF;

/* ---- shared backend state ------------------------------------------- */
C3D_RenderTarget *CTR_pTarget    = NULL;
C3D_RenderTarget *CTR_pTargetBottom = NULL;   // Build 19 lane BAR
static unsigned CTR_uBottomPaintEpoch = 0;
static aptHookCookie CTR_BottomPaintAptCookie;
static bool CTR_bBottomPaintAptHook = false;

static unsigned CTR_BottomInvalidate(void)
{
  return __atomic_add_fetch(&CTR_uBottomPaintEpoch, 1u, __ATOMIC_RELAXED);
}

unsigned CTR_BottomPaintEpoch(void)
{
  return __atomic_load_n(&CTR_uBottomPaintEpoch, __ATOMIC_RELAXED);
}

static void CTR_BottomPaintAptHook(APT_HookType eHook, void *)
{
  if( eHook==APTHOOK_ONRESTORE || eHook==APTHOOK_ONWAKEUP) {
    CTR_BottomInvalidate();
  }
}

CTR_LoadCounts    CTR_gLoadCounts = { -1.0f, -1, 0, FALSE, 0, "" };
shaderProgram_s   CTR_ShaderProg;
DVLB_s           *CTR_pDvlb      = NULL;
int               CTR_iLocMVP    = -1;
int               CTR_iLocTexMtx = -1;
BOOL              CTR_bC3DInit   = FALSE;
BOOL              CTR_bInFrame   = FALSE;
BOOL              CTR_bOwnsGfx   = FALSE;
BOOL              CTR_bFirstFrame = TRUE;   // patch 10/F2 gate

// transfer flags: match the gfxInitDefault() framebuffer (RGBA8).
#define CTR_DISPLAY_TRANSFER_FLAGS \
  (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | \
   GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8) | \
   GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))

/* ---- frame management ------------------------------------------------ */
/* Build 7 note (patch 13, crash-analysis-build6.md): the Build 6 log
 * showed exactly 2 stale-ends per endframe, and the marker
 * choreography pinned them inside DoMenu: DoMenu unlocks the main
 * drawport and locks its own (same raster), then unlocks and relocks
 * the main one -- two extra raster 0->1 locks per engine frame, each
 * reaching CTR_BeginFrame via SetCurrentViewport. The engine's lock
 * model is refcounted and free (GL has no frame concept); treating
 * every lock as "begin a new frame" split each engine frame into
 * THREE citro3d frames (green fill / menu / mode-info text), each
 * presented separately -- Nate's fast green flicker. CTR_BeginFrame
 * is now IDEMPOTENT within an engine frame: a re-begin while a frame
 * is open only re-asserts the draw target and returns. The frame is
 * ended by SwapBuffers -> CTR_EndFrame, exactly like GL. The Build 5
 * GX budget below remains the queue safety net (an abandoned frame
 * can no longer fill the queue: submissions are capped per open
 * frame and force-cycled), and svcBreak death capture is unchanged.
 *
 * Build 6 note (patch 12, crash-analysis-build5.md): the pairing
 * failure behind Builds 3-5 was upstream of this file -- the main
 * window was never reopened for GAT_CTR, so the canvas viewport's
 * vp_hWnd was NULL and CViewPort::SwapBuffers() returned before
 * CTR_EndFrame could ever run. That is fixed at the source
 * (TryToSetDisplayMode). The Build 5 discipline below stays as a
 * safety net: with pairing healthy, the stale-end and budget paths
 * should never fire, and a "SAM3DS B6 stale-frame" line in a future
 * log is itself the next diagnosis. */
/* Build 5 frame discipline (crash-analysis-build4.md): Builds 3 AND 4
 * both died in libctru's gxCmdQueueAdd full-queue svcBreak guard. The
 * GX queue's entry counter (max 32) is reset ONLY by C3D_FrameBegin,
 * so the backend now enforces the invariant itself instead of trusting
 * engine call pairing:
 *  - CTR_BeginFrame is self-healing: a stale open frame is ended
 *    first, so the queue-clearing FrameBegin provably runs.
 *  - A submission budget force-cycles the frame long before 32 if
 *    submissions accumulate inside one open frame for any reason.
 *  - Markers/heartbeat make pairing observable in build6.log.        */
static INDEX CTR_ctGxSinceBegin = 0;   // our GX submissions since last begin
static INDEX CTR_ctFramesEnded  = 0;   // lifetime CTR_EndFrame count
/* SAM3DS B25 (patch 32): ENGINE endframes only -- incremented solely
 * in CTR_EndFrame (the SwapBuffers path). The GX-budget force-cycle
 * below also increments CTR_ctFramesEnded (it does end a citro3d
 * frame), which in B24 let budget resets masquerade as frame
 * completion to the watchdog: during the class-78 flood the budget
 * path kept the counter moving while no engine frame ever completed.
 * The B25 watchdog watches THIS counter; the budget path never
 * touches it. */
static INDEX CTR_ctEngineFramesEnded = 0;
#define CTR_GX_BUDGET 20               // healthy frame ~4; the guard is 32

/* SAM3DS B24 (patch 31, class 78): live GX queue depth. gxCmdQueue_s
 * (3ds/gpu/gx.h): entries ptr @+0, maxEntries u16 @+4, numEntries
 * u16 @+6. The citro3d context's queue is the FIRST member of
 * __C3D_Context -- measured on the shipped B23 ELF: C3D_FrameBegin
 * loads its queue pointer from a literal equal to __C3D_Context's
 * own address, i.e. offset 0. Read directly; a NULL entries pointer
 * (context not up yet) reads as -1/-1. Build 23's flood died when
 * this queue filled against a wedged GPU and gxCmdQueueAdd's
 * queue-full guard broke the process -- the depth is the gauge
 * that would have named the wedge while it was still recoverable
 * information. */
extern gxCmdQueue_s __C3D_Context;
static void CTR_GxQueueDepth( int *piNum, int *piMax)
{
  if( __C3D_Context.entries==NULL) { *piNum = -1; *piMax = -1; return; }
  *piNum = (int)__C3D_Context.numEntries;
  *piMax = (int)__C3D_Context.maxEntries;
}

/* SAM3DS B35 (patch 42, vblank falsifier spec section 1 field 3):
 * PENDING GX entries = numEntries - lastEntry (gx.h: numEntries
 * is advanced by submitting threads, lastEntry is "number of
 * commands completed by GX", advanced by GX completion handling
 * in gxqueue.c's runner). u16 subtraction handles the counters'
 * wrap. This is the drain quantity: entries submitted but not
 * yet completed. A plain struct read -- the sampler never calls
 * gxCmdQueueWait (spec section 2 prohibition). */
static void CTR_GxQueuePending( int *piPend, int *piMax)
{
  if( __C3D_Context.entries==NULL) { *piPend = -1; *piMax = -1; return; }
  *piPend = (int)(u16)(__C3D_Context.numEntries
                       - __C3D_Context.lastEntry);
  *piMax = (int)__C3D_Context.maxEntries;
}

/* SAM3DS B37 (patch 44, carried -- samplerchk-spec follow-through):
 * the frame count at the menu LOADTIMER mark (set in CTR_EndFrame's
 * bMenuMarked block below); -1 until the mark fires. */
static INDEX CTR_ctFramesAtMenuMark = -1;

/* SAM3DS B37: TRUE when the settled post-boot MENU window is open
 * for SAMPLERCHK's menu arm: menu mark passed, >= 300 frames ended
 * since it, and the GX queue empty at this poll. An ARMING
 * predicate only -- the readback's own settle gate
 * (Sam3DSShotQueueSettled in the witness execute) is unchanged and
 * still decides NOREAD. Defined here because CTR_GxQueuePending
 * and CTR_ctFramesEnded are file-static in this file. */
BOOL CTR_SamplerChkMenuWindow(void)
{
  if( CTR_ctFramesAtMenuMark<0) return FALSE;
  if( CTR_ctFramesEnded - CTR_ctFramesAtMenuMark < 300) return FALSE;
  int iPend, iMax;
  CTR_GxQueuePending( &iPend, &iMax);
  return iPend==0;
}

#if SAM3DS_WITNESS
/* SAM3DS B35 (patch 42, vblank falsifier): forward declaration --
 * the definition lives with the witness cell below; the stamp is
 * one volatile store into the cell's ulLastSubmitClass. */
void Sam3DSWitnessNoteSubmitClass( INDEX iClass);
#endif

/* SAM3DS B36 (patch 43, P1 item 3): lifetime booked submissions
 * -- the true submits counter. CTR_GxSubmit is the only funnel,
 * and after M4 uploads no longer book, so this counts exactly
 * the queue submissions it claims. */
static INDEX CTR_ctGxSinceBeginTotal = 0;
void CTR_GxSubmit( INDEX ctSubmissions, INDEX iClass)
{
  CTR_ctGxSinceBegin += ctSubmissions;
  CTR_ctGxSinceBeginTotal += ctSubmissions;
#if SAM3DS_WITNESS
  Sam3DSWitnessNoteSubmitClass( iClass);
#endif
}

/* Build 18 (patch 24, crash-analysis-build17.md): per-draw booking.
 * The Build 5 budget counted GX queue submissions, but
 * ctr_DrawElements never booked one -- a frame of several hundred
 * world draws raised gxsub by ~4 while appending ~100 command words
 * per draw to the 65,536-word citro3d command buffer, until
 * GPUCMD_AddInternal's guard (libctru gpu.c:28) panicked with the
 * buffer within 2 words of full. The draw count and the command
 * buffer's own offset are now first-class gauges: booked here,
 * enforced in CTR_GxBudgetCheck below, printed in the heartbeat. */
static INDEX CTR_ctDrawsTotal  = 0;   // lifetime ctr_DrawElements calls
static INDEX CTR_ctCmdSplits   = 0;   // lifetime C3D_FrameSplit releases
/* SAM3DS B36 (patch 43, P2): fence stamps -- draws and staged
 * bytes at the moment the current frame began, so a gx-budget
 * reset line can say how much work the frame had done when the
 * fence fired (draws-since-begin / staged-since-begin). Set in
 * CTR_OpenFrameFlags on every successful open. */
static INDEX CTR_ctDrawsAtBegin  = 0;
static INDEX CTR_slStagedAtBegin = 0;
/* SAM3DS B36 (patch 43, P1 item 1): the WAIT timer -- wall time
 * spent inside C3D_FrameBegin at frame opens, accumulated per
 * PHASE window. The untraced-bucket research's candidate 1 says
 * the missing frame time is a completion wait at exactly this
 * call; this prices it instead of inferring it. */
static u64   CTR_ullBeginWaitMsWin = 0;   // window accumulator
static INDEX CTR_ctBeginWaitsWin   = 0;   // opens in the window
/* SAM3DS B36 (patch 43, F4): the async-begin A/B arm state.
 * Arm 0 = SYNCDRAW (the shipped behaviour), arm 1 = NONBLOCK
 * with a bounded queue-wait fence before the begin (the
 * lifetime condition: the staging ring is only rewound after
 * the fence proves the previous frame's queue drained, which
 * is the double-buffer substitute the research demands --
 * rewind safety comes from the fence, not from a second ring).
 * Arms alternate every 900 engine begins; per-arm begin-wait
 * totals ride the PHASE2 line. NOT a default: the alternation
 * IS the experiment, and both arms' readings print. */
static INDEX CTR_iF4Arm = 0;              // 0 = SYNCDRAW, 1 = NONBLOCK+fence
static INDEX CTR_ctF4Begins = 0;          // SAM3DS B37: funnel begins on this arm
static u64   CTR_aullF4WaitMs[2] = { 0, 0 };
static INDEX CTR_actF4Begins[2]  = { 0, 0 };
#define CTR_F4_ARM_FRAMES 900
/* SAM3DS B37 (patch 44, E3): the funnel census. B36 counted arm
 * begins in CTR_OpenFrame, which the bottom-UI-first path
 * bypasses entirely (the engine begin then absorbs as a
 * re-begin), so arm 1 never engaged in 12,675 begins. The
 * counter + switch now live in CTR_OpenFrameFlags (the funnel
 * every successful begin passes through), keyed on the
 * funnel's own count. CTR_ctF4FunnelBegins counts every
 * successful funnel begin; CTR_actF4Path[] splits the same
 * begins by entry path so a future non-engagement is visible
 * on one PHASE2 line instead of one verdict. Invariant a
 * reader can check on any PHASE2 line:
 * f4beg == f4path[0]+f4path[1]+f4path[2]. */
static INDEX CTR_ctF4FunnelBegins = 0;
static INDEX CTR_actF4Path[3] = { 0, 0, 0 };  // 0=OpenFrame 1=bottom-UI 2=reopen
#define CTR_F4PATH_OPENFRAME 0
#define CTR_F4PATH_BOTTOMUI  1
#define CTR_F4PATH_REOPEN    2
// command-buffer fill snapshotted at CTR_EndFrame entry: C3D_FrameEnd
// clears the gpuCmdBuf* globals (GPUCMD_SetBuffer(NULL,0,0)), so the
// heartbeat -- printed after FrameEnd -- must read this snapshot of
// the frame that just ended, not the live (already zeroed) globals.
static u32   CTR_ulCmdBufAtEnd = 0;
static u32   CTR_ulCmdBufSizeAtEnd = 0;

void CTR_GxBookDraw(void)
{
  CTR_ctDrawsTotal++;
}

// internal: open a citro3d frame on the top target. On success the GX
// queue has been waited on and cleared by C3D_FrameBegin, and our
// submission counter restarts. bClear=FALSE skips the repaint clear
// (budget force-cycles must not erase the frame in progress).
// The engine draw-state cache must not survive a direct effect/TEV0 write.
extern void CTR_InvalidateDrawState(void);

static BOOL CTR_OpenFrameFlags( BOOL bClear, u8 uFlags, INDEX iF4Path)
{
  // SAM3DS B41 (patch 48): entry stamp -- BEGINFRAME (6) stamps
  // only on a SUCCESSFUL begin, so a park inside C3D_FrameBegin
  // (B40's first-begin park) left the cell sitting on the previous
  // occupant's stamp (UPLOAD). This stamp names the room.
  Sam3DSWitnessStamp( SAM3DS_WP_BEGINFRAME_IN);
  const u64 tmBeginT0 = osGetTime();   // SAM3DS B36 (P1): WAIT timer
  if( !C3D_FrameBegin( uFlags)) {
    // Build 19: the NONBLOCK recovery variant gets no retry -- a
    // FALSE there means "GPU busy", and retrying with SYNCDRAW
    // would re-enter the unbounded vblank wait the recovery exists
    // to escape. The frame stays closed; the next CTR_BeginFrame()
    // (engine viewport lock) re-opens it normally.
    if( uFlags & C3D_FRAME_NONBLOCK) return FALSE;
    // Build 4 step-0 fix (dump 21 symbolication, crash-analysis-build3
    // addendum): Build 3 died in gxCmdQueueAdd's full-queue svcBreak
    // guard because the GX queue (32 entries) is only cleared inside
    // C3D_FrameBegin -- and this function used to DISCARD its return
    // value. If citro3d still believes a frame is open it returns
    // FALSE, our CTR_bInFrame desyncs from citro3d's inFrame, the
    // queue never clears, and submissions accumulate until the guard
    // fires. Recover explicitly: force-end citro3d's frame and retry
    // once; only claim a frame when citro3d agrees there is one.
    CPrintF( TRANS("SAM3DS B21 beginframe-false: recovering via FrameEnd+retry\n"));
    C3D_FrameEnd( 0);
    if( !C3D_FrameBegin( C3D_FRAME_SYNCDRAW)) {
      CPrintF( TRANS("SAM3DS B21 beginframe-false: retry failed, frame not opened\n"));
      return FALSE;
    }
  }
  C3D_FrameDrawOn( CTR_pTarget);
  CTR_bInFrame = TRUE;
  Sam3DSWitnessStamp( SAM3DS_WP_BEGINFRAME);   // SAM3DS B31: witness
  CTR_ctGxSinceBegin = 0;
  // SAM3DS B36 (patch 43, P1/P2): book the begin's wait and the
  // at-begin snapshots the budget-reset fence stamps read.
  {
    const u64 ullWait = osGetTime() - tmBeginT0;
    CTR_ullBeginWaitMsWin += ullWait;
    CTR_ctBeginWaitsWin++;
    CTR_aullF4WaitMs[CTR_iF4Arm] += ullWait;
    CTR_actF4Begins[CTR_iF4Arm]++;
    /* SAM3DS B37 (patch 44, E3): the F4 arm counter + switch
     * live HERE, in the funnel -- B36 counted in CTR_OpenFrame,
     * which the bottom-UI-first path bypasses (the engine
     * begin absorbs as a re-begin), so arm 1 never engaged.
     * This block runs exactly once per successful begin: a
     * failed NONBLOCK open returns above before any booking,
     * the B21 in-funnel recovery falls through to this same
     * single booking, and absorbed re-begins never call the
     * funnel at all. The flip is taken AFTER the wait booking,
     * so begin #900's wait books to the arm that opened it.
     * The funnel does NOT choose flags: flag choice stays in
     * the callers (arm fence+NONBLOCK vs SYNCDRAW in
     * CTR_OpenFrame, the bottom-UI NONBLOCK poll, the reopen
     * NONBLOCK) -- only the counting moved. One keying change
     * vs B36, named: force-cycle opens (bClear=FALSE) now
     * count too, because the funnel's booking never gated on
     * bClear and the switch is keyed on the funnel count. */
    CTR_ctF4FunnelBegins++;
    CTR_actF4Path[iF4Path]++;
    CTR_ctF4Begins++;
    if( CTR_ctF4Begins>=CTR_F4_ARM_FRAMES) {
      CTR_ctF4Begins = 0;
      CTR_iF4Arm = 1 - CTR_iF4Arm;
      CPrintF( TRANS("SAM3DS B37 F4AB arm=%s (next 900 funnel begins) f4beg=%d f4path=%d,%d,%d\n"),
               CTR_iF4Arm ? "NONBLOCK+fence" : "SYNCDRAW",
               (int)CTR_ctF4FunnelBegins,
               (int)CTR_actF4Path[0], (int)CTR_actF4Path[1],
               (int)CTR_actF4Path[2]);
    }
  }
  CTR_ctDrawsAtBegin  = CTR_ctDrawsTotal;
  CTR_slStagedAtBegin = (INDEX)CTR_StageTotalStaged();
  // the previous frame's staged vertex data is submitted by now
  CTR_ResetStaging();
  if( bClear) {
    // The engine expects a fresh buffer each frame (it repaints what
    // it needs); clear to black + far depth. HW depth is inverted vs
    // GL: far == 0 (see renderer-design.md).
    C3D_RenderTargetClear( CTR_pTarget, C3D_CLEAR_ALL, 0x000000FFUL, 0);
    CTR_GxSubmit( 1, CTR_GXSUB_DRAW);
  }
  return TRUE;
}

/* SAM3DS B41 (patch 48): bounded queue-settle poll for the
 * first-begin gate below -- the tree's own C1a semantics (two
 * consecutive zero reads of CTR_GxQueuePending inside the
 * budget), but UNGATED: this is a game fix, not an instrument,
 * and must hold in a witness-off build too. */
static BOOL CTR_QueueSettledBounded( INDEX iBudgetMs)
{
  INDEX iWaited = 0;
  INDEX ctZeroReads = 0;
  for(;;) {
    int iPend, iMax;
    CTR_GxQueuePending( &iPend, &iMax);
    if( iPend==0) {
      ctZeroReads++;
      if( ctZeroReads>=2) return TRUE;
    } else {
      ctZeroReads = 0;
    }
    if( iWaited>=iBudgetMs) return FALSE;
    svcSleepThread( 10000000LL);   // 10 ms
    iWaited += 10;
  }
}

/* SAM3DS B42 (patch 49): PAY THE LOST COMPLETION COUNT.
 * Design: phase2/build42/gx-recovery-design.md (read it first).
 *
 * B41's hardware run proved the accounting itself is one short
 * (pend=1/32, 2,176 refusals, never healed). libctru's
 * gxCmdQueueInterrupt retires exactly ONE queue entry per counted
 * GSP event and has no other writer of lastEntry, so the only
 * way to restore the count without touching libctru's static
 * state is to cause one genuine counted event while the queue
 * still reads "running". The event must NOT be routed through the
 * queue: gxCmdQueueAdd on a running queue only bumps numEntries
 * (the entry is dispatched solely from the Interrupt/Run paths,
 * and Run returns at once when isRunning) -- so B35's park-probe
 * kick (Add+Run) could never have paid. gspSubmitGxCommand is the
 * lock-free multi-producer submit the queue itself uses; a 32-byte
 * type-0 DMA through it completes with a DMA event, which
 * gxCmdQueueInterrupt counts -> lastEntry==numEntries ->
 * isRunning=false -> onQueueFinish (inFrame false: a no-op) ->
 * the next WaitAndClear returns at once. A late original event
 * arriving afterwards is dropped by Interrupt's !isRunning
 * early return (never banked). Only runs while NO frame has
 * ever opened, the queue is exactly one short and fully
 * dispatched (cur==num), and the state has been stable 750 ms.
 * Returns TRUE if pend reached 0. */
static u32 *CTR_pHealDma = NULL;
static INDEX CTR_ctHealAttempts = 0;
static u64 CTR_tmHealLastMs = 0;

static BOOL CTR_GxPayLostCount(void)
{
  if( __C3D_Context.entries==NULL) return FALSE;
  if( CTR_ctHealAttempts>=3) return FALSE;
  const u64 tmNow = osGetTime();
  if( CTR_ctHealAttempts>0 && tmNow-CTR_tmHealLastMs<1000) return FALSE;
  int iPend, iMax;
  CTR_GxQueuePending( &iPend, &iMax);
  if( iPend!=1) return FALSE;
  /* stability: identical (cur,num,last) across 3 reads 250 ms apart */
  const u16 usNum = __C3D_Context.numEntries;
  const u16 usLast = __C3D_Context.lastEntry;
  const u16 usCur = __C3D_Context.curEntry;
  if( usCur!=usNum) return FALSE;      // an undispatched entry: not our shape
  for( INDEX i=0; i<3; i++) {
    svcSleepThread( 250000000LL);
    if( __C3D_Context.numEntries!=usNum || __C3D_Context.lastEntry!=usLast
        || __C3D_Context.curEntry!=usCur) return FALSE;
  }
  if( CTR_pHealDma==NULL) {
    CTR_pHealDma = (u32*)linearAlloc( 64);
    if( CTR_pHealDma==NULL) return FALSE;
    for( INDEX i=0; i<16; i++) CTR_pHealDma[i] = 0xB4200000u + (u32)i;
    GSPGPU_FlushDataCache( CTR_pHealDma, 64);
  }
  CTR_ctHealAttempts++;
  CTR_tmHealLastMs = osGetTime();
  /* the stuck entry: which command class lost its completion */
  const gxCmdEntry_s &eS = __C3D_Context.entries[usLast % __C3D_Context.maxEntries];
  CPrintF( TRANS("SAM3DS B42 HEAL attempt=%d stuck type=%d args=%08x,%08x,%08x,%08x cur=%d num=%d last=%d -- paying the count (direct DMA)\n"),
           (int)CTR_ctHealAttempts, (int)eS.type,
           (unsigned)eS.args[0], (unsigned)eS.args[1],
           (unsigned)eS.args[2], (unsigned)eS.args[3],
           (int)usCur, (int)usNum, (int)usLast);
  u32 aCmd[8];
  memset( aCmd, 0, sizeof(aCmd));
  aCmd[0] = 0x01000100u;                        // GX DMA (GX_RequestDma's word)
  aCmd[1] = (u32)&CTR_pHealDma[0];              // src (32 B)
  aCmd[2] = (u32)&CTR_pHealDma[8];              // dst (32 B)
  aCmd[3] = 32;
  const Result rc = gspSubmitGxCommand( aCmd);  // NOT the queue: see above
  INDEX iWaited = 0;
  int iPend1 = iPend;
  while( iWaited<250) {
    svcSleepThread( 5000000LL);
    iWaited += 5;
    CTR_GxQueuePending( &iPend1, &iMax);
    if( iPend1!=iPend) break;
  }
  CPrintF( TRANS("SAM3DS B42 HEAL result rc=%08x pend=%d->%d in %dms (%s)\n"),
           (unsigned)rc, iPend, iPend1, (int)iWaited,
           iPend1==0 ? "healed" : (iPend1==iPend ? "no-event" : "other"));
  return iPend1==0;
}

static BOOL CTR_OpenFrame( BOOL bClear)
{
  /* SAM3DS B41 (patch 48): THE FIRST-BEGIN GATE -- the B40
   * selector park, convicted in phase2/build41/source-audit.md; B42 adds the
   * lost-count payment (CTR_GxPayLostCount above).
   * B40's hardware run parked 444.8 s inside the session's FIRST
   * C3D_FrameBegin(SYNCDRAW): its C3Di_WaitAndClearQueue(-1) is
   * gxCmdQueueWait(-1), an unbounded wait that ends only when
   * libctru's completion counter (lastEntry) reaches numEntries
   * -- and one completion event lost under the init burst's
   * pressure (frontend census + the 77-texture TSFIX reload +
   * the colour probe's display transfers; M2, registry class
   * for the GX-queue completion loss) leaves it exactly one
   * short forever (sampler: gxpend pinned 1/32, vblanks
   * advancing, no begin ever completing). The arm-0 SYNCDRAW
   * path below is that unbounded wait, and begin #1 is the most
   * burst-exposed begin of the session. So: while no funnel
   * begin has succeeded yet, a clearing begin first polls the
   * queue bounded (250 ms). Settled -> the normal path (the
   * SYNCDRAW wait is then over a provably empty queue and
   * returns at once). Not settled -> print the pend count and
   * open NONBLOCK: WaitAndClearQueue(0) succeeds if arriving
   * completions healed the accounting, else the frame stays
   * closed (the B19 contract) and CTR_BeginFrame returns
   * WITHOUT entering the unbounded wait; every later begin
   * re-takes this gate while the funnel count is 0, so the
   * unbounded wait is unreachable until a begin has succeeded
   * on a settled queue. No queue surgery (gxCmdQueueStop/Clear
   * from here was considered and rejected: Clear svcBreaks on a
   * running queue, and Stop's teardown itself completes only
   * on a future completion event -- the thing that was lost).
   * Arm scheduling after the first successful begin is
   * untouched. */
  if( bClear && CTR_ctF4FunnelBegins==0
      && __C3D_Context.entries!=NULL) {
    if( !CTR_QueueSettledBounded( 250)
        && !(CTR_GxPayLostCount() && CTR_QueueSettledBounded( 250))) {
      int iPend, iMax;
      CTR_GxQueuePending( &iPend, &iMax);
      CPrintF( TRANS("SAM3DS B41 FIRSTBEGIN queue not settled pend=%d/%d after 250ms -- unbounded SYNCDRAW refused, opening NONBLOCK\n"),
               iPend, iMax);
      return CTR_OpenFrameFlags( bClear, C3D_FRAME_NONBLOCK,
                                 CTR_F4PATH_OPENFRAME);
    }
  }
  /* SAM3DS B36 (patch 43, F4) / B37 (patch 44, E3): arm
   * selection ONLY. Arm 1 first runs the bounded fence
   * (gxCmdQueueWait, 250 ms) -- the staging ring rewind
   * inside the begin is then lifetime-safe -- and opens
   * NONBLOCK. A failed NONBLOCK open leaves the frame
   * closed (the B19 recovery contract); the next engine
   * begin retries, and the arm's wait total shows what the
   * fence cost. Force-cycles (bClear=FALSE) stay SYNCDRAW:
   * they are mid-frame surgery, not the experiment's
   * subject. The arm COUNTER and SWITCH moved into
   * CTR_OpenFrameFlags in B37 (this function is bypassed
   * whenever the bottom UI opens the frame first); this
   * chooser only reads CTR_iF4Arm, which the funnel flips. */
  if( bClear && CTR_iF4Arm==1 && __C3D_Context.entries!=NULL) {
    gxCmdQueueWait( &__C3D_Context,
                    (s64)(SYSCLOCK_ARM11/1000) * 250);
    if( CTR_OpenFrameFlags( bClear, C3D_FRAME_NONBLOCK,
                            CTR_F4PATH_OPENFRAME)) {
      return TRUE;
    }
    // NONBLOCK refused even after the fence: fall through to
    // the SYNCDRAW open so the frame exists; the refusal is
    // priced in this arm's begin-wait total either way.
  }
  return CTR_OpenFrameFlags( bClear, C3D_FRAME_SYNCDRAW,
                             CTR_F4PATH_OPENFRAME);
}

/* Build 19 (convergence): NONBLOCK re-open for the ring-sync timeout
 * recovery ONLY (see Gfx_CTR.h). bClear=TRUE mirrors the old recovery
 * behaviour (CTR_BeginFrame's repaint clear). */
BOOL CTR_ReopenFrameNonBlock(void)
{
  if( !CTR_bC3DInit) return FALSE;
  if( CTR_bInFrame) return TRUE;
  if( CTR_OpenFrameFlags( TRUE, C3D_FRAME_NONBLOCK,
                          CTR_F4PATH_REOPEN)) return TRUE;
  CPrintF( TRANS("SAM3DS B21 RINGSYNC recovery: NONBLOCK begin failed -- frame left closed, next BeginFrame re-opens\n"));
  return FALSE;
}

static INDEX CTR_ctRebegins = 0;   // patch 13: re-begins absorbed by an open frame

/* SAM3DS B34 (patch 41 sections 1-3): the bounded bottom-UI
 * frame-open's counters. Written by CTR_BeginFrameForBottomUI
 * (beside the bottom-UI primitives below); read raw by the
 * witness sampler for every W31 line (fbtimo=/fbmaxwait=).
 * Defined here, in ungated engine territory ahead of both:
 * the fix must hold in a witness-off build too -- it is a game
 * fix, not an instrument. Plain volatile counters, the
 * sampler's usual benign-race discipline. */
static volatile INDEX CTR_ctBUIBeginTimeouts = 0;
static volatile INDEX CTR_iBUIBeginMaxWaitMs = 0;

void CTR_BeginFrame(void)
{
  if( !CTR_bC3DInit) return;
  if( CTR_bInFrame) {
    // Patch 13 (crash-analysis-build6.md): a re-begin while a frame is
    // open is NOT an abandoned frame -- it is the engine's refcounted
    // raster locking (DoMenu unlocks/relocks the same raster twice per
    // frame, each 0->1 lock lands here via SetCurrentViewport). GL has
    // no frame to break; the correct CTR semantics are to keep drawing
    // into the open frame. Re-assert the draw target (cheap, and keeps
    // us correct if a future caller changes targets) and return. The
    // Build 5 stale-end that used to live here presented the partial
    // frame immediately, splitting every engine frame into three
    // presents -- the Build 6 green flicker. Genuinely abandoned
    // frames are still bounded by the GX budget force-cycle below.
    CTR_ctRebegins++;
    C3D_FrameDrawOn( CTR_pTarget);
    return;
  }
  CTR_OpenFrame( TRUE);
  // Build 19 lane BAR, boot phase: the progress hook only covers level
  // loads; the boot stretch (archives mount) has no hook and no honest
  // fraction available at this seam. On the FIRST frame only, draw the
  // bottom bar label-only with an EMPTY bar ("archives" is the stage
  // in progress when gfx init completes). A real boot fraction needs
  // the group-file loop count in engine startup code -- convergence
  // item, see lane-bar-notes.md. CTR_bFirstFrame clears at the first
  // CTR_EndFrame, and BeginFrame is idempotent while a frame is open,
  // so this fires exactly once.
  // Build 19 lane BAR drew a label-only "archives" panel here on
  // the first frame. Build 21 (patch 28) removes it: by the time
  // any frame can open, the archives mounted long ago, so the
  // label was stale the moment it appeared. The select -> game
  // stretch is covered truthfully by the CTR_DrawBottomTransition
  // checkpoints (selector exit, SE_InitEngine, SeriousSam init),
  // each drawn at the moment its stage actually starts.
}

// Build 5 budget enforcement: called at the entry of every backend
// choke point that is about to submit GX work. If submissions since
// the last begin have reached the budget, force-cycle the frame
// (present what's drawn, open a fresh one WITHOUT the repaint clear)
// so the count restarts far below libctru's 32-entry panic guard.
/* SAM3DS B24 (patch 31, class 78): frame-completion watchdog.
 * B23's TFE flood: after the skip-drain at the camera-watch ->
 * gameplay transition, draws kept being submitted but no frame
 * completed again -- three RINGSYNC rewinds staged >=52 MB, zero
 * endframes, and the process died only when the GX queue filled.
 * The log named neither what the frame was waiting on nor how deep
 * the queue ran. This watchdog watches from the one place that
 * provably keeps running during such a flood (the budget check at
 * every draw/upload choke point).
 * SAM3DS B25 (patch 32): the B24 watchdog watched CTR_ctFramesEnded,
 * which the budget force-cycle also increments -- during B24's
 * terminal floods the budget resets kept that counter moving while
 * no ENGINE frame completed, and the one-shot latch logged no
 * episode close, so the terminal flood was never narrated (verdict
 * build24 section 3). The B25 watchdog watches the engine-only
 * counter, logs episode OPEN (full machine state + the frame-event
 * ring dump) and episode CLOSE, and carries the last stall in the
 * heartbeat. */
extern void Sam3DSWatchdogDescribe( char *pszBuf, int ctBuf);
/* SAM3DS B26 (patch 33): the describe hook was split in two (see
 * SeriousSam.cpp): Sam3DSWatchdogDescribe now carries only the
 * frontend predicate set, and this second hook carries the
 * computer/console states + the PAA trail, so the OPEN payload
 * prints as several short lines instead of one ~500-char line --
 * both B25 OPENs lost everything past ~305 chars to the log
 * writer's chunk loss, and the trail never reached the file. */
extern void Sam3DSWatchdogTrail( char *pszBuf, int ctBuf);
/* B26: PAA trail for the heartbeat's HB2 companion line (verdict
 * build25 section 9.1(a): the trail rides the line class that
 * provably survives -- the heartbeat -- not only the OPEN). */
extern void Sam3DSHeartbeatTrail( char *pszBuf, int ctBuf);
/* SAM3DS B34 (patch 41 section 6): raw PAA-chain reads for the
 * witness sampler (chain dispatch index + last dispatched action);
 * a chain advance counts as live= movement. */
extern void Sam3DSChainState( INDEX *piChain, INDEX *piLastPAA);

/* SAM3DS B25 (patch 32, class 78 round 2): frame-event ring. The
 * last 48 backend frame events with ms timestamps; dumped by the
 * watchdog when a stall episode opens. An event records a
 * COMPLETION or a SUBMISSION milestone; the dump names the most
 * recent completion kind and its age, which is the fact B24's
 * silent tails never carried. */
struct CTRFrameEvent {
  u64   tmMs;      // osGetTime() at the event
  INDEX iKind;     // CTR_FEVT_*
  INDEX iA, iB;
};
#define CTR_FEVT_RING 48
static CTRFrameEvent CTR_aFrameEvents[CTR_FEVT_RING];
static INDEX CTR_iFrameEventNext = 0;   // next write slot (ring)
static INDEX CTR_ctFrameEvents = 0;     // lifetime events noted

void CTR_FrameEventNote( INDEX iKind, INDEX iA, INDEX iB)
{
  CTRFrameEvent &ev = CTR_aFrameEvents[CTR_iFrameEventNext];
  ev.tmMs = osGetTime();
  ev.iKind = iKind;
  ev.iA = iA;
  ev.iB = iB;
  CTR_iFrameEventNext = (CTR_iFrameEventNext+1) % CTR_FEVT_RING;
  CTR_ctFrameEvents++;
}

static const char *CTR_FEVTName( INDEX iKind)
{
  switch( iKind) {
    case CTR_FEVT_ENDFRAME:    return "ENDFRAME";
    case CTR_FEVT_BUDGETCYCLE: return "BUDGETCYCLE";
    case CTR_FEVT_FRAMESPLIT:  return "FRAMESPLIT";
    case CTR_FEVT_RINGREWIND:  return "RINGREWIND";
    case CTR_FEVT_STAGEFENCE:  return "STAGEFENCE";
    default:                   return "?";
  }
}

/* SAM3DS B26 (patch 33, class 78 round 3): render sub-state trace.
 * Storage for the census declared in Gfx_CTR.h. A shallow stack
 * (the nesting is TICK > VIEW > SCENE > {SHADOW, WALK, MIRROR >
 * SCENE...} -- depth 8 is generous; overflow pushes are dropped,
 * never fatal). Pop tolerates a mismatched state id (it still
 * closes the current state) so an unbalanced site degrades the
 * trace instead of corrupting it. All times are osGetTime() ms. */
static INDEX CTR_iTraceCur = 0;                 // 0 = no state open
static INDEX CTR_aiTraceStack[8];
static INDEX CTR_iTraceDepth = 0;
static u64   CTR_tmTraceCurEnter = 0;           // when CTR_iTraceCur opened
static INDEX CTR_actTraceEnter[CTR_TRACE_NSTATES+1];
static INDEX CTR_actTraceExit[CTR_TRACE_NSTATES+1];
static INDEX CTR_aiTraceMaxDwellMs[CTR_TRACE_NSTATES+1];
/* SAM3DS B28 (patch 35, Item 4): per-state TOTAL dwell (ms),
 * credited at pop with the same exclusive top-of-stack intervals
 * the max-dwell uses (a state's total excludes its children's
 * intervals -- the parent's clock restarts when the child pops).
 * Nate's B27-run read was "crazyy slow... running off cpu and 1
 * core if i had to guess"; the B26 trace only surfaced dwell in
 * stall snapshots, so healthy-but-slow play was never priced.
 * These totals are consumed (and zeroed) by the PHASE summary in
 * CTR_EndFrame, on the heartbeat cadence. */
static u64   CTR_aullTraceTotalMs[CTR_TRACE_NSTATES+1];

void CTR_TracePush( INDEX iState)
{
  if( iState<1 || iState>CTR_TRACE_NSTATES) return;
  /* SAM3DS B36 (patch 43, P1 / walk research W8): credit-on-push.
   * Through B35 an interval was credited only at Pop; a state
   * entered and then displaced by a Push without an intervening
   * Pop lost its whole dwell to the untraced bucket (the bucket
   * the frametime audit priced at 86% of the frame). Push now
   * credits the OUTGOING state's open interval to its totals
   * (totals + max-dwell, not its exit count -- the matching Pop,
   * if it ever comes, still owns the exit) and restarts the
   * clock, so Push/Pop account identically. */
  if( CTR_iTraceCur>=1 && CTR_iTraceCur<=CTR_TRACE_NSTATES) {
    const INDEX iDwellOut = (INDEX)(osGetTime() - CTR_tmTraceCurEnter);
    if( iDwellOut > CTR_aiTraceMaxDwellMs[CTR_iTraceCur]) {
      CTR_aiTraceMaxDwellMs[CTR_iTraceCur] = iDwellOut;
    }
    if( iDwellOut>0) CTR_aullTraceTotalMs[CTR_iTraceCur] += (u64)iDwellOut;
  }
  CTR_actTraceEnter[iState]++;
  if( CTR_iTraceDepth < 8) {
    CTR_aiTraceStack[CTR_iTraceDepth++] = CTR_iTraceCur;
  }
  CTR_iTraceCur = iState;
  CTR_tmTraceCurEnter = osGetTime();
}

void CTR_TracePop( INDEX iState)
{
  if( CTR_iTraceCur>=1 && CTR_iTraceCur<=CTR_TRACE_NSTATES) {
    const INDEX iDwell = (INDEX)(osGetTime() - CTR_tmTraceCurEnter);
    if( iDwell > CTR_aiTraceMaxDwellMs[CTR_iTraceCur]) {
      CTR_aiTraceMaxDwellMs[CTR_iTraceCur] = iDwell;
    }
    if( iDwell>0) CTR_aullTraceTotalMs[CTR_iTraceCur] += (u64)iDwell;  // B28
    CTR_actTraceExit[CTR_iTraceCur]++;
  }
  (void)iState;   // mismatch-tolerant by design (see block comment)
  CTR_iTraceCur = (CTR_iTraceDepth>0)
                  ? CTR_aiTraceStack[--CTR_iTraceDepth] : 0;
  CTR_tmTraceCurEnter = osGetTime();
}

void CTR_TraceDescribe( char *pszBuf, int ctBuf, BOOL bFull)
{
  if( pszBuf==NULL || ctBuf<=0) return;
  const INDEX iAge = (CTR_iTraceCur!=0)
    ? (INDEX)(osGetTime() - CTR_tmTraceCurEnter) : 0;
  INDEX iOpen = 0;
  for( INDEX i=1; i<=CTR_TRACE_NSTATES; i++) {
    iOpen += CTR_actTraceEnter[i] - CTR_actTraceExit[i];
  }
  if( bFull) {
    snprintf( pszBuf, ctBuf,
      "cur=%d age=%dms open=%d ent=%d,%d,%d,%d,%d,%d,%d "
      "maxms=%d,%d,%d,%d,%d,%d,%d",
      (int)CTR_iTraceCur, (int)iAge, (int)iOpen,
      (int)CTR_actTraceEnter[1], (int)CTR_actTraceEnter[2],
      (int)CTR_actTraceEnter[3], (int)CTR_actTraceEnter[4],
      (int)CTR_actTraceEnter[5], (int)CTR_actTraceEnter[6],
      (int)CTR_actTraceEnter[7],
      (int)CTR_aiTraceMaxDwellMs[1], (int)CTR_aiTraceMaxDwellMs[2],
      (int)CTR_aiTraceMaxDwellMs[3], (int)CTR_aiTraceMaxDwellMs[4],
      (int)CTR_aiTraceMaxDwellMs[5], (int)CTR_aiTraceMaxDwellMs[6],
      (int)CTR_aiTraceMaxDwellMs[7]);
  } else {
    snprintf( pszBuf, ctBuf,
      "cur=%d age=%dms open=%d ent=%d,%d,%d,%d,%d,%d,%d",
      (int)CTR_iTraceCur, (int)iAge, (int)iOpen,
      (int)CTR_actTraceEnter[1], (int)CTR_actTraceEnter[2],
      (int)CTR_actTraceEnter[3], (int)CTR_actTraceEnter[4],
      (int)CTR_actTraceEnter[5], (int)CTR_actTraceEnter[6],
      (int)CTR_actTraceEnter[7]);
  }
}

/* ================================================================== */
/* SAM3DS B31 (patch 38, class 78): THE WITNESS.                     */
/*                                                                    */
/* Spec: phase2/flood-reproduction3.md section 5; wire protocol:      */
/* programme-support/witness-protocol.md. Full design record:         */
/* phase2/patches/38-build31.md. The short version:                   */
/*                                                                    */
/* - The CELL below is stamped by engine code with plain volatile     */
/*   stores + a sequence bump (Sam3DSWitnessStamp): no locks, no      */
/*   formatting, no I/O on the hot path -- a few stores and one       */
/*   svcGetSystemTick per stamp. Two waypoint layers (engine frame    */
/*   loop + submission choke points, Witness_CTR.h) plus a 32-entry   */
/*   transition ring, so the parked sub-state AND the road into it    */
/*   are both recoverable.                                            */
/* - The SAMPLER is a dedicated thread on core 2 (fallback core 1),   */
/*   created in InitDriver_CTR and joined in EndDriver_CTR. It is     */
/*   NOT the PREP worker: Sam3DSTexPrepStop joins PREP at every load- */
/*   window entry, and the witness must span loads as well as the     */
/*   cinematic/gameplay the flood lives in (patch 38 section 2). Its  */
/*   survival argument is PREP's: B29 proved a core-2 thread keeps    */
/*   running, queue drained and idle, straight through a flood --     */
/*   the park is a main-thread (core 0) busy-wait and never touches   */
/*   this thread. Nothing in the load path joins it; the only join    */
/*   is driver teardown on a voluntary exit.                          */
/* - Every 250 ms the sampler reads the cell and emits lines through  */
/*   its OWN channels: a private FILE* flushed per line               */
/*   (build31-witness.log beside the engine log) and -- primary --    */
/*   a live UDP stream (SAM3DS_WITNESS_NET): each line is one         */
/*   datagram, fire-and-forget on a non-blocking socket, so the       */
/*   last records are already on the PC before any tail can be lost.  */
/*   Both channels carry identical lines, tag-first ("SAM/31 ..."),   */
/*   with the same stamp sequence numbers for cross-checking.         */
/* - Emission policy: while the engine layer is flowing, one         */
/*   heartbeat line every 20 samples (5 s). Once the newest ENGINE    */
/*   waypoint is >=1 s old (a park, or a very slow frame), a line     */
/*   every sample (250 ms). When that dwell crosses 2 s, the sampler  */
/*   dumps the 32-entry transition ring once per episode (re-armed    */
/*   when the engine layer is seen fresh again -- B33; B31/B32 keyed  */
/*   the re-arm on the cell's engframes field, which backend stamps   */
/*   creep during loads: see the sampler's liveness-edge comment).    */
/*                                                                    */
/* SAM3DS B32 (patch 39) -- what this build adds, and why: B31's      */
/* hardware run narrated the terminal park to SWAP_RET and stopped:   */
/* the park is in the CALLER segment (SubMain, between DoGame's       */
/* return and its next entry), which B31 stamped at neither end       */
/* (verdict-build31 s.7). B32 stamps the segment's four internal      */
/* boundaries (LOOP_HEAD / PACING / PUMP_DONE / INPUT_DONE,           */
/* Witness_CTR.h) -- same cell, same ring, same sampler, same          */
/* channels; the caller stamps also feed the engine-layer fields      */
/* (see Sam3DSWitnessStamp). And Sam3DSWitnessPrintf (below) gives    */
/* engine code a locked emit on these channels -- its first user is   */
/* the B24 PAA step trace in the Player flavours, whose buffered      */
/* CPrintF channel and drain-conditional arming produced zero lines   */
/* in B31. No behaviour anywhere changes: stamps are stores, the      */
/* sampler still only reads the cell, and the external emit fires     */
/* only at marker dispatches (a handful per session).                 */
/*                                                                      */
/* SAM3DS B33 (patch 40) -- what this build adds, and why: B32's        */
/* hardware run convicted the witness itself twice over                 */
/* (verdict-build32.md). (1) The 9-minute menu->NewGame load            */
/* stamped nothing at engine layer and read as CRASHED for its          */
/* whole length: the sampler now ALSO reads raw engine memory           */
/* every sample (the backend counters + CTR_gLoadCounts, none of        */
/* which pass through the stamp path) and emits a W31LIVE line          */
/* carrying them plus an in-band live= discriminator (FLOW /            */
/* LOAD / MOVE / STILL), and the load itself is covered: a              */
/* LOADING_HOOK waypoint, W31LOAD brackets at the three                 */
/* synchronous session starts, and a witness mirror of every            */
/* LOADTIMER/LOADSTATE phase mark. (2) The run's terminal park          */
/* indicted the one unstamped stretch left, PUMP_DONE ->                */
/* INPUT_DONE: it now carries per-occupant stamps (waypoints            */
/* 17-21, Witness_CTR.h). (3) The screenshot sender was perfect         */
/* and the wire drowned anyway -- the false park re-armed a             */
/* 140-chunk full-res frame ~1/s for 9 minutes (the re-arm keyed        */
/* on the cell's backend-contaminated engframes field): park            */
/* frames are now one per EPISODE (re-arm keys on engine-layer          */
/* recovery only), chunk bursts are paced, and W31SHOTSTAT              */
/* counts req/sent/dropped. The ring dump's identical re-arm            */
/* defect is fixed the same way.                                        */
/*                                                                      */
/* SAM3DS B34 (patch 41) -- three changes, one purpose each. (1) THE    */
/* FIX: B33's verdict convicted TouchKB_Frame -- the terminal park      */
/* died inside the bottom UI's SYNCDRAW frame-open (registry class      */
/* 80). The open is now bounded (CTR_BeginFrameForBottomUI, beside      */
/* the bottom-UI primitives below): fbtimo=/fbmaxwait= ride every       */
/* W31 line. (2) AUTO-DISCOVERY: the sampler binds the witness          */
/* socket and adopts the app's W2BEACON source as the unicast           */
/* target (W31DISC lines; disc= on every W31) -- zero config in         */
/* the normal path, witness.cfg demoted to an optional override;        */
/* chunk pacing is 1 ms adopted / 4 ms broadcast per the frame          */
/* diagnosis. (3) The PAA chain's dispatch index joins the              */
/* heartbeat's movement test and rides W31LIVE as chain=/paa= (the      */
/* clean half of verdict-build33 item 5; the tenure-recency half        */
/* was rejected -- patch 41 section 6). The PREP lane is closed in      */
/* the same build (TexPrep_CTR.h).                                      */
/* ================================================================== */
#if SAM3DS_WITNESS

#include <stdarg.h>   // SAM3DS B32: Sam3DSWitnessPrintf's va_list

#define SAM3DS_WITNESS_RING 32
#define SAM3DS_WITNESS_TAG  "SAM/" SAM3DS_STR(SAM3DS_BUILD_NUMBER)

struct Sam3DSWitnessRingEntry {
  volatile ULONG ulSeq;       // stamp sequence that wrote this entry
  volatile INDEX iWaypoint;   // SAM3DS_WP_*
  volatile u64   tmMs;        // osGetTime() at the stamp
  volatile INDEX iEngFrames;  // engine endframes at the stamp
  volatile INDEX iDraws;      // lifetime draws at the stamp
};

struct Sam3DSWitnessCell {
  volatile ULONG ulSeq;       // bumped LAST on every stamp
  volatile INDEX iWaypoint;   // newest stamp, any layer
  volatile u64   tmMs;        // osGetTime() of the newest stamp
  volatile INDEX iEngWaypoint;// newest ENGINE-layer stamp (WP 1..5)
  volatile u64   tmEngMs;     // osGetTime() of the newest engine stamp
  volatile INDEX iEngFrames;  // CTR_ctEngineFramesEnded at stamp
  volatile INDEX iFrames;     // CTR_ctFramesEnded at stamp
  volatile INDEX iDraws;      // CTR_ctDrawsTotal at stamp
  volatile INDEX iGxSub;      // CTR_ctGxSinceBegin at stamp
  volatile INDEX iStaged;     // CTR_StageTotalStaged() at stamp
  volatile INDEX iRingOff;    // CTR_StageOffsetNow() at stamp
  volatile INDEX iTraceCur;   // WDTRACE current state at stamp
  volatile INDEX iRingHead;   // next transition-ring write slot
  Sam3DSWitnessRingEntry aRing[SAM3DS_WITNESS_RING];
  /* SAM3DS B35 (patch 42, vblank falsifier spec section 1 field
   * 4): class of the most recent GX submission (CTR_GXSUB_*),
   * stamped inside CTR_GxSubmit via Sam3DSWitnessNoteSubmitClass
   * -- one volatile store per submission, written at submit time
   * so it predates any park it describes. 0 = none yet ("-"). */
  volatile ULONG ulLastSubmitClass;
  /* SAM3DS B35 (patch 42, intick falsifier spec section 3.3):
   * the in-tick ledger. iTkWaypoint / tmTkMs are updated by
   * Sam3DSWitnessStamp itself for waypoints 23-30 (the sampler
   * ages tkwp= from tmTkMs); the cumulative fields are folded
   * at TK_EXIT by Sam3DSWitnessTickEnd from the witness-owned
   * working registers. All plain volatile stores. */
  volatile INDEX iTkWaypoint;  // newest TK sub-stamp (23..30)
  volatile u64   tmTkMs;       // osGetTime() of that stamp
  volatile u64   ulTkMs;       // cumulative ms inside ticks
  volatile INDEX iTkUpBinds;   // first-use in-tick binds
  volatile u64   ulTkUpBytes;  // bytes those binds uploaded
  volatile u64   ulTkUpMs;     // ms inside first-use uploads
  volatile u64   ulTkRdBytes;  // bytes read via in-tick Read_t
  volatile u64   ulTkRdMs;     // ms inside in-tick Read_t
  volatile INDEX iTkEntThink;  // first thinks inside ticks
  volatile u64   ulTkMaxMs;    // longest single tick this run
  volatile INDEX iTkMaxWp;     // that tick's last sub-stamp
};
static Sam3DSWitnessCell Sam3DS_gWitness;

/* SAM3DS B35 (patch 42, intick spec section 3): the tick working
 * registers + the in-tick flag. Declared here, above the stamp
 * function, because Sam3DSWitnessStamp records the newest TK
 * sub-stamp into Sam3DS_tkLastWp while a tick is open; the
 * ledger functions themselves live below the load brackets. */
static volatile BOOL Sam3DS_gTkInTick = FALSE;
static u64   Sam3DS_tkTmStart = 0;
static INDEX Sam3DS_tkChainAtEnt = -1;
static INDEX Sam3DS_tkLastWp = 0;      // newest TK sub-stamp this tick
static INDEX Sam3DS_dUpBinds = 0;
static u64   Sam3DS_dUpBytes = 0;
static u64   Sam3DS_dUpMs = 0;
static u64   Sam3DS_dRdBytes = 0;
static u64   Sam3DS_dRdMs = 0;
static u64   Sam3DS_dRdMaxMs = 0;
static u64   Sam3DS_dRdMaxBytes = 0;
static unsigned Sam3DS_dTinyResidentReads = 0;
static void *volatile Sam3DS_pTkOwner = nullptr;
static INDEX Sam3DS_dEntThink = 0;
static INDEX Sam3DS_dPaa = 0;
static BOOL  Sam3DS_bTkSndDone = FALSE;
/* SAM3DS B37 (E1): per-tick deltas for the world span. Span
 * registers come in open/accumulated pairs: a Begin note stamps
 * the waypoint and opens the span (first opener wins -- the
 * sites are not re-entrant, the guard is defensive); an End
 * note folds osGetTime()-open into the accumulator. All zeroed
 * by Sam3DSWitnessTickBegin, folded into the W31TK line (not
 * the cell) by Sam3DSWitnessTickEnd. */
static u64   Sam3DS_tkTmNet = 0;       // osGetTime at TK_NET
static u64   Sam3DS_tkTmWorld = 0;     // osGetTime at TK_WORLD
static INDEX Sam3DS_dIter = 0;         // ProcessGameTick calls
static INDEX Sam3DS_dThkAll = 0;       // ALL think dispatches
static INDEX Sam3DS_dEvn = 0;          // events dispatched
static u64   Sam3DS_dStreamMs = 0;
static u64   Sam3DS_tmStreamOpen = 0;
static u64   Sam3DS_dThinkMs = 0;
static u64   Sam3DS_tmThinkOpen = 0;
static u64   Sam3DS_dPredMs = 0;
static u64   Sam3DS_tmPredOpen = 0;
static FLOAT Sam3DS_tkStreamTmBase = 0; // ses_tmLastProcessedTick at TK_NET
static FLOAT Sam3DS_tkStreamTmEnd = 0;  // ses_tmLastProcessedTick at TK_WORLD

#if SAM_SUBMIT_SAMPLE_MODE
static unsigned samSubmitRequests=0,samSubmitRecorded=0;
static unsigned samBudgetSeen[2]={0,0},samBudgetFull[2]={0,0};
static INDEX samSubmitPrevDraws=0;
static unsigned long long samSubmitPrevBytes=0,samSubmitPrevTick=0;
static inline bool SamSubmitCohort(unsigned frame) {
  const unsigned phase=(frame/24u)%4u;
  return phase==1||phase==2;
}
struct SamSubmitABSample {
  unsigned frame,draws,words,asked,kept;
  unsigned long long bytes,ticks;
};
static SamSubmitABSample samSubmitSamples[12];
static unsigned samCtSubmitSamples=0;
static void SamSubmitBenchmarkEnd(unsigned words) {
  const unsigned long long now=svcGetSystemTick();
  const unsigned long long bytes=CTR_StageTotalStaged();
  const unsigned frame=(unsigned)CTR_ctEngineFramesEnded;
  const SamSubmitABSample s={frame,
    (unsigned)CTR_ctDrawsTotal-(unsigned)samSubmitPrevDraws,
    words,samSubmitRequests,samSubmitRecorded,bytes-samSubmitPrevBytes,
    now-samSubmitPrevTick};
  const bool hadPrev=samSubmitPrevTick!=0;
  samSubmitPrevTick=now;
  samSubmitPrevDraws=CTR_ctDrawsTotal;
  samSubmitPrevBytes=bytes;
  samSubmitRequests=samSubmitRecorded=0;
  if(!hadPrev||s.draws==0||frame>=5800u) return;
  samSubmitSamples[samCtSubmitSamples++]=s;
  if(samCtSubmitSamples!=12) return;
  char line[900];
  int n=0;
  for(unsigned i=0;i<samCtSubmitSamples;++i) {
    const SamSubmitABSample &q=samSubmitSamples[i];
    if(n>=800) break;
    n+=snprintf(line+n,sizeof(line)-n,"%u,%u,%u,%llu,%u,%u,%u,%llu;",
      q.frame,(unsigned)SamSubmitCohort(q.frame),q.draws,q.bytes,q.words,
      q.asked,q.kept,q.ticks);
  }
  CPrintF("SAM3DS SUBMITAB %s budgets=%u/%u/%u/%u\n",line,
          samBudgetSeen[0],samBudgetFull[0],samBudgetSeen[1],samBudgetFull[1]);
  samCtSubmitSamples=0;
}
#endif

void Sam3DSWitnessStamp( INDEX iWaypoint)
{
  Sam3DSWitnessCell &c = Sam3DS_gWitness;
  // SUBMIT is emitted after ctr_DrawElements books its raw draw counter.
  // Only collapse repeats of the SAME waypoint within the SAME engine
  // frame. All transitions and every 16th draw still update the complete
  // cell/ring. The watchdog's engine stamps, raw draw/staging counts and
  // fence/upload/loader/tick stamps remain unchanged.
  if(iWaypoint==SAM3DS_WP_SUBMIT) {
#if SAM_SUBMIT_SAMPLE_MODE
    ++samSubmitRequests;
    const bool sample=SamSubmitCohort((unsigned)CTR_ctEngineFramesEnded);
#else
    const bool sample=true;
#endif
    if(sample && c.iWaypoint==SAM3DS_WP_SUBMIT &&
       c.iEngFrames==CTR_ctEngineFramesEnded &&
       (((unsigned)CTR_ctDrawsTotal)&15u)!=0u) return;
#if SAM_SUBMIT_SAMPLE_MODE
    ++samSubmitRecorded;
#endif
  }

  // ONE clock for the whole witness: osGetTime() ms -- the same
  // clock the FEVT ring, the heartbeat and the watchdog already
  // use, so witness times cross-reference build31.log directly and
  // every dwell is a difference of like quantities. (The first
  // gate run stamped svcGetSystemTick() instead: in Azahar the
  // tick clock and osGetTime have different epochs, and every
  // dwell came out as a garbage constant. On hardware the two
  // happen to share an epoch, which is exactly the kind of luck
  // a witness must not depend on.)
  const u64 tmMs = osGetTime();
  c.iWaypoint = iWaypoint;
  c.tmMs = tmMs;
  // Engine layer = the DoGame frame skeleton (1..5) PLUS the
  // caller-segment stamps (13..16, SAM3DS B32) PLUS the
  // housekeeping stamps (17..21, SAM3DS B33): the caller and
  // housekeeping stamps are main-loop stamps between SWAP_RET and
  // the next FRAME_BEGIN, and engwp/engdwell must advance to
  // them -- a park inside the caller segment has to narrate the
  // occupant's name, not sit on a stale SWAP_RET (verdict-build31
  // s.7) or a stale PUMP_DONE (verdict-build32 s.2 episode 4).
  // LOADING_HOOK (22) is deliberately NOT engine layer: see its
  // comment in Witness_CTR.h.
  if( (iWaypoint>=SAM3DS_WP_FRAME_BEGIN && iWaypoint<=SAM3DS_WP_SWAP_RET)
      || (iWaypoint>=SAM3DS_WP_LOOP_HEAD && iWaypoint<=SAM3DS_WP_HK_TOUCHKB)) {
    c.iEngWaypoint = iWaypoint;
    c.tmEngMs = tmMs;
  }
  // SAM3DS B35 (patch 42, intick spec section 3.3): the TK family
  // (23-30) additionally records itself in the dedicated TK
  // fields, so the sampler's tkwp=/tkms= read the newest tick
  // sub-stamp without touching the engine layer above.
  if( iWaypoint>=SAM3DS_WP_TK_ENT && iWaypoint<=SAM3DS_WP_TK_PRED) {
    c.iTkWaypoint = iWaypoint;
    c.tmTkMs = tmMs;
    // the release line's last= is the working registers' own
    // record (spec section 4); TK_ENT/TK_EXIT bracket the flag
    // (Begin sets it after the ENT stamp, End clears it before
    // the EXIT stamp), so only the interior stamps land here.
    if( Sam3DS_gTkInTick) {
      Sam3DS_tkLastWp = iWaypoint;
      // SAM3DS B37 (E1): world-span endpoints for the W31TK
      // ratios (sstr=/sthk=/sprd= are read against wspan=, the
      // [TK_NET -> TK_WORLD] span, not the whole tick).
      if( iWaypoint==SAM3DS_WP_TK_NET)   Sam3DS_tkTmNet   = tmMs;
      if( iWaypoint==SAM3DS_WP_TK_WORLD) Sam3DS_tkTmWorld = tmMs;
    }
  }
  c.iEngFrames = CTR_ctEngineFramesEnded;
  c.iFrames = CTR_ctFramesEnded;
  c.iDraws = CTR_ctDrawsTotal;
  c.iGxSub = CTR_ctGxSinceBegin;
  c.iStaged = (INDEX)CTR_StageTotalStaged();
  c.iRingOff = (INDEX)CTR_StageOffsetNow();
  c.iTraceCur = CTR_iTraceCur;
  Sam3DSWitnessRingEntry &e = c.aRing[c.iRingHead];
  e.iWaypoint = iWaypoint;
  e.tmMs = tmMs;
  e.iEngFrames = CTR_ctEngineFramesEnded;
  e.iDraws = CTR_ctDrawsTotal;
  e.ulSeq = c.ulSeq+1;
  c.iRingHead = (c.iRingHead+1) % SAM3DS_WITNESS_RING;
  __sync_synchronize();
  c.ulSeq++;
}

static const char *Sam3DSWitnessWPName( INDEX iWaypoint)
{
  switch( iWaypoint) {
    case SAM3DS_WP_FRAME_BEGIN:  return "FRAME_BEGIN";
    case SAM3DS_WP_RENDER_START: return "RENDER_START";
    case SAM3DS_WP_RENDER_END:   return "RENDER_END";
    case SAM3DS_WP_SWAP_CALL:    return "SWAP_CALL";
    case SAM3DS_WP_SWAP_RET:     return "SWAP_RET";
    case SAM3DS_WP_BEGINFRAME:   return "BEGINFRAME";
    case SAM3DS_WP_SUBMIT:       return "SUBMIT";
    case SAM3DS_WP_UPLOAD:       return "UPLOAD";
    case SAM3DS_WP_REWIND:       return "REWIND";
    case SAM3DS_WP_FENCE_IN:     return "FENCE_IN";
    case SAM3DS_WP_FENCE_OUT:    return "FENCE_OUT";
    case SAM3DS_WP_ENDFRAME:     return "ENDFRAME";
    case SAM3DS_WP_LOOP_HEAD:    return "LOOP_HEAD";
    case SAM3DS_WP_PACING:       return "PACING";
    case SAM3DS_WP_PUMP_DONE:    return "PUMP_DONE";
    case SAM3DS_WP_INPUT_DONE:   return "INPUT_DONE";
    case SAM3DS_WP_HK_CURSOR:    return "HK_CURSOR";
    case SAM3DS_WP_HK_ADDON:      return "HK_ADDON";
    case SAM3DS_WP_HK_INPUTSTATE: return "HK_INPUTSTATE";
    case SAM3DS_WP_HK_MENUGATE:   return "HK_MENUGATE";
    case SAM3DS_WP_HK_TOUCHKB:   return "HK_TOUCHKB";
    case SAM3DS_WP_LOADING_HOOK: return "LOADING_HOOK";
    case SAM3DS_WP_TK_ENT:    return "TK_ENT";
    case SAM3DS_WP_TK_EXIT:   return "TK_EXIT";
    case SAM3DS_WP_TK_NET:    return "TK_NET";
    case SAM3DS_WP_TK_PAA:    return "TK_PAA";
    case SAM3DS_WP_TK_UPLOAD: return "TK_UPLOAD";
    case SAM3DS_WP_TK_READ:   return "TK_READ";
    case SAM3DS_WP_TK_WORLD:  return "TK_WORLD";
    case SAM3DS_WP_TK_SND:    return "TK_SND";
    case SAM3DS_WP_TK_STREAM: return "TK_STREAM";
    case SAM3DS_WP_TK_THINK:  return "TK_THINK";
    case SAM3DS_WP_TK_PRED:   return "TK_PRED";
    case SAM3DS_WP_BEGINFRAME_IN: return "BEGINFRAME_IN";
    case SAM3DS_WP_INIT_VIEWPORT: return "INIT_VIEWPORT";
    case SAM3DS_WP_INIT_POSTMODE: return "INIT_POSTMODE";
    case SAM3DS_WP_INIT_M3DONE:   return "INIT_M3DONE";
    case SAM3DS_WP_ARB_IN:        return "ARB_IN";
    case SAM3DS_WP_ARB_OUT:       return "ARB_OUT";
    default:                     return "NONE";
  }
}

/* SAM3DS B35 (patch 42, vblank falsifier): the lsub stamp --
 * called from CTR_GxSubmit on every booked submission. One
 * volatile store; no lock, no formatting. */
void Sam3DSWitnessNoteSubmitClass( INDEX iClass)
{
  Sam3DS_gWitness.ulLastSubmitClass = (ULONG)iClass;
}

/* ---- sampler thread state ---------------------------------------- */
static Thread Sam3DS_thrWitness = NULL;
static volatile BOOL Sam3DS_bWitnessStop = FALSE;
static FILE *Sam3DS_fWitness = NULL;          // sampler-owned handle
static INDEX Sam3DS_iWitnessCore = -1;
#if SAM3DS_WITNESS_NET
static int  Sam3DS_iWitnessSock = -1;
static struct sockaddr_in Sam3DS_sinWitness;
/* SAM3DS B34 (patch 41 section 4): app auto-discovery
 * (LIVE-VIEW-DESIGN.md section 5 / witness-protocol.md
 * section 7). Sam3DS_sinWitness remains the ONE live target both
 * emitters send to; discovery only ever rewrites it. sinBase is
 * the target NetUp configured (witness.cfg if present, else the
 * broadcast default) -- the fallback adoption reverts to.
 * bDiscBound records that bind() succeeded, i.e. that the
 * sampler may listen for the app's W2BEACON; bDiscAdopted that
 * the current target came from a beacon; tmLastBeaconMs is the
 * sampler's clock at the last beacon seen. Sampler-owned; the
 * emitters only ever READ Sam3DS_sinWitness (a torn read during
 * an adoption costs at most one datagram -- the fields are
 * written address-first and the port equals the configured one
 * in every realistic setup). */
static struct sockaddr_in Sam3DS_sinBase;
static BOOL Sam3DS_bDiscBound = FALSE;
static volatile BOOL Sam3DS_bDiscAdopted = FALSE;
static u64 Sam3DS_tmLastBeaconMs = 0;
/* SAM3DS B35 (patch 42): the discovery PROBE (verdict-build34
 * section 4 item 2) + the protocol-v3 back-channel state.
 * Sam3DS_ulDiscRx counts EVERY datagram the poll receives --
 * beacon or not, well-formed or not -- so "nothing arrives"
 * (discrx= stays 0 on the W31 line) is separable from "arrives
 * but mismatched" (discrx= climbs while disc= stays 0 and the
 * W31DISC rx lines name the foreign tags). The video state is
 * written here (sampler thread) and read by the shot thread's
 * sender: held ACK id, keyframe request, requested mode/rate --
 * plain volatile scalars, the house discipline. */
static volatile ULONG Sam3DS_ulDiscRx = 0;
static volatile ULONG Sam3DS_ulVidAckId = 0;
static volatile BOOL  Sam3DS_bVidKeyReq = FALSE;
static volatile INDEX Sam3DS_iVidModeReq = 0;   // 0 stills, 1 live, 2 off
static volatile INDEX Sam3DS_iVidRateReq = 5;
static BOOL Sam3DS_bSocOwned = FALSE;         // our socInit succeeded
static INDEX Sam3DS_ctNetSent = 0;
static INDEX Sam3DS_ctNetFailed = 0;
static INDEX Sam3DS_iNetErrno = 0;   // errno of the first failed send
static char Sam3DS_strNetState[96] = "net not attempted";
#endif

/* One line, both channels, identical bytes (protocol section 2):
 * file gets line + '\n' + fflush; the stream gets the line as one
 * UDP datagram. SAM3DS B32: emission is serialised behind
 * Sam3DS_lockWitnessEmit -- since patch 39 the sampler is no
 * longer the only emitter (Sam3DSWitnessPrintf below lets engine
 * code emit on the same channels), and two unserialised emitters
 * could interleave a file line mid-way or double-book the net
 * counters the receivers' gap math reads. The lock is initialised
 * in Sam3DSWitnessInit, before the sampler thread exists; the
 * only other caller (WitnessPrintf) reaches this function solely
 * when the sampler is already live, so the lock is always
 * initialised before it can be taken. */
static LightLock Sam3DS_lockWitnessEmit;
static void Sam3DSWitnessEmit( const char *strLine)
{
  LightLock_Lock( &Sam3DS_lockWitnessEmit);
  if( Sam3DS_fWitness!=NULL) {
    fputs( strLine, Sam3DS_fWitness);
    fputc( '\n', Sam3DS_fWitness);
    fflush( Sam3DS_fWitness);
  }
#if SAM3DS_WITNESS_NET
  if( Sam3DS_iWitnessSock>=0) {
    const int iRc = sendto( Sam3DS_iWitnessSock, strLine,
                            (size_t)strlen( strLine), 0,
                            (struct sockaddr*)&Sam3DS_sinWitness,
                            sizeof(Sam3DS_sinWitness));
    if( iRc>=0) Sam3DS_ctNetSent++;
    else {
      Sam3DS_ctNetFailed++;
      if( Sam3DS_iNetErrno==0) Sam3DS_iNetErrno = errno;
    }
  }
#endif
  LightLock_Unlock( &Sam3DS_lockWitnessEmit);
}

/* SAM3DS B32 (patch 39): the witness's external emit -- the
 * contract is in Witness_CTR.h. Formats the caller's body,
 * prefixes the witness tag, and emits through the same locked
 * Sam3DSWitnessEmit the sampler uses, so external lines are
 * accounted exactly in the receivers' gap math (every datagram
 * counts against the W31 samples' net= sent counters; a line
 * that bypassed this emit would corrupt that accounting, a line
 * that rides it is just another counted line -- the same
 * treatment W31RING lines already get). Before the sampler has
 * opened either channel, fall back to CPrintF with the identical
 * line: the line must never vanish silently. */
void Sam3DSWitnessPrintf( const char *strFormat, ...)
{
  char strBody[256];
  va_list vlArgs;
  va_start( vlArgs, strFormat);
  vsnprintf( strBody, sizeof(strBody), strFormat, vlArgs);
  va_end( vlArgs);
  char strLine[320];
  snprintf( strLine, sizeof(strLine), SAM3DS_WITNESS_TAG " %s", strBody);
  const BOOL bLive = (Sam3DS_fWitness!=NULL)
#if SAM3DS_WITNESS_NET
                     || (Sam3DS_iWitnessSock>=0)
#endif
                     ;
  if( !bLive) {
    CPrintF( "%s\n", strLine);
    return;
  }
  Sam3DSWitnessEmit( strLine);
}

/* SAM3DS B33 (patch 40): the load brackets' sampler-visible state.
 * Written by Sam3DSWitnessLoadBegin/End on the game thread (a
 * handful of times per session, never on a hot path); read by the
 * sampler every sample as part of its raw, stamp-free view of the
 * engine (see the W31LIVE block in the sampler). The name buffer
 * is written once per bracket by a single thread and read with a
 * bounded copy -- the same benign-race discipline as
 * CTR_gLoadCounts.szDescription, which the sampler also reads. */
static volatile INDEX Sam3DS_iLoadDepth = 0;
static char           Sam3DS_strLoadFn[24] = "";
static u64            Sam3DS_tmLoadBeginMs = 0;
/* SAM3DS B35 (patch 42, intick spec section 2.8): TK_SND arms
 * when a load bracket has opened AND closed; LoadEnd sets this
 * as the depth returns to 0. */
static volatile BOOL  Sam3DS_bTkSndArmed = FALSE;

void Sam3DSWitnessLoadBegin( const char *strFn, const char *strDetail)
{
  if( Sam3DS_iLoadDepth==0) {
    strncpy( Sam3DS_strLoadFn, (strFn!=NULL) ? strFn : "?",
             sizeof(Sam3DS_strLoadFn)-1);
    Sam3DS_strLoadFn[sizeof(Sam3DS_strLoadFn)-1] = 0;
    Sam3DS_tmLoadBeginMs = osGetTime();
  }
  Sam3DS_iLoadDepth++;
  Sam3DSWitnessPrintf( "W31LOAD %s begin depth=%d what=%s",
                       Sam3DS_strLoadFn, (int)Sam3DS_iLoadDepth,
                       (strDetail!=NULL) ? strDetail : "");
}

void Sam3DSWitnessLoadEnd( const char *strFn, BOOL bOk)
{
  const u64 tmDurMs = (Sam3DS_tmLoadBeginMs>0)
                      ? (osGetTime() - Sam3DS_tmLoadBeginMs) : 0;
  if( Sam3DS_iLoadDepth>0) Sam3DS_iLoadDepth--;
  Sam3DSWitnessPrintf( "W31LOAD %s end ok=%d depth=%d dur=%llu",
                       (strFn!=NULL) ? strFn : "?",
                       bOk ? 1 : 0, (int)Sam3DS_iLoadDepth,
                       (unsigned long long)tmDurMs);
  if( Sam3DS_iLoadDepth==0) {
    Sam3DS_strLoadFn[0] = 0;
    Sam3DS_tmLoadBeginMs = 0;
    Sam3DS_bTkSndArmed = TRUE;   // SAM3DS B35: a bracket has closed
  }
}

/* ------------------------------------------------------------------ */
/* SAM3DS B35 (patch 42): the in-tick falsifier ledger               */
/* (phase2/intick-falsifier-spec.md sections 3-4).                   */
/*                                                                   */
/* Placement note: the spec puts the working registers "beside       */
/* DoGame's frame counter" in SeriousSam.cpp; they live here        */
/* instead, witness-owned beside the cell, because the funnels       */
/* that accumulate into them (UploadTexture_CTR, Read_t, the         */
/* think dispatch, DoAutoActions) sit in four other translation      */
/* units that cannot see SeriousSam.cpp statics. The registers       */
/* are still written only on the main thread (the funnels run        */
/* inside the tick, on the tick's thread), and the discipline is     */
/* unchanged: every Note* begins with the one volatile flag read.    */
/* ------------------------------------------------------------------ */
BOOL Sam3DSWitnessInTick(void)
{
  return Sam3DS_gTkInTick;
}

void Sam3DSWitnessTickBegin( INDEX iChainAtEnt)
{
  Sam3DS_tkTmStart = osGetTime();
  Sam3DS_tkChainAtEnt = iChainAtEnt;
  Sam3DS_tkLastWp = SAM3DS_WP_TK_ENT;
  Sam3DS_dUpBinds = 0;
  Sam3DS_dUpBytes = 0;
  Sam3DS_dUpMs = 0;
  Sam3DS_dRdBytes = 0;
  Sam3DS_dRdMs = 0;
  Sam3DS_dRdMaxMs = 0;
  Sam3DS_dRdMaxBytes = 0;
  Sam3DS_dTinyResidentReads = 0;
  Sam3DS_pTkOwner = getThreadLocalStorage();
  Sam3DS_dEntThink = 0;
  Sam3DS_dPaa = 0;
  Sam3DS_tkTmNet = 0;
  Sam3DS_tkTmWorld = 0;
  Sam3DS_dIter = 0;
  Sam3DS_dThkAll = 0;
  Sam3DS_dEvn = 0;
  Sam3DS_dStreamMs = 0;  Sam3DS_tmStreamOpen = 0;
  Sam3DS_dThinkMs = 0;   Sam3DS_tmThinkOpen = 0;
  Sam3DS_dPredMs = 0;    Sam3DS_tmPredOpen = 0;
  Sam3DS_tkStreamTmBase = 0;
  Sam3DS_tkStreamTmEnd = 0;
  __sync_synchronize();
  Sam3DS_gTkInTick = TRUE;
}

void Sam3DSWitnessTickEnd( INDEX iChainAtExit)
{
  const u64 tmNow = osGetTime();
  const u64 ulDurMs = (tmNow>=Sam3DS_tkTmStart)
                      ? (tmNow - Sam3DS_tkTmStart) : 0;
  Sam3DS_gTkInTick = FALSE;
  Sam3DSWitnessCell &c = Sam3DS_gWitness;
  c.ulTkMs      += ulDurMs;
  c.iTkUpBinds  += Sam3DS_dUpBinds;
  c.ulTkUpBytes += Sam3DS_dUpBytes;
  c.ulTkUpMs    += Sam3DS_dUpMs;
  c.ulTkRdBytes += Sam3DS_dRdBytes;
  c.ulTkRdMs    += Sam3DS_dRdMs;
  c.iTkEntThink += Sam3DS_dEntThink;
  if( ulDurMs > c.ulTkMaxMs) {
    c.ulTkMaxMs = ulDurMs;
    c.iTkMaxWp  = Sam3DS_tkLastWp;
  }
  /* SAM3DS B37 (E1): defensive span close -- a span left open by
   * an unforeseen path folds at the tick's end rather than
   * leaking into the next tick (the registers are zeroed by
   * TickBegin either way; this only keeps the CURRENT line
   * honest). wspan= is the [TK_NET -> TK_WORLD] denominator;
   * sdelt= is the tick's internal stream-time delta in ms
   * (ses_tmLastProcessedTick advances exactly one 50 ms quantum
   * per ProcessGameTick, so sdelt ~= iter*50 by construction). */
  if( Sam3DS_tmStreamOpen!=0) { Sam3DS_dStreamMs += tmNow - Sam3DS_tmStreamOpen; Sam3DS_tmStreamOpen = 0; }
  if( Sam3DS_tmThinkOpen!=0)  { Sam3DS_dThinkMs  += tmNow - Sam3DS_tmThinkOpen;  Sam3DS_tmThinkOpen = 0; }
  if( Sam3DS_tmPredOpen!=0)   { Sam3DS_dPredMs   += tmNow - Sam3DS_tmPredOpen;   Sam3DS_tmPredOpen = 0; }
  const u64 ulWorldSpanMs = (Sam3DS_tkTmWorld>=Sam3DS_tkTmNet && Sam3DS_tkTmNet!=0)
                            ? (Sam3DS_tkTmWorld - Sam3DS_tkTmNet) : 0;
  const long long llStreamDeltaMs =
    (long long)((Sam3DS_tkStreamTmEnd - Sam3DS_tkStreamTmBase) * 1000.0f);
  /* The release line (spec section 4): emitted by the completing
   * tick itself, BEFORE the TK_EXIT stamp, so the line precedes
   * the sampler's next W31 in both channels. */
  if( ulDurMs>=2000) {
    Sam3DSWitnessPrintf(
      "W31TK dur=%llu last=%d chain=%d->%d paa=%d upb=%d "
      "upby=%llu upm=%llu rdb=%llu rdm=%llu rdmax=%llu/%llu "
      "ent=%d tkms=%llu iter=%d thk=%d evn=%d sstr=%llu "
      "sthk=%llu sprd=%llu wspan=%llu sdelt=%lld rmem=%u",
      (unsigned long long)ulDurMs, (int)Sam3DS_tkLastWp,
      (int)Sam3DS_tkChainAtEnt, (int)iChainAtExit,
      (int)Sam3DS_dPaa, (int)Sam3DS_dUpBinds,
      (unsigned long long)Sam3DS_dUpBytes,
      (unsigned long long)Sam3DS_dUpMs,
      (unsigned long long)Sam3DS_dRdBytes,
      (unsigned long long)Sam3DS_dRdMs,
      (unsigned long long)Sam3DS_dRdMaxMs,
      (unsigned long long)Sam3DS_dRdMaxBytes,
      (int)Sam3DS_dEntThink,
      (unsigned long long)c.ulTkMs,
      (int)Sam3DS_dIter, (int)Sam3DS_dThkAll, (int)Sam3DS_dEvn,
      (unsigned long long)Sam3DS_dStreamMs,
      (unsigned long long)Sam3DS_dThinkMs,
      (unsigned long long)Sam3DS_dPredMs,
      (unsigned long long)ulWorldSpanMs,
      (long long)llStreamDeltaMs, Sam3DS_dTinyResidentReads);
  }
}

void Sam3DSWitnessTickNoteUpload( INDEX ctBytes, INDEX iMs)
{
  if( !Sam3DS_gTkInTick) return;
  Sam3DS_tkLastWp = SAM3DS_WP_TK_UPLOAD;
  Sam3DS_dUpBinds++;
  if( ctBytes>0) Sam3DS_dUpBytes += (u64)ctBytes;
  if( iMs>0)     Sam3DS_dUpMs    += (u64)iMs;
}

void Sam3DSWitnessTickNoteRead( INDEX ctBytes, INDEX iMs)
{
  if( !Sam3DS_gTkInTick) return;
  Sam3DS_tkLastWp = SAM3DS_WP_TK_READ;
  if( ctBytes>0) {
    Sam3DS_dRdBytes += (u64)ctBytes;
    if( (u64)iMs > Sam3DS_dRdMaxMs) {
      Sam3DS_dRdMaxMs = (u64)iMs;
      Sam3DS_dRdMaxBytes = (u64)ctBytes;
    }
  }
  if( iMs>0) Sam3DS_dRdMs += (u64)iMs;
}

/* Tiny copies inside a fully resident zip entry cannot block on
 * SD or inflate. Keep exact byte totals and occasional waypoints
 * without calling the clock three times per scalar field. Timed
 * read durations/maxima below still describe the full probe path;
 * rmem= explicitly counts the resident copies not timed in W31TK.
 * Only the tick owner may write the new working counter. */
void Sam3DSWitnessTickNoteTinyResidentRead( INDEX ctBytes)
{
  if (!Sam3DS_gTkInTick || Sam3DS_pTkOwner!=getThreadLocalStorage()) return;
  Sam3DS_dRdBytes += (u64)ctBytes;
  if ((Sam3DS_dTinyResidentReads++ & 255u)==0) {
    Sam3DSWitnessStamp(SAM3DS_WP_TK_READ);
  }
}

void Sam3DSWitnessTickNoteThink(void)
{
  if( !Sam3DS_gTkInTick) return;
  Sam3DS_dEntThink++;
}

void Sam3DSWitnessTickNotePAA(void)
{
  if( !Sam3DS_gTkInTick) return;
  Sam3DS_tkLastWp = SAM3DS_WP_TK_PAA;
  Sam3DS_dPaa++;
}

void Sam3DSWitnessTickNoteSnd(void)
{
  if( Sam3DS_bTkSndDone || !Sam3DS_bTkSndArmed) return;
  if( Sam3DS_iLoadDepth>0) return;   // a bracket is open: not yet
  Sam3DS_bTkSndDone = TRUE;
  Sam3DSWitnessStamp( SAM3DS_WP_TK_SND);
}

/* SAM3DS B37 (E1): the world-span notes. Span Begin notes stamp
 * their waypoint (31-33) and open a span accumulator; the End
 * notes close it. Counter notes increment one register. Every
 * note begins with the in-tick flag check -- one volatile read
 * outside the window, so out-of-tick callers (WarmUpWorld's
 * ProcessGameStream, load-path HandleSentEvents) cost nothing
 * and cannot corrupt a release line. */
void Sam3DSWitnessTickNoteStreamBegin(void)
{
  if( !Sam3DS_gTkInTick) return;
  Sam3DSWitnessStamp( SAM3DS_WP_TK_STREAM);
  if( Sam3DS_tmStreamOpen==0) Sam3DS_tmStreamOpen = osGetTime();
}
void Sam3DSWitnessTickNoteStreamEnd(void)
{
  if( !Sam3DS_gTkInTick || Sam3DS_tmStreamOpen==0) return;
  Sam3DS_dStreamMs += osGetTime() - Sam3DS_tmStreamOpen;
  Sam3DS_tmStreamOpen = 0;
}
void Sam3DSWitnessTickNoteThinkBegin(void)
{
  if( !Sam3DS_gTkInTick) return;
  Sam3DSWitnessStamp( SAM3DS_WP_TK_THINK);
  if( Sam3DS_tmThinkOpen==0) Sam3DS_tmThinkOpen = osGetTime();
}
void Sam3DSWitnessTickNoteThinkEnd(void)
{
  if( !Sam3DS_gTkInTick || Sam3DS_tmThinkOpen==0) return;
  Sam3DS_dThinkMs += osGetTime() - Sam3DS_tmThinkOpen;
  Sam3DS_tmThinkOpen = 0;
}
void Sam3DSWitnessTickNotePredBegin(void)
{
  if( !Sam3DS_gTkInTick) return;
  Sam3DSWitnessStamp( SAM3DS_WP_TK_PRED);
  if( Sam3DS_tmPredOpen==0) Sam3DS_tmPredOpen = osGetTime();
}
void Sam3DSWitnessTickNotePredEnd(void)
{
  if( !Sam3DS_gTkInTick || Sam3DS_tmPredOpen==0) return;
  Sam3DS_dPredMs += osGetTime() - Sam3DS_tmPredOpen;
  Sam3DS_tmPredOpen = 0;
}
void Sam3DSWitnessTickNoteIter(void)
{
  if( !Sam3DS_gTkInTick) return;
  Sam3DS_dIter++;
}
void Sam3DSWitnessTickNoteThinkAll(void)
{
  if( !Sam3DS_gTkInTick) return;
  Sam3DS_dThkAll++;
}
void Sam3DSWitnessTickNoteEvent(void)
{
  if( !Sam3DS_gTkInTick) return;
  Sam3DS_dEvn++;
}
void Sam3DSWitnessTickNoteStreamTm( BOOL bAtNet, FLOAT tmStream)
{
  if( !Sam3DS_gTkInTick) return;
  if( bAtNet) Sam3DS_tkStreamTmBase = tmStream;
  else        Sam3DS_tkStreamTmEnd  = tmStream;
}

#if SAM3DS_WITNESS_NET
/* Bring the stream up (sampler thread, once): read the optional
 * config, socInit (the port's first -- class 47, logging only),
 * open a non-blocking broadcast-capable UDP socket. Every failure
 * degrades to the file channel alone and is reported in the
 * W31NET header line; nothing here can stall or kill the game. */
static void Sam3DSWitnessNetUp(void)
{
  char strIp[64];
  strcpy( strIp, "255.255.255.255");   // limited broadcast default
  int iPort = 39731;
  // SAM3DS B34 (patch 41 section 4.1): the optional cfg is read
  // from the SESSION FLAVOUR's own data root -- the same
  // selector-follows pattern the witness log path uses in the
  // sampler proc below. The pre-fix code hardcoded the TFE
  // root, so a TSE session never read TSE's cfg at all, and in
  // B34 that TFE-rooted read would also have set TSE's bind
  // port and its beacon-loss fallback target (the TSE parity
  // audit, phase2/tse-witness-parity.md).
  extern int _sam3ds_iSecondEncounter;
  char strCfgPath[96];
  snprintf( strCfgPath, sizeof(strCfgPath), "sdmc:/sam3ds%s/witness.cfg",
            _sam3ds_iSecondEncounter ? "-tse" : "");
  FILE *fCfg = fopen( strCfgPath, "rt");
  if( fCfg!=NULL) {
    char strLineBuf[128];
    while( fgets( strLineBuf, sizeof(strLineBuf), fCfg)!=NULL) {
      char *pEq = strchr( strLineBuf, '=');
      if( pEq==NULL) continue;
      *pEq = 0;
      char *pVal = pEq+1;
      char *pNl = strpbrk( pVal, "\r\n");
      if( pNl!=NULL) *pNl = 0;
      if( strcmp( strLineBuf, "ip")==0 && pVal[0]!=0) {
        strncpy( strIp, pVal, sizeof(strIp)-1);
        strIp[sizeof(strIp)-1] = 0;
      } else if( strcmp( strLineBuf, "port")==0) {
        const int iP = atoi( pVal);
        if( iP>0 && iP<65536) iPort = iP;
      }
    }
    fclose( fCfg);
  }
  memset( &Sam3DS_sinWitness, 0, sizeof(Sam3DS_sinWitness));
  Sam3DS_sinWitness.sin_family = AF_INET;
  Sam3DS_sinWitness.sin_port = htons( (u16)iPort);
  Sam3DS_sinWitness.sin_addr.s_addr = inet_addr( strIp);
  Sam3DS_sinBase = Sam3DS_sinWitness;   // B34: the fallback target

  static u32 *pSocBuf = NULL;   // soc:U context, kept for process life
  if( pSocBuf==NULL) pSocBuf = (u32*)memalign( 0x1000, 0x100000);
  Result rcSoc = (Result)-1;
  /* SAM3DS B36 (patch 43, R2 -- class 47): this is the port's
   * SINGLE socInit/socExit point (grep-verified at build time:
   * the only socInit and socExit calls in the tree live in
   * this file, owned by the witness client; socExit runs in
   * the driver shutdown below). Before B31 the engine never
   * called socInit at all and every socket path failed
   * silently; the boot log now states the ownership out loud
   * so a future second caller is a visible event, not a
   * silent double-init. */
  CPrintF( "SAM3DS B36 R2 soc: witness client is the port's single socInit/socExit owner\n");
  if( pSocBuf!=NULL) rcSoc = socInit( pSocBuf, 0x100000);
  CPrintF( "SAM3DS B36 R2 socInit rc=%08lx owned=%d\n",
           (unsigned long)rcSoc, (int)R_SUCCEEDED( rcSoc));
  if( R_SUCCEEDED( rcSoc)) Sam3DS_bSocOwned = TRUE;
  // Whether or not OUR socInit won (it can lose to an earlier owner),
  // the socket attempt is the operative test.
  const int iSock = socket( AF_INET, SOCK_DGRAM, 0);
  if( iSock<0) {
    snprintf( Sam3DS_strNetState, sizeof(Sam3DS_strNetState),
              "socket failed (socInit rc=%08lx) -- file channel only",
              (unsigned long)rcSoc);
    return;
  }
  int iBc = 1;
  setsockopt( iSock, SOL_SOCKET, SO_BROADCAST, &iBc, sizeof(iBc));
  const int iFl = fcntl( iSock, F_GETFL, 0);
  if( iFl>=0) fcntl( iSock, F_SETFL, iFl | O_NONBLOCK);
  // SAM3DS B34 (patch 41 section 4): bind the socket to the
  // witness port so the sampler can HEAR the app's W2BEACON
  // (auto-discovery). A bind failure (port already held) only
  // disables discovery -- the stream continues exactly as B33:
  // target = cfg/broadcast, sends unaffected.
  {
    struct sockaddr_in sinBind;
    memset( &sinBind, 0, sizeof(sinBind));
    sinBind.sin_family = AF_INET;
    sinBind.sin_port = htons( (u16)iPort);
    sinBind.sin_addr.s_addr = INADDR_ANY;
    if( bind( iSock, (struct sockaddr*)&sinBind, sizeof(sinBind))==0) {
      Sam3DS_bDiscBound = TRUE;
    }
  }
  Sam3DS_iWitnessSock = iSock;
  snprintf( Sam3DS_strNetState, sizeof(Sam3DS_strNetState),
            "udp %s:%d rc=%08lx disc=%s", strIp, iPort,
            (unsigned long)rcSoc,
            Sam3DS_bDiscBound ? "listen" : "off(bind)");
}

/* SAM3DS B34 (patch 41 section 4): the discovery poll -- called
 * once per sampler wake (250 ms). Drains at most 4 datagrams
 * from the bound witness socket; any datagram headed W2BEACON
 * (the app's ~2 s broadcast, LIVE-VIEW-DESIGN.md section 5)
 * refreshes the last-beacon stamp, and the FIRST beacon from a
 * new source adopts that source -- verbatim, IP and port, as
 * recvfrom delivered it: nothing to parse beyond the tag,
 * nothing for the user to configure -- as the unicast target
 * for lines AND screenshot chunks (both emitters send to
 * Sam3DS_sinWitness). If beacons fall silent for 10 s the
 * target reverts to the configured base (cfg override if one
 * exists, else broadcast). Adoptions and reverts are announced
 * on the stream itself as W31DISC lines, so a capture shows
 * exactly when the run self-configured.
 * SAM3DS B35 (patch 42): the poll now also (a) books a RECEIPT
 * for every datagram it receives (verdict-build34 section 4
 * item 2 -- adoption failure must be observable from the
 * console side: discrx= on the W31 line plus one W31DISC rx
 * line per distinct leading tag), and (b) parses the v3
 * back-channel (W2ACK / W2MODE, tag-checked) into the video
 * sender's held state -- B35 has the sender for them to steer.
 * Tiny-client audit (patch 41 section 4): the whole addition is
 * one bind() at stream-up, this one non-blocking recvfrom loop
 * per sampler wake (<=4 datagrams of <=64 B into a fixed stack
 * buffer), one extra sockaddr_in of state and one u64 stamp.
 * No new thread, no new socket, no allocation, no engine-path
 * cost: the emit paths are untouched. */
static void Sam3DSWitnessDiscPoll( u64 tmNowMs)
{
  if( !Sam3DS_bDiscBound || Sam3DS_iWitnessSock<0) return;
  /* SAM3DS B35 (patch 42): the receipt registry -- the first
   * datagram of each distinct leading tag is announced on a
   * W31DISC rx line (the first datagram ever always is). Eight
   * tags remembered; further distinct tags still count in
   * Sam3DS_ulDiscRx / discrx= but are not announced. */
  static char aRxTags[8][17];
  static INDEX ctRxTags = 0;
  for( INDEX iDrain=0; iDrain<4; iDrain++) {
    char aBuf[72];
    struct sockaddr_in sinSrc;
    socklen_t slSrc = (socklen_t)sizeof(sinSrc);
    const int iRc = recvfrom( Sam3DS_iWitnessSock, aBuf, sizeof(aBuf)-1, 0,
                              (struct sockaddr*)&sinSrc, &slSrc);
    if( iRc<=0) break;   // queue empty (EAGAIN) or error: stop draining
    aBuf[iRc] = 0;
    /* SAM3DS B35: the receipt -- ANY received datagram books
     * itself before any tag test runs. */
    Sam3DS_ulDiscRx++;
    {
      char strTag[17];
      INDEX iT = 0;
      while( iT<iRc && iT<16 && aBuf[iT]!=' ' && aBuf[iT]!='\n'
             && aBuf[iT]!='\r') {
        const char cCh = aBuf[iT];
        strTag[iT] = (cCh>='!' && cCh<='~') ? cCh : '?';
        iT++;
      }
      strTag[iT] = 0;
      BOOL bSeen = FALSE;
      for( INDEX iS=0; iS<ctRxTags; iS++) {
        if( strcmp( aRxTags[iS], strTag)==0) { bSeen = TRUE; break; }
      }
      if( !bSeen && ctRxTags<8) {
        strcpy( aRxTags[ctRxTags], strTag);
        ctRxTags++;
        const u32 ulA = (u32)sinSrc.sin_addr.s_addr;
        char strLine[192];
        snprintf( strLine, sizeof(strLine),
                  SAM3DS_WITNESS_TAG " W31DISC rx tag=%s len=%d "
                  "from=%u.%u.%u.%u:%d total=%u",
                  strTag, (int)iRc,
                  (unsigned)(ulA&0xFF), (unsigned)((ulA>>8)&0xFF),
                  (unsigned)((ulA>>16)&0xFF), (unsigned)((ulA>>24)&0xFF),
                  (int)ntohs( sinSrc.sin_port),
                  (unsigned)Sam3DS_ulDiscRx);
        Sam3DSWitnessEmit( strLine);
      }
    }
    if( iRc>=8 && memcmp( aBuf, "W2BEACON", 8)==0) {
      Sam3DS_tmLastBeaconMs = tmNowMs;
    if( !Sam3DS_bDiscAdopted
        || sinSrc.sin_addr.s_addr!=Sam3DS_sinWitness.sin_addr.s_addr
        || sinSrc.sin_port!=Sam3DS_sinWitness.sin_port) {
      const u32 ulA = (u32)sinSrc.sin_addr.s_addr;
      Sam3DS_sinWitness = sinSrc;
      Sam3DS_bDiscAdopted = TRUE;
      char strLine[160];
      snprintf( strLine, sizeof(strLine),
                SAM3DS_WITNESS_TAG " W31DISC adopted target=%u.%u.%u.%u:%d (app beacon)",
                (unsigned)(ulA&0xFF), (unsigned)((ulA>>8)&0xFF),
                (unsigned)((ulA>>16)&0xFF), (unsigned)((ulA>>24)&0xFF),
                (int)ntohs( sinSrc.sin_port));
      Sam3DSWitnessEmit( strLine);
    }
    } else if( strncmp( aBuf, SAM3DS_WITNESS_TAG,
                        strlen( SAM3DS_WITNESS_TAG))==0) {
      /* SAM3DS B35 (patch 42, LIVE-VIEW-DESIGN section 5.2):
       * the v3 back-channel, tag-checked against our own tag.
       * W2ACK names the newest video frame the app completed
       * (and may demand a keyframe); W2MODE carries the app's
       * view-mode request -- a hint the sender's gates outrank.
       * Parsed with strstr/atoi on the NUL-terminated drain
       * buffer; no allocation, no new state beyond the five
       * volatile scalars at the discovery block. */
      const char *pBody = aBuf + strlen( SAM3DS_WITNESS_TAG);
      if( strncmp( pBody, " W2ACK ", 7)==0) {
        const char *pF = strstr( pBody, "frame=");
        if( pF!=NULL) Sam3DS_ulVidAckId = (ULONG)atoi( pF+6);
        if( strstr( pBody, "key=1")!=NULL) Sam3DS_bVidKeyReq = TRUE;
      } else if( strncmp( pBody, " W2MODE ", 8)==0) {
        const char *pM = strstr( pBody, "mode=");
        if( pM!=NULL) {
          if( strncmp( pM+5, "live", 4)==0)       Sam3DS_iVidModeReq = 1;
          else if( strncmp( pM+5, "off", 3)==0)   Sam3DS_iVidModeReq = 2;
          else if( strncmp( pM+5, "stills", 6)==0) Sam3DS_iVidModeReq = 0;
        }
        const char *pR = strstr( pBody, "rate=");
        if( pR!=NULL) {
          INDEX iRate = (INDEX)atoi( pR+5);
          if( iRate<1) iRate = 1;
          if( iRate>10) iRate = 10;
          Sam3DS_iVidRateReq = iRate;
        }
      }
    }
  }
  if( Sam3DS_bDiscAdopted
      && tmNowMs - Sam3DS_tmLastBeaconMs > 10000) {
    const u32 ulA = (u32)Sam3DS_sinBase.sin_addr.s_addr;
    Sam3DS_sinWitness = Sam3DS_sinBase;
    Sam3DS_bDiscAdopted = FALSE;
    char strLine[160];
    snprintf( strLine, sizeof(strLine),
              SAM3DS_WITNESS_TAG " W31DISC reverted target=%u.%u.%u.%u:%d (beacon silent 10s)",
              (unsigned)(ulA&0xFF), (unsigned)((ulA>>8)&0xFF),
              (unsigned)((ulA>>16)&0xFF), (unsigned)((ulA>>24)&0xFF),
              (int)ntohs( Sam3DS_sinBase.sin_port));
    Sam3DSWitnessEmit( strLine);
  }
}
#endif // SAM3DS_WITNESS_NET

/* SAM3DS B32: protocol-v2 screenshot sender (witness-protocol.md
 * section 6). The SAMPLER only requests; a dedicated SHOT thread
 * does the work, so a capture that wedges (a GPU-side park would
 * wedge C3D_SyncDisplayTransfer's queue drain) costs the pictures
 * and never the line stream -- the v1 lines remain the evidence,
 * frames are the garnish (protocol section 6 preamble).
 *
 * Capture: the out-of-frame synchronous display transfer Jak's
 * colour research (jak-3ds-port phase1/colour-research.md (d))
 * priced at ~0.3-2 ms -- the same PPF de-tile + format-convert
 * presentation itself performs every frame, from the top-left
 * render target's colour buffer into a persistent linearAlloc
 * staging buffer, out-format RGB565, presentation flag word
 * otherwise unchanged. GSPGPU_InvalidateDataCache before any CPU
 * read (the PPF writes behind the CPU's back). The staging
 * buffer carries the gfx framebuffer's portrait layout; the
 * landscape pixel (x,y) sits at index x*240 + (239-y) (the
 * mapping colour-research.md (d) step 4 calibrates).
 *
 * Discipline: a capture is attempted ONLY while CTR_bInFrame is
 * FALSE (citro3d's in-frame branch would queue the transfer into
 * the game's own command buffer -- the queued-copy trap; a
 * request that finds a frame open is dropped, not deferred into
 * one). Everything is fire-and-forget: any failure is counted,
 * said once in a W31SHOTSTAT line, and never retried hot.
 * Chunk datagrams go ONLY to the socket and deliberately do NOT
 * touch Sam3DS_ctNetSent/Sam3DS_ctNetFailed -- those counters
 * count LINES on both sides of the receivers' loss accounting;
 * the W2SHOT header and the W31SHOTSTAT line are ordinary lines
 * through Sam3DSWitnessEmit and keep that accounting exact. */
#if SAM3DS_WITNESS_NET && SAM3DS_WITNESS_SHOT
#define SAM3DS_SHOT_CHUNK 1372   // protocol section 6.1 payload cap

static u16       *Sam3DS_pShotStage = NULL;  // linearAlloc, 400x240 RGB565
static u16       *Sam3DS_pShotFrame = NULL;  // malloc, remapped frame
static volatile INDEX Sam3DS_iShotRequest = 0;  // 0 none, 1 half, 2 full
static LightEvent Sam3DS_evShot;
static Thread     Sam3DS_thrShot = NULL;
static ULONG      Sam3DS_ulShotFrameId = 0;
static INDEX      Sam3DS_ctShotFrames = 0;
static INDEX      Sam3DS_ctShotChunks = 0;
static INDEX      Sam3DS_ctShotFailed = 0;
/* SAM3DS B33 (patch 40): frame-economics counters. req counts
 * requests the shot thread ACCEPTED (picked up from the request
 * slot); sent is ctShotFrames above (frames whose chunks all
 * left); dropped counts requests refused (slot busy) or killed
 * by the frame-open discipline. B32's hardware run had no such
 * accounting: the sampler re-armed its park request on the
 * cell's backend-contaminated engframes field and fired ~361
 * full-res frames into a 9-minute load (verdict-build32 s.3).
 * The re-arm now keys on engine-layer recovery (sampler, below)
 * and these counters make the economics measurable per run. */
static INDEX      Sam3DS_ctShotRequested = 0;
static INDEX      Sam3DS_ctShotDropped = 0;
static BOOL       Sam3DS_bShotDead = FALSE;

/* SAM3DS B35 (patch 42): the sender's two persistent buffers,
 * factored out of ShotSend -- the colour probe and the video
 * sender share them (all three run on this one thread, serially,
 * so sharing cannot interleave). */
static BOOL Sam3DSWitnessShotEnsureBuffers(void)
{
  if( Sam3DS_bShotDead) return FALSE;
  if( Sam3DS_pShotStage==NULL) {
    Sam3DS_pShotStage = (u16*)linearAlloc( 400*240*sizeof(u16));
    Sam3DS_pShotFrame = (u16*)malloc( 400*240*sizeof(u16));
    if( Sam3DS_pShotStage==NULL || Sam3DS_pShotFrame==NULL) {
      Sam3DS_bShotDead = TRUE;
      Sam3DSWitnessPrintf( "W31SHOTSTAT sender off: staging alloc failed");
      return FALSE;
    }
  }
  return TRUE;
}

/* SAM3DS B35 (patch 42): the bounded frame-close wait, factored
 * out of the park path (B33 gate fix 2) -- the SAMPLERCHK
 * readback and the colour probe execute under the same
 * discipline: wait at most iBudgetMs for CTR_bInFrame to clear,
 * never enter the queued-copy trap. */
static BOOL Sam3DSWitnessWaitFrameClosed( INDEX iBudgetMs)
{
  INDEX iWaitMs = 0;
  while( CTR_bInFrame && iWaitMs<iBudgetMs && !Sam3DS_bWitnessStop) {
    svcSleepThread( 5000000LL);   // 5 ms
    iWaitMs += 5;
  }
  return !CTR_bInFrame;
}


/* ================================================================== */
/* SAM3DS B36 (patch 43, C1/C2/C3): the capture discipline, rebuilt  */
/* on the B35 regression census. Three rules now govern every        */
/* shot-thread transfer:                                             */
/*  (a) SETTLED QUEUE: the probe arms (SAMPLERCHK readback, the      */
/*      colour captures) fire only when the GX queue is drained      */
/*      (gxpend == 0, sustained) -- never into a distressed queue,    */
/*      and the safe-transfer unbounded pre-drain is never entered    */
/*      against a non-drained queue: the gate waits BOUNDED for      */
/*      settle and skips the arm if it never comes.                  */
/*  (b) FUNNEL STAMPS: every shot-thread transfer passes through     */
/*      Sam3DSShotXfer565 / Sam3DSWitnessCaptureTopRGBA8, which      */
/*      record the queue-pending count immediately before and        */
/*      after (class=shot) -- the B35 census gap (lsub blind to      */
/*      exactly this suspect) is closed.                             */
/*  (c) ONE CAPTURE PRIMITIVE (C3): stills and W2VID capture         */
/*      through Sam3DSWitnessCaptureTopRGBA8 -- present-identical    */
/*      flags (PPF, IN RGBA8, OUT RGBA8, the CTR_DISPLAY_TRANSFER_   */
/*      FLAGS word) into the RGBA8 probe staging, then convert to    */
/*      RGB565 ON THE CPU. The RGB565-out PPF stage is never used    */
/*      by the witness path again; it survives only as the colour    */
/*      probe arm-A CONTROL, measured as a control.                  */
/* The shot thread also accounts for itself: Sam3DS_iShotSite is     */
/* 1 while this thread is inside a transfer call (the M1 wait-site   */
/* word; the sampler prints it in the park block), and               */
/* Sam3DS_ctShotXfers counts completed transfers.                    */
/* ================================================================== */
static volatile INDEX Sam3DS_iShotSite = 0;    // 0 idle, 1 in-transfer
static volatile INDEX Sam3DS_ctShotXfers = 0;  // completed transfers
static INDEX Sam3DS_iShotPendBefore = -1;
static INDEX Sam3DS_iShotPendAfter = -1;

static void Sam3DSShotXferNote( const char *strClass, BOOL bBefore)
{
  int iPend, iMax;
  CTR_GxQueuePending( &iPend, &iMax);
  if( bBefore) {
    Sam3DS_iShotPendBefore = iPend;
    Sam3DS_iShotSite = 1;
  } else {
    Sam3DS_iShotPendAfter = iPend;
    Sam3DS_ctShotXfers++;
    Sam3DS_iShotSite = 0;
    Sam3DSWitnessPrintf(
      "W31XF class=%s pend=%d->%d xfers=%d",
      strClass, (int)Sam3DS_iShotPendBefore, (int)iPend,
      (int)Sam3DS_ctShotXfers);
  }
}

/* Bounded settle gate (C1a): TRUE when gxpend reads 0 on two
 * polls 50 ms apart inside the budget; FALSE when the budget
 * expires with the queue still holding entries. */
static BOOL Sam3DSShotQueueSettled( INDEX iBudgetMs)
{
  INDEX iWaited = 0;
  INDEX ctZeroReads = 0;
  while( !Sam3DS_bWitnessStop) {
    int iPend, iMax;
    CTR_GxQueuePending( &iPend, &iMax);
    if( iPend==0) {
      ctZeroReads++;
      if( ctZeroReads>=2) return TRUE;
    } else {
      ctZeroReads = 0;
    }
    if( iWaited>=iBudgetMs) return FALSE;
    svcSleepThread( 50000000LL);   // 50 ms
    iWaited += 50;
  }
  return FALSE;
}

/* SAM3DS B43 (patch 50, item 2): NO SHOT-THREAD GX ONCE FRAMES
 * EXIST. citro3d is single-threaded: C3D_SyncDisplayTransfer reads
 * the global inFrame and either runs C3D_FrameSplit on the MAIN
 * thread's command buffer (in-frame path) or Stop+Clears the one
 * shared queue (C3Di_SafeDisplayTransfer). The shot thread's
 * "frame closed" check (CTR_bInFrame) and its transfer are not
 * atomic: the main thread can open a frame between them. On a
 * running loop that is a queue-corruption race every capture.
 * Until captures move onto the main thread, the shot thread may
 * submit GX only while no frame has ever opened (the gfx-init
 * colour arms A/B). Stills, video, bars and SAMPLERCHK skip. */
static BOOL Sam3DS_bShotGxOffLogged = FALSE;
static BOOL Sam3DSShotGxAllowed( const char *strClass)
{
  /* B43 final: NEVER. Even the gfx-init colour arms race the main
   * thread's first C3D_FrameBegin (both run WaitAndClearQueue /
   * Stop / Clear on the one queue; the entry check above cannot be
   * made atomic from outside citro3d). Invariant for this build:
   * only the main thread ever calls citro3d/GX. Cost: no colour
   * census at gfx-init (a boot framebuffer, not a menu frame). */
  (void)CTR_ctF4FunnelBegins;
  if( !Sam3DS_bShotGxOffLogged) {
    Sam3DS_bShotGxOffLogged = TRUE;
    Sam3DSWitnessPrintf( "W31SHOTGX off class=%s -- B43: the shot thread never submits GX", strClass);
  }
  return FALSE;
}

/* The arm-A control transfer: PPF convert, RGB565 out, into the
 * stills staging (the B34/B35 shipped configuration, kept as the
 * colour probe's control arm only). Funnel-stamped. */
static BOOL Sam3DSShotXfer565( const char *strClass)
{
  if( !Sam3DSShotGxAllowed( strClass)) return FALSE;
  const u32 ulFlags =
    GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) |
    GX_TRANSFER_RAW_COPY(0) |
    GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
    GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB565) |
    GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO);
  Sam3DSShotXferNote( strClass, TRUE);
  C3D_SyncDisplayTransfer( (u32*)CTR_pTarget->frameBuf.colorBuf,
                           GX_BUFFER_DIM(400, 240),
                           (u32*)Sam3DS_pShotStage,
                           GX_BUFFER_DIM(400, 240), ulFlags);
  Sam3DSShotXferNote( strClass, FALSE);
  GSPGPU_InvalidateDataCache( Sam3DS_pShotStage, 400*240*sizeof(u16));
  return TRUE;
}

/* The shared RGBA8 probe staging (declared here in B36; the
 * B35 tenants section below keeps the ensure function). */
static u32 *Sam3DS_pProbeStage = NULL;  // linearAlloc, 400x240 RGBA8

/* THE capture primitive (C3): present-identical flags into the
 * RGBA8 staging. Funnel-stamped, wait-site word set across the
 * call. Returns FALSE when the staging could not be allocated;
 * the transfer itself is synchronous (the C3D_Sync contract). */
static BOOL Sam3DSWitnessCaptureTopRGBA8( const char *strClass)
{
  if( !Sam3DSShotGxAllowed( strClass)) return FALSE;
  if( Sam3DS_pProbeStage==NULL) {
    Sam3DS_pProbeStage = (u32*)linearAlloc( 400*240*sizeof(u32));
    if( Sam3DS_pProbeStage==NULL) return FALSE;
  }
  const u32 ulFlags =
    GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) |
    GX_TRANSFER_RAW_COPY(0) |
    GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
    GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8) |
    GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO);
  Sam3DSShotXferNote( strClass, TRUE);
  C3D_SyncDisplayTransfer( (u32*)CTR_pTarget->frameBuf.colorBuf,
                           GX_BUFFER_DIM(400, 240),
                           Sam3DS_pProbeStage,
                           GX_BUFFER_DIM(400, 240), ulFlags);
  Sam3DSShotXferNote( strClass, FALSE);
  GSPGPU_InvalidateDataCache( Sam3DS_pProbeStage,
                              400*240*sizeof(u32));
  return TRUE;
}

/* CPU conversion of the RGBA8 capture (probe staging, sideways
 * layout: staging index for landscape (x,y) is x*240 + (239-y),
 * the SAMPLERCHK convention) into an RGB565 picture. Byte order
 * in GPU_RGBA8 memory is A,B,G,R, so (r,g,b) = bytes (3,2,1) --
 * the DEEPCHK convention. iFull: 400x240 1:1 into pDst; else the
 * 200x120 2x2 box. Shared by stills and video (C3 factoring). */
static void Sam3DSConvertCapture565( u16 *pDst, BOOL bFull)
{
  const u8 *pubRaw = (const u8*)Sam3DS_pProbeStage;
  if( bFull) {
    for( INDEX y=0; y<240; y++) {
      for( INDEX x=0; x<400; x++) {
        const u8 *pubPx = pubRaw + ((size_t)x*240 + (239-y))*4;
        pDst[y*400+x] = (u16)(((pubPx[3]>>3)<<11)
                              | ((pubPx[2]>>2)<<5) | (pubPx[1]>>3));
      }
    }
  } else {
    for( INDEX oy=0; oy<120; oy++) {
      for( INDEX ox=0; ox<200; ox++) {
        INDEX iR=0, iG=0, iB=0;
        for( INDEX dy=0; dy<2; dy++) {
          for( INDEX dx=0; dx<2; dx++) {
            const u8 *pubPx = pubRaw
              + ((size_t)(2*ox+dx)*240 + (239-(2*oy+dy)))*4;
            iR += pubPx[3]; iG += pubPx[2]; iB += pubPx[1];
          }
        }
        iR = (iR+2)/4; iG = (iG+2)/4; iB = (iB+2)/4;
        pDst[oy*200+ox] = (u16)(((iR>>3)<<11) | ((iG>>2)<<5) | (iB>>3));
      }
    }
  }
}

static void Sam3DSWitnessShotSend( INDEX iFull)
{
  if( Sam3DS_bShotDead) return;
  if( CTR_pTarget==NULL || CTR_pTarget->frameBuf.colorBuf==NULL) return;
  if( Sam3DS_iWitnessSock<0) return;
  if( !Sam3DSWitnessShotEnsureBuffers()) return;
  /* SAM3DS B36 (patch 43, C3): the sender end-state -- capture
   * through the shared RGBA8 primitive and convert to RGB565
   * on this thread's CPU. The RGB565-out PPF stage the B34
   * frames convicted is no longer in the witness path. */
  if( !Sam3DSWitnessCaptureTopRGBA8( "shot")) return;
  const INDEX iW = iFull ? 400 : 200;
  const INDEX iH = iFull ? 240 : 120;
  Sam3DSConvertCapture565( Sam3DS_pShotFrame, iFull!=0);
  const INDEX ctBytes  = iW * iH * (INDEX)sizeof(u16);
  const INDEX ctChunks = (ctBytes + SAM3DS_SHOT_CHUNK - 1) / SAM3DS_SHOT_CHUNK;
  Sam3DS_ulShotFrameId++;
  {
    char strHead[192];
    snprintf( strHead, sizeof(strHead),
      SAM3DS_WITNESS_TAG " W2SHOT frame=%u w=%d h=%d fmt=RGB565 "
      "chunks=%d bytes=%d t=%llu reason=%s",
      (unsigned)Sam3DS_ulShotFrameId, (int)iW, (int)iH,
      (int)ctChunks, (int)ctBytes,
      (unsigned long long)osGetTime(), iFull ? "park" : "periodic");
    Sam3DSWitnessEmit( strHead);
  }
  {
    static u8 aChunk[SAM3DS_SHOT_CHUNK + 96];
    INDEX iFailedBefore = Sam3DS_ctShotFailed;
    for( INDEX iChunk=0; iChunk<ctChunks; iChunk++) {
      const INDEX iOff = iChunk * SAM3DS_SHOT_CHUNK;
      INDEX ctPayload = ctBytes - iOff;
      if( ctPayload > SAM3DS_SHOT_CHUNK) ctPayload = SAM3DS_SHOT_CHUNK;
      const int iHead = snprintf( (char*)aChunk, 96,
        SAM3DS_WITNESS_TAG " W2CHUNK frame=%u idx=%d off=%d\n",
        (unsigned)Sam3DS_ulShotFrameId, (int)iChunk, (int)iOff);
      if( iHead<0) { Sam3DS_ctShotFailed++; continue; }
      memcpy( aChunk + iHead, (const u8*)Sam3DS_pShotFrame + iOff,
              (size_t)ctPayload);
      const int iSent = sendto( Sam3DS_iWitnessSock, aChunk,
                                (size_t)(iHead + ctPayload), 0,
                                (const struct sockaddr*)&Sam3DS_sinWitness,
                                sizeof(Sam3DS_sinWitness));
      if( iSent == iHead + ctPayload) Sam3DS_ctShotChunks++;
      else Sam3DS_ctShotFailed++;
      /* SAM3DS B33: pace the burst -- 1 ms between chunks, so a
       * 140-chunk full-res frame leaves over ~140 ms instead of
       * back-to-back. B32 blasted whole frames into a broadcast
       * channel the receiver assembles whole-or-nothing; a paced
       * burst gives the receiver (and the WLAN) room to keep up,
       * which is the difference between a frame and 140 dropped
       * packets. The cost lands entirely on this thread. */
      // SAM3DS B34 (patch 41 section 4): the frame diagnosis
      // (the-witness/FRAME-DIAGNOSIS.md) priced the pacing --
      // broadcast chunks ride the WLAN basic rate, so while the
      // target is still broadcast the burst is paced at 4 ms;
      // once discovery has adopted the app's unicast address
      // the B33 1 ms pacing is safe and used.
      if( iChunk+1<ctChunks) {
        svcSleepThread( Sam3DS_bDiscAdopted ? 1000000LL : 4000000LL);
      }
    }
    Sam3DS_ctShotFrames++;
    if( Sam3DS_ctShotFailed != iFailedBefore || (Sam3DS_ctShotFrames % 12)==0
        || iFull) {
      Sam3DSWitnessPrintf(
        "W31SHOTSTAT frame=%u req=%d sent=%d dropped=%d chunks=%d chunkfail=%d",
        (unsigned)Sam3DS_ulShotFrameId, (int)Sam3DS_ctShotRequested,
        (int)Sam3DS_ctShotFrames, (int)Sam3DS_ctShotDropped,
        (int)Sam3DS_ctShotChunks, (int)Sam3DS_ctShotFailed);
    }
  }
}

/* ================================================================== */
/* SAM3DS B35 (patch 42): the shot thread's three new tenants.        */
/* All of them execute HERE, on the shot thread, under the sender's   */
/* existing discipline (capture only while CTR_bInFrame is FALSE,     */
/* bounded waits, drop-don't-block) -- the frame loop gains no        */
/* call sites and no locks from any of them.                          */
/* ================================================================== */

/* ---- shared RGBA8 probe staging ---------------------------------- */
/* One 400x240x4 linear buffer, allocated at first use and kept:
 * the SAMPLERCHK readback's dedicated staging (spec section 4)
 * and the colour probe's RAW_COPY/RGBA8 arms share it -- both
 * are shot-thread serial, so sharing cannot interleave. */
/* (Sam3DS_pProbeStage itself is declared with the B36 capture
 * primitive above; this ensure is its B35-era accessor.) */
static BOOL Sam3DSWitnessProbeStageEnsure(void)
{
  if( Sam3DS_pProbeStage==NULL) {
    Sam3DS_pProbeStage = (u32*)linearAlloc( 400*240*sizeof(u32));
  }
  return Sam3DS_pProbeStage!=NULL;
}

/* ---- SAMPLERCHK readback execution ------------------------------- */
/* The probe (Gfx_wrapper_CTR.cpp) only SETS this request from
 * its EndFrame; the transfer runs here, out-of-frame, with the
 * B33 bounded 2 s wait. Expiry hands the probe a NULL staging
 * pointer and its result lines print NOREAD -- the lines always
 * print (samplerchk-spec section 4). */
static volatile BOOL Sam3DS_bSamplerChkReq = FALSE;
void Sam3DSWitnessSamplerChkRequest(void)
{
  Sam3DS_bSamplerChkReq = TRUE;
  if( Sam3DS_thrShot!=NULL) LightEvent_Signal( &Sam3DS_evShot);
}
static void Sam3DSWitnessSamplerChkExecute(void)
{
  const u32 *pCap = NULL;
  /* SAM3DS B36 (patch 43, C1a): the readback is a probe ARM --
   * it fires only on a settled queue. B35's execution entered
   * C3D_SyncDisplayTransfer whenever a frame had closed, and
   * the transfer's internal pre-drain then waited on the very
   * queue state the M2 census later indicted. Now: frame
   * closed AND gxpend == 0 sustained, both bounded; anything
   * else completes the probe as NOREAD with the reason said. */
  if( CTR_pTarget!=NULL && CTR_pTarget->frameBuf.colorBuf!=NULL
      && Sam3DSWitnessProbeStageEnsure()
      && Sam3DSWitnessWaitFrameClosed( 2000)) {
    if( Sam3DSShotQueueSettled( 2000)) {
      if( Sam3DSWitnessCaptureTopRGBA8( "samplerchk")) {
        pCap = Sam3DS_pProbeStage;
      }
    } else {
      int iPend, iMax;
      CTR_GxQueuePending( &iPend, &iMax);
      Sam3DSWitnessPrintf(
        "W31SHOTSTAT samplerchk skipped: queue not settled pend=%d "
        "(readback completes as NOREAD)", iPend);
    }
  }
  CTR_SamplerChkFinishReadback( pCap);
}

/* ---- screenshot colour probe (B36 redesign, patch 43 C1/C2) ----- */
/* B35's three arms are replaced per the regression census and
 * the colour-mechanism research:
 *   A  -- CONTROL: the shipped B34/B35 configuration (PPF
 *         convert, RGB565 out), re-measured so the run carries
 *         its own baseline.
 *   Bp -- the present-identical capture (PPF, IN RGBA8, OUT
 *         RGBA8 -- the CTR_DISPLAY_TRANSFER_FLAGS word) + CPU
 *         conversion, with the per-byte-position census. This
 *         is the C3 sender primitive, measured as an arm.
 *   The B35 RAW_COPY arm is REMOVED, not retried (C1d): the
 *         research proved it void by construction (under
 *         texture-copy semantics its dimension words read as
 *         linesize/gap; the job moved no bytes). Its one-shot
 *         replacement is the Bpp known-answer check below,
 *         which nothing depends on.
 *   Bbars -- authored colour bars through the production
 *         target (drawn by the wrapper at the EndFrame seam,
 *         SAMPLERCHK-style), captured under arm-A flags and Bp
 *         flags back-to-back and censused per patch against
 *         the research's prediction table: the six patches
 *         separate the field-cycle mechanism from a plain
 *         channel swap in one run (gold is the discriminator:
 *         cycle predicts (31,45,0) read as (45>>1..) -- the
 *         patch doc carries the full table).
 * All arms fire only on a settled queue (C1a) and every
 * transfer is funnel-stamped (C1b). Armed once by the sampler
 * at the first periodic-still moment; runs back-to-back here. */
static volatile BOOL Sam3DS_bColourArmed = FALSE;
static BOOL Sam3DS_bColourDone = FALSE;
/* SAM3DS B37 (patch 44, carried hardening -- named in the
 * e3-carried design as optional, taken here with its reason):
 * B36's only colour attempt was spent at the first settle gate
 * (pend=4, during distress) because Sam3DS_bColourDone latched
 * BEFORE the gate, so the settled menu later in the run never
 * got an attempt. B37 unlatches on the settle-skip return only,
 * bounded at 12 attempts (the sampler's ~5 s slot cadence --
 * about a minute of retries), after which the latch sets as
 * before. The probe machinery itself is unchanged. */
static INDEX Sam3DS_ctColourAttempts = 0;
#define SAM3DS_COLOUR_MAX_ATTEMPTS 12

static void Sam3DSWitnessColourCensus( const char *strVariant,
                                       const u16 *pFrame565,
                                       const u32 *pRawRGBA8)
{
  INDEX ctRnz=0, ctGnz=0, ctBnz=0;
  unsigned long long ullR=0, ullG=0, ullB=0;
  for( INDEX i=0; i<200*120; i++) {
    const u16 px = pFrame565[i];
    const INDEX iR = (px>>11) & 0x1F;
    const INDEX iG = (px>>5) & 0x3F;
    const INDEX iB = px & 0x1F;
    if( iR) ctRnz++;
    if( iG) ctGnz++;
    if( iB) ctBnz++;
    ullR += (unsigned)iR; ullG += (unsigned)iG; ullB += (unsigned)iB;
  }
  if( pRawRGBA8!=NULL) {
    INDEX ctBnz0=0, ctBnz1=0, ctBnz2=0, ctBnz3=0;
    const u8 *pubRaw = (const u8*)pRawRGBA8;
    for( INDEX i=0; i<400*240; i++) {
      if( pubRaw[i*4+0]) ctBnz0++;
      if( pubRaw[i*4+1]) ctBnz1++;
      if( pubRaw[i*4+2]) ctBnz2++;
      if( pubRaw[i*4+3]) ctBnz3++;
    }
    Sam3DSWitnessPrintf(
      "W31COLOUR variant=%s rnz=%d gnz=%d bnz=%d rsum=%llu "
      "gsum=%llu bsum=%llu bytenz=%d,%d,%d,%d",
      strVariant, (int)ctRnz, (int)ctGnz, (int)ctBnz,
      ullR, ullG, ullB,
      (int)ctBnz0, (int)ctBnz1, (int)ctBnz2, (int)ctBnz3);
  } else {
    Sam3DSWitnessPrintf(
      "W31COLOUR variant=%s rnz=%d gnz=%d bnz=%d rsum=%llu "
      "gsum=%llu bsum=%llu",
      strVariant, (int)ctRnz, (int)ctGnz, (int)ctBnz,
      ullR, ullG, ullB);
  }
}

/* send Sam3DS_pShotFrame (200x120 RGB565) as a W2SHOT frame */
static void Sam3DSColourSendFrame( const char *strReason)
{
  const INDEX ctBytes  = 200 * 120 * (INDEX)sizeof(u16);
  const INDEX ctChunks = (ctBytes + SAM3DS_SHOT_CHUNK - 1) / SAM3DS_SHOT_CHUNK;
  Sam3DS_ulShotFrameId++;
  {
    char strHead[192];
    snprintf( strHead, sizeof(strHead),
      SAM3DS_WITNESS_TAG " W2SHOT frame=%u w=200 h=120 fmt=RGB565 "
      "chunks=%d bytes=%d t=%llu reason=%s",
      (unsigned)Sam3DS_ulShotFrameId, (int)ctChunks, (int)ctBytes,
      (unsigned long long)osGetTime(), strReason);
    Sam3DSWitnessEmit( strHead);
  }
  {
    static u8 aChunk[SAM3DS_SHOT_CHUNK + 96];
    for( INDEX iChunk=0; iChunk<ctChunks; iChunk++) {
      const INDEX iOff = iChunk * SAM3DS_SHOT_CHUNK;
      INDEX ctPayload = ctBytes - iOff;
      if( ctPayload > SAM3DS_SHOT_CHUNK) ctPayload = SAM3DS_SHOT_CHUNK;
      const int iHead = snprintf( (char*)aChunk, 96,
        SAM3DS_WITNESS_TAG " W2CHUNK frame=%u idx=%d off=%d\n",
        (unsigned)Sam3DS_ulShotFrameId, (int)iChunk, (int)iOff);
      if( iHead<0) { Sam3DS_ctShotFailed++; continue; }
      memcpy( aChunk + iHead, (const u8*)Sam3DS_pShotFrame + iOff,
              (size_t)ctPayload);
      const int iSent = sendto( Sam3DS_iWitnessSock, aChunk,
                                (size_t)(iHead + ctPayload), 0,
                                (const struct sockaddr*)&Sam3DS_sinWitness,
                                sizeof(Sam3DS_sinWitness));
      if( iSent == iHead + ctPayload) Sam3DS_ctShotChunks++;
      else Sam3DS_ctShotFailed++;
      if( iChunk+1<ctChunks) {
        svcSleepThread( Sam3DS_bDiscAdopted ? 1000000LL : 4000000LL);
      }
    }
    Sam3DS_ctShotFrames++;
  }
}

static void Sam3DSWitnessColourSend( INDEX iVariant)
{
  // iVariant: 1 = A (control, RGB565 out), 3 = Bp (RGBA8 + CPU)
  if( Sam3DS_bShotDead) return;
  if( CTR_pTarget==NULL || CTR_pTarget->frameBuf.colorBuf==NULL) return;
  if( Sam3DS_iWitnessSock<0) return;
  if( !Sam3DSWitnessShotEnsureBuffers()) return;
  if( CTR_bInFrame && !Sam3DSWitnessWaitFrameClosed( 2000)) return;
  if( iVariant==1) {
    if( !Sam3DSShotXfer565( "colourA")) return;
    // the B35 arm-A downscale, unchanged (control fidelity)
    for( INDEX oy=0; oy<120; oy++) {
      for( INDEX ox=0; ox<200; ox++) {
        INDEX iR=0, iG=0, iB=0;
        for( INDEX dy=0; dy<2; dy++) {
          for( INDEX dx=0; dx<2; dx++) {
            const u16 px = Sam3DS_pShotStage[(2*ox+dx)*240 + (239-(2*oy+dy))];
            iR += (px>>11) & 0x1F;
            iG += (px>>5) & 0x3F;
            iB += px & 0x1F;
          }
        }
        Sam3DS_pShotFrame[oy*200+ox] = (u16)(
          (((iR+2)/4)<<11) | (((iG+2)/4)<<5) | ((iB+2)/4));
      }
    }
    Sam3DSWitnessColourCensus( "A-cur565", Sam3DS_pShotFrame, NULL);
    Sam3DSColourSendFrame( "colourA");
  } else {
    if( !Sam3DSWitnessCaptureTopRGBA8( "colourB")) return;
    Sam3DSConvertCapture565( Sam3DS_pShotFrame, FALSE);
    Sam3DSWitnessColourCensus( "Bp-ppf-rgba8", Sam3DS_pShotFrame,
                               Sam3DS_pProbeStage);
    Sam3DSColourSendFrame( "colourB");
  }
}

/* Bpp: the one-shot known-answer raw-copy capability check.
 * A pattern-filled linear source is copied to a zeroed linear
 * destination twice: (1) with arm B's exact call shape
 * (C3D_SyncDisplayTransfer, RAW_COPY, GX_BUFFER_DIM(400,240)
 * on both sides), (2) with C3D_SyncTextureCopy and an explicit
 * byte size. Match counts print; nothing depends on either. */
static void Sam3DSColourKnownAnswer(void) __attribute__((unused));
static void Sam3DSColourKnownAnswer(void)
{
  u32 *pSrc = (u32*)linearAlloc( 400*240*sizeof(u32));
  u32 *pDst = (u32*)linearAlloc( 400*240*sizeof(u32));
  if( pSrc==NULL || pDst==NULL) {
    if( pSrc!=NULL) linearFree( pSrc);
    if( pDst!=NULL) linearFree( pDst);
    Sam3DSWitnessPrintf( "W31COLOURK skipped: staging alloc failed");
    return;
  }
  for( INDEX i=0; i<400*240; i++) {
    pSrc[i] = 0xFF000000u | ((u32)i * 2654435761u >> 8);
  }
  GSPGPU_FlushDataCache( pSrc, 400*240*sizeof(u32));
  const u32 ulFlagsRaw =
    GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) |
    GX_TRANSFER_RAW_COPY(1) |
    GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
    GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8) |
    GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO);
  memset( pDst, 0, 400*240*sizeof(u32));
  GSPGPU_FlushDataCache( pDst, 400*240*sizeof(u32));
  Sam3DSShotXferNote( "colourK1", TRUE);
  C3D_SyncDisplayTransfer( pSrc, GX_BUFFER_DIM(400, 240),
                           pDst, GX_BUFFER_DIM(400, 240), ulFlagsRaw);
  Sam3DSShotXferNote( "colourK1", FALSE);
  GSPGPU_InvalidateDataCache( pDst, 400*240*sizeof(u32));
  INDEX ctMatchRaw = 0;
  for( INDEX i=0; i<400*240; i++) if( pDst[i]==pSrc[i]) ctMatchRaw++;
  memset( pDst, 0, 400*240*sizeof(u32));
  GSPGPU_FlushDataCache( pDst, 400*240*sizeof(u32));
  Sam3DSShotXferNote( "colourK2", TRUE);
  C3D_SyncTextureCopy( pSrc, GX_BUFFER_DIM(400, 240),
                       pDst, GX_BUFFER_DIM(400, 240),
                       400*240*sizeof(u32), 0);
  Sam3DSShotXferNote( "colourK2", FALSE);
  GSPGPU_InvalidateDataCache( pDst, 400*240*sizeof(u32));
  INDEX ctMatchTex = 0;
  for( INDEX i=0; i<400*240; i++) if( pDst[i]==pSrc[i]) ctMatchTex++;
  Sam3DSWitnessPrintf(
    "W31COLOURK rawcopy_match=%d texcopy_match=%d of=%d",
    (int)ctMatchRaw, (int)ctMatchTex, 400*240);
  linearFree( pSrc);
  linearFree( pDst);
}

/* the bars census: six authored patches, means in 565 units.
 * Patch i covers landscape x in [16+i*64, 48+i*64], y in
 * [100,140] of the bars the wrapper draws (bar i spans
 * x in [8+i*64, 56+i*64], y in [60,180] -- the census window
 * sits well inside every bar). Expectations (565 units):
 * R (31,0,0), G (0,63,0), B (0,0,31), white (31,63,31),
 * gold (31,45,0), dark warm (16,2,2). */
static const INDEX Sam3DS_aiBarsExpect[6][3] = {
  { 31, 0, 0 }, { 0, 63, 0 }, { 0, 0, 31 },
  { 31, 63, 31 }, { 31, 45, 0 }, { 16, 2, 2 } };
static void Sam3DSColourBarsCensus( const char *strArm, BOOL bRGBA8)
{
  for( INDEX iPatch=0; iPatch<6; iPatch++) {
    unsigned long long ullR=0, ullG=0, ullB=0;
    INDEX ctPx = 0;
    for( INDEX y=100; y<140; y++) {
      for( INDEX x=16+iPatch*64; x<48+iPatch*64; x++) {
        if( bRGBA8) {
          const u8 *pubPx = (const u8*)Sam3DS_pProbeStage
            + ((size_t)x*240 + (239-y))*4;
          ullR += pubPx[3]>>3; ullG += pubPx[2]>>2; ullB += pubPx[1]>>3;
        } else {
          const u16 px = Sam3DS_pShotStage[x*240 + (239-y)];
          ullR += (px>>11) & 0x1F;
          ullG += (px>>5) & 0x3F;
          ullB += px & 0x1F;
        }
        ctPx++;
      }
    }
    Sam3DSWitnessPrintf(
      "W31COLOURB arm=%s patch=%d mean=(%d,%d,%d) expect=(%d,%d,%d)",
      strArm, (int)iPatch,
      (int)(ullR/ctPx), (int)(ullG/ctPx), (int)(ullB/ctPx),
      (int)Sam3DS_aiBarsExpect[iPatch][0],
      (int)Sam3DS_aiBarsExpect[iPatch][1],
      (int)Sam3DS_aiBarsExpect[iPatch][2]);
  }
}

static void Sam3DSWitnessColourRun(void)
{
  Sam3DS_bColourArmed = FALSE;
  Sam3DS_bColourDone = TRUE;
  if( Sam3DS_bWitnessStop) return;
  /* C1a: the whole probe is an arm -- it fires only on a
   * settled queue. If the queue never settles, the probe
   * completes as a named skip instead of entering a transfer
   * against a distressed queue. */
  if( !Sam3DSShotQueueSettled( 3000)) {
    int iPend, iMax;
    CTR_GxQueuePending( &iPend, &iMax);
    /* SAM3DS B37: bounded retry-on-skip (see the attempts
     * counter's comment above). The skip line carries the
     * attempt count so a run's colour history reads whole. */
    Sam3DS_ctColourAttempts++;
    if( Sam3DS_ctColourAttempts < SAM3DS_COLOUR_MAX_ATTEMPTS) {
      Sam3DS_bColourDone = FALSE;
    }
    Sam3DSWitnessPrintf(
      "W31COLOUR skipped: queue not settled pend=%d try=%d/%d",
      iPend, (int)Sam3DS_ctColourAttempts,
      SAM3DS_COLOUR_MAX_ATTEMPTS);
    return;
  }
  Sam3DSWitnessColourSend( 1);   // A control
  if( Sam3DS_bWitnessStop) return;
  Sam3DSWitnessColourSend( 3);   // Bp
  if( Sam3DS_bWitnessStop) return;
  /* SAM3DS B43 (patch 50): Bpp REMOVED -- convicted as the
   * pre-first-frame park of B39-B42. Its arm (1) is a type-3
   * display transfer with GX_TRANSFER_RAW_COPY(1) (flags=8);
   * B42's HEAL line printed the stuck queue entry and it is this
   * call, byte for byte (in/out 400x240, flags 00000008). The
   * PPF never raised its completion; the shot thread parked in
   * gspWaitForPPF, the queue stayed one short, and every later
   * GX command (B42's three heal DMAs) queued behind it in the
   * GSP module and never ran. Patch 43 had already ruled
   * "the RAW_COPY arm is REMOVED, not retried"; Bpp brought the
   * same call shape back. Design: phase2/build43/ppf-wedge-design.md. */
  if( Sam3DS_bWitnessStop) return;
  /* Bbars: arm the wrapper bars, wait for a presented bars
   * frame, then capture under both flag sets back-to-back
   * (the bars keep redrawing while armed, so both captures
   * read bars frames). */
  CTR_ColourBarsArm();
  INDEX iWaitMs = 0;
  while( !CTR_ColourBarsDrawn() && iWaitMs<3000
         && !Sam3DS_bWitnessStop) {
    svcSleepThread( 5000000LL);   // 5 ms
    iWaitMs += 5;
  }
  if( CTR_ColourBarsDrawn()
      && Sam3DSWitnessWaitFrameClosed( 2000)
      && Sam3DSShotQueueSettled( 2000)) {
    if( Sam3DSShotXfer565( "barsA")) Sam3DSColourBarsCensus( "A", FALSE);
    if( Sam3DSWitnessCaptureTopRGBA8( "barsB")) {
      Sam3DSColourBarsCensus( "Bp", TRUE);
    }
  } else {
    Sam3DSWitnessPrintf(
      "W31COLOURB skipped: bars frame not presented or queue "
      "not settled");
  }
  CTR_ColourBarsRelease();
}

#if SAM3DS_WITNESS_VIDEO
/* ---- W2VID video sender (LIVE-VIEW-DESIGN section 5.3) ----------- */
/* Budget audit (section 5.1, hard gates):
 *   B1 memory: exactly two new linearAllocs of 48,000 B (the
 *     ACKed delta base + the last-sent picture), never freed,
 *     never grown; the gather buffer is the stills sender's
 *     pre-existing Sam3DS_pShotFrame malloc -- video adds
 *     96,000 B total, not a byte more. State below is ~100 B.
 *   B2 frame loop: untouched -- no new engine call sites; all
 *     capture/encode/send happens here on the shot thread.
 *   B3 drop-don't-block: a capture that finds a frame open is
 *     dropped, never deferred; park stills pre-empt (the shot
 *     proc serves the stills slot before any video step).
 *   B5 transport: the one bound socket, the sampler's one
 *     recvfrom drain, one sockaddr_in, one timestamp set. */
static u16  *Sam3DS_pVidBase = NULL;   // last ACKed picture
static u16  *Sam3DS_pVidLast = NULL;   // last sent picture
static BOOL  Sam3DS_bVidDead = FALSE;
static ULONG Sam3DS_ulVidFrameId = 0;  // last sent frame id
static ULONG Sam3DS_ulVidBaseId = 0;   // frame id pVidBase holds (0 = none)
static BOOL  Sam3DS_bVidForceKey = FALSE;
static BOOL  Sam3DS_bVidWasLive = FALSE;
static u64   Sam3DS_tmVidNextMs = 0;
static u64   Sam3DS_tmVidLastKeyMs = 0;
static INDEX Sam3DS_iVidAvgT = 0;      // rolling capture+encode avg, tenths of ms
static INDEX Sam3DS_ctVidFrames = 0;

static INDEX Sam3DSVidLadderCap( void)
{
  // design section 5.1 B2: >3 ms rolling avg steps the rate
  // down 5 -> 2 -> 1 Hz -> stills-only; 10 Hz only while the
  // average holds at or under 1.5 ms.
  if( Sam3DS_iVidAvgT<=15)  return 10;
  if( Sam3DS_iVidAvgT<=30)  return 5;
  if( Sam3DS_iVidAvgT<=60)  return 2;
  if( Sam3DS_iVidAvgT<=120) return 1;
  return 0;
}

static void Sam3DSWitnessVideoStep(void)
{
  const u64 tmNow = osGetTime();
  // gates outrank the app's ask (protocol section 7.3): video
  // runs only while the app asked for live AND a unicast target
  // is adopted; while broadcast the sender stays in stills mode.
  if( Sam3DS_bVidDead || Sam3DS_iVidModeReq!=1
      || !Sam3DS_bDiscAdopted) {
    Sam3DS_bVidWasLive = FALSE;
    Sam3DS_tmVidNextMs = tmNow + 250;
    return;
  }
  if( CTR_pTarget==NULL || CTR_pTarget->frameBuf.colorBuf==NULL
      || Sam3DS_iWitnessSock<0) {
    Sam3DS_tmVidNextMs = tmNow + 250;
    return;
  }
  if( !Sam3DSWitnessShotEnsureBuffers()) {
    Sam3DS_tmVidNextMs = tmNow + 250;
    return;
  }
  if( Sam3DS_pVidBase==NULL) {
    Sam3DS_pVidBase = (u16*)linearAlloc( 200*120*sizeof(u16));
    Sam3DS_pVidLast = (u16*)linearAlloc( 200*120*sizeof(u16));
    if( Sam3DS_pVidBase==NULL || Sam3DS_pVidLast==NULL) {
      Sam3DS_bVidDead = TRUE;
      Sam3DSWitnessPrintf(
        "W31SHOTSTAT vid sender off: video buffer alloc failed");
      return;
    }
    memset( Sam3DS_pVidBase, 0, 200*120*sizeof(u16));
    memset( Sam3DS_pVidLast, 0, 200*120*sizeof(u16));
  }
  /* ACK bookkeeping (the receiver's semantics, wvideo.py: only
   * COMPLETE frames advance its base, and it ACKs the newest
   * complete frame it holds): an ACK naming our last sent frame
   * promotes that picture to the base -- a pointer swap, no
   * copy. An ACK naming our current base is a no-op (the common
   * re-send). An ACK naming anything else is a base we no
   * longer hold a picture of: the next frame keys. */
  {
    const ULONG ulAck = Sam3DS_ulVidAckId;
    if( ulAck!=0 && ulAck==Sam3DS_ulVidFrameId
        && ulAck!=Sam3DS_ulVidBaseId) {
      u16 *pTmp = Sam3DS_pVidBase;
      Sam3DS_pVidBase = Sam3DS_pVidLast;
      Sam3DS_pVidLast = pTmp;
      Sam3DS_ulVidBaseId = ulAck;
    } else if( ulAck!=0 && ulAck!=Sam3DS_ulVidBaseId
               && ulAck!=Sam3DS_ulVidFrameId) {
      Sam3DS_bVidForceKey = TRUE;
    }
  }
  if( CTR_bInFrame) {
    // drop, never defer into a frame (B3); retry next period
    Sam3DS_tmVidNextMs = tmNow + 100;
    return;
  }
  const u64 tmVidStart = osGetTime();
  // capture: SAM3DS B36 (patch 43, C3) -- through the shared
  // RGBA8 primitive + CPU conversion into the last-sent picture
  // buffer, exactly like stills (one capture primitive for the
  // whole witness path, per the w2vid spec section 5.1
  // factoring). The B5 budget is unchanged: no new buffers --
  // the probe staging pre-exists for SAMPLERCHK.
  if( !Sam3DSWitnessCaptureTopRGBA8( "vid")) {
    Sam3DS_tmVidNextMs = tmNow + 250;
    return;
  }
  Sam3DSConvertCapture565( Sam3DS_pVidLast, FALSE);
  // keyframe: at live entry, on the app's key=1, on base
  // mismatch, and at least every 2 s (design section 5.3)
  const BOOL bKey = !Sam3DS_bVidWasLive || Sam3DS_bVidKeyReq
    || Sam3DS_bVidForceKey || Sam3DS_ulVidBaseId==0
    || (tmNow - Sam3DS_tmVidLastKeyMs >= 2000);
  Sam3DS_bVidKeyReq = FALSE;
  Sam3DS_bVidForceKey = FALSE;
  const u16 *pStream = NULL;
  INDEX ctStreamBytes = 0;
  INDEX ctTiles = 0;
  char strMap[31] = "";
  if( bKey) {
    pStream = Sam3DS_pVidLast;   // tiles in order = the picture
    ctStreamBytes = 200*120*(INDEX)sizeof(u16);
    ctTiles = 120;
  } else {
    // delta: exact memcmp per 20x10 tile against the ACKed
    // base; changed tiles gathered ascending into the stills
    // frame buffer (the B1 gather buffer)
    u8 aMapBytes[15];
    memset( aMapBytes, 0, sizeof(aMapBytes));
    u16 *pGather = Sam3DS_pShotFrame;
    INDEX iW = 0;
    for( INDEX iTile=0; iTile<120; iTile++) {
      const INDEX iTX = (iTile % 10) * 20;    // 10 tiles per row
      const INDEX iTY = (iTile / 10) * 10;    // 12 tile rows
      BOOL bDiff = FALSE;
      for( INDEX iRow=0; iRow<10 && !bDiff; iRow++) {
        const u16 *pNew = Sam3DS_pVidLast + (iTY+iRow)*200 + iTX;
        const u16 *pOld = Sam3DS_pVidBase + (iTY+iRow)*200 + iTX;
        if( memcmp( pNew, pOld, 20*sizeof(u16))!=0) bDiff = TRUE;
      }
      if( !bDiff) continue;
      for( INDEX iRow=0; iRow<10; iRow++) {
        memcpy( pGather + iW + iRow*20,
                Sam3DS_pVidLast + (iTY+iRow)*200 + iTX,
                20*sizeof(u16));
      }
      iW += 200;
      ctTiles++;
      aMapBytes[iTile/8] |= (u8)(1u << (iTile%8));
    }
    for( INDEX iB=0; iB<15; iB++) {
      snprintf( strMap + iB*2, 3, "%02x", (unsigned)aMapBytes[iB]);
    }
    pStream = Sam3DS_pShotFrame;
    ctStreamBytes = ctTiles * 400;
  }
  const ULONG ulFrameId = Sam3DS_ulVidFrameId + 1;
  const INDEX ctChunks = (ctStreamBytes + SAM3DS_SHOT_CHUNK - 1)
                         / SAM3DS_SHOT_CHUNK;
  {
    char strHead[320];
    if( bKey) {
      snprintf( strHead, sizeof(strHead),
        SAM3DS_WITNESS_TAG " W2VID frame=%u w=200 h=120 "
        "fmt=RGB565 enc=TDELTA key=1 chunks=%d bytes=%d t=%llu",
        (unsigned)ulFrameId, (int)ctChunks, (int)ctStreamBytes,
        (unsigned long long)tmNow);
    } else {
      snprintf( strHead, sizeof(strHead),
        SAM3DS_WITNESS_TAG " W2VID frame=%u w=200 h=120 "
        "fmt=RGB565 enc=TDELTA key=0 base=%u map=%s chunks=%d "
        "bytes=%d t=%llu",
        (unsigned)ulFrameId, (unsigned)Sam3DS_ulVidBaseId, strMap,
        (int)ctChunks, (int)ctStreamBytes,
        (unsigned long long)tmNow);
    }
    Sam3DSWitnessEmit( strHead);
  }
  {
    static u8 aChunk[SAM3DS_SHOT_CHUNK + 96];
    for( INDEX iChunk=0; iChunk<ctChunks; iChunk++) {
      const INDEX iOff = iChunk * SAM3DS_SHOT_CHUNK;
      INDEX ctPayload = ctStreamBytes - iOff;
      if( ctPayload > SAM3DS_SHOT_CHUNK) ctPayload = SAM3DS_SHOT_CHUNK;
      const int iHead = snprintf( (char*)aChunk, 96,
        SAM3DS_WITNESS_TAG " W2VCHUNK frame=%u idx=%d off=%d\n",
        (unsigned)ulFrameId, (int)iChunk, (int)iOff);
      if( iHead<0) continue;
      memcpy( aChunk + iHead, (const u8*)pStream + iOff,
              (size_t)ctPayload);
      sendto( Sam3DS_iWitnessSock, aChunk,
              (size_t)(iHead + ctPayload), 0,
              (const struct sockaddr*)&Sam3DS_sinWitness,
              sizeof(Sam3DS_sinWitness));
      // unicast pacing (video only runs adopted): 1 ms
      if( iChunk+1<ctChunks) svcSleepThread( 1000000LL);
    }
  }
  Sam3DS_ulVidFrameId = ulFrameId;
  if( bKey) Sam3DS_tmVidLastKeyMs = tmNow;
  Sam3DS_bVidWasLive = TRUE;
  Sam3DS_ctVidFrames++;
  // cost accounting + the ladder (B2): vidms= joins SHOTSTAT
  const INDEX iVidMs = (INDEX)(osGetTime() - tmVidStart);
  if( Sam3DS_ctVidFrames<=1) Sam3DS_iVidAvgT = iVidMs * 10;
  else Sam3DS_iVidAvgT = (Sam3DS_iVidAvgT*7 + iVidMs*10) / 8;
  INDEX iRate = Sam3DS_iVidRateReq;
  const INDEX iCap = Sam3DSVidLadderCap();
  if( iRate>iCap) iRate = iCap;
  if( (Sam3DS_ctVidFrames % 12)==0 || bKey) {
    Sam3DSWitnessPrintf(
      "W31SHOTSTAT vid frame=%u rate=%d vidms=%d avg=%d.%d "
      "key=%d tiles=%d",
      (unsigned)ulFrameId, (int)iRate, (int)iVidMs,
      (int)(Sam3DS_iVidAvgT/10), (int)(Sam3DS_iVidAvgT%10),
      bKey ? 1 : 0, (int)ctTiles);
  }
  if( iRate<=0) {
    // ladder floor: stills-only until the average recovers --
    // the average only moves when frames are measured, so
    // probe again at the slowest cadence instead of never.
    Sam3DS_tmVidNextMs = osGetTime() + 1000;
  } else {
    Sam3DS_tmVidNextMs = osGetTime() + (1000 / iRate);
  }
}
#endif // SAM3DS_WITNESS_VIDEO

static void Sam3DSWitnessShotProc( void *pvArg)
{
  (void)pvArg;
  while( !Sam3DS_bWitnessStop) {
#if SAM3DS_WITNESS_VIDEO
    // while video is live the wake cadence tightens to 50 ms so
    // the step deadlines (200 ms at 5 Hz) are met; otherwise the
    // B32 500 ms poll stands and stills behaviour is unchanged.
    const BOOL bVidHot = (Sam3DS_iVidModeReq==1
                          && Sam3DS_bDiscAdopted);
    LightEvent_WaitTimeout( &Sam3DS_evShot,
                            bVidHot ? 50000000LL : 500000000LL);
#else
    LightEvent_WaitTimeout( &Sam3DS_evShot, 500000000LL);   // 500 ms
#endif
    if( Sam3DS_bWitnessStop) break;
    /* SAM3DS B35: service order on every wake -- SAMPLERCHK
     * readback (one-shot, evidence), the stills slot (park
     * pre-empts everything), the colour probe (one-shot), then
     * the video step if its deadline has come. */
    if( Sam3DS_bSamplerChkReq) {
      Sam3DS_bSamplerChkReq = FALSE;
      Sam3DSWitnessSamplerChkExecute();
      continue;
    }
    const INDEX iReq = Sam3DS_iShotRequest;
    if( iReq==0) {
      if( Sam3DS_bColourArmed) { Sam3DSWitnessColourRun(); continue; }
#if SAM3DS_WITNESS_VIDEO
      if( (s64)(osGetTime() - Sam3DS_tmVidNextMs)>=0) {
        Sam3DSWitnessVideoStep();
      }
#endif
      continue;
    }
    Sam3DS_iShotRequest = 0;
    Sam3DS_ctShotRequested++;
    if( CTR_bInFrame && iReq!=2) {
      // periodic frame: dropped, never deferred into a frame --
      // another comes in 5 s, it is expendable by design.
      Sam3DS_ctShotDropped++;
      continue;
    }
    if( CTR_bInFrame) {
      /* SAM3DS B33 gate fix 2: a PARK request is not expendable
       * -- it is the episode's one money shot, and the first
       * version of this thread dropped it whenever a frame
       * happened to be open at pickup (the TSE gate's load
       * episode lost its frame in both gate runs: during a load,
       * hook frames are open much of the time). The shot thread
       * may WAIT for the frame to close -- it is not the game
       * thread, and waiting costs it nothing the game can feel.
       * Bounded at 2 s: if the frame never closes, the capture
       * would have to enter the queued-copy trap (a transfer
       * queued into the game's own command buffer), and the
       * trap rule outranks the picture -- the request drops,
       * counted. (A park that sits mid-frame forever therefore
       * gets no frame; B31/B32's terminal parks sit between
       * frames, where this wait returns immediately.)
       * SAM3DS B35: the wait is Sam3DSWitnessWaitFrameClosed
       * above -- same budget, same discipline. */
      if( !Sam3DSWitnessWaitFrameClosed( 2000)) {
        Sam3DS_ctShotDropped++;
        continue;
      }
    }
    Sam3DSWitnessShotSend( iReq==2);
    /* SAM3DS B33: per-frame send budget -- after any frame, the
     * shot thread rests 200 ms before it may start another, so
     * even a request-happy sampler cannot turn this thread into
     * a continuous transmitter. */
    svcSleepThread( 200000000LL);   // 200 ms
  }
}

/* Returns TRUE when the request was accepted into the slot.
 * SAM3DS B33 gate fix: the sampler's park request used to mark
 * its episode served at REQUEST time, so a park request that
 * lost the slot race to an in-flight periodic frame (the TSE
 * gate's load episode) was dropped and never retried -- zero
 * money shots for that episode. Acceptance is now the latch:
 * the sampler retries on later samples of the same episode
 * until the slot takes it, and the episode is served exactly
 * once, by the send itself. */
static BOOL Sam3DSWitnessShotRequest( INDEX iFull)
{
  if( Sam3DS_thrShot==NULL || Sam3DS_bShotDead) return FALSE;
  if( Sam3DS_iShotRequest!=0) {   // one in flight is enough
    Sam3DS_ctShotDropped++;
    return FALSE;
  }
  Sam3DS_iShotRequest = iFull ? 2 : 1;
  LightEvent_Signal( &Sam3DS_evShot);
  return TRUE;
}
#endif // SAM3DS_WITNESS_NET && SAM3DS_WITNESS_SHOT

#if !(SAM3DS_WITNESS_NET && SAM3DS_WITNESS_SHOT)
/* SAM3DS B35 (patch 42): without the shot thread the SAMPLERCHK
 * readback can never execute -- complete the probe at once
 * with a NULL staging pointer so its lines print NOREAD. */
void Sam3DSWitnessSamplerChkRequest(void)
{
  CTR_SamplerChkFinishReadback( NULL);
}
#endif


/* ================================================================== */
/* SAM3DS B36 (patch 43, M1/M2): the park probe -- the M2 decisive  */
/* test and the watchdog re-kick in one mechanism. On a park         */
/* classification (engine layer still >= 2 s, the ring-dump          */
/* moment), the sampler:                                             */
/*  (a) dumps the stuck queue slot: 32 bytes of                      */
/*      entries[lastEntry] -- the type byte names the command        */
/*      class whose completion event is missing, and garbled         */
/*      bytes would convict the concurrent-add race (L2);            */
/*  (b) reads curEntry/numEntries/lastEntry raw (the consistency     */
/*      read);                                                       */
/*  (c) submits ONE minimal counted-class command through the raw    */
/*      queue -- a 32-byte GX DMA (type 0, the GX_RequestDma         */
/*      command word) via gxCmdQueueAdd + gxCmdQueueRun, never       */
/*      via C3D_SyncDisplayTransfer -- and re-reads gxpend           */
/*      250 ms later. The DMA is also the re-kick (M2): if the       */
/*      park is a lost completion count, this event pays it and      */
/*      the begin it starves returns. One probe per park episode,    */
/*      never a loop.                                                */
/* Outcomes (research section 5.1): pend falls = the count was       */
/* payable (then: engine recovers -> outcome=healed, printed at      */
/* the live edge; engine still parked 1 s later ->                   */
/* outcome=paid-but-parked, the accounting loss proven in the        */
/* act); pend unchanged/rises = no completion arrived for the        */
/* new entry either (outcome=no-complete; the hardware-hang           */
/* channel revives).                                                 */
/* ================================================================== */
static u32 *Sam3DS_pProbeDmaSrc = NULL;
static u32 *Sam3DS_pProbeDmaDst = NULL;
static BOOL  Sam3DS_bParkProbed = FALSE;
static BOOL  Sam3DS_bParkOutcomeLogged = FALSE;
static INDEX Sam3DS_iPendAtProbe = -1;
static BOOL  Sam3DS_bProbePaid = FALSE;
static u64   Sam3DS_tmProbeMs = 0;

/* ================================================================== */
/* SAM3DS B37 (patch 44, E2 instruments 1+3): the wedge split.       */
/* Instrument 1 -- the GSP module's own command-buffer header for    */
/* the queue citro3d submits through. gspSharedMem/gspThreadId are   */
/* statics inside libctru's gspgpu.c -- local symbols in the linked  */
/* libctru.a, NOT linkable from the app (nm-verified). But           */
/* GSPGPU_RegisterInterruptRelayQueue IS exported: a second          */
/* registration from this process returns a handle to the SAME       */
/* shared-memory block plus our own thread id. Map the block         */
/* ourselves (the mappableAlloc+svcMapMemoryBlock sequence gspInit   */
/* uses) and read libctru's slot by elimination: registrations are   */
/* numbered densely from 0 and libctru's is the only one predating   */
/* ours. We never submit through our registration and never wait on  */
/* its event. Design: phase2/build37-notes/e2-instruments-design.md. */
/* ================================================================== */
static void    *Sam3DS_pGspShm       = NULL;  // our mapping of the GSP shared block
static Handle   Sam3DS_hGspShm       = 0;
static Handle   Sam3DS_hGspEvent     = 0;     // our relay event: KEPT for the
                                              // process lifetime (see below)
static int      Sam3DS_iGspMyTid     = -1;    // our registration's id
static int      Sam3DS_iGspQueueTid  = -1;    // libctru's id (the citro3d queue's)
static BOOL     Sam3DS_bGspArmTried  = FALSE;

static void Sam3DSGspArmIfNeeded( void)
{
  if( Sam3DS_pGspShm!=NULL || Sam3DS_bGspArmTried) return;
  Sam3DS_bGspArmTried = TRUE;   // one attempt per sampler start;
                                // the park path re-arms on failure
  /* SAM3DS B37 GATE FIX (patch 44): the first B37 gate run
   * wedged pre-menu -- gxpend pinned at 2, one draw ever --
   * with this arm as the only new GSP actor: it armed at
   * sampler start, BEFORE libctru's gspInit, took tid 0 for
   * itself, and closed its relay event immediately. The
   * bisect build (arm calls disabled, everything else
   * identical) passed the same point in ~4 minutes
   * (1,419-line log, menu reached). Two hardenings, both
   * named in the design doc's own risk note:
   *  (1) the caller now arms ONLY after the engine layer has
   *      ended at least one frame -- libctru's registration
   *      provably exists and ours is the second, as designed;
   *  (2) the relay event handle is KEPT in a static for the
   *      process lifetime, exactly as libctru keeps its own --
   *      never closed. */
  Handle hEvent = 0;
  if( R_FAILED( svcCreateEvent( &hEvent, RESET_ONESHOT))) return;
  u8 bTid = 0xFF;
  Handle hShm = 0;
  Result rc = GSPGPU_RegisterInterruptRelayQueue(
                hEvent, 0x1, &hShm, &bTid);   // flags 0x1: same as gspInit
  if( R_FAILED( rc) || bTid==0xFF) {
    svcCloseHandle( hEvent);
    return;
  }
  Sam3DS_hGspEvent = hEvent;   // kept, never waited on, never closed
  void *pMap = mappableAlloc( 0x1000);
  if( pMap==NULL) return;
  if( R_FAILED( svcMapMemoryBlock( hShm, (u32)pMap,
                MEMPERM_READ, MEMPERM_DONTCARE))) {
    mappableFree( pMap);
    return;
  }
  Sam3DS_pGspShm    = pMap;
  Sam3DS_hGspShm    = hShm;
  Sam3DS_iGspMyTid  = (int)bTid;
  /* Latch libctru's slot: the plausible header (totalCommands
   * <= 15, the module cap in gspSubmitGxCommand) at the
   * lowest tid that is not ours. Print ALL four headers so a
   * wrong latch is visible in the log, not silent. */
  const volatile u32 *pBase = (const volatile u32 *)pMap;
  int iLatch = -1;
  char strHdrs[96]; int iOff = 0;
  for( int t=0; t<4; t++) {
    const u32 ulH = pBase[(0x800 + t*0x200)/4];
    iOff += snprintf( strHdrs+iOff, sizeof(strHdrs)-iOff,
                      "%s%08x", (t?",":""), (unsigned)ulH);
    if( t!=(int)bTid && ((ulH>>8)&0xFF)<=15 && iLatch<0) iLatch = t;
  }
  Sam3DS_iGspQueueTid = iLatch;
  Sam3DSWitnessPrintf(
    "W31GSPARM mytid=%d modtid=%d hdrs=%s",
    Sam3DS_iGspMyTid, Sam3DS_iGspQueueTid, strHdrs);
}

/* The header word for the citro3d queue's module buffer:
 * bits 0-7 commandIndex, bits 8-15 totalCommands
 * (gspSubmitGxCommand, gspgpu.c). Plain aligned volatile
 * read -- the module updates it concurrently; a u32 read
 * cannot tear. Returns FALSE if unarmed/unlatched. */
static BOOL Sam3DSGspModuleHeader( int *piIdx, int *piTot)
{
  if( Sam3DS_pGspShm==NULL || Sam3DS_iGspQueueTid<0) return FALSE;
  const volatile u32 *pHdr = (const volatile u32 *)
    ((const u8 *)Sam3DS_pGspShm + 0x800 + Sam3DS_iGspQueueTid*0x200);
  const u32 ulH = *pHdr;
  *piIdx = (int)(ulH & 0xFF);
  *piTot = (int)((ulH>>8) & 0xFF);
  return TRUE;
}

/* SAM3DS B37 (E2 instrument 3): the immediate-mode PPF probe.
 * gspWaitForPPF/gspWaitForEvent are unusable here -- they wait
 * unbounded on a LightEvent array that is static inside
 * gspgpu.c. Instead: gspSetEventCallback(PPF) (the slot is
 * free -- citro3d takes only VBlank0/1, renderqueue.c:104-105).
 * The GSP event thread runs the callback for every popped PPF,
 * AFTER gxCmdQueueInterrupt has counted it; the callback only
 * signals our own LightEvent, and the sampler waits on that
 * with a bounded LightEvent_WaitTimeout. Popped-but-not-
 * counted is therefore distinguishable from counted. */
static u32       *Sam3DS_pProbePpfSrc = NULL;
static u32       *Sam3DS_pProbePpfDst = NULL;
static LightEvent Sam3DS_evProbePpf;
static BOOL       Sam3DS_bPpfCbArmed = FALSE;

static void Sam3DSPpfProbeCallback( void *pvData)
{
  (void)pvData;
  // GSP event-thread context: signal only. No printf, no
  // locks, no allocation -- ever.
  LightEvent_Signal( &Sam3DS_evProbePpf);
}

static void Sam3DSWitnessParkProbe( u64 tmNowMs)
{
  if( __C3D_Context.entries==NULL || __C3D_Context.maxEntries==0) {
    Sam3DSWitnessPrintf( "W31PARK probe=unavailable (queue not up)");
    Sam3DS_bParkProbed = TRUE;
    Sam3DS_bParkOutcomeLogged = TRUE;
    return;
  }
  if( Sam3DS_pProbeDmaSrc==NULL) {
    Sam3DS_pProbeDmaSrc = (u32*)linearAlloc( 32);
    Sam3DS_pProbeDmaDst = (u32*)linearAlloc( 32);
    if( Sam3DS_pProbeDmaSrc==NULL || Sam3DS_pProbeDmaDst==NULL) {
      Sam3DSWitnessPrintf( "W31PARK probe=unavailable (dma staging)");
      Sam3DS_bParkProbed = TRUE;
      Sam3DS_bParkOutcomeLogged = TRUE;
      return;
    }
    for( INDEX i=0; i<8; i++) Sam3DS_pProbeDmaSrc[i] = 0xB3600000u + (u32)i;
    GSPGPU_FlushDataCache( Sam3DS_pProbeDmaSrc, 32);
  }
  int iPend0, iMax;
  CTR_GxQueuePending( &iPend0, &iMax);
  const u16 usLast = __C3D_Context.lastEntry;
  const u16 usCur  = __C3D_Context.curEntry;
  const u16 usNum  = __C3D_Context.numEntries;
  const u16 usSlot = (u16)(usLast % __C3D_Context.maxEntries);
  const gxCmdEntry_s eSlot = __C3D_Context.entries[usSlot];
  const INDEX iConsistent =
    (usNum>=usLast && usCur<=usNum) ? 1 : 0;
  /* SAM3DS B37 (E2 instrument 1): the GSP module's own header,
   * read BEFORE the kick below is added -- the kick's
   * gxCmdQueueRun can call gspSubmitGxCommand, which rewrites
   * the header; a post-kick read would price our own
   * submission, not the wedge. modtot=0 convicts accounting
   * loss; modtot>=1 standing at the list convicts the
   * completion stop; -2 = instrument unarmed/unlatched. */
  if( Sam3DS_pGspShm==NULL) {
    // SHIPPED DISABLED with the sampler arm (see the sampler
    // loop's comment): the park-path re-arm stays off too.
    // Sam3DS_bGspArmTried = FALSE;
    // Sam3DSGspArmIfNeeded();
  }
  int iModIdx = -1, iModTot = -1;
  if( !Sam3DSGspModuleHeader( &iModIdx, &iModTot)) {
    iModIdx = -2; iModTot = -2;
  }
  /* SAM3DS B37 (E2 instrument 2): the FULL outstanding census
   * -- every entry the module has not retired,
   * entries[lastEntry..numEntries), type + all 7 args, dumped
   * BEFORE the kick appends its own entry (its DMA type 0
   * would otherwise pollute the census). One W31SLOT line per
   * entry, once per park episode. When lastEntry==numEntries
   * the census is empty and the slotidx= field on the W31PARK
   * line is the known stale-slot artefact -- the ABSENCE of
   * W31SLOT lines is the tell. Type bytes (gx.c): 0=DMA,
   * 1=ProcessCommandList, 2=MemoryFill, 3=DisplayTransfer,
   * 4=TextureCopy. */
  for( u16 usI = usLast; usI<usNum; usI++) {
    const gxCmdEntry_s &e = __C3D_Context.entries[usI];
    Sam3DSWitnessPrintf(
      "W31SLOT idx=%d type=%d args=%08x,%08x,%08x,%08x,"
      "%08x,%08x,%08x",
      (int)usI, (int)e.type,
      (unsigned)e.args[0], (unsigned)e.args[1],
      (unsigned)e.args[2], (unsigned)e.args[3],
      (unsigned)e.args[4], (unsigned)e.args[5],
      (unsigned)e.args[6]);
  }
  gxCmdEntry_s eKick;
  memset( &eKick, 0, sizeof(eKick));
  eKick.data[0] = 0x01000100u;   // GX DMA request (GX_RequestDma's word)
  eKick.data[1] = (u32)Sam3DS_pProbeDmaSrc;
  eKick.data[2] = (u32)Sam3DS_pProbeDmaDst;
  eKick.data[3] = 32;
  gxCmdQueueAdd( &__C3D_Context, &eKick);
  gxCmdQueueRun( &__C3D_Context);
  svcSleepThread( 250000000LL);   // 250 ms: let the event land
  int iPend1;
  CTR_GxQueuePending( &iPend1, &iMax);
  const char *strOutcome = (iPend1<iPend0) ? "paid"
                         : (iPend1==iPend0) ? "no-complete" : "added";
  Sam3DS_bParkProbed = TRUE;
  Sam3DS_bParkOutcomeLogged = FALSE;
  Sam3DS_iPendAtProbe = iPend1;
  Sam3DS_bProbePaid = (iPend1<iPend0);
  Sam3DS_tmProbeMs = tmNowMs;
  Sam3DSWitnessPrintf(
    "W31PARK probe=kick pend=%d->%d slotidx=%d type=%d "
    "args=%08x,%08x,%08x cur=%d num=%d last=%d "
    "modidx=%d modtot=%d ok=%d "
    "shotsite=%d shotxfers=%d outcome=%s",
    (int)iPend0, (int)iPend1, (int)usSlot, (int)eSlot.type,
    (unsigned)eSlot.args[0], (unsigned)eSlot.args[1],
    (unsigned)eSlot.args[2],
    (int)usCur, (int)usNum, (int)usLast,
    (int)iModIdx, (int)iModTot, (int)iConsistent,
#if SAM3DS_WITNESS_NET && SAM3DS_WITNESS_SHOT
    (int)Sam3DS_iShotSite, (int)Sam3DS_ctShotXfers,
#else
    -1, -1,
#endif
    strOutcome);

  /* SAM3DS B37 (E2 instrument 3): one tiny DisplayTransfer
   * submitted DIRECTLY via gspSubmitGxCommand -- the
   * GX_FlushCacheRegions bypass path (gx.c) -- never via
   * GX_DisplayTransfer, which submitGxCommand would route
   * into the bound (wedged) queue. Vocabulary:
   *   ppf+count-moves : PPF arrived AND lastEntry advanced
   *   ppf+count-frozen: PPF arrived, lastEntry frozen -- the
   *                     event was popped but not counted
   *                     (interrupt/filter leg)
   *   no-ppf          : no PPF within 2 s (or submit refused:
   *                     subres says which)
   * ppfdata= is the destination-pattern check: only OUR
   * transfer can write the pattern into our private dst, so
   * it acquits lastEntry movement caused by a healing engine
   * rather than by this probe. lastEntry is read immediately
   * before submitting, so the kick's payment cannot
   * contaminate the before/after pair. */
  if( !Sam3DS_bPpfCbArmed) {
    LightEvent_Init( &Sam3DS_evProbePpf, RESET_STICKY);
    gspSetEventCallback( GSPGPU_EVENT_PPF,
                         Sam3DSPpfProbeCallback, NULL, false);
    Sam3DS_bPpfCbArmed = TRUE;
  }
  if( Sam3DS_pProbePpfSrc==NULL) {
    Sam3DS_pProbePpfSrc = (u32*)linearAlloc( 0x1000);
    Sam3DS_pProbePpfDst = (u32*)linearAlloc( 0x1000);
  }
  if( Sam3DS_pProbePpfSrc==NULL || Sam3DS_pProbePpfDst==NULL) {
    Sam3DSWitnessPrintf( "W31PPF outcome=no-ppf subres=nostage");
  } else {
    for( INDEX i=0; i<256; i++) {
      Sam3DS_pProbePpfSrc[i] = 0xB3700000u + (u32)i;
      Sam3DS_pProbePpfDst[i] = 0xDEAD3700u;
    }
    GSPGPU_FlushDataCache( Sam3DS_pProbePpfSrc, 1024);
    GSPGPU_FlushDataCache( Sam3DS_pProbePpfDst, 1024);
    const u16 usLastBefore = __C3D_Context.lastEntry;
    u32 aCmd[8];
    memset( aCmd, 0, sizeof(aCmd));
    aCmd[0] = 0x01000100u | 0x03u;      // DisplayTransfer (gx.c)
    aCmd[1] = (u32)Sam3DS_pProbePpfSrc; // inadr
    aCmd[2] = (u32)Sam3DS_pProbePpfDst; // outadr
    aCmd[3] = GX_BUFFER_DIM( 16, 16);   // indim
    aCmd[4] = GX_BUFFER_DIM( 16, 16);   // outdim
    aCmd[5] = GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0)
            | GX_TRANSFER_RAW_COPY(0)
            | GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8)
            | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8)
            | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO);
    LightEvent_Clear( &Sam3DS_evProbePpf);
    const Result rcSubmit = gspSubmitGxCommand( aCmd);
    if( R_FAILED( rcSubmit)) {
      // -2 == module buffer already holds 15 commands
      // (gspgpu.c): the module is not consuming at all.
      Sam3DSWitnessPrintf(
        "W31PPF outcome=no-ppf subres=submit rc=%08x "
        "last=%d->%d",
        (unsigned)rcSubmit,
        (int)usLastBefore, (int)__C3D_Context.lastEntry);
    } else {
      const int iTimedOut = LightEvent_WaitTimeout(
        &Sam3DS_evProbePpf, 2000000000LL);   // 2 s, bounded
      const u16 usLastAfter = __C3D_Context.lastEntry;
      GSPGPU_InvalidateDataCache( Sam3DS_pProbePpfDst, 1024);
      const INDEX iDataOk =
        (Sam3DS_pProbePpfDst[0]==0xB3700000u
         && Sam3DS_pProbePpfDst[255]==0xB37000FFu) ? 1 : 0;
      const char *strPpf =
        iTimedOut ? "no-ppf"
        : (usLastAfter!=usLastBefore) ? "ppf+count-moves"
        : "ppf+count-frozen";
      Sam3DSWitnessPrintf(
        "W31PPF outcome=%s subres=ok last=%d->%d ppfdata=%d",
        strPpf, (int)usLastBefore, (int)usLastAfter,
        (int)iDataOk);
    }
  }
}

static void Sam3DSWitnessSamplerProc( void *pvArg)
{
#if SAM3DS_WITNESS_NET && SAM3DS_WITNESS_SHOT
  FILE *probe=fopen("sdmc:/sam3ds/vischk.txt","rb");
  const BOOL bVisualDiagnostics=probe!=NULL;
  if (probe) fclose(probe);
#endif
  (void)pvArg;
  // private file, beside the engine log, in the chosen game's root
  // (the BootMark3DS path pattern: flavour follows the selector).
  extern int _sam3ds_iSecondEncounter;
  char strPath[96];
  snprintf( strPath, sizeof(strPath), "sdmc:/sam3ds%s/%s-witness.log",
            _sam3ds_iSecondEncounter ? "-tse" : "",
            SAM3DS_BUILD_LOGNAME);
  Sam3DS_fWitness = fopen( strPath, "wt");
#if SAM3DS_WITNESS_NET
  Sam3DSWitnessNetUp();
#endif
  {
    char strHead[256];
    snprintf( strHead, sizeof(strHead),
      SAM3DS_WITNESS_TAG " W31HEAD file=%s core=%d t=%llu build=%s",
      strPath, (int)Sam3DS_iWitnessCore,
      (unsigned long long)osGetTime(), SAM3DS_BUILD_BANNER);
    Sam3DSWitnessEmit( strHead);
#if SAM3DS_WITNESS_NET
    char strNet[160];
    snprintf( strNet, sizeof(strNet), SAM3DS_WITNESS_TAG " W31NET %s",
              Sam3DS_strNetState);
    Sam3DSWitnessEmit( strNet);
#else
    Sam3DSWitnessEmit( SAM3DS_WITNESS_TAG
      " W31NET compiled out (SAM3DS_WITNESS_NET=0) -- file channel only");
#endif
    if( Sam3DS_fWitness==NULL) {
      // No file and (maybe) a stream: CPrintF is the last resort --
      // one line, at startup, not on any hot path.
      CPrintF( TRANS("SAM3DS B32 WITNESS: file open failed for %s (stream-only witness)\n"),
               strPath);
    }
  }

  BOOL  bRingDumped = FALSE;
  BOOL  bNetErrPrinted = FALSE;
#if SAM3DS_WITNESS_NET && SAM3DS_WITNESS_SHOT
  INDEX iLastShotFrames = -1;
  BOOL  bParkShotDone = FALSE;
#endif
  /* SAM3DS B33 (patch 40): engine-layer liveness edge. The ring
   * dump and the park shot re-arm ONLY on the edge back to a
   * fresh engine layer (engdwell < 1 s) -- never on the cell's
   * engframes field, which backend stamps (the loading hook's
   * ENDFRAMEs) creep through an entire load: keying B32's re-arm
   * on it re-fired the ring dump and the full-res park shot
   * ~1/s for 9 minutes (verdict-build32 s.1 + s.3). One episode,
   * one dump, one money shot; the next episode must first prove
   * the engine layer lived again. */
  BOOL  bEngWasLive = TRUE;
  /* SAM3DS B33: the previous sample's RAW reads, for the
   * heartbeat's movement tests. Updated every sample, whether
   * the sample is emitted or not, so "moved" always means
   * "moved in the last 250 ms", never "moved since the last
   * emitted line". */
  INDEX iPrevRawEng = -1, iPrevRawFrames = -1;
  INDEX iPrevRawDraws = -1, iPrevRawStaged = -1;
  INDEX iPrevLdDone = -1, iPrevLdPct = -1;
  INDEX iPrevChain = -1;   // B34: PAA chain dispatch index
  BOOL  bPrevLdValid = FALSE, bPrevBracket = FALSE;
  char  strPrevLdDesc[64] = "";
  INDEX ctSamples = 0;
  u64 tmLastLoadMovement = 0;
  while( !Sam3DS_bWitnessStop) {
    svcSleepThread( 250000000LL);   // 250 ms
    if( Sam3DS_bWitnessStop) break;
    // snapshot the cell (double-read the sequence; one retry, then
    // accept -- a torn snapshot costs one line, never a hang)
    Sam3DSWitnessCell snap;
    for( INDEX iTry=0; iTry<2; iTry++) {
      const ULONG ulBefore = Sam3DS_gWitness.ulSeq;
      memcpy( &snap, (const void*)&Sam3DS_gWitness, sizeof(snap));
      if( snap.ulSeq==ulBefore) break;
    }
    /* SAM3DS B37 (E2 instrument 1): SHIPPED DISABLED -- the
     * arm is convicted in Azahar, twice. Gate run 1 (arm at
     * sampler start) wedged pre-menu: gxpend pinned at 2, one
     * draw ever. Gate run 3 (arm deferred until the engine
     * had ended a frame, relay event handle kept for the
     * process lifetime -- both hardenings from the design
     * doc's risk note) wedged again at engine frame 4:
     * engwp=FRAME_BEGIN, gxpend=10/32, 848 s dwell, sampler
     * streaming throughout. The bisect build (this call
     * disabled, everything else identical) completed the
     * full Azahar user path (gate run 2: 3,900+ frames,
     * menu/load/in-game). Something about the second
     * relay-queue registration itself breaks completion
     * counting under Azahar's GSP; whether hardware behaves
     * the same is untested and, under the Azahar rule, moot
     * for this build. The module-header read therefore
     * reports modidx=-2/modtot=-2 (unarmed) by design; the
     * slot census and the PPF probe (instruments 2+3, which
     * register nothing at arm time) are unaffected and ran
     * clean in run 2. Re-activation is a future lane's call,
     * hardware-first; Route B (libctru accessor patch) is
     * the design doc's alternative. Full record:
     * phase2/patches/44-build37.md. */
    // if( snap.iEngFrames>0) Sam3DSGspArmIfNeeded();
    const u64 tmNowMs = osGetTime();
#if SAM3DS_WITNESS_NET
    // SAM3DS B34: discovery runs on EVERY wake, not only on
    // emitted samples -- adoption must land within a beacon
    // period (~2 s), not within a heartbeat (5 s).
    Sam3DSWitnessDiscPoll( tmNowMs);
#endif
    const INDEX iDwellMs = (tmNowMs>=snap.tmMs)
                           ? (INDEX)(tmNowMs - snap.tmMs) : 0;
    const INDEX iEngDwellMs = (snap.tmEngMs>0 && tmNowMs>=snap.tmEngMs)
                              ? (INDEX)(tmNowMs - snap.tmEngMs) : 0;
    /* SAM3DS B33: THE INDEPENDENT HEARTBEAT. Read raw engine
     * memory directly -- the backend counters and the
     * load-progress struct -- bypassing the stamp path entirely
     * (flood-pump-research.md s.6.1; verdict-build32 s.5 items
     * 1-2). Stamps are placed by hand at known sites; any long
     * operation nobody stamped used to read as a freeze. These
     * reads cannot go dark for that reason: the counters are
     * written by the backend itself, and CTR_gLoadCounts is
     * written by the load's own loops and hook. All are plain
     * aligned counter reads -- the same benign-race discipline
     * the cell snapshot already accepts. The description is
     * copied bounded and sanitised to one token (spaces and
     * key-breaking characters become '_') so the line stays
     * key=value parseable. */
    const INDEX iRawEng    = CTR_ctEngineFramesEnded;
    const INDEX iRawFrames = CTR_ctFramesEnded;
    const INDEX iRawDraws  = CTR_ctDrawsTotal;
    const INDEX iRawStaged = (INDEX)CTR_StageTotalStaged();
    const BOOL  bLdValid   = CTR_gLoadCounts.bCountsValid;
    const INDEX iLdDone    = CTR_gLoadCounts.iDone;
    const INDEX iLdTotal   = CTR_gLoadCounts.iTotal;
    const INDEX iLdKind    = CTR_gLoadCounts.iKind;
    const INDEX iLdPct     = (INDEX)(CTR_gLoadCounts.fCompleted * 1000.0f);
    char strLdDesc[64];
    strncpy( strLdDesc, CTR_gLoadCounts.szDescription, sizeof(strLdDesc)-1);
    strLdDesc[sizeof(strLdDesc)-1] = 0;
    for( char *pCh = strLdDesc; *pCh!=0; pCh++) {
      if( *pCh==' ' || *pCh=='"' || *pCh=='=') *pCh = '_';
    }
    const BOOL bBracket = (Sam3DS_iLoadDepth>0);
    char strBracketFn[24];
    strncpy( strBracketFn, Sam3DS_strLoadFn, sizeof(strBracketFn)-1);
    strBracketFn[sizeof(strBracketFn)-1] = 0;
    /* SAM3DS B34 (patch 41 section 6): the PAA chain's dispatch
     * index, read raw like the counters above. A chain ADVANCE
     * is unambiguous forward progress of the opening script and
     * joins the MOVE test below; the WaitForever TENURE the
     * chain sits in is deliberately NOT movement (patch 41
     * section 6: B31's EP3 was a genuine 48.8 s in-tick freeze
     * inside an active tenure -- tenure-recency would have
     * relabelled its first minute benign). */
    INDEX iChain = -1, iLastPAA = -1;
    Sam3DSChainState( &iChain, &iLastPAA);
    const BOOL bChainMoved = (iPrevChain>=0) && (iChain!=iPrevChain);
    iPrevChain = iChain;
    const BOOL bRawMoved = (iPrevRawEng>=0)
      && (iRawEng!=iPrevRawEng || iRawFrames!=iPrevRawFrames
          || iRawDraws!=iPrevRawDraws || iRawStaged!=iPrevRawStaged);
    const BOOL bLoadMoved = (iLdDone!=iPrevLdDone || iLdPct!=iPrevLdPct
                             || bLdValid!=bPrevLdValid
                             || bBracket!=bPrevBracket
                             || strcmp( strLdDesc, strPrevLdDesc)!=0);
    iPrevRawEng = iRawEng;   iPrevRawFrames = iRawFrames;
    iPrevRawDraws = iRawDraws; iPrevRawStaged = iRawStaged;
    iPrevLdDone = iLdDone;   iPrevLdPct = iLdPct;
    bPrevLdValid = bLdValid; bPrevBracket = bBracket;
    strcpy( strPrevLdDesc, strLdDesc);
    /* The in-band discriminator. FLOW: engine stamps fresh --
     * normal operation. LOAD: engine layer dark but a load
     * bracket is open or the load counts are live (the counters
     * in the W31LIVE line show whether it is progressing; a
     * load whose counters ALSO freeze is visible there, not
     * hidden by this label). MOVE: no load, stamps dark, but
     * raw counters still move -- the stamp path has a hole the
     * load brackets don't cover (WITNESS STALE in the app).
     * STILL: stamps dark and nothing raw moved either -- the
     * engine-frozen candidate, the only reading that may wear
     * the red word. */
    const char *strLive;
    if( iEngDwellMs<1000) strLive = "FLOW";
    else if( bBracket || bLdValid) strLive = "LOAD";
    else if( bRawMoved || bLoadMoved || bChainMoved) strLive = "MOVE";
    else strLive = "STILL";
    if( iEngDwellMs<1000) {
      if( !bEngWasLive) {
        /* SAM3DS B36 (patch 43, M1/M2): if the probe fired this
         * episode and the engine layer lives again, the kick is
         * the recovery's last suspect standing -- say so, once,
         * then re-arm the probe for the next episode. */
        if( Sam3DS_bParkProbed && !Sam3DS_bParkOutcomeLogged) {
          Sam3DS_bParkOutcomeLogged = TRUE;
          Sam3DSWitnessPrintf(
            "W31PARK outcome=healed (engine layer live after the "
            "probe kick)");
        }
        Sam3DS_bParkProbed = FALSE;
        bRingDumped = FALSE;   // engine layer lived again: re-arm
#if SAM3DS_WITNESS_NET && SAM3DS_WITNESS_SHOT
        bParkShotDone = FALSE;   // the dump and the money shot
#endif
      }
      bEngWasLive = TRUE;
    } else {
      bEngWasLive = FALSE;
    }
    ctSamples++;
    const BOOL bLoading = bBracket || bLdValid;
    if (bLoading && (bLoadMoved || bRawMoved || tmLastLoadMovement==0
                     || tmNowMs<tmLastLoadMovement)) {
      tmLastLoadMovement=tmNowMs;
    } else if (!bLoading) {
      tmLastLoadMovement=0;
    }
    // During a load the ordinary scene's stamps naturally go dark. Do
    // not treat observed warm-up/display progress as a GPU park, or do
    // synchronous log/socket work on every sampler wake. When even the
    // independent counters stop for ten seconds, retain the one-shot
    // stall diagnostics and send heartbeat pairs once per second.
    const BOOL bLoadIdle = bLoading && tmNowMs-tmLastLoadMovement>=10000;
    const BOOL bParked = iEngDwellMs>=1000 && (!bLoading || bLoadIdle);
    const INDEX iEmitEvery = !bParked ? 20 : (bLoading ? 4 : 1);
    if ((ctSamples%iEmitEvery)!=0) continue;
    int iGxNum, iGxMax;
    CTR_GxQueueDepth( &iGxNum, &iGxMax);
    char strLine[448];
    snprintf( strLine, sizeof(strLine),
      SAM3DS_WITNESS_TAG " W31 t=%llu seq=%u wp=%s(%d) dwell=%d "
      "engwp=%s(%d) engdwell=%d engframes=%d frames=%d draws=%d "
      "staged=%d gxsub=%d ringoff=%d cmdbuf=%u trace=%d gxq=%d/%d "
      "net=%d/%d live=%s fbtimo=%d fbmaxwait=%d disc=%d discrx=%u",
      (unsigned long long)tmNowMs, (unsigned)snap.ulSeq,
      Sam3DSWitnessWPName( snap.iWaypoint), (int)snap.iWaypoint,
      (int)iDwellMs,
      Sam3DSWitnessWPName( snap.iEngWaypoint), (int)snap.iEngWaypoint,
      (int)iEngDwellMs,
      (int)snap.iEngFrames, (int)snap.iFrames, (int)snap.iDraws,
      (int)snap.iStaged, (int)snap.iGxSub, (int)snap.iRingOff,
      (unsigned)gpuCmdBufOffset, (int)snap.iTraceCur,
      iGxNum, iGxMax,
#if SAM3DS_WITNESS_NET
      (int)Sam3DS_ctNetSent, (int)Sam3DS_ctNetFailed,
#else
      -1, -1,
#endif
      strLive,
      // SAM3DS B34: the bottom-UI fix's counters (fbtimo =
      // skipped opens, fbmaxwait = longest open wait) and the
      // discovery state (disc=1: unicast target adopted).
      (int)CTR_ctBUIBeginTimeouts, (int)CTR_iBUIBeginMaxWaitMs,
#if SAM3DS_WITNESS_NET
      // SAM3DS B35: discrx= -- datagrams received by the
      // discovery poll (0 = nothing arrives at all).
      Sam3DS_bDiscAdopted ? 1 : 0, (unsigned)Sam3DS_ulDiscRx);
#else
      0, 0u);
#endif
    Sam3DSWitnessEmit( strLine);
    /* SAM3DS B33: the heartbeat's own line, paired with every
     * W31 sample -- the raw counters the discriminator read, so
     * a verdict never has to take the label on faith. During a
     * load this is the line that shows loaddone/loadpct climbing
     * while the stamp path is dark (the 9-minute B32 hole would
     * have read LOAD with climbing counters throughout, instead
     * of CRASHED @ PACING). */
    {
      /* SAM3DS B35 (patch 42): the vblank falsifier fields
       * (vbt=/vbb=/gxpend=/lsub=, spec section 3 -- read LIVE
       * here: C3D_FrameCounter is the only citro3d call the
       * sampler is permitted; the queue numbers are a plain
       * struct read) and the in-tick ledger fields (tkwp= ...
       * tkmax=, intick spec section 3.3), appended at the end
       * of the existing key order, append-only as fbtimo was. */
      int iGxPend, iGxPendMax;
      CTR_GxQueuePending( &iGxPend, &iGxPendMax);
      const char *strLSub = "-";
      if( snap.ulLastSubmitClass==CTR_GXSUB_DRAW) strLSub = "draw";
      else if( snap.ulLastSubmitClass==CTR_GXSUB_UPL) strLSub = "upl";
      else if( snap.ulLastSubmitClass==CTR_GXSUB_DISP) strLSub = "disp";
      char strLiveLine[768];
      snprintf( strLiveLine, sizeof(strLiveLine),
        SAM3DS_WITNESS_TAG " W31LIVE t=%llu live=%s raweng=%d "
        "rawframes=%d rawdraws=%d rawstaged=%d bracket=%s "
        "loadvalid=%d loaddone=%d loadtotal=%d loadkind=%d "
        "loadpct=%d loaddesc=%s chain=%d paa=%d "
        "vbt=%u vbb=%u gxpend=%d/%d lsub=%s "
        "tkwp=%d tkms=%llu upb=%d upby=%llu upms=%llu "
        "rdb=%llu rdm=%llu ent=%d tkmax=%llu",
        (unsigned long long)tmNowMs, strLive,
        (int)iRawEng, (int)iRawFrames, (int)iRawDraws,
        (int)iRawStaged, bBracket ? strBracketFn : "-",
        bLdValid ? 1 : 0, (int)iLdDone, (int)iLdTotal,
        (int)iLdKind, (int)iLdPct,
        (strLdDesc[0]!=0) ? strLdDesc : "-",
        (int)iChain, (int)iLastPAA,
        (unsigned)C3D_FrameCounter( 0), (unsigned)C3D_FrameCounter( 1),
        iGxPend, iGxPendMax, strLSub,
        (int)snap.iTkWaypoint, (unsigned long long)snap.ulTkMs,
        (int)snap.iTkUpBinds, (unsigned long long)snap.ulTkUpBytes,
        (unsigned long long)snap.ulTkUpMs,
        (unsigned long long)snap.ulTkRdBytes,
        (unsigned long long)snap.ulTkRdMs,
        (int)snap.iTkEntThink, (unsigned long long)snap.ulTkMaxMs);
      Sam3DSWitnessEmit( strLiveLine);
    }
#if SAM3DS_WITNESS_NET
    // name the stream's failure exactly once, with its errno --
    // a silent net=0/N counter is how the first gate run's stream
    // failure would have stayed a shrug (patch 38 section 5).
    if( Sam3DS_iNetErrno!=0 && !bNetErrPrinted) {
      bNetErrPrinted = TRUE;
      char strErr[192];
      snprintf( strErr, sizeof(strErr),
        SAM3DS_WITNESS_TAG " W31NETERR first sendto failed "
        "errno=%d (%s) -- stream degraded, file channel continues",
        (int)Sam3DS_iNetErrno, strerror( (int)Sam3DS_iNetErrno));
      Sam3DSWitnessEmit( strErr);
    }
#endif
    // the road into the park: once per episode, when the engine
    // layer has been still for 2 s, dump the transition ring
    // oldest -> newest.
    if( bParked && iEngDwellMs>=2000 && !bRingDumped) {
      bRingDumped = TRUE;
      for( INDEX k=0; k<SAM3DS_WITNESS_RING; k++) {
        const INDEX iSlot = (snap.iRingHead + k) % SAM3DS_WITNESS_RING;
        const Sam3DSWitnessRingEntry &e = snap.aRing[iSlot];
        if( e.ulSeq==0) continue;
        char strRing[192];
        snprintf( strRing, sizeof(strRing),
          SAM3DS_WITNESS_TAG " W31RING seq=%u wp=%s(%d) t=%llu "
          "engframes=%d draws=%d",
          (unsigned)e.ulSeq,
          Sam3DSWitnessWPName( e.iWaypoint), (int)e.iWaypoint,
          (unsigned long long)e.tmMs,
          (int)e.iEngFrames, (int)e.iDraws);
        Sam3DSWitnessEmit( strRing);
      }
    }
    /* SAM3DS B36 (patch 43, M1/M2 + C1c): at the same park
     * classification, after the ring dump: fire the one probe
     * kick, and make the shot thread account for itself
     * (SHOTSTAT) so a park verdict can see whether the shot
     * thread was inside a transfer when the queue wedged. */
    /* SAM3DS B43 (patch 50, item 3): park-probe kick DISABLED. It
     * adds a GX entry to citro3d's queue from the sampler thread
     * (gxCmdQueueAdd+Run) -- a third submitter racing the main
     * thread mid-frame (B36: pend=3->4 outcome=added) -- and it
     * can never pay a lost count (Add on a running queue does not
     * dispatch; Run returns when isRunning). See build42 design. */
    /* SAM3DS B44 (patch 51, item 2): READ-ONLY queue census at the
     * first >=2 s engine dwell of the session. B43 froze in-game
     * with gxpend 3/32, lsub=disp: three entries (the frame-end
     * list + two display transfers) never completed. This names
     * the stuck entries' types/args and the cursor state, so the
     * next verdict can split "GPU hung on the command list"
     * (cur==num, entry[last] type 1) from "lost completions".
     * Pure struct reads -- no GX, no citro3d call, no lock. */
    {
      /* B45: B44's census spent itself on a load dwell with an empty
       * queue (cur=num=last=9). Fire only while work is actually
       * pending (num!=last), and up to 3 times. */
      static INDEX ctCensus = 0;
      if( bParked && iEngDwellMs>=2000 && ctCensus<3 && __C3D_Context.entries!=NULL
       && __C3D_Context.numEntries!=__C3D_Context.lastEntry) {
        ctCensus++;
        const u16 usLast = __C3D_Context.lastEntry;
        const u16 usCur  = __C3D_Context.curEntry;
        const u16 usNum  = __C3D_Context.numEntries;
        Sam3DSWitnessPrintf( "W44CENSUS dwell=%d cur=%d num=%d last=%d max=%d",
                             (int)iEngDwellMs, (int)usCur, (int)usNum,
                             (int)usLast, (int)__C3D_Context.maxEntries);
        for( u16 usI = usLast; usI<usNum && usI<__C3D_Context.maxEntries; usI++) {
          const gxCmdEntry_s &e = __C3D_Context.entries[usI];
          Sam3DSWitnessPrintf(
            "W44SLOT idx=%d type=%d args=%08x,%08x,%08x,%08x,%08x,%08x,%08x",
            (int)usI, (int)e.type,
            (unsigned)e.args[0], (unsigned)e.args[1], (unsigned)e.args[2],
            (unsigned)e.args[3], (unsigned)e.args[4], (unsigned)e.args[5],
            (unsigned)e.args[6]);
        }
      }
    }
    if( FALSE && iEngDwellMs>=2000 && !Sam3DS_bParkProbed) {
      Sam3DSWitnessParkProbe( tmNowMs);
#if SAM3DS_WITNESS_NET && SAM3DS_WITNESS_SHOT
      Sam3DSWitnessPrintf(
        "W31SHOTSTAT park req=%d sent=%d dropped=%d chunks=%d "
        "chunkfail=%d shotsite=%d shotxfers=%d",
        (int)Sam3DS_ctShotRequested, (int)Sam3DS_ctShotFrames,
        (int)Sam3DS_ctShotDropped, (int)Sam3DS_ctShotChunks,
        (int)Sam3DS_ctShotFailed, (int)Sam3DS_iShotSite,
        (int)Sam3DS_ctShotXfers);
#endif
    }
    /* the third outcome needs a second look: the kick paid the
     * count (pend fell) but the engine is STILL parked 1 s on --
     * the accounting loss, proven in the act. And if pend never
     * moved at all, the no-complete reading firms up here. */
    if( Sam3DS_bParkProbed && !Sam3DS_bParkOutcomeLogged
        && iEngDwellMs>=2000 && tmNowMs>=Sam3DS_tmProbeMs+1000) {
      int iPendNow, iPendMax;
      CTR_GxQueuePending( &iPendNow, &iPendMax);
      Sam3DS_bParkOutcomeLogged = TRUE;
      Sam3DSWitnessPrintf(
        "W31PARK outcome=%s pendat=%d pendnow=%d",
        Sam3DS_bProbePaid ? "paid-but-parked" : "no-complete",
        (int)Sam3DS_iPendAtProbe, (int)iPendNow);
    }
#if SAM3DS_WITNESS_NET && SAM3DS_WITNESS_SHOT
    // SAM3DS B32 v2 shots (the sender itself lives on the shot
    // thread; this only requests): a half-res frame on the 5 s
    // heartbeat while frames flow, and one full-res frame per
    // park episode -- requested AFTER the ring dump above, so
    // the lines are already out before any picture is attempted.
    if( !bLoading && !bParked && (ctSamples % 20)==0 && snap.iFrames!=iLastShotFrames) {
      iLastShotFrames = snap.iFrames;
      /* SAM3DS B35 (patch 42): the colour probe takes the first
       * periodic slot (one-shot; three captures run back-to-back
       * on the shot thread). Afterwards periodic stills resume --
       * except while the app has asked for mode=off, which
       * suppresses them; the park still below outranks the hint
       * (protocol section 7.3: gates outrank the ask, and the
       * money shot is a gate, not an ask). */
      if( bVisualDiagnostics && !Sam3DS_bColourDone && !Sam3DS_bColourArmed) {
        Sam3DS_bColourArmed = TRUE;
        LightEvent_Signal( &Sam3DS_evShot);
      } else if( Sam3DS_iVidModeReq!=2) {
        Sam3DSWitnessShotRequest( 0);
      }
    }
    if( bParked && iEngDwellMs>=2000 && !bParkShotDone) {
      // SAM3DS B33: the episode latches on ACCEPTANCE, not on
      // the request -- a request refused by a busy slot is
      // retried on the next sample of the same episode (see
      // Sam3DSWitnessShotRequest). Still exactly one full-res
      // frame per episode: once accepted, bParkShotDone holds
      // until the engine layer lives again.
      if( Sam3DSWitnessShotRequest( 1)) bParkShotDone = TRUE;
    }
#endif
  }
  {
    char strEnd[128];
    snprintf( strEnd, sizeof(strEnd),
      SAM3DS_WITNESS_TAG " W31END t=%llu seq=%u net=%d/%d",
      (unsigned long long)osGetTime(), (unsigned)Sam3DS_gWitness.ulSeq,
#if SAM3DS_WITNESS_NET
      (int)Sam3DS_ctNetSent, (int)Sam3DS_ctNetFailed);
#else
      -1, -1);
#endif
    Sam3DSWitnessEmit( strEnd);
  }
#if SAM3DS_WITNESS_NET
  if( Sam3DS_iWitnessSock>=0) {
    close( Sam3DS_iWitnessSock);
    Sam3DS_iWitnessSock = -1;
  }
  if( Sam3DS_bSocOwned) { socExit(); Sam3DS_bSocOwned = FALSE; }
#endif
  if( Sam3DS_fWitness!=NULL) {
    fclose( Sam3DS_fWitness);
    Sam3DS_fWitness = NULL;
  }
}

void Sam3DSWitnessInit(void)
{
  if( Sam3DS_thrWitness!=NULL) return;
  // SAM3DS B32: the emit lock exists before the sampler does --
  // see the lock's comment at Sam3DSWitnessEmit.
  LightLock_Init( &Sam3DS_lockWitnessEmit);
#if SAM3DS_WITNESS_NET && SAM3DS_WITNESS_SHOT
  /* SAM3DS B43 (patch 50, item 5): libctru's linear allocator
   * (allocator/linear.cpp: one static MemPool, NO lock) is not
   * thread-safe. The shot thread used to linearAlloc its staging
   * lazily at gfx-init -- concurrently with the main thread's
   * TSFIX reload, whose C3D_TexInit calls linearMemAlign on the
   * same pool. Allocate every witness linear buffer HERE, on the
   * main thread, before either witness thread exists; the lazy
   * ensure paths then only ever see non-NULL pointers. */
  Sam3DSWitnessShotEnsureBuffers();
  Sam3DSWitnessProbeStageEnsure();
  if( Sam3DS_pVidBase==NULL) {
    Sam3DS_pVidBase = (u16*)linearAlloc( 200*120*sizeof(u16));
    Sam3DS_pVidLast = (u16*)linearAlloc( 200*120*sizeof(u16));
  }
#endif
  INDEX iCore = 0;
  if( Sam3DSParCoreGranted(2)) iCore = 2;
  else if( Sam3DSParCoreGranted(1)) iCore = 1;
  Sam3DS_iWitnessCore = iCore;
  Sam3DS_bWitnessStop = FALSE;
  s32 iPrio = 0x30;
  svcGetThreadPriority( &iPrio, CUR_THREAD_HANDLE);
  Sam3DS_thrWitness = threadCreate( Sam3DSWitnessSamplerProc, NULL,
                                    256*1024, (int)iPrio, (int)iCore,
                                    false);
  if( Sam3DS_thrWitness==NULL) {
    Sam3DS_iWitnessCore = -1;
    CPrintF( TRANS("SAM3DS B32 WITNESS: sampler threadCreate failed (core=%d) -- witness off\n"),
             (int)iCore);
  }
#if SAM3DS_WITNESS_NET && SAM3DS_WITNESS_SHOT
  // SAM3DS B32: the v2 shot thread rides the sampler's core and
  // priority; if its creation fails the sender is simply off
  // (requests check the handle) and the lines are unaffected.
  if( Sam3DS_thrWitness!=NULL && Sam3DS_thrShot==NULL) {
    LightEvent_Init( &Sam3DS_evShot, RESET_ONESHOT);
    Sam3DS_thrShot = threadCreate( Sam3DSWitnessShotProc, NULL,
                                   64*1024, (int)iPrio, (int)iCore,
                                   false);
  }
#endif
}

void Sam3DSWitnessShutdown(void)
{
  if( Sam3DS_thrWitness==NULL) return;
  Sam3DS_bWitnessStop = TRUE;
  threadJoin( Sam3DS_thrWitness, U64_MAX);
  threadFree( Sam3DS_thrWitness);
  Sam3DS_thrWitness = NULL;
#if SAM3DS_WITNESS_NET && SAM3DS_WITNESS_SHOT
  if( Sam3DS_thrShot!=NULL) {
    // the shot thread polls the stop flag on a 500 ms timeout;
    // the signal just hurries it. A shot wedged inside the GPU
    // copy would hang this join -- but shutdown only runs on the
    // clean exit path, where no park is in progress.
    LightEvent_Signal( &Sam3DS_evShot);
    threadJoin( Sam3DS_thrShot, U64_MAX);
    threadFree( Sam3DS_thrShot);
    Sam3DS_thrShot = NULL;
  }
#endif
  Sam3DS_iWitnessCore = -1;
}
#else  // SAM3DS_WITNESS == 0: stripped build -- empty entry points
void Sam3DSWitnessStamp( INDEX iWaypoint) { (void)iWaypoint; }
void Sam3DSWitnessPrintf( const char *strFormat, ...) { (void)strFormat; }
void Sam3DSWitnessLoadBegin( const char *strFn, const char *strDetail)
{ (void)strFn; (void)strDetail; }
void Sam3DSWitnessLoadEnd( const char *strFn, BOOL bOk)
{ (void)strFn; (void)bOk; }
void Sam3DSWitnessInit(void) {}
void Sam3DSWitnessShutdown(void) {}
/* SAM3DS B35 (patch 42): the in-tick ledger + SAMPLERCHK
 * request, stripped with the rest of the witness. */
void Sam3DSWitnessTickBegin( INDEX iChainAtEnt) { (void)iChainAtEnt; }
void Sam3DSWitnessTickEnd( INDEX iChainAtExit) { (void)iChainAtExit; }
BOOL Sam3DSWitnessInTick(void) { return FALSE; }
void Sam3DSWitnessTickNoteUpload( INDEX ctBytes, INDEX iMs)
{ (void)ctBytes; (void)iMs; }
void Sam3DSWitnessTickNoteRead( INDEX ctBytes, INDEX iMs)
{ (void)ctBytes; (void)iMs; }
void Sam3DSWitnessTickNoteTinyResidentRead( INDEX ctBytes) { (void)ctBytes; }
void Sam3DSWitnessTickNoteThink(void) {}
void Sam3DSWitnessTickNotePAA(void) {}
void Sam3DSWitnessTickNoteSnd(void) {}
void Sam3DSWitnessTickNoteStreamBegin(void) {}
void Sam3DSWitnessTickNoteStreamEnd(void) {}
void Sam3DSWitnessTickNoteThinkBegin(void) {}
void Sam3DSWitnessTickNoteThinkEnd(void) {}
void Sam3DSWitnessTickNotePredBegin(void) {}
void Sam3DSWitnessTickNotePredEnd(void) {}
void Sam3DSWitnessTickNoteIter(void) {}
void Sam3DSWitnessTickNoteThinkAll(void) {}
void Sam3DSWitnessTickNoteEvent(void) {}
void Sam3DSWitnessTickNoteStreamTm( BOOL bAtNet, FLOAT tmStream) { (void)bAtNet; (void)tmStream; }
void Sam3DSWitnessSamplerChkRequest(void) {}
#endif // SAM3DS_WITNESS

/* Watchdog episode state (B25): an episode OPENS when the engine
 * endframe counter has not advanced for >2 s and CLOSES when it
 * next advances; both transitions print. The most recent closed
 * episode's duration is carried in the heartbeat via the accessors
 * below, so even a log cut before the close line shows whether the
 * tail was inside an episode and how long the last one ran. */
static INDEX CTR_iWatchdogLastStallMs = -1;
static BOOL  CTR_bWatchdogEpisodeOpen = FALSE;
INDEX CTR_WatchdogLastStallMs(void)  { return CTR_iWatchdogLastStallMs; }
BOOL  CTR_WatchdogEpisodeOpen(void)  { return CTR_bWatchdogEpisodeOpen; }

static void CTR_WatchdogDumpEvents( u64 tmNow)
{
  // oldest -> newest over the live entries, capped at the last 24
  const INDEX ctLive = (CTR_ctFrameEvents<CTR_FEVT_RING)
                       ? CTR_ctFrameEvents : CTR_FEVT_RING;
  const INDEX ctShow = (ctLive<24) ? ctLive : 24;
  INDEX iLastCompletionKind = 0;
  u64   tmLastCompletion = 0;
  for( INDEX k=0; k<ctShow; k++) {
    const INDEX iSlot = (CTR_iFrameEventNext - ctShow + k + CTR_FEVT_RING)
                        % CTR_FEVT_RING;
    const CTRFrameEvent &ev = CTR_aFrameEvents[iSlot];
    CPrintF( TRANS("SAM3DS B25 FEVT age=%dms %s a=%d b=%d\n"),
             (int)(tmNow - ev.tmMs), CTR_FEVTName( ev.iKind),
             (int)ev.iA, (int)ev.iB);
    if( ev.iKind==CTR_FEVT_ENDFRAME || ev.iKind==CTR_FEVT_BUDGETCYCLE) {
      iLastCompletionKind = ev.iKind;
      tmLastCompletion = ev.tmMs;
    }
  }
  if( iLastCompletionKind!=0) {
    CPrintF( TRANS("SAM3DS B25 FEVT last completion %s %d ms ago; the wait since is for the engine's next SwapBuffers -> CTR_EndFrame (no backend endframe has run)\n"),
             CTR_FEVTName( iLastCompletionKind),
             (int)(tmNow - tmLastCompletion));
  } else {
    CPrintF( TRANS("SAM3DS B25 FEVT no completion event in the ring; the wait is for the engine's next SwapBuffers -> CTR_EndFrame\n"));
  }
}

/* SAM3DS B26 (patch 33): the check is now a poll with two callers --
 * the budget check (as B24/B25) and the ring fence's entry
 * (CTR_WatchdogFenceEntry below; verdict build25 section 9.1(b)).
 * The episode state moved to file scope so both polls share one
 * episode. The OPEN payload is SPLIT into short lines (verdict
 * build25 section 2: both B25 OPENs truncated mid-word at ~305
 * chars and the describe tail -- the PAA fields -- never reached
 * the file; the FEVT header then concatenated onto the stump).
 * Each line below is < ~210 chars, so the log writer's chunk loss
 * can cost at most one line, and the trail has its own. All tail
 * line classes now carry t= (osGetTime ms) so a future tail's
 * duration is measurable (verdict section 9.1(d)). */
static INDEX CTR_iWatchdogEngAtLastCheck = -1;
static u64   CTR_tmWatchdogLastAdvance = 0;
static u64   CTR_tmWatchdogEpisodeStart = 0;
/* SAM3DS B28 (patch 35): when the last repeating WDSTALL snapshot
 * printed (0 = none yet this stall); reset on every engine-frame
 * advance so each new stall snapshots immediately. */
static u64   CTR_tmWatchdogLastSnap = 0;

/* SAM3DS B28 (patch 35, verdict build27 section 5 + section 9
 * item 2): WHY THE EPISODE OPEN NEVER NARRATED THE TERMINAL FLOOD
 * -- the diagnosis this build's fix is shaped by, from this source.
 * The poll's arithmetic is NOT wrong: the only writer of
 * CTR_tmWatchdogLastAdvance is the advance branch above, and it
 * fires only on a genuine CTR_EndFrame (the budget force-cycle
 * increments CTR_ctFramesEnded, never CTR_ctEngineFramesEnded --
 * B25's separation, verified in this tree); the episode flag
 * cannot stick from a prior episode (B27's episodes 1-2 CLOSEd on
 * the record). The defect is structural: narration was SINGLE-SHOT
 * and THRESHOLD-LATE. One OPEN block, emitted once, >2 s after the
 * last completion, through the same buffered log path whose tail
 * loss every flood verdict documents (B25: chunk loss truncated
 * both OPENs; B27: the file cuts mid-line-class) -- and the
 * episode flag latches TRUE *before* the first print, so if that
 * one emission lands in the final unflushed window (B27's
 * timeline puts the crossing within ~0.5 s of the file cut), no
 * code path ever narrates again, however long the park lasts,
 * with every poll executing perfectly. Compounding it, no
 * surviving tail line carried the stall age, so "not yet crossed"
 * and "crossed and lost" were undecidable from the log -- the
 * ambiguity that consumed two verdicts. The fix below therefore
 * does not touch the episode machinery (it works in recoverable
 * stalls): it adds a REPEATING snapshot on the stall clock --
 * every poll from either site, budget or fence, prints the full
 * WDTRACE split at most once per second for as long as no engine
 * frame completes -- and stamps the live stall age onto the
 * budget-reset line, the tail's most frequent survivor. A stall
 * can no longer go unnarrated unless the log itself stops. */
static void CTR_WatchdogPoll( const char *strVia)
{
  if( CTR_iWatchdogEngAtLastCheck<0) {
    CTR_iWatchdogEngAtLastCheck = CTR_ctEngineFramesEnded;
    CTR_tmWatchdogLastAdvance = osGetTime();
    return;
  }
  const u64 tmNow = osGetTime();
  if( CTR_ctEngineFramesEnded != CTR_iWatchdogEngAtLastCheck) {
    // engine frames are completing again: re-arm, and CLOSE any
    // open episode on the record (B24's latch never logged a
    // close, so a recovered stall and a terminal one read alike).
    CTR_iWatchdogEngAtLastCheck = CTR_ctEngineFramesEnded;
    CTR_tmWatchdogLastAdvance = tmNow;
    CTR_tmWatchdogLastSnap = 0;   // B28: next stall snapshots afresh
    if( CTR_bWatchdogEpisodeOpen) {
      CTR_bWatchdogEpisodeOpen = FALSE;
      CTR_iWatchdogLastStallMs = (INDEX)(tmNow - CTR_tmWatchdogEpisodeStart);
      CPrintF( TRANS("SAM3DS B26 WATCHDOG episode CLOSE t=%d after %d ms; engine frames resumed at engframes=%d frames=%d\n"),
               (int)tmNow, (int)CTR_iWatchdogLastStallMs,
               (int)CTR_ctEngineFramesEnded, (int)CTR_ctFramesEnded);
    }
    return;
  }
  const u64 ullAge = tmNow - CTR_tmWatchdogLastAdvance;
  if( ullAge<=2000) return;
  if( !CTR_bWatchdogEpisodeOpen) {
  // OPEN a new episode: machine state first, then the frontend
  // state, the PAA trail and the sub-state trace on their own
  // lines, then the frame-event ring so the stall narrates its
  // own run-up.
  CTR_bWatchdogEpisodeOpen = TRUE;
  CTR_tmWatchdogEpisodeStart = CTR_tmWatchdogLastAdvance;
  int iGxNum, iGxMax;
  CTR_GxQueueDepth( &iGxNum, &iGxMax);
  CPrintF( TRANS("SAM3DS B26 WATCHDOG episode OPEN via=%s t=%d: no engine frame end for %d ms; engframes=%d frames=%d draws=%d gxsub=%d cmdbuf=%u/%u gxq=%d/%d inframe=%d\n"),
           strVia, (int)tmNow, (int)(tmNow-CTR_tmWatchdogLastAdvance),
           (int)CTR_ctEngineFramesEnded, (int)CTR_ctFramesEnded,
           (int)CTR_ctDrawsTotal,
           (int)CTR_ctGxSinceBegin,
           (unsigned)gpuCmdBufOffset, (unsigned)gpuCmdBufSize,
           iGxNum, iGxMax, (int)CTR_bInFrame);
  CPrintF( TRANS("SAM3DS B26 WDOPEN2 ringoff=%d ringtotal=%d rewinds=%d fences=%d fencelastms=%d fenceforced=%d\n"),
           (int)CTR_StageOffsetNow(), (int)CTR_StageTotalStaged(),
           (int)CTR_StageRewindCount(), (int)CTR_StageSyncCount(),
           (int)CTR_StageSyncLastMs(), (int)CTR_StageFenceForcedCount());
  char strState[256];
  Sam3DSWatchdogDescribe( strState, sizeof(strState));
  CPrintF( TRANS("SAM3DS B26 WDSTATE %s\n"), strState);
  char strTrail[256];
  Sam3DSWatchdogTrail( strTrail, sizeof(strTrail));
  CPrintF( TRANS("SAM3DS B26 WDTRAIL %s\n"), strTrail);
  char strTrace[256];
  CTR_TraceDescribe( strTrace, sizeof(strTrace), TRUE);
  CPrintF( TRANS("SAM3DS B26 WDTRACE %s\n"), strTrace);
  CTR_WatchdogDumpEvents( tmNow);
  }
  /* SAM3DS B28 (patch 35): the repeating stall snapshot -- the
   * fix proper (diagnosis above). Runs on EVERY poll that finds
   * the stall older than the episode threshold, from whichever
   * site polled (budget or fence -- a fence entry inside a stall
   * narrates with via=fence), at most once per 1000 ms of stall
   * time, for as long as the stall lasts. Repetition is the
   * point: any single emission can still be lost with a log tail;
   * the park outlasts the loss window by minutes, so the parked
   * state -- cur, its age, the full enter/max split -- reaches
   * the file again and again until the process dies. This is the
   * snapshot the WALK suspect's trial depends on. */
  if( CTR_tmWatchdogLastSnap==0
      || (tmNow-CTR_tmWatchdogLastSnap)>=1000) {
    CTR_tmWatchdogLastSnap = tmNow;
    int iGxNum, iGxMax;
    CTR_GxQueueDepth( &iGxNum, &iGxMax);
    CPrintF( TRANS("SAM3DS B28 WDSTALL via=%s t=%d stall=%d engframes=%d frames=%d draws=%d gxq=%d/%d inframe=%d\n"),
             strVia, (int)tmNow, (int)ullAge,
             (int)CTR_ctEngineFramesEnded, (int)CTR_ctFramesEnded,
             (int)CTR_ctDrawsTotal, iGxNum, iGxMax, (int)CTR_bInFrame);
    char strSnapTrace[256];
    CTR_TraceDescribe( strSnapTrace, sizeof(strSnapTrace), TRUE);
    CPrintF( TRANS("SAM3DS B28 WDTRACE %s\n"), strSnapTrace);
  }
}

static void CTR_WatchdogCheck(void)
{
  // This is the diagnostic poll, not the GX-budget/FrameSplit or fence
  // check. The latter runs unchanged after this call. Every new engine
  // frame and every open watchdog episode still uses the full wall clock.
  // On a busy frame, use the same ARM11 tick source as osGetTime to skip
  // a redundant conversion for at most about 2 ms between budget checks.
  static INDEX iLastBudgetFrame=-1;
  static u64 ullLastBudgetPoll=0;
  const INDEX iFrame=CTR_ctEngineFramesEnded;
  const u64 ullTick=svcGetSystemTick();
#if SAM_SUBMIT_SAMPLE_MODE
  const bool bThrottle=SamSubmitCohort((unsigned)iFrame);
  ++samBudgetSeen[bThrottle];
#else
  const bool bThrottle=true;
#endif
  if(bThrottle && !CTR_bWatchdogEpisodeOpen &&
     iFrame==iLastBudgetFrame && ullTick>=ullLastBudgetPoll &&
     ullTick-ullLastBudgetPoll<(u64)(SYSCLOCK_ARM11/500)) return;
  iLastBudgetFrame=iFrame;
  ullLastBudgetPoll=ullTick;
#if SAM_SUBMIT_SAMPLE_MODE
  ++samBudgetFull[bThrottle];
#endif
  CTR_WatchdogPoll( "budget");
}

/* B26 fence-entry poll (declared in Gfx_CTR.h): called at
 * CTR_StageSyncBounded entry in Gfx_wrapper_CTR.cpp, BEFORE the
 * fence waits -- a path B25 proved runs inside flood tails (three
 * RINGFENCE enters printed there). If the engine has been stalled
 * >2 s, the episode OPEN is written from here even if every later
 * line of the tail is lost. */
void CTR_WatchdogFenceEntry(void)
{
  CTR_WatchdogPoll( "fence");
}

void CTR_GxBudgetCheck( const char *strSite)
{
  if( !CTR_bInFrame) return;
  CTR_WatchdogCheck();
  /* Build 18 (patch 24): budget the resource that actually ran out.
   * gpuCmdBufOffset/gpuCmdBufSize are libctru's public globals
   * (3ds/gpu/gpu.h): the live fill of the citro3d command buffer the
   * current frame is appending to. At 75% full (0xC000 of the stock
   * 0x10000 words; 0x30000 of Build 18's raised 0x40000), release the
   * accumulated list mid-frame with C3D_FrameSplit(0) -- citro3d's
   * intended valve: it appends the flush/invalidate commands,
   * GPUCMD_Splits and submits, and drawing continues in the SAME
   * frame with the remainder of the buffer. No repaint, no clear, no
   * FrameBegin/End pairing risk -- strictly safer than the queue
   * force-cycle below, which is why this check is safe at every
   * existing call site (draw/upload/clearcolor/cleardepth entries:
   * each already tolerates the far more invasive force-cycle, and
   * FrameSplit is a no-op when nothing has been drawn yet). The
   * staging ring is NOT touched: the crash analysis exonerated it --
   * its rewinds were the same flood seen from the staging side. */
  if( gpuCmdBufSize>0) {
    const u32 ulHighWater = gpuCmdBufSize - gpuCmdBufSize/4;
    if( gpuCmdBufOffset >= ulHighWater) {
      static INDEX ctCmdSplitLogged = 0;
      if( ctCmdSplitLogged<200) {
        ctCmdSplitLogged++;
        CPrintF( TRANS("SAM3DS B21 cmdsplit at %s t=%d (cmdbuf was %u/%u words, draws=%d)\n"),
                 strSite, (int)osGetTime(),
                 (unsigned)gpuCmdBufOffset, (unsigned)gpuCmdBufSize,
                 (int)CTR_ctDrawsTotal);
      }
      CTR_InvalidateDrawState();
      C3D_FrameSplit( 0);
      CTR_ctCmdSplits++;
      CTR_GxSubmit( 1, CTR_GXSUB_DRAW);   // the split submits one command list
      CTR_FrameEventNote( CTR_FEVT_FRAMESPLIT, (INDEX)gpuCmdBufOffset, 0);
    }
  }
  if( CTR_ctGxSinceBegin < CTR_GX_BUDGET) return;
  // SAM3DS B26: t= stamp (verdict build25 section 9.1(d)) -- the
  // budget reset is the flood tail's most frequent line class, and
  // B25's tail carried no timestamps at all, so its duration (and
  // with it the watchdog's missing OPEN) was unmeasurable.
  // SAM3DS B28 (patch 35): the reset line gains engstall -- the
  // live age of the engine-frame counter (ms since the last
  // CTR_EndFrame). The reset is the flood tail's most frequent
  // survivor; with the age on every one of them, "not yet crossed"
  // vs "crossed and lost" is decidable from any tail fragment
  // (verdict build27 section 5's undecidable question).
  /* SAM3DS B36 (patch 43, M6 + P2): the reset line gains the
   * force-cycle's own wait duration (waitms -- the U2 price)
   * and the fence stamps: draws and staged bytes SINCE BEGIN,
   * so a reset names the frame's accumulated work, not just
   * its submission count. */
  const u64 tmCycleT0 = osGetTime();
  const INDEX ctDrawsSinceBegin  = CTR_ctDrawsTotal - CTR_ctDrawsAtBegin;
  const INDEX slStagedSinceBegin =
    (INDEX)CTR_StageTotalStaged() - CTR_slStagedAtBegin;
  CTR_FrameEventNote( CTR_FEVT_BUDGETCYCLE, CTR_ctGxSinceBegin, 0);
  C3D_FrameEnd( 0);
  CTR_bInFrame = FALSE;
  CTR_ctFramesEnded++;
  CTR_OpenFrame( FALSE);
  CPrintF( TRANS("SAM3DS B21 gx-budget reset at %s t=%d (gxsub was %d, engstall=%dms) waitms=%d draws=%d staged=%d\n"),
           strSite, (int)osGetTime(), (int)CTR_ctGxSinceBegin,
           (CTR_iWatchdogEngAtLastCheck<0)
             ? -1 : (int)(osGetTime()-CTR_tmWatchdogLastAdvance),
           (int)(osGetTime() - tmCycleT0),
           (int)ctDrawsSinceBegin, (int)slStagedSinceBegin);
}

/* SAM3DS B36 (patch 43, P1 correction): the PHASE2 frame-time
 * histogram samples EVERY EndFrame from here -- the first gate
 * run showed the sampler living inside the 300-frame heartbeat
 * block, so it collected one sample per window and printed
 * -1 percentiles. The ring and its clock are file-scope; the
 * heartbeat print below only reads and resets them. t on the
 * PHASE2 line is ms since the first sample, not a raw clock. */
static u64   CTR_tmPhase2Last = 0;
static u64   CTR_tmPhase2First = 0;
static INDEX CTR_aiPhase2Hist[300];
static INDEX CTR_ctPhase2Hist = 0;
static INDEX CTR_iLastFrameMs = -1;   // SAM3DS B53: this frame's ms (SPIKE)
static void CTR_Phase2Sample(void)
{
  const u64 tmNow = osGetTime();
  if( CTR_tmPhase2First==0) CTR_tmPhase2First = tmNow;
  CTR_iLastFrameMs = (CTR_tmPhase2Last!=0) ? (INDEX)(tmNow - CTR_tmPhase2Last) : -1;
  if( CTR_tmPhase2Last!=0 && CTR_ctPhase2Hist<300) {
    CTR_aiPhase2Hist[CTR_ctPhase2Hist++] = (INDEX)(tmNow - CTR_tmPhase2Last);
  }
  CTR_tmPhase2Last = tmNow;
}

/* SAM3DS B53 (patch 59): SPIKE -- one log line for a hitch, naming
 * where its time went, so a stutter Nate feels can be matched to a
 * cause in the log instead of being averaged away in the 300-frame
 * PHASE windows. A frame is a spike when it took >= 50 ms AND at
 * least twice the running average of normal frames. At most one
 * line per second (the rest are counted in skipped=), never within
 * 90 frames of a loading-bar frame (loads are slow by design).
 * Fields: ms = whole frame; tick/view/scene/walk/shadow/mirror/swap
 * = the B28 trace phases' share of it (ms, exclusive); upl = texture
 * uploads this frame (count/ms), fx = effect-texture re-renders this
 * frame (count/ms); avg = running average before this frame. The
 * remainder (ms minus the listed parts) is the untraced share:
 * sound mixing, input, the frame-begin wait. Logging is async from
 * B53, so writing this line does not itself stall a frame. */
static INDEX CTR_ctFramesAtLastLoadBar = -100000;
static u64   CTR_aullSpikePrev[CTR_TRACE_NSTATES+1];
static u64   CTR_ullSpikeUplPrev = 0;
static INDEX CTR_ctSpikeUplPrev = 0;
static u64   CTR_ullSpikeFxPrev = 0;
static INDEX CTR_ctSpikeFxPrev = 0;
static INDEX CTR_ctSpikes = 0;          // lifetime spike frames (printed or not)
static INDEX CTR_ctSpikesSkipped = 0;   // since the last printed SPIKE
static INDEX CTR_iSpikeAvgX16 = 33*16;  // running average frame ms, x16
static u64   CTR_tmSpikeLastPrint = 0;
extern unsigned long long Sam3DSUploadTicks(void);   // Gfx_wrapper_CTR.cpp
extern INDEX CTR_UploadCallsTotal(void);              // Gfx_wrapper_CTR.cpp
extern u64   Sam3DSFxTicksTotal(void);                // Texture.cpp
extern INDEX Sam3DSFxRendersTotal(void);              // Texture.cpp

static void CTR_SpikeCheck(void)
{
  const INDEX iMs = CTR_iLastFrameMs;
  const u64 ullUpl = Sam3DSUploadTicks();
  const INDEX ctUpl = CTR_UploadCallsTotal();
  const u64 ullFx = Sam3DSFxTicksTotal();
  const INDEX ctFx = Sam3DSFxRendersTotal();
  if( iMs<0) return;
  const BOOL bNearLoad = (CTR_ctFramesEnded - CTR_ctFramesAtLastLoadBar) < 90;
  const INDEX iAvg = CTR_iSpikeAvgX16/16;
  if( !bNearLoad && iMs>=50 && iMs>=2*iAvg) {
    CTR_ctSpikes++;
    const u64 tmNow = osGetTime();
    if( CTR_tmSpikeLastPrint==0 || tmNow - CTR_tmSpikeLastPrint >= 1000) {
      INDEX aiPh[CTR_TRACE_NSTATES+1];
      for( INDEX i=1; i<=CTR_TRACE_NSTATES; i++) {
        const u64 ullNow = CTR_aullTraceTotalMs[i];
        const u64 ullPrev = CTR_aullSpikePrev[i];
        aiPh[i] = (INDEX)((ullNow>=ullPrev) ? (ullNow-ullPrev) : ullNow);
      }
      const INDEX iUplMs = (INDEX)(((ullUpl - CTR_ullSpikeUplPrev)*1000ULL)
                                   / (unsigned long long)SYSCLOCK_ARM11);
      const INDEX iFxMs  = (INDEX)(((ullFx - CTR_ullSpikeFxPrev)*1000ULL)
                                   / (unsigned long long)SYSCLOCK_ARM11);
      CPrintF( TRANS("SAM3DS B53 SPIKE t=%d frame=%d ms=%d avg=%d tick=%d view=%d scene=%d walk=%d shadow=%d mirror=%d swap=%d upl=%d/%dms fx=%d/%dms skipped=%d\n"),
               (int)tmNow, (int)CTR_ctFramesEnded, (int)iMs, (int)iAvg,
               aiPh[1], aiPh[2], aiPh[3], aiPh[4], aiPh[5], aiPh[6], aiPh[7],
               (int)(ctUpl - CTR_ctSpikeUplPrev), iUplMs,
               (int)(ctFx - CTR_ctSpikeFxPrev), iFxMs,
               (int)CTR_ctSpikesSkipped);
      CTR_tmSpikeLastPrint = tmNow;
      CTR_ctSpikesSkipped = 0;
    } else {
      CTR_ctSpikesSkipped++;
    }
  } else if( iMs<250) {
    // average only ordinary frames (a spike must not raise the bar)
    CTR_iSpikeAvgX16 += iMs - CTR_iSpikeAvgX16/16;
  }
  CTR_ullSpikeUplPrev = ullUpl;  CTR_ctSpikeUplPrev = ctUpl;
  CTR_ullSpikeFxPrev  = ullFx;   CTR_ctSpikeFxPrev  = ctFx;
}

// End of CTR_EndFrame: after the heartbeat may have zeroed the trace
// totals, so the next frame's deltas start from what it will see.
static void CTR_SpikeSnapshot(void)
{
  for( INDEX i=1; i<=CTR_TRACE_NSTATES; i++) {
    CTR_aullSpikePrev[i] = CTR_aullTraceTotalMs[i];
  }
}

void CTR_EndFrame(void)
{
  CTR_Phase2Sample();
  if( !CTR_bInFrame) return;
  // Build 18: snapshot the command-buffer fill of the frame that is
  // about to end (see CTR_ulCmdBufAtEnd's declaration comment).
  CTR_ulCmdBufAtEnd = gpuCmdBufOffset;
  CTR_ulCmdBufSizeAtEnd = gpuCmdBufSize;
#if SAM_SUBMIT_SAMPLE_MODE
  SamSubmitBenchmarkEnd(CTR_ulCmdBufAtEnd);
#endif
  // patch 15 (Build 9): TESTQUAD probe -- the seam is HERE, not inside
  // ctr_DrawElements: SwapBuffers reaches this function only after ALL
  // of the frame's engine draws have been submitted, and the probe
  // must land after them (uniforms/BufInfo are per-draw state, so a
  // mid-frame hook would be overwritten by the next engine draw). The
  // probe sets every piece of state it depends on explicitly and
  // restores nothing (the next frame's draws re-emit all state via
  // CTR_EmitState/CTR_UploadMatrices -- see Gfx_wrapper_CTR.cpp).
  // Patch 17 (Build 11): the probe at this seam is now ORIENT.
  static const BOOL bVisualDiagnostics=[]()->BOOL {
    FILE *probe=fopen("sdmc:/sam3ds/vischk.txt","rb");
    const BOOL enabled=probe!=NULL;
    if (probe) fclose(probe);
    return enabled;
  }();
  if (bVisualDiagnostics) CTR_OrientProbe();
  // SAM3DS B35 (patch 42): SAMPLERCHK at the same seam, after
  // ORIENT -- builds its synthetics and draws its quads on the
  // first armed frame after game-on, then only sets the
  // readback request (the shot thread executes it).
  if (bVisualDiagnostics) CTR_SamplerChkProbe();
  // SAM3DS B38 diagnostic VISCHK: the visible sampler inquest,
  // same seam, marker-file armed (inert without the marker).
  CTR_VisChkProbe();
  // SAM3DS B36 (patch 43, C2 bars arm): the authored colour
  // bars, drawn at the same seam while the witness shot thread's
  // colour probe has them armed (a bounded frame window; the
  // probe disarms). Inert otherwise.
  CTR_ColourBarsProbe();
  C3D_FrameEnd( 0);
  /* SAM3DS B36 (patch 43, M5): deferred first-bind chains run
   * here, after the frame has ended (uploads are CPU work into
   * texture memory; running them at the seam keeps them out of
   * every open frame). */
  CTR_ProcessDeferredUploads();
  CTR_GxSubmit( 2, CTR_GXSUB_DISP);   // command-list + display transfer (booked for the record)
  CTR_bInFrame = FALSE;
  CTR_bFirstFrame = FALSE;   // patch 10/F2: first-frame syncs are done
  CTR_ctFramesEnded++;
  CTR_ctEngineFramesEnded++;   // B25: engine completions only (watchdog)
  CTR_FrameEventNote( CTR_FEVT_ENDFRAME,
                      CTR_ctEngineFramesEnded, CTR_ctDrawsTotal);
  Sam3DSWitnessStamp( SAM3DS_WP_ENDFRAME);   // SAM3DS B31: witness
  // Build 5 observability, patch 13 caps raised: pairing marker for
  // the first 120 frames, then a heartbeat every 300 frames carrying
  // the absorbed-rebegin count (patch 13: expect ~2 rebegins per
  // endframe in the menu -- DoMenu's two relocks -- and ZERO
  // stale-frame lines, which no longer exist as a code path).
  // Build 19 (lane LOAD deferred seam): the "menu" LOADTIMER mark
  // fires at the FIRST CTR_EndFrame -- the first presented frame is
  // the menu coming up. Helper is Sam3DSLoadMark (Memory.cpp),
  // extern-declared here exactly as the LOAD lane did at its sites.
  {
    static BOOL bMenuMarked = FALSE;
    if( !bMenuMarked) {
      bMenuMarked = TRUE;
      CTR_ctFramesAtMenuMark = CTR_ctFramesEnded;   // SAM3DS B37
      extern void Sam3DSLoadMark( const char *strStage );
      extern void Sam3DSPrintUploadStats( const char *strTag );
      Sam3DSLoadMark("menu");
      // SAM3DS B36 (patch 43, M6): UPLOADTIMER at the menu-out
      // mark -- the accumulator always ran; only the print site
      // was missing (menu-upload-stall research section 8.4).
      Sam3DSPrintUploadStats("menu");
      // SAM3DS B53 (patch 59): from the first presented frame on,
      // log lines go to the SD card from a writer thread instead of
      // being flushed mid-frame (Console.cpp has the design).
      extern void Sam3DSLogAsyncStart(void);
      Sam3DSLogAsyncStart();
    }
  }
  CTR_SpikeCheck();   // SAM3DS B53 (patch 59)
  if( CTR_ctFramesEnded<=120) {
    CPrintF( TRANS("SAM3DS B21 endframe %d\n"), (int)CTR_ctFramesEnded);
  } else if( (CTR_ctFramesEnded % 300)==0) {
    // Build 19 (lane LOCK deferred seam): heartbeat gains the ring /
    // ring-sync state (verdict Build 19 item 1(ii)) -- ring offset +
    // cumulative staged total, rewind count, sync count, timeouts and
    // the last sync's duration. CTR_StageSyncInFlight() /
    // CTR_StageSyncEnterTick() stay available for a future watchdog.
    // SAM3DS B24 (patch 31): heartbeat gains the GX queue depth
    // (class 78's fatal gauge -- see CTR_GxQueueDepth).
    int iGxNum, iGxMax;
    CTR_GxQueueDepth( &iGxNum, &iGxMax);
    // SAM3DS B25 (patch 32): heartbeat gains the engine-only frame
    // count and the watchdog's last-stall state (verdict build24
    // section 9.1(b)): a log cut mid-flood still shows, at its last
    // heartbeat, whether an episode had closed before and for how
    // long, and the syncs= fields below now describe the ring
    // FENCE (attempts / last wait ms / timeouts).
    CPrintF( TRANS("SAM3DS HB frame=%d engframes=%d gxsub=%d rebegins=%d draws=%d cmdbuf=%u/%u splits=%d ringoff=%d ringtotal=%d rewinds=%d syncs=%d synclastms=%d synctimeouts=%d gxq=%d/%d wdlast=%d wdopen=%d\n"),
             (int)CTR_ctFramesEnded, (int)CTR_ctEngineFramesEnded,
             (int)CTR_ctGxSinceBegin,
             (int)CTR_ctRebegins, (int)CTR_ctDrawsTotal,
             (unsigned)CTR_ulCmdBufAtEnd, (unsigned)CTR_ulCmdBufSizeAtEnd,
             (int)CTR_ctCmdSplits,
             (int)CTR_StageOffsetNow(), (int)CTR_StageTotalStaged(),
             (int)CTR_StageRewindCount(), (int)CTR_StageSyncCount(),
             (int)CTR_StageSyncLastMs(), (int)CTR_StageSyncTimeoutCount(),
             iGxNum, iGxMax,
             (int)CTR_WatchdogLastStallMs(),
             (int)CTR_WatchdogEpisodeOpen());
    // SAM3DS B26 (patch 33, verdict build25 sections 9.1(a) and
    // 9.1(d)): HB2 companion line -- the PAA trail and the render
    // sub-state trace ride the heartbeat cadence on their OWN
    // line (B25's OPEN truncation is what one long line risks),
    // t=-stamped. The heartbeat stops when CTR_EndFrame stops,
    // so the LAST HB2 before a flood names the state the engine
    // was in one heartbeat before the park, and the PAA dispatch
    // the opening phase had most recently reached.
    {
      char strHBTrail[128];
      Sam3DSHeartbeatTrail( strHBTrail, sizeof(strHBTrail));
      char strHBTrace[192];
      CTR_TraceDescribe( strHBTrace, sizeof(strHBTrace), FALSE);
      CPrintF( TRANS("SAM3DS B26 HB2 t=%d %s trace %s\n"),
               (int)osGetTime(), strHBTrail, strHBTrace);
    }
    // SAM3DS B28 (patch 35, Item 4): CPU phase pricing. Nate's
    // B27-run read -- "crazyy slow... running off cpu and 1 core
    // if i had to guess" -- and the source answer (patch 35
    // section 4) is that every traced phase runs on the one main
    // thread, so the phases' dwell IS the frame's CPU price.
    // This line prices it in healthy play, not only in stalls:
    // per-phase exclusive dwell totals over the window since the
    // last PHASE line (~300 completed frames, the HB cadence),
    // the window's engine-frame count and wall time, the mean
    // engine-frame time, and the untraced remainder (frame time
    // no phase bracket covers -- frontend, IO, waits). Totals
    // are credited at pop, so a state open across a window
    // boundary bills the window it closes in; boundary noise
    // only. The window counters reset here, after the read.
    {
      static u64   tmPhaseLast = 0;
      static INDEX ctPhaseEngLast = 0;
      const u64 tmNowP = osGetTime();
      if( tmPhaseLast!=0) {
        const INDEX ctWinEng = CTR_ctEngineFramesEnded - ctPhaseEngLast;
        const INDEX iWinMs = (INDEX)(tmNowP - tmPhaseLast);
        const INDEX iMean = (ctWinEng>0) ? (iWinMs/ctWinEng) : -1;
        INDEX iSum = 0;
        for( INDEX i=1; i<=CTR_TRACE_NSTATES; i++) {
          iSum += (INDEX)CTR_aullTraceTotalMs[i];
        }
        INDEX iUntraced = iWinMs - iSum;
        if( iUntraced<0) iUntraced = 0;
        CPrintF( TRANS("SAM3DS B28 PHASE t=%d wineng=%d winms=%d meaneng=%dms tick=%d view=%d scene=%d walk=%d shadow=%d mirror=%d swap=%d untraced=%d\n"),
                 (int)tmNowP, (int)ctWinEng, iWinMs, iMean,
                 (int)CTR_aullTraceTotalMs[1], (int)CTR_aullTraceTotalMs[2],
                 (int)CTR_aullTraceTotalMs[3], (int)CTR_aullTraceTotalMs[4],
                 (int)CTR_aullTraceTotalMs[5], (int)CTR_aullTraceTotalMs[6],
                 (int)CTR_aullTraceTotalMs[7], iUntraced);
      }
      tmPhaseLast = tmNowP;
      ctPhaseEngLast = CTR_ctEngineFramesEnded;
      for( INDEX i=1; i<=CTR_TRACE_NSTATES; i++) {
        CTR_aullTraceTotalMs[i] = 0;
      }
    }
    /* SAM3DS B36 (patch 43, P1): PHASE2 -- the frametime audit
     * section 5 instruments the B28 PHASE line could not carry:
     * (1) the WAIT split: beginwait = ms inside C3D_FrameBegin
     * this window (the untraced bucket candidate-1 price) and
     * its count; (2) submits = true booked GX submissions this
     * window (CTR_GxSubmit is the only booking funnel after M4
     * removed the upload bookings, so this counts what it
     * claims); (3) staged bytes this window; (4) GPU busy:
     * citro3d C3D_GetDrawingTime / GetProcessingTime for the
     * last frame, in ms; (5) the frame-time histogram over
     * engine frames this window (p50/p95/p99, ms); (6) heap
     * high-water; (7) loglines = flushed CPrintF lines this
     * window (M6); (8) the F4 A/B arms begin-wait totals;
     * (9) the RS sub-counters (PTI_RS_*, windowed). mixer=
     * prints the written finding "unmeasured": the sound mixer
     * carries no ms accumulator in this tree (audit item 7's
     * other half is heap= above). Per-core busy (audit item 2)
     * is served by the trace states themselves plus the
     * sampler core reads; libctru exposes no per-core tick
     * counter to read honestly, so PHASE2 does not invent one. */
    {
      static INDEX ctSubmitsLast = 0;
      static INDEX slStagedLast = 0;
      static INDEX ctLogLast = 0;
      static INDEX aiRSLast[8] = { 0,0,0,0,0,0,0,0 };
      const u64 tmNowH = osGetTime();
      INDEX *aiFrameHist = CTR_aiPhase2Hist;
      const INDEX ctFrameHist = CTR_ctPhase2Hist;
      if( (CTR_ctFramesEnded % 300)==0) {
        extern INDEX Sam3DSLogLineCount(void);
        extern SLONG Sam3DSHeapHighWater(void);
        extern void Sam3DSGetRSProfileMs( INDEX*);
        INDEX aiRSNow[8];
        Sam3DSGetRSProfileMs( aiRSNow);
        INDEX aiRSWin[8];
        for( INDEX i=0; i<8; i++) {
          aiRSWin[i] = aiRSNow[i] - aiRSLast[i];
          aiRSLast[i] = aiRSNow[i];
        }
        INDEX iP50=-1, iP95=-1, iP99=-1;
        if( ctFrameHist>0) {
          static INDEX aiSorted[300];
          memcpy( aiSorted, aiFrameHist, sizeof(INDEX)*ctFrameHist);
          for( INDEX i=1; i<ctFrameHist; i++) {
            const INDEX v = aiSorted[i];
            INDEX j = i-1;
            while( j>=0 && aiSorted[j]>v) { aiSorted[j+1]=aiSorted[j]; j--; }
            aiSorted[j+1] = v;
          }
          iP50 = aiSorted[(ctFrameHist*50)/100];
          iP95 = aiSorted[Min( ctFrameHist-1, (ctFrameHist*95)/100)];
          iP99 = aiSorted[Min( ctFrameHist-1, (ctFrameHist*99)/100)];
        }
        const INDEX ctLogWin = Sam3DSLogLineCount() - ctLogLast;
        ctLogLast = Sam3DSLogLineCount();
        const INDEX ctSubWin = CTR_ctGxSinceBeginTotal - ctSubmitsLast;
        ctSubmitsLast = CTR_ctGxSinceBeginTotal;
        const INDEX slStagedWin = (INDEX)CTR_StageTotalStaged() - slStagedLast;
        slStagedLast = (INDEX)CTR_StageTotalStaged();
        extern unsigned Sam3DSQuietPadCount(void);
        CPrintF( TRANS("SAM3DS B37 PHASE2 t=%d beginwait=%d/%d submits=%d staged=%d gpu_draw=%.2f gpu_proc=%.2f hist=%d/%d/%d heap_hw=%d loglines=%d f4arm=%d f4wait=%d,%d f4beg=%d f4path=%d,%d,%d mixer=unmeasured rs=%d,%d,%d,%d,%d,%d,%d,%d padquiet=%u buitimo=%d buimax=%d\n"),
                 (int)(tmNowH - CTR_tmPhase2First),
                 (int)CTR_ullBeginWaitMsWin,
                 (int)CTR_ctBeginWaitsWin, (int)ctSubWin,
                 (int)slStagedWin,
                 C3D_GetDrawingTime(), C3D_GetProcessingTime(),
                 iP50, iP95, iP99, (int)Sam3DSHeapHighWater(),
                 (int)ctLogWin, (int)CTR_iF4Arm,
                 (int)CTR_aullF4WaitMs[0], (int)CTR_aullF4WaitMs[1],
                 (int)CTR_ctF4FunnelBegins,
                 (int)CTR_actF4Path[0], (int)CTR_actF4Path[1],
                 (int)CTR_actF4Path[2],
                 aiRSWin[0], aiRSWin[1], aiRSWin[2], aiRSWin[3],
                 aiRSWin[4], aiRSWin[5], aiRSWin[6], aiRSWin[7],
                 Sam3DSQuietPadCount(), (int)CTR_ctBUIBeginTimeouts,
                 (int)CTR_iBUIBeginMaxWaitMs);
        CTR_ullBeginWaitMsWin = 0;
        CTR_ctBeginWaitsWin = 0;
        CTR_ctPhase2Hist = 0;
      }
    }
    /* SAM3DS B53 (patch 59): FRAME -- the window's texture-upload
     * and effect-texture CPU cost (the two inline costs PHASE does
     * not separate), spike count, and the async log writer's state
     * (logcore -1 = synchronous; ringfull = lines that found the
     * ring full and were flushed in place). */
    {
      static u64   ullUplLast = 0, ullFxLast = 0;
      static INDEX ctUplLast = 0, ctFxLast = 0, ctSpikesLast = 0;
      const u64 ullUpl = Sam3DSUploadTicks();
      const u64 ullFx = Sam3DSFxTicksTotal();
      const INDEX ctUpl = CTR_UploadCallsTotal();
      const INDEX ctFx = Sam3DSFxRendersTotal();
      extern INDEX Sam3DSLogRingFullCount(void);
      extern INDEX Sam3DSLogAsyncCore(void);
      CPrintF( TRANS("SAM3DS B53 FRAME t=%d upl=%d/%dms fx=%d/%dms spikes=%d avg=%d logcore=%d ringfull=%d\n"),
               (int)osGetTime(),
               (int)(ctUpl - ctUplLast),
               (int)(((ullUpl - ullUplLast)*1000ULL) / (unsigned long long)SYSCLOCK_ARM11),
               (int)(ctFx - ctFxLast),
               (int)(((ullFx - ullFxLast)*1000ULL) / (unsigned long long)SYSCLOCK_ARM11),
               (int)(CTR_ctSpikes - ctSpikesLast), (int)(CTR_iSpikeAvgX16/16),
               (int)Sam3DSLogAsyncCore(), (int)Sam3DSLogRingFullCount());
      ullUplLast = ullUpl;  ullFxLast = ullFx;
      ctUplLast = ctUpl;    ctFxLast = ctFx;  ctSpikesLast = CTR_ctSpikes;
    }
    // SAM3DS B29 (patch 36): PREP receipt on the same cadence --
    // the gameplay texture-prep worker's counters (core, prepared
    // count / ready bytes, first-bind hits vs inline fallbacks,
    // queue depth, discards, active flag). The card's free-play
    // minute is read off the delta of these lines.
    // SAM3DS B30 (patch 37): the receipt gains the widened set's
    // accounting -- cumulative enqueued / cancelled, and the hit
    // split by phase (hitsopening vs hitsfree) -- so a hardware
    // run names which population the hits came from.
    // SAM3DS B34 (patch 41 section 5): with the lane closed the
    // receipt is replaced by a single closure line per run --
    // printing four runs' worth of zeros on every heartbeat
    // would only bury the fact that the lane is OFF by decision.
#if SAM3DS_TEXPREP
    {
      INDEX iPrepCore, iPrepDone, iPrepBytes, iPrepHits, iPrepInline,
            iPrepQueued, iPrepDiscarded, iPrepActive;
      INDEX iPrepEnqueued, iPrepCancelled, iPrepHitsOpening, iPrepHitsFree;
      Sam3DSTexPrepStats( &iPrepCore, &iPrepDone, &iPrepBytes, &iPrepHits,
                          &iPrepInline, &iPrepQueued, &iPrepDiscarded,
                          &iPrepActive, &iPrepEnqueued, &iPrepCancelled,
                          &iPrepHitsOpening, &iPrepHitsFree);
      CPrintF( TRANS("SAM3DS B30 PREP core=%d enqueued=%d prepared=%d bytes=%d hits=%d hitsopening=%d hitsfree=%d inline=%d queued=%d discarded=%d cancelled=%d active=%d\n"),
               (int)iPrepCore, (int)iPrepEnqueued, (int)iPrepDone,
               (int)iPrepBytes, (int)iPrepHits, (int)iPrepHitsOpening,
               (int)iPrepHitsFree, (int)iPrepInline, (int)iPrepQueued,
               (int)iPrepDiscarded, (int)iPrepCancelled, (int)iPrepActive);
    }
#else
    {
      static BOOL bPrepClosedPrinted = FALSE;
      if( !bPrepClosedPrinted) {
        bPrepClosedPrinted = TRUE;
        CPrintF( TRANS("SAM3DS B34 PREP lane closed (patch 41) -- worker reclaimed, uploads inline by design\n"));
      }
    }
#endif
  }
  CTR_SpikeSnapshot();   // SAM3DS B53 (patch 59)
}

/* ---- bottom-screen loading bar (Build 19 lane BAR) ------------------- */
/* Design constraints, in load-bearing order:
 * 1. FRAME DISCIPLINE: the bar draws INSIDE the caller's already-open
 *    citro3d frame -- C3D_FrameDrawOn(bottom) ... draw ...
 *    C3D_FrameDrawOn(top) restore -- and NEVER opens a private
 *    FrameBegin/FrameEnd pair (the Builds 3-5 desync class). The
 *    caller's SwapBuffers -> CTR_EndFrame presents both screens.
 * 2. DEDICATED VERTEX BUFFER: all bar/glyph vertices live in ONE
 *    linearAlloc buffer allocated once at InitDriver. Nothing here
 *    touches CTR_StageAlloc's staging ring, so a bar draw can never
 *    trigger a ring rewind, the rewind's unbounded C3D_FrameSync()
 *    (the Build 18 hard-lock wait), or a budget reset -- CTR_GxBudget
 *    Check is deliberately NOT called from this path; the whole bar
 *    books exactly 3 GX submissions (clear + 2 draws), far under the
 *    Build 5 budget of 20.
 * 3. FRONTEND-OWNED FONT: no engine text path reaches the bottom
 *    screen, so the bar carries its own 3x5 mini-font atlas, generated
 *    at init following the ORIENT-probe pattern (procedural texels ->
 *    Morton swizzle with the wrapper's full row reversal -> citro3d
 *    upload; see CTR_BuildOrientTexture in Gfx_wrapper_CTR.cpp).
 * 4. HONEST NUMBERS ONLY: the fill is the hook's per-stage fraction,
 *    verbatim; counts come from CTR_gLoadCounts (WorldIO write-sites
 *    pending -- see lane-bar-notes.md). fCompleted<0 = label-only
 *    frame with an EMPTY bar (boot); nothing is ever interpolated.
 * State pollution: like the ORIENT probe, this draw sets every piece
 * of state it depends on and restores none -- the next engine draw
 * re-emits cull/depth/alpha/TEV-0/uniforms/BufInfo via CTR_EmitState,
 * CTR_UploadMatrices and ctr_DrawElements (verified against
 * Gfx_wrapper_CTR.cpp, same argument as the probe's header comment).
 * The one stale-bind caveat is identical too: an untextured engine
 * draw's TEV never samples texture 0, so the font bind left behind
 * is inert. The draw-target restore, by contrast, IS done here --
 * FrameDrawOn is frame state the engine does NOT re-assert per draw.
 */

// vertex layout identical to the wrapper's CTRVtx (AttrInfo 0x210):
// position float3, texcoord float4, colour float4.
struct CTRBUIVtx {
  FLOAT x, y, z;
  FLOAT s, t, r, q;
  FLOAT cr, cg, cb, ca;
};
#define CTR_BUI_MAXVTX 3072   // bar worst case ~500; TOUCHKB keyboard ~2050
static CTRBUIVtx *CTR_pBUIVtx = NULL;   // linearAlloc'd at InitDriver
static INDEX      CTR_ctBUIVtx = 0;     // verts emitted this draw

// 3x5 mini-font: 5 rows of 3 pixels per glyph, '#' = on. Glyph order:
// A-Z, 0-9, then / . - : % ( ) + ' and (TOUCHKB lane) ~ , ; < > = _
// (index via CTR_BUI_GlyphIndex). Atlas is 16x4 = 64 cells, 52 used.
static const char *CTR_apszFont[52] = {
  ".#." "#.#" "###" "#.#" "#.#",   // A
  "##." "#.#" "##." "#.#" "##.",   // B
  ".##" "#.." "#.." "#.." ".##",   // C
  "##." "#.#" "#.#" "#.#" "##.",   // D
  "###" "#.." "##." "#.." "###",   // E
  "###" "#.." "##." "#.." "#..",   // F
  ".##" "#.." "#.#" "#.#" ".##",   // G
  "#.#" "#.#" "###" "#.#" "#.#",   // H
  "###" ".#." ".#." ".#." "###",   // I
  "..#" "..#" "..#" "#.#" ".#.",   // J
  "#.#" "#.#" "##." "#.#" "#.#",   // K
  "#.." "#.." "#.." "#.." "###",   // L
  "#.#" "###" "#.#" "#.#" "#.#",   // M
  "#.#" "###" "###" "#.#" "#.#",   // N
  ".#." "#.#" "#.#" "#.#" ".#.",   // O
  "##." "#.#" "##." "#.." "#..",   // P
  ".#." "#.#" "#.#" "#.#" ".##",   // Q
  "##." "#.#" "##." "#.#" "#.#",   // R
  ".##" "#.." ".#." "..#" "##.",   // S
  "###" ".#." ".#." ".#." ".#.",   // T
  "#.#" "#.#" "#.#" "#.#" "###",   // U
  "#.#" "#.#" "#.#" "#.#" ".#.",   // V
  "#.#" "#.#" "#.#" "###" "#.#",   // W
  "#.#" "#.#" ".#." "#.#" "#.#",   // X
  "#.#" "#.#" ".#." ".#." ".#.",   // Y
  "###" "..#" ".#." "#.." "###",   // Z
  "###" "#.#" "#.#" "#.#" "###",   // 0
  ".#." "##." ".#." ".#." "###",   // 1
  "##." "..#" ".#." "#.." "###",   // 2
  "##." "..#" ".#." "..#" "##.",   // 3
  "#.#" "#.#" "###" "..#" "..#",   // 4
  "###" "#.." "##." "..#" "##.",   // 5
  ".##" "#.." "##." "#.#" ".#.",   // 6
  "###" "..#" ".#." ".#." ".#.",   // 7
  ".#." "#.#" ".#." "#.#" ".#.",   // 8
  ".#." "#.#" ".##" "..#" "##.",   // 9
  "..#" "..#" ".#." "#.." "#..",   // /
  "..." "..." "..." "..." ".#.",   // .
  "..." "..." "###" "..." "...",   // -
  "..." ".#." "..." ".#." "...",   // :
  "#.#" "..#" ".#." "#.." "#.#",   // %
  "..#" ".#." ".#." ".#." "..#",   // (
  "#.." ".#." ".#." ".#." "#..",   // )
  "..." ".#." "###" ".#." "...",   // +
  ".#." ".#." "..." "..." "...",   // '
  ".#." "#.#" "..." "..." "...",   // ~  (TOUCHKB)
  "..." "..." "..." ".#." "#..",   // ,  (TOUCHKB)
  "..." ".#." "..." ".#." "#..",   // ;  (TOUCHKB)
  "..#" ".#." "#.." ".#." "..#",   // <  (TOUCHKB)
  "#.." ".#." "..#" ".#." "#..",   // >  (TOUCHKB)
  "..." "###" "..." "###" "...",   // =  (TOUCHKB)
  "..." "..." "..." "..." "###",   // _  (TOUCHKB)
};
// atlas: 16x4 cells of 8x8 in a 128x32 RGBA8 texture; glyph pixels sit
// at cell+(1..3, 1..5). Texel bytes are A,B,G,R (GPU_RGBA8 memory
// order); glyph texels are all-255 and background all-0, so the byte
// order is moot for this atlas.
#define CTR_FONT_TEX_W 128
#define CTR_FONT_TEX_H 32
static C3D_Tex CTR_texFont;
static BOOL    CTR_bFontReady = FALSE;
#include "BottomSmoothAtlas.h"
// Second atlas, only used by the actual in-game control-card paint. Legacy
// menu, keyboard and load overlays stay on the original font.
static C3D_Tex CTR_texSmooth;
static bool CTR_bSmoothReady=false;
static bool CTR_bBuiSmooth=false;

static void CTR_BuildSmooth(void)
{
  if(CTR_bSmoothReady) return;
  if(!C3D_TexInit(&CTR_texSmooth,128,128,GPU_RGBA8)) return;
  C3D_TexSetFilter(&CTR_texSmooth,GPU_LINEAR,GPU_LINEAR);
  C3D_TexSetWrap(&CTR_texSmooth,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
  // The embedded mask already has the same Morton/Y-flipped order as
  // C3D expects. RGB stays white even on translucent texels.
  UBYTE *dst=(UBYTE*)CTR_texSmooth.data;
  for(unsigned i=0; i<sizeof(CTR_aSmoothAlpha); ++i) {
    dst[i*4]=CTR_aSmoothAlpha[i];
    dst[i*4+1]=dst[i*4+2]=dst[i*4+3]=255;
  }
  C3D_TexFlush(&CTR_texSmooth);
  CTR_bSmoothReady=true;
}

static INDEX CTR_BUI_GlyphIndex( char ch)
{
  if( ch>='a' && ch<='z') ch = (char)(ch - 'a' + 'A');   // hook strupr()s too
  if( ch>='A' && ch<='Z') return ch - 'A';
  if( ch>='0' && ch<='9') return 26 + (ch - '0');
  switch( ch) {
    case '/': return 36;  case '.': return 37;  case '-': return 38;
    case ':': return 39;  case '%': return 40;  case '(': return 41;
    case ')': return 42;  case '+': return 43;  case '\'': return 44;
    case '~': return 45;  case ',': return 46;  case ';': return 47;
    case '<': return 48;  case '>': return 49;  case '=': return 50;
    case '_': return 51;
    default:  return -1;   // space and anything unknown: blank advance
  }
}

// Morton (Z-order) index within an 8x8 tile -- same formula as the
// wrapper's CTR_MortonIndex (kept local: that one is TU-static there).
static unsigned CTR_BUI_MortonIndex( unsigned x, unsigned y)
{
  return ((x & 1) << 0) | ((y & 1) << 1) | ((x & 2) << 1)
       | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3);
}

// Build the font atlas once at driver init: procedural texels in a
// linear buffer, Morton-swizzled with the wrapper's full row reversal
// (CTR_SwizzleLevel's convention: PICA tiled row 0 samples at the far
// end of the t axis, SE sources are top-first), then uploaded through
// citro3d. C3D_TexLoadImage is a synchronous CPU memcpy into linear
// texture memory (wrapper patch-14 audit) -- no GX queue entries, no
// frame required, safe at init.
/* SAM3DS B44 FONTGUARD (patch 51, item 3). B43 on hardware: the
 * bottom-screen text is crisp in the menu and becomes solid
 * glyph-sized blocks in-game (B39 saw blue tiles in the same place).
 * The atlas is a 1-bit mask, so blocks mean the draw is not
 * sampling the atlas as built: either the 16 KB of linear memory
 * (or the C3D_Tex descriptor) was rewritten -- by the CPU or by a
 * GPU/DMA write -- or the draw's state is wrong. This guard runs
 * before every text draw: it invalidates the CPU cache over the
 * atlas (so a GPU/DMA write is SEEN, not masked by stale lines),
 * compares bytes and descriptor against the pristine copy kept at
 * build time, and on any difference logs WHAT changed (first 8
 * events: offset of first diff, count, 8 bytes before/after,
 * descriptor fields) and re-uploads. Receipts:
 *   FONTHEAL lines + crisp text  -> overwrite convicted AND fixed;
 *     the logged bytes name the writer's data (texels vs vertices
 *     vs zeros).
 *   no FONTHEAL + blocks         -> data acquitted; state is the
 *     culprit (next build: draw-state census).
 * Cost: one 16 KB compare per drawn bottom-UI frame (~20 us). */
static UBYTE  *CTR_pubFontPristine = NULL;
static size_t  CTR_slFontPristine  = 0;
static C3D_Tex CTR_texFontPristine;
static INDEX   CTR_ctFontHeals     = 0;
static void CTR_FontGuard( const char *strWhere)
{
  if( !CTR_bFontReady || CTR_pubFontPristine==NULL) return;
  BOOL bDesc = ( CTR_texFont.data    !=CTR_texFontPristine.data
              || CTR_texFont.param   !=CTR_texFontPristine.param
              || CTR_texFont.lodParam!=CTR_texFontPristine.lodParam
              || CTR_texFont.dim     !=CTR_texFontPristine.dim
              || CTR_texFont.fmt     !=CTR_texFontPristine.fmt
              || CTR_texFont.size    !=CTR_texFontPristine.size
              || CTR_texFont.border  !=CTR_texFontPristine.border);
  UBYTE *pubLive = (UBYTE*)CTR_texFontPristine.data;
  GSPGPU_InvalidateDataCache( pubLive, (u32)CTR_slFontPristine);
  INDEX iFirst = -1, ctDiff = 0;
  for( size_t i=0; i<CTR_slFontPristine; i++) {
    if( pubLive[i]!=CTR_pubFontPristine[i]) {
      if( iFirst<0) iFirst = (INDEX)i;
      ctDiff++;
    }
  }
  if( !bDesc && ctDiff==0) return;
  CTR_ctFontHeals++;
  if( CTR_ctFontHeals<=8 || (CTR_ctFontHeals%300)==0) {
    const INDEX iAt = (iFirst<0) ? 0 : (iFirst & ~7);
    const UBYTE *pl = pubLive + iAt, *pp = CTR_pubFontPristine + iAt;
    CPrintF( TRANS("SAM3DS B44 FONTHEAL #%d where=%s desc=%d data=%p/%p param=%08x/%08x lod=%08x/%08x diff=%d first=%d live=%02x%02x%02x%02x%02x%02x%02x%02x was=%02x%02x%02x%02x%02x%02x%02x%02x linfree=%uKB\n"),
             (int)CTR_ctFontHeals, strWhere, (int)bDesc,
             CTR_texFont.data, CTR_texFontPristine.data,
             (unsigned)CTR_texFont.param, (unsigned)CTR_texFontPristine.param,
             (unsigned)CTR_texFont.lodParam, (unsigned)CTR_texFontPristine.lodParam,
             (int)ctDiff, (int)iFirst,
             pl[0],pl[1],pl[2],pl[3],pl[4],pl[5],pl[6],pl[7],
             pp[0],pp[1],pp[2],pp[3],pp[4],pp[5],pp[6],pp[7],
             (unsigned)(linearSpaceFree()>>10));
  }
  CTR_texFont = CTR_texFontPristine;
  memcpy( pubLive, CTR_pubFontPristine, CTR_slFontPristine);
  C3D_TexFlush( &CTR_texFont);
}

static void CTR_BuildFontTexture(void)
{
  if( CTR_bFontReady) return;
  const size_t slTex = (size_t)CTR_FONT_TEX_W * CTR_FONT_TEX_H * 4;
  UBYTE *pubLin   = (UBYTE*)malloc( slTex);
  UBYTE *pubStage = (UBYTE*)malloc( slTex);
  if( pubLin==NULL || pubStage==NULL) {
    free( pubLin); free( pubStage);
    CPrintF( TRANS("SAM3DS B21 BAR: font atlas malloc failed -- bar will draw without text\n"));
    return;
  }
  memset( pubLin, 0, slTex);
  for( INDEX iGlyph=0; iGlyph<52; iGlyph++) {
    const INDEX iCellX = (iGlyph % 16) * 8, iCellY = (iGlyph / 16) * 8;
    const char *psz = CTR_apszFont[iGlyph];
    for( INDEX y=0; y<5; y++) {
      for( INDEX x=0; x<3; x++) {
        if( psz[y*3+x]=='#') {
          memset( pubLin + ((size_t)(iCellY+1+y)*CTR_FONT_TEX_W + (iCellX+1+x))*4, 0xFF, 4);
        }
      }
    }
  }
  // swizzle: tile order + full row reversal, mirroring CTR_SwizzleLevel
  memset( pubStage, 0, slTex);
  const INDEX ctTilesX = CTR_FONT_TEX_W/8, ctTilesY = CTR_FONT_TEX_H/8;
  for( INDEX ty=0; ty<ctTilesY; ty++) {
    for( INDEX tx=0; tx<ctTilesX; tx++) {
      UBYTE *pubTile = pubStage + ((size_t)ty*ctTilesX + tx) * 256;
      const INDEX sty = ctTilesY-1 - ty;   // tile rows bottom-up
      for( INDEX y=0; y<8; y++) {
        for( INDEX x=0; x<8; x++) {
          memcpy( pubTile + CTR_BUI_MortonIndex(x, y)*4,
                  pubLin + ((size_t)(sty*8 + (7-y))*CTR_FONT_TEX_W + (tx*8+x))*4, 4);
        }
      }
    }
  }
  if( !C3D_TexInit( &CTR_texFont, CTR_FONT_TEX_W, CTR_FONT_TEX_H, GPU_RGBA8)) {
    free( pubLin); free( pubStage);
    CPrintF( TRANS("SAM3DS B21 BAR: font C3D_TexInit failed -- bar will draw without text\n"));
    return;
  }
  C3D_TexSetFilter( &CTR_texFont, GPU_NEAREST, GPU_NEAREST);
  C3D_TexSetWrap( &CTR_texFont, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
  C3D_TexLoadImage( &CTR_texFont, pubStage, GPU_TEXFACE_2D, 0);
  C3D_TexFlush( &CTR_texFont);
  free( pubLin);
  // SAM3DS B44 FONTGUARD: keep the swizzled atlas (heap, 16 KB) and
  // the descriptor as built; CTR_FontGuard compares and heals.
  CTR_pubFontPristine = pubStage;
  CTR_slFontPristine  = slTex;
  CTR_texFontPristine = CTR_texFont;
  CTR_bFontReady = TRUE;
  CPrintF( TRANS("SAM3DS B21 BAR: font atlas ready (128x32, 45 glyphs)\n"));
}

// bottom-screen pixel coords (320x240, origin top-left, y down) ->
// clip space, WITH the framebuffer tilt fold applied (see the Build 20
// note inside): clipX = 1 - py/120, clipY = 1 - px/160. The uv (0,0)
// corner stays attached to the pixel-space top-left corner (fX0, fY0).
static void CTR_BUI_EmitQuad( FLOAT fX0, FLOAT fY0, FLOAT fX1, FLOAT fY1,
                              FLOAT fU0, FLOAT fV0, FLOAT fU1, FLOAT fV1,
                              FLOAT fR, FLOAT fG, FLOAT fB, FLOAT fA)
{
  if( CTR_ctBUIVtx + 6 > CTR_BUI_MAXVTX) return;
  // Build 20 (patch 27): the framebuffer tilt fold, same convention as
  // the wrapper's CTR_UploadMatrices (x' = y, y' = -x on the composed
  // MVP). Pixel space here is y-down from the panel's top-left over
  // 320x240; an ortho(0,320,240,0) into GL NDC gives nx = px/160-1,
  // ny = 1-py/120, and the fold maps that to clip (ny, -nx):
  //   clipX = 1 - py/120,  clipY = 1 - px/160.
  // Build 19 emitted (px/160-1, py/120-1) with NO fold -- the missing
  // transpose is exactly the 90-degree rotation + glyph mirroring in
  // Nate's Build 19 hardware photo (bar vertical, text running
  // bottom-to-top mirror-flipped). The fold's Jacobian is negative
  // (it is a transpose), which reverses winding; the bar draw sets
  // GPU_CULL_NONE, so the vertex order below is unaffected.
  const FLOAT fCX0 = 1.0f - fY0/120.0f, fCX1 = 1.0f - fY1/120.0f;
  const FLOAT fCY0 = 1.0f - fX0/160.0f, fCY1 = 1.0f - fX1/160.0f;
  // vertex order TL, TR, BR, BL with triangles (0,1,2)(2,3,0) -- the
  // ORIENT Q1 / TESTQUAD assignment, expanded to a triangle list.
  static const INDEX aidxEmit[6] = { 0, 1, 2, 2, 3, 0 };
  CTRBUIVtx avQuad[4];
  avQuad[0] = (CTRBUIVtx){ fCX0, fCY0, -0.5f,  fU0, fV0, 0, 1,  fR, fG, fB, fA };
  avQuad[1] = (CTRBUIVtx){ fCX0, fCY1, -0.5f,  fU1, fV0, 0, 1,  fR, fG, fB, fA };
  avQuad[2] = (CTRBUIVtx){ fCX1, fCY1, -0.5f,  fU1, fV1, 0, 1,  fR, fG, fB, fA };
  avQuad[3] = (CTRBUIVtx){ fCX1, fCY0, -0.5f,  fU0, fV1, 0, 1,  fR, fG, fB, fA };
  for( INDEX i=0; i<6; i++) CTR_pBUIVtx[CTR_ctBUIVtx++] = avQuad[aidxEmit[i]];
}

// one line of mini-font text; returns the pixel width drawn.
// SAM3DS B36 (patch 43, U1): coloured variant first -- the kit's
// type table needs ink/dim/accent text, and the glyph range's
// MODULATE TEV multiplies the atlas by the vertex colour, so
// colour is free. CTR_BUI_EmitText keeps the historical white.
static FLOAT CTR_BUI_EmitTextCol( const char *strText, FLOAT fX, FLOAT fY,
                                  FLOAT fScale,
                                  FLOAT fR, FLOAT fG, FLOAT fB)
{
  const FLOAT fAdv = 4.0f * fScale;          // 3px glyph + 1px gap, scaled
  FLOAT fPen = fX;
  for( const char *pch=strText; *pch!='\0'; pch++, fPen+=fAdv) {
    const INDEX iGlyph = CTR_BUI_GlyphIndex( *pch);
    if( iGlyph<0) continue;                  // blank advance
    const FLOAT fU0 = ((iGlyph%16)*8 + 1) / (FLOAT)CTR_FONT_TEX_W;
    const FLOAT fV0 = ((iGlyph/16)*8 + 1) / (FLOAT)CTR_FONT_TEX_H;
    const FLOAT fU1 = ((iGlyph%16)*8 + 4) / (FLOAT)CTR_FONT_TEX_W;
    const FLOAT fV1 = ((iGlyph/16)*8 + 6) / (FLOAT)CTR_FONT_TEX_H;
    CTR_BUI_EmitQuad( fPen, fY, fPen + 3.0f*fScale, fY + 5.0f*fScale,
                      fU0, fV0, fU1, fV1,  fR, fG, fB, 1);
  }
  return fPen - fX;
}
static FLOAT CTR_BUI_EmitText( const char *strText, FLOAT fX, FLOAT fY, FLOAT fScale)
{
  return CTR_BUI_EmitTextCol( strText, fX, fY, fScale, 1, 1, 1);
}

/* SAM3DS B40 BUICENS (patch 47): the bottom-UI text thread.
 * The glyph atlas is a 1-bit mask in RGBA8 clothing (every
 * texel 0xFFFFFFFF or 0x00000000), so NO addressing error can
 * produce the BLUE tiles the B39 clean run showed in-game --
 * the glyph range must be sampling memory that is not the
 * atlas as built, or the atlas itself must have been
 * overwritten. This census prints the atlas object's identity
 * (data pointer, param, lodParam, size) and an FNV-1a over
 * its texel memory, plus the first glyph vertex, at both BUI
 * draw sites. Menu vs load vs in-game values split the two
 * families: FNV/pointer moves -> the memory or the object was
 * rewritten (and the sequence says when); all stable -> the
 * fault is in the draw's execution, not the data. */
static BOOL CTR_bBuiCensChecked = FALSE;
static BOOL CTR_bBuiCensArmed = FALSE;
static INDEX CTR_ctBuiCensPrints = 0;
static void CTR_BuiCensus( const char *strWhere, INDEX ctSolid, INDEX ctText)
{
  if( !CTR_bBuiCensChecked) {
    CTR_bBuiCensChecked = TRUE;
    FILE *pf = fopen( "sdmc:/sam3ds/buicens.txt", "rb");
    if( pf!=NULL) { fclose( pf); CTR_bBuiCensArmed = TRUE; }
  }
  if( !CTR_bBuiCensArmed || CTR_ctBuiCensPrints>=64) return;
  CTR_ctBuiCensPrints++;
  ULONG ulHash = 2166136261UL;
  const UBYTE *pubData = (const UBYTE*)CTR_texFont.data;
  const size_t slData = (size_t)CTR_texFont.size;
  if( pubData!=NULL) {
    for( size_t i=0; i<slData; i++) {
      ulHash ^= (ULONG)pubData[i];
      ulHash *= 16777619UL;
    }
  }
  FLOAT fVX=0, fVY=0, fVS=0, fVT=0;
  if( ctText>0 && CTR_pBUIVtx!=NULL) {
    const CTRBUIVtx &vtx = CTR_pBUIVtx[ctSolid];
    fVX = vtx.x; fVY = vtx.y; fVS = vtx.s; fVT = vtx.t;
  }
  CPrintF( TRANS("SAM3DS B40 BUICENS #%d where=%s data=%p size=%d wh=%dx%d param=%08x lod=%08x fnv=%08x solid=%d text=%d v0=(%d,%d) uv0=(%d,%d) (milli)\n"),
           (int)CTR_ctBuiCensPrints, strWhere, (void*)CTR_texFont.data,
           (int)slData, (int)CTR_texFont.width, (int)CTR_texFont.height,
           (unsigned)CTR_texFont.param, (unsigned)CTR_texFont.lodParam,
           (unsigned)ulHash, (int)ctSolid, (int)ctText,
           (int)(fVX*1000), (int)(fVY*1000),
           (int)(fVS*1000), (int)(fVT*1000));
}

void CTR_DrawBottomLoading( const char *strDescription, FLOAT fCompleted,
                            INDEX iDone, INDEX iTotal)
{
  CTR_ctFramesAtLastLoadBar = CTR_ctFramesEnded;   // SAM3DS B53: SPIKE quiet window
  if( !CTR_bC3DInit || CTR_pTargetBottom==NULL || CTR_pBUIVtx==NULL) return;
  // inside the shared frame: open one only if the caller has none
  // (the loading hook's drawport lock normally opened it already).
  if( !CTR_bInFrame) CTR_BeginFrame();
  if( !CTR_bInFrame) return;

  /* SAM3DS B36 (patch 43, U1): this surface is now a
   * bottom-ui-kit instantiation (programme-support/
   * bottom-ui-kit.md), replacing the pre-spec bar dialect.
   * Kit contract honoured here: header band y8..38 (wordmark
   * left in accent gold, build tag right in dim), accent rule
   * y40..42, state block y48..208 (headline = the hook's stage
   * description verbatim, counts row at the fixed slots
   * x16/116/216 -- ENTITIES-or-FILES / TEXTURES / TIME, honest
   * "-" where a count does not exist), bar geometry
   * x16..272 y128 h10 with the percent right-aligned at x304,
   * and the black status strip y216..240 as the only always-on
   * element (witness-liveness dot at x16, status line, pill
   * slot x240..304 EMPTY -- the kit exempts the pill during
   * blocking loads, the strip itself is drawn by this surface
   * as the kit requires). Sam tokens: bg #220E0A, accent gold
   * #FFD02E, accent2 orange #FF8C14, ink #F5EEE4, dim #A8948A.
   * Redraw discipline (kit section 4): the surface redraws on
   * CHANGE only, coalesced to 100 ms -- an unchanged call
   * returns before emitting a single vertex, and the bottom
   * target keeps its last presented image. Frame discipline
   * is unchanged from the proven path: draw inside the
   * caller's open frame, zero new frame-open/wait sites. */
  static char  strPrevDesc[64] = "";
    static INDEX iPrevPct = -1, iPrevDone = -1, iPrevTotal = -1;
    static INDEX iPrevSecs = -1;
    static u64   tmFirstDraw = 0;
    static u64   tmLastDraw = 0;
    const u64 tmNowB = osGetTime();
    if( tmFirstDraw==0) tmFirstDraw = tmNowB;
    const INDEX iPctNow = (fCompleted<0.0f) ? -1
                          : (INDEX)(fCompleted*100.0f + 0.5f);
    const INDEX iSecsNow = (INDEX)((tmNowB - tmFirstDraw)/1000);
    const char *strDescNow = (strDescription!=NULL) ? strDescription : "";
    if( iPctNow==iPrevPct && iDone==iPrevDone && iTotal==iPrevTotal
        && iSecsNow==iPrevSecs
        && strncmp( strDescNow, strPrevDesc, sizeof(strPrevDesc))==0
        && (tmNowB - tmLastDraw) < 100) {
      return;   // unchanged inside the coalesce window: no redraw
    }
    strncpy( strPrevDesc, strDescNow, sizeof(strPrevDesc)-1);
    strPrevDesc[sizeof(strPrevDesc)-1] = '\0';
    iPrevPct = iPctNow; iPrevDone = iDone; iPrevTotal = iTotal;
    iPrevSecs = iSecsNow; tmLastDraw = tmNowB;

    // --- build the vertex list (CPU only, own buffer, no staging) ---
    CTR_ctBUIVtx = 0;
    // background + header band + accent rule + status strip (solids)
    CTR_BUI_EmitQuad( 0, 0, 320, 240,  0,0,0,0,  0.133f, 0.055f, 0.039f, 1);  // bg #220E0A
    CTR_BUI_EmitQuad( 16, 40, 304, 42,  0,0,0,0,  1.0f, 0.816f, 0.180f, 1);   // accent rule
    CTR_BUI_EmitQuad( 0, 216, 320, 240,  0,0,0,0,  0, 0, 0, 1);              // status strip
    // witness-liveness dot (kit 8.4): solid accent while the
    // sampler's cell is fresh, dim when it is not.
#if SAM3DS_WITNESS
    const BOOL bWitLive =
      (tmNowB >= Sam3DS_gWitness.tmMs) && (tmNowB - Sam3DS_gWitness.tmMs) < 2000;
#else
    const BOOL bWitLive = TRUE;
#endif
    if( bWitLive) {
      CTR_BUI_EmitQuad( 16, 224, 24, 232,  0,0,0,0,  1.0f, 0.816f, 0.180f, 1);
    } else {
      CTR_BUI_EmitQuad( 16, 224, 24, 232,  0,0,0,0,  0.659f, 0.580f, 0.541f, 1);
    }
    // bar: dim border, dark track, accent fill (kit geometry)
    const FLOAT fFrac = (fCompleted<0.0f) ? 0.0f : Clamp( fCompleted, 0.0f, 1.0f);
    CTR_BUI_EmitQuad( 16, 128, 272, 138,  0,0,0,0,  0.659f, 0.580f, 0.541f, 1);
    CTR_BUI_EmitQuad( 17, 129, 271, 137,  0,0,0,0,  0.05f, 0.03f, 0.02f, 1);
    if( fFrac>0.0f) {
      CTR_BUI_EmitQuad( 17, 129, 17 + 254*fFrac, 137,  0,0,0,0,
                        1.0f, 0.816f, 0.180f, 1);
    }
    const INDEX ctSolidVtx = CTR_ctBUIVtx;
    // glyph range: wordmark + build tag, headline, counts, percent,
    // strip line.
    if( CTR_bFontReady) {
      CTR_BUI_EmitTextCol( "SERIOUS SAM", 16, 14, 3.0f,
                           1.0f, 0.816f, 0.180f);
      {
        char strTag[16];
        snprintf( strTag, sizeof(strTag), "B%d", (int)SAM3DS_BUILD_NUMBER);
        const FLOAT fW = (FLOAT)((strlen(strTag)*4 - 1) * 2);
        CTR_BUI_EmitTextCol( strTag, 304.0f - fW, 16, 2.0f,
                             0.659f, 0.580f, 0.541f);
      }
      if( strDescription!=NULL && strDescription[0]!='\0') {
        char strHead[40];
        strncpy( strHead, strDescription, sizeof(strHead)-1);
        strHead[sizeof(strHead)-1] = '\0';
        CTR_BUI_EmitTextCol( strHead, 16, 56, 2.0f,
                             0.961f, 0.933f, 0.894f);
      }
      // counts row, fixed slots: x16 kind count, x116 textures,
      // x216 time. Honest "-" where a count does not exist.
      {
        char strSlot[40];
        if( iDone>=0 && iTotal>0) {
          const char *strKind = (CTR_gLoadCounts.iKind==1) ? "FILES "
                              : (CTR_gLoadCounts.iKind==2) ? "ENTITIES " : "";
          snprintf( strSlot, sizeof(strSlot), "%s%d/%d", strKind,
                    (int)iDone, (int)iTotal);
        } else {
          snprintf( strSlot, sizeof(strSlot), "-");
        }
        CTR_BUI_EmitTextCol( strSlot, 16, 96, 2.0f,
                             0.961f, 0.933f, 0.894f);
      }
      {
        extern INDEX CTR_UploadCallsTotal(void);
        char strSlot[40];
        snprintf( strSlot, sizeof(strSlot), "TEX %d",
                  (int)CTR_UploadCallsTotal());
        CTR_BUI_EmitTextCol( strSlot, 116, 96, 2.0f,
                             0.961f, 0.933f, 0.894f);
      }
      {
        char strSlot[40];
        snprintf( strSlot, sizeof(strSlot), "TIME %d:%02d",
                  (int)(iSecsNow/60), (int)(iSecsNow%60));
        CTR_BUI_EmitTextCol( strSlot, 216, 96, 2.0f,
                             0.961f, 0.933f, 0.894f);
      }
      if( fCompleted>=0.0f) {
        char strPerc[16];
        snprintf( strPerc, sizeof(strPerc), "%.0f%%", fCompleted*100.0f);
        const FLOAT fW = (FLOAT)((strlen( strPerc) - 1) * 8.0f + 6.0f);
        CTR_BUI_EmitTextCol( strPerc, 304.0f - fW, 124, 2.0f,
                             0.961f, 0.933f, 0.894f);
      }
      // status strip line: the load's own status while loading
      {
        char strStrip[32];
        if( strDescription!=NULL && strDescription[0]!='\0') {
          strncpy( strStrip, strDescription, sizeof(strStrip)-1);
          strStrip[sizeof(strStrip)-1] = '\0';
        } else {
          extern const char *TouchKB_StatusText(void);
          strncpy( strStrip, TouchKB_StatusText(), sizeof(strStrip)-1);
          strStrip[sizeof(strStrip)-1] = '\0';
        }
        CTR_BUI_EmitTextCol( strStrip, 32, 222, 2.0f,
                             0.961f, 0.933f, 0.894f);
      }
    }
  const INDEX ctTextVtx = CTR_ctBUIVtx - ctSolidVtx;
  CTR_BuiCensus( "load", ctSolidVtx, ctTextVtx);
  GSPGPU_FlushDataCache( CTR_pBUIVtx, (size_t)CTR_ctBUIVtx * sizeof(CTRBUIVtx));

  // --- draw on the bottom target, inside the shared frame ---
  C3D_FrameDrawOn( CTR_pTargetBottom);
  C3D_RenderTargetClear( CTR_pTargetBottom, C3D_CLEAR_ALL, 0x000000FFUL, 0);
  CTR_GxSubmit( 1, CTR_GXSUB_DRAW);

  // every state item this draw depends on, set explicitly (TESTQUAD set)
  CTR_InvalidateDrawState(); // bottom overlay writes effect and TEV0
  C3D_CullFace( GPU_CULL_NONE);
  C3D_DepthTest( false, GPU_ALWAYS,
                 (GPU_WRITEMASK)(GPU_WRITE_RED|GPU_WRITE_GREEN|GPU_WRITE_BLUE|GPU_WRITE_ALPHA));
  C3D_AlphaTest( false, GPU_ALWAYS, 0);
  C3D_Mtx mtxIdent;
  for( INDEX i=0; i<4; i++) {
    mtxIdent.r[i].x = (i==0) ? 1.0f : 0.0f;
    mtxIdent.r[i].y = (i==1) ? 1.0f : 0.0f;
    mtxIdent.r[i].z = (i==2) ? 1.0f : 0.0f;
    mtxIdent.r[i].w = (i==3) ? 1.0f : 0.0f;
  }
  C3D_FVUnifMtx4x4( GPU_VERTEX_SHADER, CTR_iLocMVP, &mtxIdent);
  C3D_FVUnifMtx4x4( GPU_VERTEX_SHADER, CTR_iLocTexMtx, &mtxIdent);
  C3D_BufInfo *pBuf = C3D_GetBufInfo();
  BufInfo_Init( pBuf);
  BufInfo_Add( pBuf, CTR_pBUIVtx, sizeof(CTRBUIVtx), 3, 0x210);

  C3D_TexEnv env;
  // solid range: vertex colour only
  C3D_AlphaBlend( GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
  C3D_TexEnvInit( &env);
  C3D_TexEnvSrc( &env, C3D_Both, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
  C3D_TexEnvFunc( &env, C3D_Both, GPU_REPLACE);
  C3D_SetTexEnv( 0, &env);
  if( ctSolidVtx>0) {
    C3D_DrawArrays( GPU_TRIANGLES, 0, ctSolidVtx);
    CTR_GxBookDraw(); CTR_GxSubmit( 1, CTR_GXSUB_DRAW);
  }
  // glyph range: font atlas modulated by vertex colour (white)
  if( ctTextVtx>0) {
    C3D_AlphaBlend( GPU_BLEND_ADD, GPU_BLEND_ADD,
                    GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
                    GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
    CTR_FontGuard( "load");
    C3D_TexBind( 0, &CTR_texFont);
    C3D_TexEnvInit( &env);
    C3D_TexEnvSrc( &env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc( &env, C3D_Both, GPU_MODULATE);
    C3D_SetTexEnv( 0, &env);
    C3D_DrawArrays( GPU_TRIANGLES, ctSolidVtx, ctTextVtx);
    CTR_GxBookDraw(); CTR_GxSubmit( 1, CTR_GXSUB_DRAW);
  }

  // MANDATORY restore: the rest of this frame belongs to the top screen.
  C3D_FrameDrawOn( CTR_pTarget);
}

/* ---- bottom-screen UI primitives (SAM3DS TOUCHKB lane) --------------- */
// The bar's machinery, opened up for the touch keyboard/mouse overlay.
// Same buffer, same font, same flush discipline as
// CTR_DrawBottomLoading above (whose code path is deliberately NOT
// refactored -- it is hardware-proven). Two ranges in the one buffer:
// quads first, then text; CTR_BottomUIEnd draws them exactly like the
// bar does. State: bBUIOpen brackets a Begin/End pair; ctBUISolid
// splits the ranges.
static BOOL  CTR_bBUIOpen  = FALSE;
static INDEX CTR_ctBUISolid = 0;
static BOOL  CTR_bBUITextPhase = FALSE;

/* SAM3DS B34 (patch 41 sections 1-3): the bounded frame-open for
 * the bottom UI -- THE FIX for the B33 terminal park (registry
 * class 80: an unbounded GPU-completion wait on the frame loop's
 * critical path in port-added UI code).
 *
 * B33's verdict convicted TouchKB_Frame: the park's last stamp
 * was HK_MENUGATE and no BEGINFRAME ever followed, because
 * CTR_BottomUIBegin's frame-open was CTR_BeginFrame() =
 * C3D_FrameBegin(C3D_FRAME_SYNCDRAW), and SYNCDRAW is two
 * unbounded waits (citro3d renderqueue.c, read at the source for
 * this patch): C3D_FrameSync() loops gspWaitForAnyEvent until
 * BOTH screens' vblank frameCounters advance, and
 * C3Di_WaitAndClearQueue(-1) waits on the GPU command queue with
 * an infinite timeout. Executed unconditionally in the post-pump
 * housekeeping stretch, downstream of RINGFENCE distress, the
 * wait starved and the game parked inside it.
 *
 * The bottom UI is garnish: a skipped frame costs one status
 * repaint, nothing else. So the open is now a NONBLOCK poll
 * (C3D_FRAME_NONBLOCK -> C3Di_WaitAndClearQueue(0): one poll,
 * returns FALSE with NO side effects when the queue has not
 * drained -- the queue, the targets and the frame state are all
 * untouched, verified against renderqueue.c) retried on a 0.5 ms
 * sleep against an 8 ms budget. The budget is priced, not
 * guessed: B33's healthy runs open the bottom UI mid-frame with
 * the queue already drained (the poll succeeds on the first
 * attempt -- zero added latency on the healthy path, the common
 * case); a genuinely busy queue drains within one frame period
 * (16.7 ms at 60 fps), and 8 ms is half that period: long enough
 * to ride a normal in-flight frame's tail, far too short to
 * ever park a run. On timeout CTR_BottomUIBegin leaves
 * CTR_bBUIOpen FALSE, every draw entry point already no-ops on
 * it, TouchKB_Frame's touch processing (which runs before the
 * draw) is unaffected, and the frame loop continues to DoGame --
 * whose own begin is the natural sync seam. The wait is not
 * deleted from the loop; it is moved back to the one place that
 * may legitimately wait, reachable only with the loop's stamps
 * still flowing.
 *
 * Witness visibility (the sampler reads these two counters raw):
 * CTR_ctBUIBeginTimeouts counts skipped opens; CTR_iBUIBegin-
 * MaxWaitMs is the longest open that eventually succeeded (a
 * timeout books the full budget). Both ride every W31 line as
 * fbtimo=/fbmaxwait=. Expected hardware signatures (patch 41
 * section 3): fix holds under distress -> fbtimo climbs while
 * engframes keep advancing and HK_TOUCHKB keeps stamping;
 * distress deeper than the wait -> the park relocates to the
 * engine's own begin (last stamps BEGINFRAME / FRAME_BEGIN
 * family), a different bug, distinguishable at a glance. */
/* (The two counters -- CTR_ctBUIBeginTimeouts /
 * CTR_iBUIBeginMaxWaitMs -- are defined in ungated engine
 * territory near CTR_BeginFrame above: the witness sampler
 * reads them for every W31 line, and the fix must hold in a
 * witness-off build too.) */
#define CTR_BUI_BEGIN_BUDGET_MS 8
static BOOL CTR_BeginFrameForBottomUI( void)
{
  if( CTR_bInFrame) return TRUE;
  const u64 tmStart = osGetTime();
  for(;;) {
    CTR_OpenFrameFlags( TRUE, C3D_FRAME_NONBLOCK,
                        CTR_F4PATH_BOTTOMUI);
    if( CTR_bInFrame) break;
    const u64 tmWait = osGetTime() - tmStart;
    if( tmWait >= CTR_BUI_BEGIN_BUDGET_MS) {
      CTR_ctBUIBeginTimeouts++;
      if( CTR_iBUIBeginMaxWaitMs < CTR_BUI_BEGIN_BUDGET_MS) {
        CTR_iBUIBeginMaxWaitMs = CTR_BUI_BEGIN_BUDGET_MS;
      }
      // Read these counters in the existing PHASE2 heartbeat. Don't
      // add a filesystem flush to a frame that already missed budget.
      return FALSE;
    }
    svcSleepThread( 500000LL);   // 0.5 ms between polls
  }
  const u64 tmWait = osGetTime() - tmStart;
  if( tmWait>0 && (INDEX)tmWait > CTR_iBUIBeginMaxWaitMs) {
    CTR_iBUIBeginMaxWaitMs = (INDEX)tmWait;
  }
  return TRUE;
}

// Draw only the top this frame. Citro3D transfers/swaps a screen only
// when its output render target was used; leaving the bottom target
// unmarked leaves the current bottom LCD framebuffer untouched.
bool CTR_BottomRetainStatus(unsigned uEpoch)
{
  if( !CTR_bC3DInit || CTR_pTargetBottom==NULL || CTR_pBUIVtx==NULL
      || CTR_bBUIOpen || uEpoch!=CTR_BottomPaintEpoch()) return false;
  // Same bounded opener and top-target restore as a full UI pass.
  if( !CTR_bInFrame && !CTR_BeginFrameForBottomUI()) return true;
  if( uEpoch!=CTR_BottomPaintEpoch()) return false;
  C3D_FrameDrawOn( CTR_pTarget);
  return true;
}

void CTR_BottomUIBegin( void)
{
  if( CTR_bBUIOpen) return;
  if( !CTR_bC3DInit || CTR_pTargetBottom==NULL || CTR_pBUIVtx==NULL) return;
  if( !CTR_bInFrame) CTR_BeginFrameForBottomUI();
  if( !CTR_bInFrame) return;
  CTR_ctBUIVtx = 0;
  CTR_ctBUISolid = 0;
  CTR_bBUITextPhase = FALSE;
  CTR_bBuiSmooth=false;
  CTR_bBUIOpen = TRUE;
}

void CTR_BottomUIQuad( FLOAT fX0, FLOAT fY0, FLOAT fX1, FLOAT fY1,
                       FLOAT fR, FLOAT fG, FLOAT fB, FLOAT fA)
{
  if( !CTR_bBUIOpen || CTR_bBUITextPhase) return;   // quads precede text
  CTR_BUI_EmitQuad( fX0, fY0, fX1, fY1,  0, 0, 0, 0,  fR, fG, fB, fA);
}

void CTR_BottomUIUseSmooth(void)
{
  if(CTR_bBUIOpen && !CTR_bBUITextPhase) CTR_bBuiSmooth=CTR_bSmoothReady;
}
static INDEX CTR_SmoothIndex(char c)
{
  if(c>='A' && c<='Z') return c-'A';
  return c=='-' ? 26 : 27;
}
FLOAT CTR_BottomUITextWidth(const char* text, FLOAT scale)
{
  if(!CTR_bBuiSmooth) return (strlen(text)*4.0f)*scale;
  const FLOAT s=scale/3.0f;
  unsigned w=0;
  for(; *text; ++text) w+=CTR_aSmoothAdvance[CTR_SmoothIndex(*text)]+45;
  return (FLOAT)w*(s/64.0f);
}
static void CTR_BottomSmoothText(const char* text,FLOAT x,FLOAT y,FLOAT scale)
{
  const FLOAT s=scale/3.0f;
  for(; *text; ++text) {
    const INDEX i=CTR_SmoothIndex(*text);
    if(i<27) {
      const FLOAT tx=(FLOAT)(i%7*18), ty=(FLOAT)(i/7*24);
      CTR_BUI_EmitQuad(x-s,y-(2.0f*s),x+17.0f*s,y+22.0f*s,
                       tx/128.0f,ty/128.0f,(tx+18.0f)/128.0f,(ty+24.0f)/128.0f,
                       1,1,1,1);
    }
    x+=(CTR_aSmoothAdvance[i]+45)*(s/64.0f);
  }
}
void CTR_BottomUIText( const char *strText, FLOAT fX, FLOAT fY, FLOAT fScale)
{
  if( !CTR_bBUIOpen || (!CTR_bFontReady && !CTR_bBuiSmooth) || strText==NULL) return;
  if( !CTR_bBUITextPhase) {
    CTR_bBUITextPhase = TRUE;
    CTR_ctBUISolid = CTR_ctBUIVtx;   // solid range ends here
  }
  if(CTR_bBuiSmooth) CTR_BottomSmoothText(strText,fX,fY,fScale);
  else CTR_BUI_EmitText( strText, fX, fY, fScale);
}

bool CTR_BottomUIEnd(unsigned *puPaintEpoch)
{
  if( !CTR_bBUIOpen) return false;
  CTR_bBUIOpen = FALSE;
  if( !CTR_bBUITextPhase) CTR_ctBUISolid = CTR_ctBUIVtx;
  const INDEX ctSolidVtx = CTR_ctBUISolid;
  const INDEX ctTextVtx  = CTR_ctBUIVtx - ctSolidVtx;
  CTR_BuiCensus( "bui", ctSolidVtx, ctTextVtx);
  GSPGPU_FlushDataCache( CTR_pBUIVtx, (size_t)CTR_ctBUIVtx * sizeof(CTRBUIVtx));

  // draw on the bottom target, inside the shared frame (bar discipline)
  const bool bPainted=C3D_FrameDrawOn( CTR_pTargetBottom);
  if( bPainted) *puPaintEpoch=CTR_BottomInvalidate();
  C3D_RenderTargetClear( CTR_pTargetBottom, C3D_CLEAR_ALL, 0x000000FFUL, 0);
  CTR_GxSubmit( 1, CTR_GXSUB_DRAW);

  CTR_InvalidateDrawState(); // bottom overlay writes effect and TEV0
  C3D_CullFace( GPU_CULL_NONE);
  C3D_DepthTest( false, GPU_ALWAYS,
                 (GPU_WRITEMASK)(GPU_WRITE_RED|GPU_WRITE_GREEN|GPU_WRITE_BLUE|GPU_WRITE_ALPHA));
  C3D_AlphaTest( false, GPU_ALWAYS, 0);
  C3D_Mtx mtxIdent;
  for( INDEX i=0; i<4; i++) {
    mtxIdent.r[i].x = (i==0) ? 1.0f : 0.0f;
    mtxIdent.r[i].y = (i==1) ? 1.0f : 0.0f;
    mtxIdent.r[i].z = (i==2) ? 1.0f : 0.0f;
    mtxIdent.r[i].w = (i==3) ? 1.0f : 0.0f;
  }
  C3D_FVUnifMtx4x4( GPU_VERTEX_SHADER, CTR_iLocMVP, &mtxIdent);
  C3D_FVUnifMtx4x4( GPU_VERTEX_SHADER, CTR_iLocTexMtx, &mtxIdent);
  C3D_BufInfo *pBuf = C3D_GetBufInfo();
  BufInfo_Init( pBuf);
  BufInfo_Add( pBuf, CTR_pBUIVtx, sizeof(CTRBUIVtx), 3, 0x210);

  C3D_TexEnv env;
  // solid range: vertex colour only
  C3D_AlphaBlend( GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
  C3D_TexEnvInit( &env);
  C3D_TexEnvSrc( &env, C3D_Both, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
  C3D_TexEnvFunc( &env, C3D_Both, GPU_REPLACE);
  C3D_SetTexEnv( 0, &env);
  if( ctSolidVtx>0) {
    C3D_DrawArrays( GPU_TRIANGLES, 0, ctSolidVtx);
    CTR_GxBookDraw(); CTR_GxSubmit( 1, CTR_GXSUB_DRAW);
  }
  // glyph range: font atlas modulated by vertex colour (white)
  if( ctTextVtx>0) {
    C3D_AlphaBlend( GPU_BLEND_ADD, GPU_BLEND_ADD,
                    GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
                    GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
    if(!CTR_bBuiSmooth) CTR_FontGuard( "bui");
    C3D_TexBind(0,CTR_bBuiSmooth ? &CTR_texSmooth : &CTR_texFont);
    C3D_TexEnvInit( &env);
    C3D_TexEnvSrc( &env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc( &env, C3D_Both, GPU_MODULATE);
    C3D_SetTexEnv( 0, &env);
    C3D_DrawArrays( GPU_TRIANGLES, ctSolidVtx, ctTextVtx);
    CTR_GxBookDraw(); CTR_GxSubmit( 1, CTR_GXSUB_DRAW);
  }

  // MANDATORY restore: the rest of this frame belongs to the top screen.
  C3D_FrameDrawOn( CTR_pTarget);
  return bPainted;
}

// SAM3DS B21 (patch 28): one transition checkpoint (see Gfx_CTR.h).
// The fraction is a checkpoint count -- stage iStage of iStages
// boot stages -- drawn with the same panel as the load bar. When
// no frame is open (the boot checkpoints have no rendering loop),
// the panel is presented in a frame of its own; the presented
// frame then stays on the bottom screen until the next stage (or
// the game's first frame) replaces it, which is exactly the
// feedback the select -> game stretch was missing.
void CTR_DrawBottomTransition( const char *strStage, INDEX iStage, INDEX iStages)
{
  if( !CTR_bC3DInit || CTR_pTargetBottom==NULL || CTR_pBUIVtx==NULL) return;
  const BOOL bWasInFrame = CTR_bInFrame;
  const FLOAT fFrac = (iStages>0)
    ? Clamp( (FLOAT)iStage/(FLOAT)iStages, 0.0f, 1.0f) : -1.0f;
  CTR_DrawBottomLoading( strStage, fFrac, -1, -1);
  if( !bWasInFrame && CTR_bInFrame) CTR_EndFrame();
}

/* ---- hardware clears (CDrawPort CTR arms) ---------------------------- */
void CTR_ClearColor( COLOR col)
{
  if( CTR_pTarget==NULL) return;
  // a clear can arrive just after SwapBuffers (its tail Fill) -- that
  // paints the NEXT frame's buffer in GL terms, so open the frame first
  if( !CTR_bInFrame) CTR_BeginFrame();
  if( !CTR_bInFrame) return;
  CTR_GxBudgetCheck( "clearcolor");
  if( !CTR_bInFrame) return;
  UBYTE ubR, ubG, ubB;
  ColorToRGB( col, ubR, ubG, ubB);
  const UBYTE ubA = (UBYTE)((col&CT_AMASK)>>CT_ASHIFT);
  // citro3d clear colour word is R<<24 | G<<16 | B<<8 | A.
  const ULONG ulClear = (ULONG(ubR)<<24) | (ULONG(ubG)<<16) | (ULONG(ubB)<<8) | ULONG(ubA);
  C3D_RenderTargetClear( CTR_pTarget, C3D_CLEAR_COLOR, ulClear, 0);
  CTR_GxSubmit( 1, CTR_GXSUB_DRAW);
}

void CTR_ClearDepth( FLOAT fDepth)
{
  if( CTR_pTarget==NULL) return;
  if( !CTR_bInFrame) CTR_BeginFrame();
  if( !CTR_bInFrame) return;
  CTR_GxBudgetCheck( "cleardepth");
  if( !CTR_bInFrame) return;
  // GL depth 1.0 (far) -> HW 0; GL 0.0 (near) -> HW 0xFFFFFF.
  const ULONG ulDepth = (ULONG)((1.0f - Clamp( fDepth, 0.0f, 1.0f)) * 16777215.0f);
  C3D_RenderTargetClear( CTR_pTarget, C3D_CLEAR_DEPTH, 0, ulDepth);
  CTR_GxSubmit( 1, CTR_GXSUB_DRAW);
}

/* ---- driver entry points --------------------------------------------- */
BOOL CGfxLibrary::InitDriver_CTR(void)
{
  if( CTR_bC3DInit) return TRUE;

  // SDL's n3ds video backend already ran gfxInitDefault(); if citro3d
  // cannot init on top of that, take ownership of GFX ourselves.
  // Build 18 (patch 24): command buffer raised 0x40000 -> 0x100000
  // bytes (256K words) as HEADROOM ONLY -- it moves the
  // GPUCMD_AddInternal cliff ~4x for 768 KB of linear heap, but the
  // actual fix is the CTR_GxBudgetCheck high-water FrameSplit above:
  // any fixed size loses to a big enough un-split burst.
  if( !C3D_Init( 0x100000)) {
    gfxInitDefault();
    CTR_bOwnsGfx = TRUE;
    if( !C3D_Init( 0x100000)) {
      CPrintF( TRANS("SAM3DS CTR: C3D_Init failed!\n"));
      return FALSE;
    }
  }

  // top-screen target: citro3d takes (height, width) -- the framebuffer
  // is physically 240x400 and the display transfer rotates it out.
  CTR_pTarget = C3D_RenderTargetCreate( 240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
  if( CTR_pTarget==NULL) {
    CPrintF( TRANS("SAM3DS CTR: C3D_RenderTargetCreate failed!\n"));
    C3D_Fini();
    return FALSE;
  }
  C3D_RenderTargetSetOutput( CTR_pTarget, GFX_TOP, GFX_LEFT, CTR_DISPLAY_TRANSFER_FLAGS);

  // Build 19 lane BAR: bottom-screen target (240 wide x 320 tall in
  // citro3d's (height, width) order, same as the top target). Cost:
  // 240*320*4 colour + 240*320*4 depth24/stencil8 = 614,400 bytes
  // (~600 KiB) of VRAM/linear heap. NON-fatal if it fails: the bar is
  // disabled and the top screen is unaffected.
  CTR_pTargetBottom = C3D_RenderTargetCreate( 240, 320, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
  if( CTR_pTargetBottom!=NULL) {
    C3D_RenderTargetSetOutput( CTR_pTargetBottom, GFX_BOTTOM, GFX_LEFT, CTR_DISPLAY_TRANSFER_FLAGS);
  } else {
    CPrintF( TRANS("SAM3DS B21 BAR: bottom render target creation failed -- loading bar disabled\n"));
  }

  // the one vertex shader
  CTR_pDvlb = DVLB_ParseFile( (u32*)sam_vshader_shbin, sam_vshader_shbin_size);
  if( CTR_pDvlb==NULL) {
    CPrintF( TRANS("SAM3DS CTR: DVLB_ParseFile failed!\n"));
    C3D_RenderTargetDelete( CTR_pTarget); CTR_pTarget = NULL;
    C3D_Fini();
    return FALSE;
  }
  shaderProgramInit( &CTR_ShaderProg);
  shaderProgramSetVsh( &CTR_ShaderProg, &CTR_pDvlb->DVLE[0]);
  C3D_BindProgram( &CTR_ShaderProg);
  CTR_iLocMVP    = shaderInstanceGetUniformLocation( CTR_ShaderProg.vertexShader, "mvp");
  CTR_iLocTexMtx = shaderInstanceGetUniformLocation( CTR_ShaderProg.vertexShader, "texmtx");
  if( CTR_iLocMVP<0 || CTR_iLocTexMtx<0) {
    CPrintF( TRANS("SAM3DS CTR: shader uniform lookup failed (mvp=%d texmtx=%d)!\n"),
             CTR_iLocMVP, CTR_iLocTexMtx);
    return FALSE;
  }

  // vertex attribute layout (must match sam_vshader.v.pica + staging):
  //   v0 = position float3, v1 = texcoord float4, v2 = colour float4
  C3D_AttrInfo *pAttrInfo = C3D_GetAttrInfo();
  AttrInfo_Init( pAttrInfo);
  AttrInfo_AddLoader( pAttrInfo, 0, GPU_FLOAT, 3);
  AttrInfo_AddLoader( pAttrInfo, 1, GPU_FLOAT, 4);
  AttrInfo_AddLoader( pAttrInfo, 2, GPU_FLOAT, 4);

  // TEV stages 1..5: passthrough. Stage 0 is programmed per draw.
  for( INDEX iStage=1; iStage<6; iStage++) {
    C3D_TexEnv env;
    C3D_TexEnvInit( &env);
    C3D_TexEnvSrc( &env, C3D_Both, GPU_PREVIOUS, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc( &env, C3D_Both, GPU_REPLACE);
    C3D_SetTexEnv( iStage, &env);
  }

  // capability report (mirrors what InitContext_OGL publishes)
  gl_ctTextureUnits     = 1;   // single-texture path for Build 3 (design doc)
  gl_ctRealTextureUnits = 1;
  gl_pixMaxTextureDimension = 2048;
  gl_iMaxTextureAnisotropy  = 1;
  gl_fMaxTextureLODBias     = 0.0f;
  gl_iMaxTessellationLevel  = 0;
  gl_iCurrentDepth = 24;
  if( gl_gaAPI[GAT_CTR].ga_ctAdapters>0) {
    CDisplayAdapter &da = gl_gaAPI[GAT_CTR].ga_adaAdapter[0];
    da.da_strVendor   = "Nintendo";
    da.da_strRenderer = "PICA200 (citro3d)";
    da.da_strVersion  = "GAT_CTR 1";
  }

  // reset wrapper state to the same defaults InitContext_OGL establishes
  for( INDEX iUnit=0; iUnit<GFX_MAXTEXUNITS; iUnit++) {
    GFX_abTexture[iUnit] = FALSE;
    GFX_iTexModulation[iUnit] = 1;
  }
  GFX_iActiveTexUnit = 0;
  GFX_abTexture[0]   = TRUE;
  GFX_bDithering     = TRUE;
  GFX_bBlending      = FALSE;
  GFX_bDepthTest     = FALSE;
  GFX_bAlphaTest     = FALSE;
  GFX_bClipPlane     = FALSE;
  GFX_eCullFace      = GFX_NONE;
  GFX_bFrontFace     = TRUE;   // CCW
  GFX_bDepthWrite    = FALSE;
  GFX_eDepthFunc     = GFX_LESS_EQUAL;
  GFX_eBlendSrc      = GFX_ONE;
  GFX_eBlendDst      = GFX_ONE;
  GFX_fMinDepthRange = 0.0f;
  GFX_fMaxDepthRange = 1.0f;
  GFX_bColorArray    = FALSE;
  GFX_bTruform       = FALSE;
  GFX_bClipping      = TRUE;
  GFX_bViewMatrix    = TRUE;
  GFX_fLastL = GFX_fLastR = GFX_fLastT = GFX_fLastB = GFX_fLastN = GFX_fLastF = 0;
  // patch 16 (Build 10): the wrapper backend's own matrix defaults --
  // per-unit texture matrices to IDENTITY (GL's default; the engine
  // only ever sets one for terrain). Through Build 9 they stayed at
  // their static zero value and degenerated every textured draw's UVs
  // in the shader's projective divide (crash-analysis-build9.md).
  CTR_InitMatrixState();

  // Build 19 lane BAR: the bar's dedicated vertex buffer (one-time
  // linearAlloc, ~45 KB) + generated font atlas. Deliberately NOT the
  // wrapper's staging ring -- see the lane BAR block comment above
  // CTR_DrawBottomLoading for why that is load-bearing.
  // SAM3DS B44 (patch 51, item 4): staging ring first, at the
  // bottom of the linear heap, inside the GPU vertex window.
  { extern void CTR_StagePrealloc(void); CTR_StagePrealloc(); }
  if( CTR_pTargetBottom!=NULL) {
    CTR_pBUIVtx = (CTRBUIVtx*)linearAlloc( sizeof(CTRBUIVtx) * CTR_BUI_MAXVTX);
    if( CTR_pBUIVtx==NULL) {
      CPrintF( TRANS("SAM3DS B21 BAR: vertex buffer allocation failed -- loading bar disabled\n"));
    } else {
      CTR_BuildFontTexture();
      CTR_BuildSmooth();
    }
  }

  CTR_bC3DInit = TRUE;
  CTR_BottomInvalidate();
  if( CTR_pTargetBottom!=NULL && CTR_pBUIVtx!=NULL) {
    aptHook(&CTR_BottomPaintAptCookie, CTR_BottomPaintAptHook, NULL);
    CTR_bBottomPaintAptHook = true;
  }

  // SAM3DS B31 (patch 38): start the witness sampler. Driver init
  // precedes every world load, so the sampler spans loads,
  // cinematics and gameplay; EndDriver_CTR joins it. No-op in a
  // stripped build (Witness_CTR.h).
  Sam3DSWitnessInit();
  // Build 19 (lane LOAD deferred seam): gfx-init LOADTIMER mark at
  // the end of successful CTR driver init (helper in Memory.cpp).
  {
    extern void Sam3DSLoadMark( const char *strStage );
    Sam3DSLoadMark("gfx-init");
  }
  /* SAM3DS B43 (patch 50, item 4): memory receipt -- which heap
   * split this run got (CIA 178 MB grant vs a .3dsx under the
   * host's mode). See build43/ppf-wedge-design.md section 6d. */
  {
    extern u32 __ctru_heap_size, __ctru_linear_heap_size;
    CPrintF( TRANS("SAM3DS B43 MEM heap=%uKB linear=%uKB linfree=%uKB vramfree=%uKB\n"),
             (unsigned)(__ctru_heap_size>>10),
             (unsigned)(__ctru_linear_heap_size>>10),
             (unsigned)(linearSpaceFree()>>10),
             (unsigned)(vramSpaceFree()>>10));
  }
  CPrintF( TRANS("\n* CTR context created: *-----------------------------------\n"));
  CPrintF( TRANS("  (Nintendo, PICA200 (citro3d), GAT_CTR 1)\n\n"));

  /* SAM3DS B38 (class 42 root fix): populate the texture settings
   * (TS) and recover whatever the zero-TS clamp already stripped.
   *
   * TS (Texture.cpp) is zero-initialised and is only ever written
   * by UpdateTextureSettings(), whose only callers are the
   * TexturesInfo console report and ReloadTextures(). The desktop
   * backends call ReloadTextures() from their mode-set tails
   * (Gfx_OpenGL.cpp / Gfx_Direct3D.cpp); the CTR mode path never
   * did, so TS.ts_pixNormSize / ts_pixAnimSize stayed 0 for the
   * whole session. RemoveOversizedMipmaps (Texture.cpp, run by
   * every texture Load_t) clamps against that 0: ClampTextureSize
   * loops while area>0, stripping EVERY non-TEX_CONSTANT texture
   * to its deepest mip (1x1, the average colour) at load. That is
   * the flat-faceted world: brushes upload as 1x1 average-colour
   * textures while TEX_CONSTANT fonts/logos/menu art (exempt via
   * the 4096x4096 constant area) render perfectly. Convicted by
   * the B38 CLAMPDUMP/VISCHK census runs (normsize=0 in every
   * clamp; world textures at-upload with firstmip 9-16, dims 1x1).
   *
   * The fix mirrors the desktop contract at the same point in
   * the flow: settings first, then Reload() exactly the stock
   * textures the bad clamp marked TEX_DISPOSED (Reload re-reads
   * each from its file and re-clamps with valid settings).
   * Textures loaded later in the session clamp correctly from
   * now on. (ReloadTextures() itself is not called here: it also
   * mutes sound, and _pSound may not exist yet at this lazy
   * first-viewport-lock init.) */
  {
    extern void UpdateTextureSettings(void);
    UpdateTextureSettings();
    INDEX ctRecovered = 0;
    if( _pTextureStock!=NULL) {
      FOREACHINDYNAMICCONTAINER( _pTextureStock->st_ctObjects, CTextureData, ittd)
      {
        CTextureData &td = *ittd;
        if( td.td_ulFlags&TEX_DISPOSED) {
          td.Reload();
          td.td_tpLocal.Clear();
          ctRecovered++;
        }
      }
    }
    CPrintF( TRANS("SAM3DS B38 TSFIX settings populated; %d stripped textures reloaded\n"),
             (int)ctRecovered);
  }
  return TRUE;
}

/* Build 19 class-44 fold-in: exit-kind flag (see Gfx_CTR.h).
 * All EXIT lines below go through CPrintF, whose console path
 * fflushes the log file on EVERY line (Engine/Base/Console.cpp,
 * CConsole::PutString) -- flushed at print time by construction,
 * which is what an exit witness needs. */
static BOOL CTR_bExitParked = FALSE;
void CTR_SetExitParked( BOOL bParked) { CTR_bExitParked = bParked; }
BOOL CTR_ExitParked(void) { return CTR_bExitParked; }

void CGfxLibrary::EndDriver_CTR(void)
{
  if( !CTR_bC3DInit) return;
  CTR_BottomInvalidate();
  if( CTR_bBottomPaintAptHook) {
    aptUnhook(&CTR_BottomPaintAptCookie);
    CTR_bBottomPaintAptHook = false;
  }

  // SAM3DS B31 (patch 38): stop the witness sampler FIRST, on both
  // exit paths -- joining it is always safe (it touches no GPU
  // state), and on the voluntary path its W31END line + fclose are
  // the witness's own clean close.
  Sam3DSWitnessShutdown();
  if( CTR_bExitParked) {
    /* PARKED exit (HOME/APT): GSP event delivery is starved by
     * the exit itself, so every library teardown wait below is
     * unbounded (audit-class44.md section 0: RenderTargetDelete
     * and C3D_Fini both end in gxCmdQueueWait(-1); gfxExit waits
     * on VBlank0). Skip S1-S3 whole, one flushed line per skip;
     * free only CPU-side state; the process exit reclaims the
     * GPU state. */
    CPrintF( TRANS("SAM3DS B21 EXIT: parked teardown -- skipping GPU library waits (class 44)\n"));
    CPrintF( TRANS("SAM3DS B21 EXIT: SKIPPED CTR_EndFrame (parked)\n"));
    CTR_ShutdownBackendCPUSide();   // staging ring + texture structs only, no C3D_TexDelete
    if( CTR_pTarget!=NULL) {
      CPrintF( TRANS("SAM3DS B21 EXIT: SKIPPED C3D_RenderTargetDelete top (parked)\n"));
      CTR_pTarget = NULL;
    }
    if( CTR_pTargetBottom!=NULL) {
      CPrintF( TRANS("SAM3DS B21 EXIT: SKIPPED C3D_RenderTargetDelete bottom (parked)\n"));
      CTR_pTargetBottom = NULL;
    }
    CTR_bSmoothReady=false; // parked: process owns cleanup, no GPU wait
    if( CTR_bFontReady) {
      CPrintF( TRANS("SAM3DS B21 EXIT: SKIPPED C3D_TexDelete font (parked)\n"));
      CTR_bFontReady = FALSE;
    }
    if( CTR_pBUIVtx!=NULL) {
      linearFree( CTR_pBUIVtx);
      CTR_pBUIVtx = NULL;
    }
    if( CTR_pDvlb!=NULL) {
      DVLB_Free( CTR_pDvlb);
      CTR_pDvlb = NULL;
    }
    CPrintF( TRANS("SAM3DS B21 EXIT: SKIPPED C3D_Fini (parked)\n"));
    CTR_bC3DInit = FALSE;
    if( CTR_bOwnsGfx) {
      CPrintF( TRANS("SAM3DS B21 EXIT: SKIPPED gfxExit (parked)\n"));
      CTR_bOwnsGfx = FALSE;
    }
    CPrintF( TRANS("SAM3DS B21 EXIT: parked teardown done\n"));
    return;
  }
  /* UNPARKED (voluntary) exit: full teardown, bracketed with
   * flushed lines so a hang at any step names that step. */
  CPrintF( TRANS("SAM3DS B21 EXIT: teardown begin (voluntary)\n"));
  CTR_EndFrame();
  CTR_ShutdownBackend();   // free textures + staging ring while C3D lives
  if( CTR_pTarget!=NULL) {
    C3D_RenderTargetDelete( CTR_pTarget);
    CTR_pTarget = NULL;
  }
  // Build 19 lane BAR: bottom target + bar resources, beside the top's.
  if( CTR_pTargetBottom!=NULL) {
    C3D_RenderTargetDelete( CTR_pTargetBottom);
    CTR_pTargetBottom = NULL;
  }
  if(CTR_bSmoothReady) {
    C3D_TexDelete(&CTR_texSmooth);
    CTR_bSmoothReady=false;
  }
  if( CTR_bFontReady) {
    C3D_TexDelete( &CTR_texFont);
    CTR_bFontReady = FALSE;
  }
  if( CTR_pBUIVtx!=NULL) {
    linearFree( CTR_pBUIVtx);
    CTR_pBUIVtx = NULL;
  }
  if( CTR_pDvlb!=NULL) {
    DVLB_Free( CTR_pDvlb);
    CTR_pDvlb = NULL;
  }
  C3D_Fini();
  CTR_bC3DInit = FALSE;
  if( CTR_bOwnsGfx) {
    gfxExit();
    CTR_bOwnsGfx = FALSE;
  }
  CPrintF( TRANS("SAM3DS B21 EXIT: teardown done\n"));
}

// prepare current viewport for rendering thru CTR (mirrors
// SetCurrentViewport_OGL's structure)
BOOL CGfxLibrary::SetCurrentViewport_CTR( CViewPort *pvp)
{
  // if must init entire backend
  if( gl_ulFlags & GLF_INITONNEXTWINDOW)
  {
    gl_ulFlags &= ~GLF_INITONNEXTWINDOW;
    // reopen window
    pvp->CloseCanvas();
    pvp->OpenCanvas();
    // init now
    gl_pvpActive = pvp; // remember as current viewport (before init)
    if( !InitDriver_CTR()) return FALSE;
    gl_ulFlags |= GLF_HASACCELERATION;
    pvp->vp_ctDisplayChanges = gl_ctDriverChanges;
    // SAM3DS B41 (patch 48): bracket the session's first begin --
    // the exact call B40 never returned from, previously with no
    // stamp or print on either side of it.
    Sam3DSWitnessStamp( SAM3DS_WP_INIT_VIEWPORT);
    CPrintF( TRANS("SAM3DS B41 INITSPAN driver up -- first CTR_BeginFrame next\n"));
    CTR_BeginFrame();
    CPrintF( TRANS("SAM3DS B41 INITSPAN first CTR_BeginFrame returned inframe=%d\n"),
             (int)CTR_bInFrame);
    return TRUE;
  }

  // if window was not set for this driver
  if( pvp->vp_ctDisplayChanges<gl_ctDriverChanges)
  {
    // reopen window
    pvp->CloseCanvas();
    pvp->OpenCanvas();
    pvp->vp_ctDisplayChanges = gl_ctDriverChanges;
  }

  // remember as current window and make sure a frame is open
  gl_pvpActive = pvp;
  CTR_BeginFrame();
  return TRUE;
}

/* SAM3DS B54: network multiplayer sockets.
 * Until 1.52.0 the only socInit in the port was the witness's UDP
 * client (SAM3DS_WITNESS_NET). With the witness compiled out, nothing
 * started soc:U, so every socket the NETWORK menus open (LAN browse,
 * join, host) failed. The soc:U context is 512 KB of heap, and heap is
 * tight at the menu, so it is started lazily, once, when the player
 * opens NETWORK (Menu.cpp StartNetworkMenu), never at boot, and only
 * when the witness client does not already own it. */
#if !(SAM3DS_WITNESS && SAM3DS_WITNESS_NET)
#include <malloc.h>   // memalign for the soc:U context buffer
static BOOL  Sam3DS_bNetSocTried = FALSE;
static BOOL  Sam3DS_bNetSocUp    = FALSE;
static u32  *Sam3DS_pNetSocBuf   = NULL;
static void Sam3DSNetSocExit(void)
{
  if( Sam3DS_bNetSocUp) { socExit(); Sam3DS_bNetSocUp = FALSE; }
}
void Sam3DSNetEnsureSockets(void)
{
  if( Sam3DS_bNetSocTried) return;
  Sam3DS_bNetSocTried = TRUE;
  u32 ulSize = 0x80000;
  Sam3DS_pNetSocBuf = (u32*)memalign( 0x1000, ulSize);
  if( Sam3DS_pNetSocBuf==NULL) {   // fall back to a smaller context
    ulSize = 0x40000;
    Sam3DS_pNetSocBuf = (u32*)memalign( 0x1000, ulSize);
  }
  if( Sam3DS_pNetSocBuf==NULL) {
    CPrintF( "SAM3DS B54 NET socInit skipped: no %lu KB for soc:U\n", (unsigned long)(ulSize/1024));
    return;
  }
  Result rc = socInit( Sam3DS_pNetSocBuf, ulSize);
  if( R_SUCCEEDED(rc)) {
    Sam3DS_bNetSocUp = TRUE;
    atexit( Sam3DSNetSocExit);
  } else {
    free( Sam3DS_pNetSocBuf);
    Sam3DS_pNetSocBuf = NULL;
  }
  CPrintF( "SAM3DS B54 NET socInit rc=%08lx size=%lu KB up=%d\n",
           (unsigned long)rc, (unsigned long)(ulSize/1024), (int)Sam3DS_bNetSocUp);
}
#else
void Sam3DSNetEnsureSockets(void) {}   // the witness client owns soc:U
#endif

#endif // PLATFORM_3DS
