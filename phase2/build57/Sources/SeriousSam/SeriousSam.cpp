/* Copyright (c) 2002-2012 Croteam Ltd. 
This program is free software; you can redistribute it and/or modify
it under the terms of version 2 of the GNU General Public License as published by
the Free Software Foundation


This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program; if not, write to the Free Software Foundation, Inc.,
51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA. */

#include "SeriousSam/StdH.h"
#include <Engine/Base/Memory.h>   // SAM3DS patch 22: Sam3DSPrintGuardCounts

// SAM3DS B19 (load-profiling audit): LOADTIMER helper, defined in
// Engine/Base/Memory.cpp beside Sam3DSStage; declared extern here
// to keep this lane inside its file domain.
extern void Sam3DSLoadMark( const char *strStage );

#ifdef PLATFORM_WIN32
#include <io.h>
#include <process.h>
#endif

#ifdef PLATFORM_PSVITA
#include <vitasdk.h>
#include <vitaGL.h>
extern "C" SceUInt32 sceUserMainThreadStackSize = 256 * 1024;
extern "C" unsigned int _pthread_stack_default_user = 256 * 1024;
extern "C" unsigned int _newlib_heap_size_user = 256 * 1024 * 1024;
#endif

#ifdef PLATFORM_3DS
#include <unistd.h>  // chdir()
#endif

#ifdef PLATFORM_3DS
#include <Engine/Base/SDL/BootMark3DS.h>  // patch 07: boot markers
#include <Engine/Base/Sam3DSBuild.h>      // SAM3DS B28: build-number source of truth
#ifdef PLATFORM_3DS
/* SAM3DS B44 (patch 51, item 1): THE HEAP SPLIT. libctru's
 * __system_allocateHeaps auto-splits the CIA's 178 MB grant as
 * 96 MiB app heap (its cap) + the rest linear. B43 on hardware:
 * heap=98304KB linear=73812KB, linear EXHAUSTED during the
 * Hatshepsut load (linfree 98 KB, 113 C3D_TexInit failures)
 * while the app heap's high-water was only ~31 MB (heap_hw).
 * Every texture, vertex ring and command buffer lives in linear;
 * the app heap does not. 64 MiB app heap (2x the measured peak)
 * leaves ~104 MB linear (+30 MB). Strong definition overrides
 * libctru's weak one; linear is then "the rest" automatically. */
extern "C" { unsigned int __ctru_heap_size = 64u*1024u*1024u; }
#endif
// Build 19 class-44 fold-in (programme-support/audit-class44.md
// section 1): exit-kind capture. aptMainLoop is libctru's C entry;
// CTR_SetExitParked / CTR_ExitParked live in Gfx_CTR.cpp (declared
// in Gfx_CTR.h, extern-declared here to keep this TU's include set
// unchanged -- the local-declaration pattern used across the port).
extern "C" bool aptMainLoop(void);
extern void CTR_SetExitParked( BOOL bParked);
extern BOOL CTR_ExitParked(void);
// SAM3DS B26 (patch 33): render sub-state trace (defined in
// Gfx_CTR.cpp, declared in Gfx_CTR.h; extern-declared here under
// the same local-declaration pattern). State ids mirror
// CTR_TRACE_* in Gfx_CTR.h: 1=TICK, 7=SWAP are the two states this
// TU brackets (the frontend's own ends of the frame).
extern void CTR_TracePush( INDEX iState);
extern void CTR_TracePop( INDEX iState);
#define SAM3DS_TRACE_TICK 1
#define SAM3DS_TRACE_SWAP 7
// SAM3DS B31 (patch 38): flood-witness stamps (defined in
// Gfx_CTR.cpp, declared in Engine/Graphics/Witness_CTR.h;
// extern-declared here under the same local-declaration pattern).
// Waypoint ids mirror SAM3DS_WP_* in Witness_CTR.h: the engine
// frame-loop layer (1..5) is this TU's to stamp.
extern void Sam3DSWitnessStamp( INDEX iWaypoint);
#define SAM3DS_WP_FRAME_BEGIN  1
#define SAM3DS_WP_RENDER_START 2
#define SAM3DS_WP_RENDER_END   3
#define SAM3DS_WP_SWAP_CALL    4
#define SAM3DS_WP_SWAP_RET     5
// SAM3DS B32 (patch 39): the caller-segment waypoints (13..16,
// Witness_CTR.h) -- SubMain's between-frames occupants, stamped
// below in SubMain. Build 31's park sat in this segment with no
// stamp inside it (verdict-build31 section 7).
#define SAM3DS_WP_LOOP_HEAD    13
#define SAM3DS_WP_PACING       14
#define SAM3DS_WP_PUMP_DONE    15
#define SAM3DS_WP_INPUT_DONE   16
// SAM3DS B33 (patch 40): the housekeeping waypoints (17..21,
// Witness_CTR.h) -- one per occupant of the PUMP_DONE ->
// INPUT_DONE stretch, stamped below in SubMain. Build 32's
// terminal park's last stamp was PUMP_DONE (verdict-build32
// section 2, episode 4); the pacer and the pump are cleared and
// this stretch is the indicted remainder.
#define SAM3DS_WP_HK_CURSOR    17
#define SAM3DS_WP_HK_ADDON     18
#define SAM3DS_WP_HK_INPUTSTATE 19
#define SAM3DS_WP_HK_MENUGATE  20
#define SAM3DS_WP_HK_TOUCHKB   21
// SAM3DS B41 (patch 48): the init-span waypoints (35..37,
// Witness_CTR.h) -- this TU stamps the two that live in Init();
// 35 (INIT_VIEWPORT) is stamped in Gfx_CTR.cpp.
#define SAM3DS_WP_INIT_POSTMODE 36
#define SAM3DS_WP_INIT_M3DONE   37
// SAM3DS B35 (patch 42): the in-tick falsifier bracket
// (intick-falsifier-spec sections 2.1/2.2). TK_ENT/TK_EXIT
// bracket the GameMainLoop CALL inside DoGame below -- the
// call, not the interior, so GameMainLoop's and MainLoop's
// interior early returns are covered by construction. The
// ledger itself is witness-owned (Gfx_CTR.cpp); the chain
// indices come from this TU's own Sam3DSChainState (defined
// below; declared here for DoGame's use).
extern void Sam3DSWitnessTickBegin( INDEX iChainAtEnt);
extern void Sam3DSWitnessTickEnd( INDEX iChainAtExit);
void Sam3DSChainState( INDEX *piChain, INDEX *piLastPAA);
#define SAM3DS_WP_TK_ENT       23
#define SAM3DS_WP_TK_EXIT      24
// Capture the exit kind NOW and thread it to EndDriver_CTR:
// aptMainLoop() false means APT has parked the process (HOME
// exit) and GSP delivery is starved, so the library teardown
// waits must be skipped there. The line is CPrintF, which the
// console path fflushes per line (Console.cpp PutString).
static void Sam3DSCaptureExitKind( const char *strSite)
{
  const BOOL bParked = aptMainLoop() ? FALSE : TRUE;
  CTR_SetExitParked( bParked);
  CPrintF( "SAM3DS B21 EXIT: kind=%s site=%s aptMainLoop=%d\n",
           bParked ? "parked" : "voluntary", strSite,
           bParked ? 0 : 1);
}
#endif

// !!! FIXME: rcg01082002 Do something with these.
#ifdef PLATFORM_UNIX
  #include <Engine/Base/SDL/SDLEvents.h>
  // SAM3DS: PLATFORM_3DS added to this exclusion — newlib has no <mntent.h>
  // (glibc mount-table API) and nothing in this file uses it. Compile-level
  // only; no startup logic touched (Lane 1 note for the startup lane).
  #if !defined(PLATFORM_MACOSX) && !defined(PLATFORM_FREEBSD) && !defined(PLATFORM_PSVITA) && !defined(PLATFORM_3DS)
    #include <mntent.h>
  #endif
#endif

#include <fcntl.h>
#include <sys/stat.h>
#include <Engine/CurrentVersion.h>
#include <GameMP/Game.h>
#define DECL_DLL
#ifdef FIRST_ENCOUNTER
#include <Entities/Global.h>
#else
#include <EntitiesMP/Global.h>
#endif
#include "resource.h"
#include "SplashScreen.h"
#include "MainWindow.h"
#ifdef PLATFORM_3DS
#include "GameSelect3DS.h"   // SAM3DS Build 20: combined-title game selector
#ifdef PLATFORM_3DS
#include "TouchKB3DS.h"      // SAM3DS TOUCHKB lane: touch keyboard/mouse overlay
#endif
#endif
#include "GLSettings.h"
#include "SeriousSam/LevelInfo.h"
#include "LCDDrawing.h"
#include "CmdLine.h"
#include "Credits.h"


CGame *_pGame = NULL;

// application state variables
BOOL _bRunning = TRUE;
BOOL _bQuitScreen = TRUE;
BOOL bMenuActive = FALSE;
BOOL bMenuRendering = FALSE;

extern BOOL _bDefiningKey;
static BOOL _bReconsiderInput = FALSE;

PIX  _pixDesktopWidth = 0;    // desktop width when started (for some tests)

static INDEX sam_iMaxFPSActive   = 500;
static INDEX sam_iMaxFPSInactive = 10;
static INDEX sam_bPauseOnMinimize = TRUE; // auto-pause when window has been minimized
INDEX sam_bWideScreen = FALSE;
FLOAT sam_fPlayerOffset = 0.0f;

// display mode settings
INDEX sam_bFullScreenActive = TRUE;
#ifdef PLATFORM_3DS
INDEX sam_iScreenSizeI = 400;  // n3ds top screen width
INDEX sam_iScreenSizeJ = 240;  // n3ds top screen height
#else
INDEX sam_iScreenSizeI = 640;  // current size of the window
INDEX sam_iScreenSizeJ = 480;  // current size of the window
#endif
INDEX sam_iDisplayDepth  = 0;  // 0==default, 1==16bit, 2==32bit
INDEX sam_iDisplayAdapter = 0;
#ifdef PLATFORM_3DS
// SAM3DS B24 (patch 31, class 42 discriminator): texture LOD A/B
// arm. 0 = shipped behaviour (full mip chain); 1 = every texture's
// sampler clamped to level 0 (the JK clamp pattern -- sampler state
// on the existing texture, no re-upload). Read by the CTR wrapper
// at upload and applied live to all allocated textures when it
// changes (checked at bind). Settable from the console:
//   sam_iTexMaxLevel0=1;
INDEX sam_iTexMaxLevel0 = 0;
#endif
#ifdef PLATFORM_3DS
INDEX sam_iGfxAPI = -1;        // -1==GAT_NONE (null GFX backend; SDL n3ds has no OpenGL)
#else
INDEX sam_iGfxAPI = 0;         // 0==OpenGL
#endif
INDEX sam_bFirstStarted = TRUE;
FLOAT sam_tmDisplayModeReport = 5.0f;
INDEX sam_bShowAllLevels = FALSE;
INDEX sam_bMentalActivated = FALSE;

// network settings
CTString sam_strNetworkSettings = "";
// command line
CTString sam_strCommandLine = "";

// 0...app started for the first time
// 1...all ok
// 2...automatic fallback
static INDEX _iDisplayModeChangeFlag = 0;
static TIME _tmDisplayModeChanged = 100.0f; // when display mode was last changed

// rendering preferences for automatic settings
INDEX sam_iVideoSetup = 1;  // 0==speed, 1==normal, 2==quality, 3==custom
// automatic adjustment of audio quality
BOOL sam_bAutoAdjustAudio = TRUE;

#ifdef PLATFORM_3DS
INDEX sam_bAutoPlayDemos = FALSE;  // patch 08/F4: a safe boot never depends on the user-placed ini
#else
INDEX sam_bAutoPlayDemos = TRUE;
#endif
static INDEX _bInAutoPlayLoop = TRUE;

// menu calling
INDEX sam_bMenuSave     = FALSE;
INDEX sam_bMenuLoad     = FALSE;
INDEX sam_bMenuControls = FALSE;
INDEX sam_bMenuHiScore  = FALSE;
INDEX sam_bToggleConsole = FALSE;
INDEX sam_iStartCredits = FALSE;

// for mod re-loading
CTFileName _fnmModToLoad = CTString("");
CTString _strModServerJoin = CTString("");
CTString _strURLToVisit = CTString("");


// state variables fo addon execution
// 0 - nothing
// 1 - start (invoke console)
// 2 - console invoked, waiting for one redraw
INDEX _iAddonExecState = 0;
CTFileName _fnmAddonToExec = CTString("");

// logo textures
static CTextureObject  _toLogoCT;
static CTextureObject  _toLogoODI;
static CTextureObject  _toLogoEAX;
CTextureObject *_ptoLogoCT  = NULL;
CTextureObject *_ptoLogoODI = NULL;
CTextureObject *_ptoLogoEAX = NULL;

/* SAM3DS Build 20 (patch 27): in the combined title these globals are
 * runtime values. The combined build compiles this TU with
 * FIRST_ENCOUNTER defined (per-target), so the TFE values below are
 * the defaults; the game selector in Init() overwrites the
 * game-specific ones (sam_strGameName, sam_strFirstLevel,
 * sam_strIntroLevel, sam_strTechTestLevel) when the Second Encounter
 * is chosen. Legacy single-game builds keep their compile-time values
 * exactly as before. The boundary audit (combined-design.md section
 * 7) proved these globals are the only flavour state the executable
 * itself owns. */
#ifdef FIRST_ENCOUNTER  // First Encounter
CTString sam_strVersion = "1.10";
CTString sam_strModName = TRANS("-   O P E N   S O U R C E   -");
#if _SE_DEMO
  CTString sam_strFirstLevel = "Levels\\KarnakDemo.wld";
#else
  CTString sam_strFirstLevel = "Levels\\01_Hatshepsut.wld";
#endif
CTString sam_strIntroLevel = "Levels\\Intro.wld";
CTString sam_strGameName = "serioussamfe";

CTString sam_strTechTestLevel = "Levels\\TechTest.wld";
CTString sam_strTrainingLevel = "Levels\\KarnakDemo.wld";
#else    // Second Encounter
CTString sam_strVersion = "1.10";
CTString sam_strModName = TRANS("-   O P E N   S O U R C E   -");

CTString sam_strFirstLevel = "Levels\\LevelsMP\\1_0_InTheLastEpisode.wld";
CTString sam_strIntroLevel = "Levels\\LevelsMP\\Intro.wld";
CTString sam_strGameName = "serioussamse";

CTString sam_strTechTestLevel = "Levels\\LevelsMP\\Technology\\TechTest.wld";
CTString sam_strTrainingLevel = "Levels\\KarnakDemo.wld";
#endif

ENGINE_API extern INDEX snd_iFormat;

// main window canvas
CDrawPort *pdp;
CDrawPort *pdpNormal;
CDrawPort *pdpWideScreen;
CViewPort *pvpViewPort;
HINSTANCE _hInstance;


static void PlayDemo(void* pArgs)
{
  CTString strDemoFilename = *NEXTARGUMENT(CTString*);
  _gmMenuGameMode = GM_DEMO;
  CTFileName fnDemo = "demos\\" + strDemoFilename + ".dem";
  extern BOOL LSLoadDemo(const CTFileName &fnm);
  LSLoadDemo(fnDemo);
}

#ifdef PLATFORM_3DS
/* SAM3DS B55 (patch 61): make the original Options menus work.
 *
 * 1) Video Options > PREFERENCES (Speed / Normal / Quality / Custom)
 *    sets sam_iVideoSetup, and stock ApplyGLSettings() then runs the
 *    matching Scripts/GLSettings preset for the detected card. On this
 *    port no GLSettings entry matches the citro3d renderer (B45 log:
 *    "No matching preferences found! Automatic adjustment disabled!"),
 *    so PREFERENCES changed nothing. Sam3DSApplyVideoPreset() is the
 *    3DS stand-in, called right after every ApplyGLSettings() with the
 *    same rule: a preset is applied when it is new or forced, and kept
 *    (with any RENDERING / ADVANCED OPTIONS tweaks on top) otherwise.
 *    Custom never touches anything.
 *
 * 2) Builds 46-55 forced their lighter values at every boot, after the
 *    persistent symbols load, so whatever the player set in RENDERING
 *    OPTIONS or ADVANCED OPTIONS was undone at the next boot. Those
 *    values are now the Normal preset: applied once (first boot of
 *    1.55.0, sam3ds_iVideoPreset still -1) and whenever the player
 *    picks Normal again.
 *
 * 3) Stock saves the persistent symbols only on a clean quit; closing
 *    from the HOME menu skips it. Sam3DSStoreSettings() writes the file
 *    when an Options page applies (Menu.cpp) and after a preset. */
INDEX sam3ds_iVideoPreset = -1;   // persistent: last preset applied

void Sam3DSStoreSettings(const char *strWhy)
{
  try {
    _pShell->StorePersistentSymbols(CTString("Scripts\\PersistentSymbols.ini"));
    CPrintF("SAM3DS B55 SETTINGS saved (%s)\n", strWhy);
  } catch (char *strError) {
    CPrintF("SAM3DS B55 SETTINGS save failed (%s): %s\n", strWhy, strError);
  }
}

static void Sam3DSApplyVideoPreset(BOOL bForce)
{
  const INDEX iSetup = Clamp(sam_iVideoSetup, (INDEX)0, (INDEX)3);
  static const char *astrName[] = { "speed", "normal", "quality", "custom" };
  /* SAM3DS B57 (patch 63): how far busy fights may lower model detail
   * (Render.cpp, Sam3DSAdaptLOD). Set on every call, applied or kept,
   * so it follows the preset the player has. Custom keeps Normal's. */
  {
    extern FLOAT sam3ds_fAdaptiveLODMax;
    static const FLOAT afLODMax[] = { 2.0f, 1.5f, 0.0f, 1.5f };
    sam3ds_fAdaptiveLODMax = afLODMax[iSetup];
    CPrintF("SAM3DS B57 MODELDETAIL busy-fight cap=%.1f (%s)\n",
            (double)sam3ds_fAdaptiveLODMax, astrName[iSetup]);
  }
  if (iSetup==3) {
    // Custom: the player's own RENDERING / ADVANCED OPTIONS values
    sam3ds_iVideoPreset = 3;
    CPrintF("SAM3DS B55 PRESET custom (nothing changed)\n");
    return;
  }
  if (!bForce && iSetup==sam3ds_iVideoPreset) {
    CPrintF("SAM3DS B55 PRESET %s kept\n", astrName[iSetup]);
    return;
  }
  static const char *astrPreset[] = {
    // 0 Speed: Normal, plus smaller water/fire and wall lighting and
    //   earlier removal of the fine detail layer on far walls.
    "shd_iAllowDynamic=0; mdl_bRenderSpecular=0; mdl_bRenderReflection=0;"
    " mdl_bRenderDetail=0; mdl_bFineQuality=0; shd_iFiltering=0; mdl_fLODMul=1.0;"
    " tex_iEffectSize=5; tex_iEffectFiltering=0; shd_iStaticSize=6;"
    " wld_iDetailRemovingBias=7;",
    // 1 Normal: exactly what Builds 46-55 forced at boot.
    "shd_iAllowDynamic=0; mdl_bRenderSpecular=0; mdl_bRenderReflection=0;"
    " mdl_bRenderDetail=0; mdl_bFineQuality=0; shd_iFiltering=0; mdl_fLODMul=1.0;"
    " tex_iEffectSize=6; tex_iEffectFiltering=0; shd_iStaticSize=7;"
    " wld_iDetailRemovingBias=5;",
    // 2 Quality: the PC defaults for these variables (upstream values).
    "shd_iAllowDynamic=1; mdl_bRenderSpecular=1; mdl_bRenderReflection=1;"
    " mdl_bRenderDetail=1; mdl_bFineQuality=1; shd_iFiltering=3; mdl_fLODMul=1.0;"
    " tex_iEffectSize=7; tex_iEffectFiltering=4; shd_iStaticSize=8;"
    " wld_iDetailRemovingBias=3;",
  };
  _pShell->Execute(astrPreset[iSetup]);
  sam3ds_iVideoPreset = iSetup;
  CPrintF("SAM3DS B55 PRESET %s applied\n", astrName[iSetup]);
  Sam3DSStoreSettings("preset");
}
#endif // PLATFORM_3DS

static void ApplyRenderingPreferences(void)
{
  ApplyGLSettings(TRUE);
#ifdef PLATFORM_3DS
  Sam3DSApplyVideoPreset(TRUE);
#endif
}

void ApplyVideoMode(void)
{
  StartNewMode( (GfxAPIType)sam_iGfxAPI, sam_iDisplayAdapter, sam_iScreenSizeI, sam_iScreenSizeJ,
                (enum DisplayDepth)sam_iDisplayDepth, sam_bFullScreenActive);
}

static void BenchMark(void)
{
  _pGfx->Benchmark(pvpViewPort, pdp);
}


static void QuitGame(void)
{
#ifdef PLATFORM_3DS
  Sam3DSCaptureExitKind( "QuitGame");
#endif
  _bRunning = FALSE;
  _bQuitScreen = FALSE;
}

// check if another app is already running
// !!! FIXME: rcg01042002 Actually, I've abstracted this code, but it didn't
// !!! FIXME: rcg01042002  really seem to care if there was another copy
// !!! FIXME: rcg01042002  running before anyhow. What SHOULD be done is
// !!! FIXME: rcg01042002  we should see if the lockfile exists, and if not
// !!! FIXME: rcg01042002  create it and write our process ID in it. Then, if
// !!! FIXME: rcg01042002  another copy of Serious Sam is run, it sees the
// !!! FIXME: rcg01042002  file exists, opens it for reading, gets the process
// !!! FIXME: rcg01042002  ID, and sees if that process is still running. If
// !!! FIXME: rcg01042002  so, the second copy of the game should abort.
// !!! FIXME: rcg01042002  If the process ID isn't running, recreate the file
// !!! FIXME: rcg01042002  and THEN give the warning about not shutting down
// !!! FIXME: rcg01042002  properly last time. At exit, delete the file.
// !!! FIXME: rcg01042002  This is all platform independent except for the
// !!! FIXME: rcg01042002  method of determining the current process ID and
// !!! FIXME: rcg01042002  determining if a given process ID is still running,
// !!! FIXME: rcg01042002  and those are easy abstractions.
static CTFileName _fnmLock;
static FILE *_hLock = NULL;

static void DirectoryLockOn(void)
{
  // create lock filename
  _fnmLock = _fnmUserDir + "SeriousSam.loc";
  // try to open lock file

  if (_pFileSystem->Exists(_fnmLock))
    CPrintF(TRANSV("WARNING: SeriousSam didn't shut down properly last time!\n"));

  _hLock = fopen(_fnmLock, "w");
  if (_hLock == NULL) {
    FatalError(TRANS("Failed to create lockfile %s! (%s)"),
                     (const char *) _fnmLock, strerror(errno));
  }
}

static void DirectoryLockOff(void)
{
  // if lock is open
  if (_hLock!=NULL) {
    fclose(_hLock);
    _hLock = NULL;
  }
  unlink(_fnmLock);
}


void End(void);

// automaticaly manage input enable/disable toggling
static BOOL _bInputEnabled = FALSE;
void UpdateInputEnabledState(void)
{
  // do nothing if window is invalid
  if( _hwndMain==NULL) return;

  // input should be enabled if application is active
  // and no menu is active and no console is active
  BOOL bShouldBeEnabled = (!IsIconic(_hwndMain) && !bMenuActive && _pGame->gm_csConsoleState==CS_OFF
                       && (_pGame->gm_csComputerState==CS_OFF || _pGame->gm_csComputerState==CS_ONINBACKGROUND))
                       || _bDefiningKey;

  // if should be turned off
  if( (!bShouldBeEnabled && _bInputEnabled) || _bReconsiderInput) {
    // disable it and remember new state
    _pInput->DisableInput();
    _bInputEnabled = FALSE;
  }
  // if should be turned on
  if( bShouldBeEnabled && !_bInputEnabled) {
    // enable it and remember new state
    _pInput->EnableInput(_hwndMain);
    _bInputEnabled = TRUE;
  }
  _bReconsiderInput = FALSE;
}


// automaticaly manage pause toggling
static void UpdatePauseState(void)
{
  BOOL bShouldPause = (_gmRunningGameMode==GM_SINGLE_PLAYER) && (bMenuActive || 
                       _pGame->gm_csConsoleState ==CS_ON || _pGame->gm_csConsoleState ==CS_TURNINGON || _pGame->gm_csConsoleState ==CS_TURNINGOFF ||
                       _pGame->gm_csComputerState==CS_ON || _pGame->gm_csComputerState==CS_TURNINGON || _pGame->gm_csComputerState==CS_TURNINGOFF);
  _pNetwork->SetLocalPause(bShouldPause);
}


// limit current frame rate if neeeded
void LimitFrameRate(void)
{
  // do not limit FPS on the Pandora, it's not powerfull enough and doesn't "iconise" games either
  #if !defined(PLATFORM_PANDORA) && !defined(PLATFORM_PYRA) && !defined(PLATFORM_PSVITA)
  // measure passed time for each loop
  static CTimerValue tvLast(-1.0f);
  CTimerValue tvNow   = _pTimer->GetHighPrecisionTimer();
  TIME tmCurrentDelta = (tvNow-tvLast).GetSeconds();

  // limit maximum frame rate
  sam_iMaxFPSActive   = ClampDn( (INDEX)sam_iMaxFPSActive,   1);
  sam_iMaxFPSInactive = ClampDn( (INDEX)sam_iMaxFPSInactive, 1);
  INDEX iMaxFPS = sam_iMaxFPSActive;
  if( IsIconic(_hwndMain)) iMaxFPS = sam_iMaxFPSInactive;
  if(_pGame->gm_CurrentSplitScreenCfg==CGame::SSC_DEDICATED) {
    iMaxFPS = ClampDn(iMaxFPS, 60); // never go very slow if dedicated server
  }
  TIME tmWantedDelta = 1.0f / iMaxFPS;
  // SAM3DS B36 (patch 43, W1): clamp the pacer sleep to
  // [0, 100] ms -- a stale tvLast (first frame, post-load)
  // could otherwise request a multi-second sleep here.
  if( tmCurrentDelta<tmWantedDelta) _pTimer->Sleep( Clamp( (tmWantedDelta-tmCurrentDelta)*1000.0f, 0.0f, 100.0f));
  
  // remember new time
  tvLast = _pTimer->GetHighPrecisionTimer();
  #endif
}

// load first demo
void StartNextDemo(void)
{
  if (!sam_bAutoPlayDemos || !_bInAutoPlayLoop) {
    _bInAutoPlayLoop = FALSE;
    return;
  }

  // skip if no demos
  if(_lhAutoDemos.IsEmpty()) {
    _bInAutoPlayLoop = FALSE;
    return;
  }

  // get first demo level and cycle the list
  CLevelInfo *pli = LIST_HEAD(_lhAutoDemos, CLevelInfo, li_lnNode);
  pli->li_lnNode.Remove();
  _lhAutoDemos.AddTail(pli->li_lnNode);

  // if intro
  if (pli->li_fnLevel==CTFileName(sam_strIntroLevel)) {
    // start intro
    _gmRunningGameMode = GM_NONE;
    _pGame->gm_aiStartLocalPlayers[0] = 0;
    _pGame->gm_aiStartLocalPlayers[1] = -1;
    _pGame->gm_aiStartLocalPlayers[2] = -1;
    _pGame->gm_aiStartLocalPlayers[3] = -1;
    _pGame->gm_strNetworkProvider = "Local";
    _pGame->gm_StartSplitScreenCfg = CGame::SSC_PLAY1;

    _pShell->SetINDEX("gam_iStartDifficulty", CSessionProperties::GD_NORMAL);
    _pShell->SetINDEX("gam_iStartMode", CSessionProperties::GM_FLYOVER);

    CUniversalSessionProperties sp;
    _pGame->SetSinglePlayerSession(sp);

    _pGame->gm_bFirstLoading = TRUE;

    if (_pGame->NewGame( sam_strIntroLevel, sam_strIntroLevel, sp)) {
      _gmRunningGameMode = GM_INTRO;
    }
  // if not intro
  } else {
    // start the demo
    _pGame->gm_StartSplitScreenCfg = CGame::SSC_OBSERVER;
    _pGame->gm_aiStartLocalPlayers[0] = -1;
    _pGame->gm_aiStartLocalPlayers[1] = -1;
    _pGame->gm_aiStartLocalPlayers[2] = -1;
    _pGame->gm_aiStartLocalPlayers[3] = -1;
    // play the demo
    _pGame->gm_strNetworkProvider = "Local";
    _gmRunningGameMode = GM_NONE;
    if( _pGame->StartDemoPlay( pli->li_fnLevel)) {
      _gmRunningGameMode = GM_DEMO;
      CON_DiscardLastLineTimes();
    }
  }

  if (_lhAutoDemos.Count()==1){
    _bInAutoPlayLoop = FALSE;
  }

  if (_gmRunningGameMode==GM_NONE) {
    _bInAutoPlayLoop = FALSE;
  }
}

BOOL _bCDPathFound = FALSE;

BOOL FileExistsOnHD(const CTString &strFile)
{
  FILE *f = fopen(_fnmApplicationPath+strFile, "rb");
  if (f!=NULL) {
    fclose(f);
    return TRUE;
  } else {
    return FALSE;
  }
}

void TrimString(char *str)
{
  int i = strlen(str);
  if (str[i-1]=='\n' || str[i-1]=='\r') {
    str[i-1]=0;
  }
}

// run web browser and view an url
void RunBrowser(const char *strUrl)
{
#ifdef PLATFORM_WIN32
  int iResult = (int)ShellExecuteA( _hwndMain, "OPEN", strUrl, NULL, NULL, SW_SHOWMAXIMIZED);
  if (iResult<32) {
    // should report error?
    NOTHING;
  }

#else

    STUBBED("Should spawn browser here");

#endif
}

#if defined(PLATFORM_PSVITA) || defined(PLATFORM_3DS)

// raw joystick index of the START button (always translated, even
// outside menus, so it can toggle the menu / leave the quit screen)
#ifdef PLATFORM_PSVITA
#define JOYBTN_START 11
#else
#define JOYBTN_START 3   // libctru KEY_START bit position
#endif

static WPARAM JoyButtonToMenuKey(const WPARAM wKey)
{
#ifdef PLATFORM_PSVITA
  static const WPARAM _awJoyMap[] = {
    /*  0 TRIANGLE */ SDLK_BACKSPACE,
    /*  1 CIRCLE   */ SDLK_ESCAPE,
    /*  2 CROSS    */ SDLK_RETURN,
    /*  3 SQUARE   */ SDLK_UNKNOWN,
    /*  4 LTRIGGER */ SDLK_F23,
    /*  5 RTRIGGER */ SDLK_F24,
    /*  6 DOWN     */ SDLK_DOWN,
    /*  7 LEFT     */ SDLK_LEFT,
    /*  8 UP       */ SDLK_UP,
    /*  9 RIGHT    */ SDLK_RIGHT,
    /* 10 SELECT   */ SDLK_F1,
    /* 11 START    */ SDLK_ESCAPE,
  };
#else  // PLATFORM_3DS: index == libctru HID bit position (SDL n3ds joystick driver)
  static const WPARAM _awJoyMap[] = {
    /*  0 A        */ SDLK_RETURN,
    /*  1 B        */ SDLK_ESCAPE,
    /*  2 SELECT   */ SDLK_F1,
    /*  3 START    */ SDLK_ESCAPE,
    /*  4 D-RIGHT  */ SDLK_RIGHT,
    /*  5 D-LEFT   */ SDLK_LEFT,
    /*  6 D-UP     */ SDLK_UP,
    /*  7 D-DOWN   */ SDLK_DOWN,
    /*  8 R        */ SDLK_F24,
    /*  9 L        */ SDLK_F23,
    /* 10 X        */ SDLK_BACKSPACE,
    /* 11 Y        */ SDLK_UNKNOWN,
  };
#endif

  if( wKey < ARRAYCOUNT(_awJoyMap) )
    return _awJoyMap[wKey];

  return SDLK_UNKNOWN;
}

// fake mouse position
static FLOAT _flMousePos[2];
static FLOAT _flMouseDelta[2];

// SAM3DS B21 (verdict-build19 fix 5): defined in Menu.cpp; cleared
// here whenever a pad press is translated, so pad keys are always
// offered to MenuOnKeyDown regardless of the mouse-last state.
extern BOOL _bMouseUsedLast;

/* SAM3DS B48 (patch 55, item 1): "consumed" marker for JoyMenuEvent.
 * The SDL event shim defines WM_NULL and WM_CLOSE as the SAME value
 * (SDL_FIRSTEVENT), and the main loop's quit check
 * (msg==WM_QUIT || msg==WM_CLOSE) runs AFTER JoyMenuEvent. So every
 * press JoyMenuEvent "consumed" by setting WM_NULL was read as
 * WM_CLOSE and quit the game. It never fired before B47 because the
 * pad's events were off whenever NETRICSA was up; B47 turned them on,
 * and the first B press on the level-end stats screen closed the
 * game (B47 log: "netricsa-exit joy=1" -> "EXIT ... site=WM_QUIT").
 * 0xFFFE is no SDL event type (registered events count up from
 * 0x8000) and matches no WM_* the loop tests. */
#define SAM3DS_WM_CONSUMED ((UINT)0xFFFE)

// Input diagnostics are opt-in in live gameplay. Each detailed log
// line otherwise writes and flushes to SD on the input/render thread.
static INDEX sam3ds_iTracePad = 0;
static unsigned sam3ds_ctQuietPad = 0;
unsigned Sam3DSQuietPadCount(void) { return sam3ds_ctQuietPad; }

static void JoyMenuEvent(MSG& msg)
{
  // check if NETRICSA is on, which is for some reason separate from normal menus
  const BOOL bComputerOn = _pGame->gm_bGameOn &&
    (_pGame->gm_csComputerState == CS_ON || _pGame->gm_csComputerState == CS_TURNINGON);

  // if this is a joystick message, translate it to keyboard message if controlling GUI, or if it translates to ESC
  if (msg.message == WM_JOYBUTTONDOWN || msg.message == WM_JOYBUTTONUP) {
    const WPARAM wTranslated = JoyButtonToMenuKey(msg.wParam);
    // SAM3DS Build 20 (controls audit D-1): during the intro/demo the
    // gate used to stay shut for every button except START, so the
    // main loop's own skip keys (VK_RETURN/VK_SPACE = "any key, skip",
    // VK_ESCAPE = stop) could never fire from the pad -- A and B were
    // dead and START's Escape landed the player in the menu system
    // instead of just skipping. Translate in GM_INTRO/GM_DEMO too:
    // A (Return) skips, B (Escape) stops to the menu, as on PC.
    const BOOL bDemoKeys = (_gmRunningGameMode==GM_INTRO || _gmRunningGameMode==GM_DEMO);
    const BOOL bGateOpen = (bMenuActive || bComputerOn || bDemoKeys || msg.wParam == JOYBTN_START || (_pGame && _pGame->gm_csConsoleState!=CS_OFF));
    // SAM3DS B21 INPUT (verdict-build19 fix 1): one line per pad
    // press/release -- raw SDL index, translated key, gate state and
    // the frontend state the press is delivered to. Build 19's log
    // carried NO input evidence at all; this makes the next controls
    // report data instead of anecdote.
    if (bGateOpen || !_pGame || !_pGame->gm_bGameOn || sam3ds_iTracePad!=0) {
      CPrintF( "SAM3DS B21 INPUT joy=%d %s trans=%d gate=%d menu=%d comp=%d console=%d mode=%d\n",
             (int)msg.wParam,
             (msg.message == WM_JOYBUTTONDOWN) ? "down" : "up",
             (int)wTranslated, (int)bGateOpen, (int)bMenuActive,
             _pGame ? (int)_pGame->gm_csComputerState : -1,
             _pGame ? (int)_pGame->gm_csConsoleState : -1,
             (int)_gmRunningGameMode);
    } else {
      ++sam3ds_ctQuietPad;
    }
    // SAM3DS B23 (patch 30, class 75): swallow the SDL copy of a
    // press the raw-HID polled exit already fired on. The poll arms
    // a marker on CGame (Computer.cpp); the joystick index here IS
    // the libctru HID bit position (see the map above JoyMenuEvent),
    // so the press matches when its bit is in the armed mask. The
    // key-UP of the same press is harmless (the menu toggle is
    // keydown-only) and passes through. Without this, the press
    // arrives here as Escape after the computer fade reaches CS_OFF
    // and latches bMenuActive -- Build 22's green screen.
    if (_pGame!=NULL && msg.message == WM_JOYBUTTONDOWN
        && (msg.wParam == 1 || msg.wParam == JOYBTN_START)
        && _pGame->gm_tmNetricsaSwallowArm >= 0.0f) {
      const FLOAT tmNow = _pTimer->GetRealTimeTick();
      const FLOAT tmAge = tmNow - _pGame->gm_tmNetricsaSwallowArm;
      const BOOL bMatch
        = (_pGame->gm_ulNetricsaSwallowButtons & (1u<<msg.wParam)) != 0;
      if (bMatch && tmAge <= 2.0f) {
        CPrintF( "SAM3DS B23 INPUT netricsa-exit-swallow joy=%d dt=%.3f\n",
                 (int)msg.wParam, tmAge);
        _pGame->gm_tmNetricsaSwallowArm = -1.0f;
        _pGame->gm_ulNetricsaSwallowButtons = 0;
        msg.message = SAM3DS_WM_CONSUMED;
        return;
      }
      if (tmAge > 2.0f) {
        // stale marker: drop it so it can never match a later press
        _pGame->gm_tmNetricsaSwallowArm = -1.0f;
        _pGame->gm_ulNetricsaSwallowButtons = 0;
      }
    }
    if (bGateOpen) {
      // SAM3DS B21 (verdict-build19 fix 4): NETRICSA pad exit. While
      // the computer is on, B (joy 1) and START deliver the Escape
      // DIRECTLY to CGame::ComputerKeyDown -- the computer-off path --
      // instead of relying on the main loop's Escape routing, which
      // the B19 session proved can leave the computer up with no pad
      // exit but re-pressing the invoke button (X). The message is
      // consumed here so nothing downstream double-fires.
      if (bComputerOn && msg.message == WM_JOYBUTTONDOWN
          && (msg.wParam == 1 || msg.wParam == JOYBTN_START)) {
        MSG msgEsc;
        memset(&msgEsc, 0, sizeof(msgEsc));
        msgEsc.message = WM_KEYDOWN;
        msgEsc.wParam = VK_ESCAPE;
        _pGame->ComputerKeyDown(msgEsc);
        CPrintF( "SAM3DS B21 INPUT netricsa-exit joy=%d\n", (int)msg.wParam);
        // SAM3DS B23: this press is now accounted for by the SDL
        // path; if the polled exit also armed the swallow marker for
        // it, disarm -- nothing is left to swallow.
        _pGame->gm_tmNetricsaSwallowArm = -1.0f;
        _pGame->gm_ulNetricsaSwallowButtons = 0;
        msg.message = SAM3DS_WM_CONSUMED;
        return;
      }
      // SAM3DS B21 (verdict-build19 fix 5): a pad press is never
      // mouse input -- clear the mouse-last flag on translation so
      // MenuOnKeyDown always offers pad keys to the menu, whatever
      // the touch layer did last.
      if (msg.message == WM_JOYBUTTONDOWN) {
        _bMouseUsedLast = FALSE;
      }
      // in normal menus enter is enter, but in the computer it acts as left mouse
      if (bComputerOn && wTranslated == VK_RETURN) {
        msg.message = (msg.message == WM_JOYBUTTONDOWN) ? WM_LBUTTONDOWN : WM_LBUTTONUP;
        msg.wParam = 0;
      } else {
        msg.message = msg.message - WM_JOYBUTTONDOWN + WM_KEYDOWN;
        msg.wParam = wTranslated;
      }
    }
  } else if (bComputerOn) {
    if (msg.message == WM_JOYAXISMOTION) {
      const FLOAT flVal = msg.lParam / 2048.f;
      _flMouseDelta[msg.wParam & 1] = (Abs(flVal) > 4.f) ? flVal : 0.f;
    } else if (msg.message == WM_LBUTTONDOWN) {
      // touched the screen; set our virtual mouse coords to match the touch point
      POINT pt;
      ::GetCursorPos(&pt);
      _flMouseDelta[0] = 0.f;
      _flMouseDelta[1] = 0.f;
      _flMousePos[0] = pt.x;
      _flMousePos[1] = pt.y;
    }
  }

  if (!bComputerOn)
    _flMousePos[0] = _flMousePos[1] = 0.f;
}

#endif

void LoadAndForceTexture(CTextureObject &to, CTextureObject *&pto, const CTFileName &fnm)
{
  try {
    to.SetData_t(fnm);
    CTextureData *ptd = (CTextureData*)to.GetData();
    ptd->Force( TEX_CONSTANT);
    ptd = ptd->td_ptdBaseTexture;
    if( ptd!=NULL) ptd->Force( TEX_CONSTANT);
    pto = &to;
  } catch( char *pchrError) {
    (void*)pchrError;
    pto = NULL;
  }
}

#ifdef PLATFORM_3DS
/* SAM3DS B46 (patch 53, item 7): THE CONSOLE LAYOUT. B45 was the
 * first build played through a level; Nate asked for the pad to be
 * mapped "properly, for a console". The shipped Controls0.ctl was a
 * PC file with a few joystick buttons bolted on (Fire on R only, no
 * ZL/ZR, Use split across X and SELECT). This rewrites every player's
 * pad bindings once, in code, so nothing has to be copied to the SD
 * card, then saves them; a marker file records that layout v46 was
 * applied, so a player's later changes in Options > Controls stick.
 * Joystick button N == libctru HID bit N (verified B19):
 *   R(8) / ZR(15)  Fire              A(0) / L(9)    Jump
 *   B(1) / ZL(14)  Crouch            X(10)          Use
 *   Y(11)/ D-Right(4) Next weapon    D-Left(5)      Previous weapon
 *   D-Down(7)      Reload            D-Up(6)        Flip weapon
 *   SELECT(2)      NETRICSA          START          menu (menu layer)
 * B47 (patch 54): layout v47 replaces that last line. SELECT is the
 * touch keyboard's toggle (TouchKB3DS), and the B46 run showed the
 * two fighting: a SELECT press that toggled the keyboard in the pause
 * menu also reached the player as a held "Invoke NETRICSA", whose
 * release was lost while input was disabled (SDL joystick events
 * off), so NETRICSA re-opened after every close. v47:
 *   X(10)          Use / NETRICSA (tap = use, double-tap = NETRICSA,
 *                  the PC "Use/Invoke NETRICSA" action; edge-based)
 *   SELECT(2)      touch keyboard only -- no game action
 * and "Use" / "Invoke NETRICSA" get no pad button at all.
 * Axes: circle pad = move/strafe, C-stick = turn/look (signs and the
 * C-stick x2 are fixed at the read, SDLInput.cpp). Keyboard keys are
 * left alone. */
static INDEX Sam3DSJoyButton( INDEX iBit)
{
  CTString strName;
  strName.PrintF( "Joy 1 Button %d", (int)iBit);
  for( INDEX i=0; i<_pInput->GetAvailableButtonsCount(); i++) {
    if( _pInput->GetButtonName(i)==strName) return i;
  }
  return -1;
}
static INDEX Sam3DSJoyAxis( const char *strAxis)
{
  CTString strName;
  strName.PrintF( "Joy 1 Axis %s", strAxis);
  for( INDEX i=0; i<_pInput->GetAvailableAxisCount(); i++) {
    if( _pInput->GetAxisName(i)==strName) return i;
  }
  return -1;
}
static BOOL Sam3DSIsJoyButton( INDEX iKey)
{
  if( iKey<=0) return FALSE;
  const CTString &str = _pInput->GetButtonName(iKey);
  return strncmp( (const char*)str, "Joy ", 4)==0;
}
static void Sam3DSApplyConsoleLayout(void)
{
  static const char *strMarker = "Controls/sam3ds-layout-47.txt";
  FILE *pfMark = fopen( strMarker, "rb");
  if( pfMark!=NULL) {
    fclose( pfMark);
    CPrintF("SAM3DS B47 LAYOUT already applied (marker present) -- player bindings kept\n");
    return;
  }
  struct Bind { const char *strAction; INDEX iBit1, iBit2; };
  static const Bind abind[] = {
    { "Fire",              8, 15 },
    { "Up/Jump",           0,  9 },
    { "Down/Duck",         1, 14 },
    { "Use/Invoke NETRICSA", 10, -1 },
    { "Next Weapon",      11,  4 },
    { "Previous Weapon",   5, -1 },
    { "Reload",            7, -1 },
    { "Flip Weapon",       6, -1 },
  };
  const INDEX ctBind = sizeof(abind)/sizeof(abind[0]);
  INDEX ctMatched = 0;
  for( INDEX iPlr=0; iPlr<8; iPlr++) {
    CControls &ctrl = _pGame->gm_actrlControls[iPlr];
    FOREACHINLIST( CButtonAction, ba_lnNode, ctrl.ctrl_lhButtonActions, itba) {
      CButtonAction &ba = *itba;
      // drop every existing pad binding (keyboard keys stay)
      if( Sam3DSIsJoyButton( ba.ba_iFirstKey))  ba.ba_iFirstKey  = KID_NONE;
      if( Sam3DSIsJoyButton( ba.ba_iSecondKey)) ba.ba_iSecondKey = KID_NONE;
      for( INDEX iB=0; iB<ctBind; iB++) {
        // names load translated ("Fire"); accept the raw TTRS form too
        if( ba.ba_strName!=abind[iB].strAction
         && ba.ba_strName!=CTString("TTRS ")+abind[iB].strAction) continue;
        // pad buttons take both slots: the keyboard is not there
        const INDEX iK1 = Sam3DSJoyButton( abind[iB].iBit1);
        const INDEX iK2 = (abind[iB].iBit2>=0) ? Sam3DSJoyButton( abind[iB].iBit2) : -1;
        ba.ba_iFirstKey  = (iK1>=0) ? iK1 : KID_NONE;
        ba.ba_iSecondKey = (iK2>=0) ? iK2 : KID_NONE;
        if( iPlr==0) ctMatched++;
      }
    }
    struct AxisBind { INDEX iAction; const char *strAxis; };
    static const AxisBind aax[] = {
      { AXIS_MOVE_LR, "X" }, { AXIS_MOVE_FB, "Y" },
      { AXIS_TURN_LR, "Z" }, { AXIS_TURN_UD, "R" },
    };
    for( INDEX iA=0; iA<4; iA++) {
      const INDEX iAxis = Sam3DSJoyAxis( aax[iA].strAxis);
      if( iAxis<0) continue;
      CAxisAction &aa = ctrl.ctrl_aaAxisActions[ aax[iA].iAction];
      aa.aa_iAxisAction = iAxis;
      aa.aa_fSensitivity = 50;
      aa.aa_fDeadZone = 15;
      aa.aa_bInvert = FALSE;
      aa.aa_bRelativeControler = TRUE;
      aa.aa_bSmooth = FALSE;
    }
    ctrl.ctrl_bInvertLook = FALSE;
    ctrl.CalculateInfluencesForAllAxis();
    // B47: X is "Use/Invoke NETRICSA" -- it must stay double-tap for
    // the computer, or every door/switch tap would also open NETRICSA.
    {
      CPlayerSettings *pps = (CPlayerSettings *)_pGame->gm_apcPlayers[iPlr].pc_aubAppearance;
      pps->ps_ulFlags &= ~PSF_COMPSINGLECLICK;
    }
    try {
      CTString strFile;
      strFile.PrintF( "Controls\\Controls%d.ctl", (int)iPlr);
      ctrl.Save_t( CTFileName(strFile));
    } catch( char *strError) {
      CPrintF("SAM3DS B47 LAYOUT save player %d failed: %s\n", (int)iPlr, strError);
    }
  }
  try {
    _pGame->SavePlayersAndControls();
  } catch( char *strError) {
    CPrintF("SAM3DS B47 LAYOUT player save failed: %s\n", strError);
  }
  CPrintF("SAM3DS B47 LAYOUT console layout v47 applied: %d/%d actions matched\n",
          (int)ctMatched, (int)ctBind);
  pfMark = fopen( strMarker, "wb");
  if( pfMark!=NULL) { fputs( "SAM3DS console layout v47 applied\n", pfMark); fclose( pfMark); }
}
#endif

/* SAM3DS B50 (patch 57): sharp turning on for every player profile,
 * every boot. PSF_SHARPTURNING is the engine's "use prescanning to
 * eliminate mouse lag" switch: with it the view shows this frame's
 * stick/stylus rotation at once instead of waiting for the next
 * 20 Hz game tick. Profiles that came from PC data have it off. */
static void Sam3DSForceSharpTurning(void)
{
  INDEX ctSet = 0;
  for( INDEX iPlr=0; iPlr<8; iPlr++) {
    CPlayerSettings *pps = (CPlayerSettings *)_pGame->gm_apcPlayers[iPlr].pc_aubAppearance;
    if( !(pps->ps_ulFlags & PSF_SHARPTURNING)) { pps->ps_ulFlags |= PSF_SHARPTURNING; ctSet++; }
  }
  _pShell->Execute( "inp_bAllowPrescan=1;");
  CPrintF("SAM3DS B50 SHARPTURN on (%d profiles switched) inp_bAllowPrescan=1\n", (int)ctSet);
}

static char *argv0 = NULL;

void InitializeGame(void)
{
  try {
    #ifdef STATIC_GAMELIBS
      CTFileName fnmExpanded = "Game"+_strModExt;
      CPrintF(TRANSV("Loading game library '%s'...\n"), (const char *)fnmExpanded);
    #else
      CTFileName fnmDLL;
      #ifndef NDEBUG
        fnmDLL = "Bin\\Debug\\Game"+_strModExt+"D.dll";
      #else
        fnmDLL = "Bin\\Game"+_strModExt+".dll";
      #endif

      fnmDLL = CDynamicLoader::ConvertLibNameToPlatform(fnmDLL);
      CTFileName fnmExpanded;
      ExpandFilePath(EFP_READ | EFP_NOZIPS,fnmDLL,fnmExpanded);
      CPrintF(TRANSV("Loading game library '%s'...\n"), (const char *)fnmExpanded);
    #endif
  
    const char *err;
    CDynamicLoader *hGame = CDynamicLoader::GetInstance(fnmExpanded);
    if ((err = hGame->GetError()) != NULL) {
      ThrowF_t("%s", err);
    }
    CGame* (*GAME_Create)(void) = (CGame* (*)(void))hGame->FindSymbol("GAME_Create");
    if ((err = hGame->GetError()) != NULL) {
      ThrowF_t("%s", err);
    }

    _pGame = GAME_Create();
  } catch (char *strError) {
    FatalError("%s", strError);
  }
  // init game - this will load persistent symbols
  _pGame->Initialize(CTString("Data\\SeriousSam.gms"));
#ifdef PLATFORM_3DS
  Sam3DSApplyConsoleLayout();
  Sam3DSForceSharpTurning();   // SAM3DS B50
#endif
}

#ifdef PLATFORM_UNIX
static void atexit_sdlquit(void) { static bool firsttime = true; if (firsttime) { firsttime = false; SDL_Quit(); } }
#endif

#ifdef PLATFORM_3DS
INDEX sam3ds_iCStickAimPercent = 100;
#endif

BOOL Init( HINSTANCE hInstance, int nCmdShow, CTString strCmdLine)
{
  SAM3DS_BOOTMARK("M4-init");
#ifdef PLATFORM_PSVITA
  constexpr int iVglMemFfp = 512 * 1024;
  constexpr int iVglMemThresh = 12 * 1024 * 1024;
  constexpr int iVglPoolSize = 48 * 1024 * 1024;

  sceCtrlSetSamplingModeExt( SCE_CTRL_MODE_ANALOG_WIDE );
  sceTouchSetSamplingState( SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START );
  scePowerSetArmClockFrequency( 444 );
  scePowerSetBusClockFrequency( 222 );
  scePowerSetGpuClockFrequency( 222 );
  scePowerSetGpuXbarClockFrequency( 166 );
  sceSysmoduleLoadModule( SCE_SYSMODULE_NET );

  vglUseVram( GL_TRUE );
  vglUseExtraMem( GL_TRUE );
  vglUseTripleBuffering( GL_FALSE );
  vglSetVertexPoolSize( iVglPoolSize );
  vglInitExtended( iVglMemFfp, 960, 544, iVglMemThresh, SCE_GXM_MULTISAMPLE_NONE );
#endif

#ifdef PLATFORM_3DS
  // SAM3DS Build 20 (patch 27): the combined title's game selection.
  // Runs the compilation-disc selector (or the silent auto-detect when
  // only one game is installed) and applies the chosen flavour BEFORE
  // anything reads the flavour flag or the sam_str* globals:
  // _sam3ds_iSecondEncounter steers the fake-loader remap
  // (FakeDynamicLoader.cpp) and the per-game SD root
  // (UnixFileSystem.cpp); the globals below carry the TSE values when
  // the Second Encounter is chosen. SE_InitEngine (below) reads
  // sam_strGameName and constructs the filesystem, so this must run
  // first. The selector exits the process itself when no game data is
  // installed (see GameSelect3DS.cpp).
  {
    extern int _sam3ds_iSecondEncounter;
    const int iPicked = Sam3DS_RunGameSelect();
    if (iPicked == 1) {
      _sam3ds_iSecondEncounter = 1;
      sam_strGameName = "serioussamse";
      sam_strFirstLevel = "Levels\\LevelsMP\\1_0_InTheLastEpisode.wld";
      sam_strIntroLevel = "Levels\\LevelsMP\\Intro.wld";
      sam_strTechTestLevel = "Levels\\LevelsMP\\Technology\\TechTest.wld";
    }
    // Engine root is the chosen game's data dir (see the PLATFORM_3DS
    // branch in Engine/Base/Unix/UnixFileSystem.cpp). chdir there as
    // insurance for raw relative opens that bypass the stream layer
    // (splash.bmp, ...).
    chdir(_sam3ds_iSecondEncounter ? "sdmc:/sam3ds-tse/data" : "sdmc:/sam3ds/data");
  }
  // Console log name: SE_InitEngine opens _fnmUserDir+_strLogFile+".log",
  // i.e. sdmc:/sam3ds[-tse]/buildNN.log under the chosen game's root.
  // SAM3DS B28 (patch 35): derived from SAM3DS_BUILD_NUMBER in
  // Sam3DSBuild.h -- the per-build hand edit this replaces is what
  // let a Build 27 run arrive named build26.log (verdict build27
  // section 1). The log now self-identifies its build forever.
  _strLogFile = SAM3DS_BUILD_LOGNAME;
#endif

#ifdef PLATFORM_UNIX
#ifdef PLATFORM_3DS
  // patch 08/F2: split the subsystem inits so the patch 07 markers
  // bracket VIDEO and AUDIO separately. Behaviour-preserving: same
  // subsystems, same order, same failure semantics per subsystem.
  if (SDL_Init(0) == -1)
    FatalError("SDL_Init(0) failed. Reason: [%s].", SDL_GetError());
  if (SDL_InitSubSystem(SDL_INIT_VIDEO) == -1)
    FatalError("SDL_InitSubSystem(VIDEO) failed. Reason: [%s].", SDL_GetError());
  SAM3DS_BOOTMARK("M5a-video");
  if (SDL_InitSubSystem(SDL_INIT_AUDIO) == -1)
    FatalError("SDL_InitSubSystem(AUDIO) failed. Reason: [%s].", SDL_GetError());
  SAM3DS_BOOTMARK("M5b-audio");
  atexit(atexit_sdlquit);
  SDL_Init(SDL_INIT_JOYSTICK);  // don't care if this fails.
  SAM3DS_BOOTMARK("M5c-joy");
#else
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) == -1)
    FatalError("SDL_Init(VIDEO|AUDIO) failed. Reason: [%s].", SDL_GetError());
  atexit(atexit_sdlquit);
  SDL_Init(SDL_INIT_JOYSTICK);  // don't care if this fails.
#endif
#endif

#ifdef PLATFORM_PANDORA
  // enable Cortex A8 RunFast
  int v = 0;
  __asm__ __volatile__ (
    "vmrs %0, fpscr\n"
    "orr  %0, #((1<<25)|(1<<24))\n" // default NaN, flush-to-zero
    "vmsr fpscr, %0\n"
    //"vmrs %0, fpscr\n"
    : "=&r"(v));
#endif

  _hInstance = hInstance;
  ShowSplashScreen(hInstance);

  // remember desktop width
  _pixDesktopWidth = DetermineDesktopWidth();

  // prepare main window
  MainWindow_Init();
  OpenMainWindowInvisible();

  // parse command line before initializing engine
  ParseCommandLine(strCmdLine);

  // initialize engine
  SAM3DS_BOOTMARK("M6-seinit");
  SE_InitEngine(argv0, sam_strGameName);

#ifdef PLATFORM_3DS
  // SAM3DS B21 (patch 28): selector-transition stage 2 of 3 --
  // fonts, translation, shell and game init remain before the
  // menu's first frame; the game's own presentation takes over
  // from there (menu, then the loading hook during loads).
  {
    extern void CTR_DrawBottomTransition( const char *strStage, INDEX iStage, INDEX iStages);
    CTR_DrawBottomTransition( "LOADING MENU", 2, 3);
  }
#endif

  SE_LoadDefaultFonts();
  // now print the output of command line parsing
  CPrintF("%s", (const char *) cmd_strOutput);

  // lock the directory
  DirectoryLockOn();

  // load all translation tables
  InitTranslation();
  try {
    AddTranslationTablesDir_t(CTString("Data\\Translations\\"), CTString("*.txt"));
    FinishTranslationTable();
  } catch (char *strError) {
    FatalError("%s", strError);
  }

  // always disable all warnings when in serious sam
  _pShell->Execute( "con_bNoWarnings=1;");

  // declare shell symbols
  _pShell->DeclareSymbol("user void PlayDemo(CTString);", (void *) &PlayDemo);
  _pShell->DeclareSymbol("persistent INDEX sam_bFullScreen;",   (void *) &sam_bFullScreenActive);
  _pShell->DeclareSymbol("persistent INDEX sam_iScreenSizeI;",  (void *) &sam_iScreenSizeI);
  _pShell->DeclareSymbol("persistent INDEX sam_iScreenSizeJ;",  (void *) &sam_iScreenSizeJ);
  _pShell->DeclareSymbol("persistent INDEX sam_iDisplayDepth;", (void *) &sam_iDisplayDepth);
  _pShell->DeclareSymbol("persistent INDEX sam_iDisplayAdapter;", (void *) &sam_iDisplayAdapter);
  _pShell->DeclareSymbol("persistent INDEX sam_iGfxAPI;",         (void *) &sam_iGfxAPI);
  _pShell->DeclareSymbol("persistent INDEX sam_bFirstStarted;", (void *) &sam_bFirstStarted);
#ifdef PLATFORM_3DS
  _pShell->DeclareSymbol("persistent user INDEX sam_iTexMaxLevel0;", (void *) &sam_iTexMaxLevel0);
#endif
  _pShell->DeclareSymbol("persistent INDEX sam_bAutoAdjustAudio;", (void *) &sam_bAutoAdjustAudio);
  _pShell->DeclareSymbol("persistent user INDEX sam_bWideScreen;", (void *) &sam_bWideScreen);
  _pShell->DeclareSymbol("persistent user FLOAT sam_fPlayerOffset;", (void *) &sam_fPlayerOffset);
  _pShell->DeclareSymbol("persistent user INDEX sam_bAutoPlayDemos;", (void *) &sam_bAutoPlayDemos);
  _pShell->DeclareSymbol("persistent user INDEX sam_iMaxFPSActive;",   (void *) &sam_iMaxFPSActive);
  _pShell->DeclareSymbol("persistent user INDEX sam_iMaxFPSInactive;", (void *) &sam_iMaxFPSInactive);
  _pShell->DeclareSymbol("persistent user INDEX sam_bPauseOnMinimize;", (void *) &sam_bPauseOnMinimize);
  _pShell->DeclareSymbol("persistent user FLOAT sam_tmDisplayModeReport;",   (void *) &sam_tmDisplayModeReport);
  _pShell->DeclareSymbol("persistent user CTString sam_strNetworkSettings;", (void *) &sam_strNetworkSettings);
  _pShell->DeclareSymbol("persistent user CTString sam_strIntroLevel;",      (void *) &sam_strIntroLevel);
  _pShell->DeclareSymbol("persistent user CTString sam_strGameName;",      (void *) &sam_strGameName);
  _pShell->DeclareSymbol("user CTString sam_strVersion;",    (void *) &sam_strVersion);
  _pShell->DeclareSymbol("user CTString sam_strFirstLevel;", (void *) &sam_strFirstLevel);
  _pShell->DeclareSymbol("user CTString sam_strModName;", (void *) &sam_strModName);
  _pShell->DeclareSymbol("persistent INDEX sam_bShowAllLevels;", (void *) &sam_bShowAllLevels);
  _pShell->DeclareSymbol("persistent INDEX sam_bMentalActivated;", (void *) &sam_bMentalActivated);

  _pShell->DeclareSymbol("user void Quit(void);", (void *) &QuitGame);

  _pShell->DeclareSymbol("persistent user INDEX sam_iVideoSetup;",     (void *) &sam_iVideoSetup);
  _pShell->DeclareSymbol("user void ApplyRenderingPreferences(void);", (void *) &ApplyRenderingPreferences);
  _pShell->DeclareSymbol("user void ApplyVideoMode(void);",            (void *) &ApplyVideoMode);
  _pShell->DeclareSymbol("user void Benchmark(void);", (void *) &BenchMark);

  _pShell->DeclareSymbol("user INDEX sam_bMenuSave;",     (void *) &sam_bMenuSave);
  _pShell->DeclareSymbol("user INDEX sam_bMenuLoad;",     (void *) &sam_bMenuLoad);
  _pShell->DeclareSymbol("user INDEX sam_bMenuControls;", (void *) &sam_bMenuControls);
  _pShell->DeclareSymbol("user INDEX sam_bMenuHiScore;",  (void *) &sam_bMenuHiScore);
  _pShell->DeclareSymbol("user INDEX sam_bToggleConsole;",(void *) &sam_bToggleConsole);
  _pShell->DeclareSymbol("INDEX sam_iStartCredits;", (void *) &sam_iStartCredits);

#ifdef PLATFORM_3DS
  // Game initialization loads Scripts/PersistentSymbols.ini.
  extern FLOAT sam3ds_fTouchAimSpeed;
  _pShell->DeclareSymbol("persistent user FLOAT sam3ds_fTouchAimSpeed;", (void *)&sam3ds_fTouchAimSpeed);
  _pShell->DeclareSymbol("persistent user INDEX sam3ds_iCStickAimPercent;", (void *)&sam3ds_iCStickAimPercent);
  _pShell->DeclareSymbol("user INDEX sam3ds_iTracePad;", (void *)&sam3ds_iTracePad);
  _pShell->DeclareSymbol("persistent user INDEX sam3ds_iVideoPreset;", (void *)&sam3ds_iVideoPreset);
#endif
  InitializeGame();
  _pNetwork->md_strGameID = sam_strGameName;

  _pGame->LCDInit();

  if( sam_bFirstStarted) {
    InfoMessage("%s", TRANS(
      "SeriousSam is starting for the first time.\n"
      "If you experience any problems, please consult\n"
      "ReadMe file for troubleshooting information."));
  }

  // initialize sound library
  snd_iFormat = Clamp( snd_iFormat, (INDEX)CSoundLibrary::SF_NONE, (INDEX)CSoundLibrary::SF_44100_16);
  _pSound->SetFormat( (enum CSoundLibrary::SoundFormat)snd_iFormat);

  if (sam_bAutoAdjustAudio) {
    _pShell->Execute("include \"Scripts\\Addons\\SFX-AutoAdjust.ini\"");
  }

  // execute script given on command line
  if (cmd_strScript!="") {
    CPrintF("Command line script: '%s'\n", (const char *) cmd_strScript);
    CTString strCmd;
    strCmd.PrintF("include \"%s\"", (const char *) cmd_strScript);
    _pShell->Execute(strCmd);
  }
  
  // load logo textures
  LoadAndForceTexture(_toLogoCT,   _ptoLogoCT,   CTFILENAME("Textures\\Logo\\LogoCT.tex"));
  LoadAndForceTexture(_toLogoODI,  _ptoLogoODI,  CTFILENAME("Textures\\Logo\\GodGamesLogo.tex"));
  LoadAndForceTexture(_toLogoEAX,  _ptoLogoEAX,  CTFILENAME("Textures\\Logo\\LogoEAX.tex"));

  LoadStringVar(CTString("Data\\Var\\Sam_Version.var"), sam_strVersion);
  LoadStringVar(CTString("Data\\Var\\ModName.var"), sam_strModName);
  CPrintF(TRANSV("Serious Sam version: %s\n"), (const char *) sam_strVersion);
  CPrintF(TRANSV("Active mod: %s\n"), (const char *) sam_strModName);
  InitializeMenus();

  // if there is a mod
  if (_fnmMod!="") {
    // execute the mod startup script
    _pShell->Execute(CTString("include \"Scripts\\Mod_startup.ini\";"));
  }

  // init gl settings module
  InitGLSettings();
#ifdef PLATFORM_3DS
  /* SAM3DS B46-B55: the handheld render budget (dynamic shadows and
   * extra model passes off, cheaper model vertex path, no shadow-map
   * blur, B49 full-detail enemies, B55 smaller water/fire and wall
   * lighting, earlier far-detail removal) used to be forced here at
   * every boot, which undid the player's Options choices. It is now
   * the Normal preset of Video Options > PREFERENCES, applied once on
   * the first 1.55.0 boot and kept until the player picks another
   * preset (Sam3DSApplyVideoPreset, called after every ApplyGLSettings,
   * including the boot mode-set below). Nothing here is read while a
   * level loads except mdl_bFineQuality, which B47 already set at boot. */
  Sam3DSApplyVideoPreset(FALSE);
  { extern unsigned int _sam3ds_uFpscrBoot;
    unsigned int uNow; __asm__ __volatile__( "vmrs %0, fpscr" : "=r"(uNow));
    CPrintF("SAM3DS B48 FPSCR boot=%08x now=%08x (FZ|DN = runfast)\n", _sam3ds_uFpscrBoot, uNow); }
#endif

  // init level-info subsystem
#ifndef PLATFORM_3DS
  LoadLevelsList();
#else
  // SAM3DS Build 20 (patch 27): R-SCAN-1 -- the levels scan is LAZY
  // on the combined title: it runs at first use (the level-select
  // screens, via EnsureLevelsList in LevelInfo.cpp) behind the
  // bottom-screen progress bar, never on the boot path. The TSE
  // Build 1 hardware hang died inside this scan at boot; boot must
  // not depend on it. The demos list is enumeration-only (no header
  // parsing) and still loads here.
#endif
  LoadDemosList();

  // apply application mode
  StartNewMode( (GfxAPIType)sam_iGfxAPI, sam_iDisplayAdapter, sam_iScreenSizeI, sam_iScreenSizeJ,
                (enum DisplayDepth)sam_iDisplayDepth, sam_bFullScreenActive);

#ifdef PLATFORM_3DS
  // SAM3DS B41 (patch 48): bracket Init()'s post-mode tail -- in
  // B40 the log ended at the TSFIX receipt (inside StartNewMode)
  // and nothing in this span printed or stamped, so the park's
  // seat could only be bounded, not named.
  Sam3DSWitnessStamp( SAM3DS_WP_INIT_POSTMODE);
  CPrintF("SAM3DS B41 INITSPAN post-mode (StartNewMode returned)\n");
#endif

#ifdef PLATFORM_3DS
  // SAM3DS B37 (patch 44, M3 moved): pre-upload the frontend
  // texture population HERE -- after StartNewMode has created
  // the CTR backend, before the first presented menu frame.
  // B36 ran this block inside Init() BEFORE StartNewMode,
  // while the current API was still GAT_NONE: every upload
  // dispatched to the none_* stubs (a silent no-op), and
  // SetAsCurrent then freed each texture's only copy of its
  // pixels, orphaning the whole frontend population for the
  // session (menu-text-loss-forensics.md: convicted -- the
  // menu drew alloc=0 textures as solid bars and Nate got no
  // text). At this point the backend exists ("CTR context
  // created" precedes this line in the log), so the uploads
  // land for real; the class hardening in SetAsCurrent
  // (patch 44) additionally refuses to free any texture whose
  // upload has no confirmed backend allocation, so an early
  // caller can never orphan a texture again. The purpose is
  // unchanged from B36: B35's menu burst first-bound nine
  // textures (~2.4 MB) inside one presented frame; uploading
  // the closed frontend set now keeps the first menu frame
  // free of first-binds. Each helper prints its own M3 line;
  // a texture that still will not pre-upload keeps its frames
  // and uploads at first bind instead.
  {
    extern void Sam3DSMenuPreUpload(void);
    extern void Sam3DSLcdPreUpload(void);
    CPrintF("SAM3DS B41 INITSPAN M3 block entry\n");
    CTextureData *ptdLogo;
    ptdLogo = (CTextureData *)_toLogoCT.GetData();
    if (ptdLogo!=NULL) ptdLogo->SetAsCurrent(0, TRUE);
    ptdLogo = (CTextureData *)_toLogoODI.GetData();
    if (ptdLogo!=NULL) ptdLogo->SetAsCurrent(0, TRUE);
    ptdLogo = (CTextureData *)_toLogoEAX.GetData();
    if (ptdLogo!=NULL) ptdLogo->SetAsCurrent(0, TRUE);
    CPrintF("SAM3DS B37 M3 logos pre-uploaded (post-mode)\n");
    Sam3DSMenuPreUpload();
    CPrintF("SAM3DS B41 INITSPAN menu pre-upload done\n");
    Sam3DSLcdPreUpload();
    CPrintF("SAM3DS B41 INITSPAN lcd pre-upload done\n");
    Sam3DSWitnessStamp( SAM3DS_WP_INIT_M3DONE);
  }
#endif

  // set default mode reporting
  if( sam_bFirstStarted) {
    _iDisplayModeChangeFlag = 0;
    sam_bFirstStarted = FALSE;
  }
  
  HideSplashScreen();

  if (cmd_strPassword!="") {
    _pShell->SetString("net_strConnectPassword", cmd_strPassword);
  }

  // if connecting to server from command line
  if (cmd_strServer!="") {
    CTString strPort = "";
    if (cmd_iPort>0) {
      _pShell->SetINDEX("net_iPort", cmd_iPort);
      strPort.PrintF(":%d", cmd_iPort);
    }
    CPrintF(TRANSV("Command line connection: '%s%s'\n"), (const char *) cmd_strServer, (const char *) strPort);
    // go to join menu
    _pGame->gam_strJoinAddress = cmd_strServer;
    if (cmd_bQuickJoin) {
      extern void JoinNetworkGame(void);
      JoinNetworkGame();
    } else {
      StartMenus("join");
    }
  // if starting world from command line
  } else if (cmd_strWorld!="") {
    CPrintF(TRANSV("Command line world: '%s'\n"), (const char *) cmd_strWorld);
    // try to start the game with that level
    try {
      if (cmd_iGoToMarker>=0) {
        CPrintF(TRANSV("Command line marker: %d\n"), cmd_iGoToMarker);
        CTString strCommand;
        strCommand.PrintF("cht_iGoToMarker = %d;", cmd_iGoToMarker);
        _pShell->Execute(strCommand);
      }
      _pGame->gam_strCustomLevel = cmd_strWorld;
      if (cmd_bServer) {
        extern void StartNetworkGame(void);
        StartNetworkGame();
      } else {
        extern void StartSinglePlayerGame(void);
        StartSinglePlayerGame();
      }
    } catch (char *strError) {
      CPrintF(TRANSV("Cannot start '%s': '%s'\n"), (const char *) cmd_strWorld, strError);
    }
  // if no relevant starting at command line
  } else {
    StartNextDemo();
  }
#ifdef PLATFORM_3DS
  CPrintF("SAM3DS F1 init-return\n");   // patch 09 marker
#endif
  return TRUE;
}


void End(void)
{
#ifdef PLATFORM_3DS
  // Build 19 class-44: final capture at the top of the shutdown
  // path -- this one wins over the quit-site captures (APT may
  // have parked the process between the quit request and here).
  Sam3DSCaptureExitKind( "End");
#endif
  _pGame->DisableLoadingHook();
  // cleanup level-info subsystem
  ClearLevelsList();
  ClearDemosList();

  // destroy the main window and its canvas
  if (pvpViewPort!=NULL) {
    _pGfx->DestroyWindowCanvas( pvpViewPort);
    pvpViewPort = NULL;
    pdpNormal   = NULL;
  }

  CloseMainWindow();
  MainWindow_End();
  DestroyMenus();
  _pGame->End();
  _pGame->LCDEnd();
  // unlock the directory
  DirectoryLockOff();
  SE_EndEngine();

#if PLATFORM_UNIX
#ifdef PLATFORM_3DS
  // Build 19 class-44, site S5: SDL_Quit -> N3DS_VideoQuit calls
  // gfxExit() unconditionally, and the vendored SDL exposes no
  // state that would let us pre-mark its GFX as exited without
  // editing SDL -- so on a parked exit this step cannot be
  // skipped from here. It is NAMED instead: this flushed line
  // goes out immediately before the call, so if the log ends
  // here, the hang is S5's gfxExit VBlank wait (documented
  // residual in patch 25), not an unknown.
  if( CTR_ExitParked()) {
    CPrintF( "SAM3DS B21 EXIT: SDL_Quit next (parked) -- S5 gfxExit inside N3DS_VideoQuit is not skippable without editing SDL; if the log ends here, that is the hang\n");
  } else {
    CPrintF( "SAM3DS B21 EXIT: SDL_Quit next (voluntary)\n");
  }
#endif
  SDL_Quit();
#endif
#ifdef PLATFORM_3DS
  // Build 19 class-44: Sam's first CLEAN-EXIT MARKER -- the very
  // end of shutdown. Every future exit is classifiable from the
  // log tail: marker present = End() completed; EXIT lines
  // without it = the hang is at the last step named.
  CPrintF( "SAM3DS B21 EXIT: clean exit -- End() complete (kind=%s)\n",
           CTR_ExitParked() ? "parked" : "voluntary");
#endif
}


// print display mode info if needed
void PrintDisplayModeInfo(void)
{
  // skip if timed out
  if( _pTimer->GetRealTimeTick() > (_tmDisplayModeChanged+sam_tmDisplayModeReport)) return;

  // cache some general vars
  SLONG slDPWidth  = pdp->GetWidth();
  SLONG slDPHeight = pdp->GetHeight();
  if( pdp->IsDualHead()) slDPWidth/=2;

  CDisplayMode dm;
  dm.dm_pixSizeI = slDPWidth;
  dm.dm_pixSizeJ = slDPHeight;
  // determine proper text scale for statistics display
  FLOAT fTextScale = (FLOAT)slDPWidth/640.0f;

  // get resolution
  CTString strRes;
  extern CTString _strPreferencesDescription;
  strRes.PrintF( "%dx%dx%s", slDPWidth, slDPHeight, (const char *) _pGfx->gl_dmCurrentDisplayMode.DepthString());
  if( dm.IsDualHead())   strRes += TRANS(" DualMonitor");
  if( dm.IsWideScreen()) strRes += TRANS(" WideScreen");
       if( _pGfx->gl_eCurrentAPI==GAT_OGL) strRes += " (OpenGL)";
#ifdef PLATFORM_WIN32
  else if( _pGfx->gl_eCurrentAPI==GAT_D3D) strRes += " (Direct3D)";
#endif

  CTString strDescr;
  strDescr.PrintF("\n%s (%s)\n", (const char *) _strPreferencesDescription, (const char *) RenderingPreferencesDescription(sam_iVideoSetup));
  strRes+=strDescr;
  // tell if application is started for the first time, or failed to set mode
  if( _iDisplayModeChangeFlag==0) {
    strRes += TRANS("Display mode set by default!");
  } else if( _iDisplayModeChangeFlag==2) {
    strRes += TRANS("Last mode set failed!");
  }

  // print it all
  pdp->SetFont( _pfdDisplayFont);
  pdp->SetTextScaling( fTextScale);
  pdp->SetTextAspect( 1.0f);
  pdp->PutText( strRes, slDPWidth*0.05f, slDPHeight*0.85f, _pGame->LCDGetColor(C_GREEN|255, "display mode"));
}

// do the main game loop and render screen
void DoGame(void)
{
#ifdef PLATFORM_3DS
  // patch 09: frame markers. The last F1 marker in the log before a
  // death names the call that died (Build 3 died mute). Build 5: the
  // window is the first 60 frames, not frame 1 -- Build 4's markers
  // stopped long before its death, leaving the dying frames
  // invisible (crash-analysis-build4.md).
  static INDEX sam3ds_ctDoGameFrames = 0;
  sam3ds_ctDoGameFrames++;
  const BOOL sam3ds_bF1 = (sam3ds_ctDoGameFrames<=60);
  const BOOL sam3ds_bF1Menu = (sam3ds_ctDoGameFrames<=60);
  if( sam3ds_bF1) CPrintF("SAM3DS F1 dogame\n");
  if( sam3ds_ctDoGameFrames==2) CPrintF("SAM3DS F1 frame2\n");
  // SAM3DS B31: witness -- the frame loop's own entry stamp.
  Sam3DSWitnessStamp( SAM3DS_WP_FRAME_BEGIN);
#endif
  #ifdef SINGLE_THREADED
    _pTimer->HandleTimerHandlers();
  #endif

  // set flag if not in game
  if( !_pGame->gm_bGameOn) _gmRunningGameMode = GM_NONE;

#ifdef PLATFORM_3DS
  // SAM3DS B23 (patch 30, class 75): frontend branch-predicate
  // watcher. Build 22's green screen rested on the render branch
  // below (world view vs the C_dGREEN full-screen fill) and on
  // WHICH predicate flipped it; that log carried neither value.
  // Log the full predicate whenever the computer state changes --
  // transitions are rare (a handful per session) -- so the next
  // occurrence is decidable from the log alone.
  {
    static int sam3ds_iPrevCompState = -1;
    const int iCompState = (int)_pGame->gm_csComputerState;
    if (iCompState != sam3ds_iPrevCompState) {
      CPrintF("SAM3DS B23 FRONTEND computer %d->%d mode=%d menuactive=%d menurendering=%d gameon=%d\n",
              sam3ds_iPrevCompState, iCompState,
              (int)_gmRunningGameMode, (int)bMenuActive,
              (int)bMenuRendering, (int)_pGame->gm_bGameOn);
      sam3ds_iPrevCompState = iCompState;
    }
  }
#endif

  if( (_gmRunningGameMode==GM_DEMO  && _pNetwork->IsDemoPlayFinished())
    ||(_gmRunningGameMode==GM_INTRO && _pNetwork->IsGameFinished())) {
    _pGame->StopGame();
    _gmRunningGameMode = GM_NONE;

    // load next demo
    StartNextDemo();
    if (!_bInAutoPlayLoop) {
      // start menu
      StartMenus();
    }
  }

  // do the main game loop
#ifdef PLATFORM_3DS
  // SAM3DS B26 (patch 33): sub-state trace -- TICK brackets the
  // whole game-loop call (world tick incl. DoAutoActions marker
  // dispatch lives inside it; the render half below is VIEW/SCENE/
  // WALK's territory). See Gfx_CTR.h for the census.
  CTR_TracePush( SAM3DS_TRACE_TICK);
#endif
  if( _gmRunningGameMode != GM_NONE) {
#ifdef PLATFORM_3DS
    // SAM3DS B35 (patch 42): TK_ENT -- at GameMainLoop's
    // doorstep, inside the existing TICK trace bracket: sets
    // the in-tick flag and captures the tick's start time and
    // chain index into the witness's working registers.
    {
      INDEX iChainEnt, iLastPAAEnt;
      Sam3DSChainState( &iChainEnt, &iLastPAAEnt);
      Sam3DSWitnessStamp( SAM3DS_WP_TK_ENT);
      Sam3DSWitnessTickBegin( iChainEnt);
    }
#endif
    _pGame->GameMainLoop();
#ifdef PLATFORM_3DS
    // SAM3DS B35 (patch 42): TK_EXIT -- folds the ledger,
    // emits the W31TK release line for a tick >= 2000 ms
    // (inside TickEnd, BEFORE this stamp, so the line precedes
    // the sampler's next W31 in both channels), clears the
    // in-tick flag.
    {
      INDEX iChainExit, iLastPAAExit;
      Sam3DSChainState( &iChainExit, &iLastPAAExit);
      Sam3DSWitnessTickEnd( iChainExit);
      Sam3DSWitnessStamp( SAM3DS_WP_TK_EXIT);
    }
#endif
  // if game is not started
  } else {
    // just handle broadcast messages
    _pNetwork->GameInactive();
  }
#ifdef PLATFORM_3DS
  CTR_TracePop( SAM3DS_TRACE_TICK);
#endif

  if (sam_iStartCredits>0) {
    Credits_On(sam_iStartCredits);
    sam_iStartCredits = 0;
  }
  if (sam_iStartCredits<0) {
    Credits_Off();
    sam_iStartCredits = 0;
  }
  if( _gmRunningGameMode==GM_NONE) {
    Credits_Off();
    sam_iStartCredits = 0;
  }

  // redraw the view
  if( !IsIconic(_hwndMain) && pdp!=NULL && pdp->Lock())
  {
#ifdef PLATFORM_3DS
    if( sam3ds_bF1) CPrintF("SAM3DS F1 lock\n");
    // SAM3DS B31: witness -- render half of the frame begins.
    Sam3DSWitnessStamp( SAM3DS_WP_RENDER_START);
#endif
#ifdef PLATFORM_3DS
    // SAM3DS B36 (patch 43, R1 -- class 75): latch watchdog.
    // Whatever road latched it, bMenuActive TRUE with
    // bMenuRendering FALSE while a game is on and the computer
    // is off is not a state the frontend can leave by itself
    // (the world branch is vetoed, the menu never draws). Two
    // seconds of it clears the latch and logs -- the session
    // under the fill survives.
    {
      static INDEX ctLatchFrames = 0;
      if (bMenuActive && !bMenuRendering && _pGame->gm_bGameOn
          && _pGame->gm_csComputerState==CS_OFF) {
        if (++ctLatchFrames == 120) {
          CPrintF("SAM3DS B36 R1 latch watchdog: menu active-not-rendering for 120 frames in-game -- clearing\n");
          StopMenus(FALSE);
          bMenuActive = FALSE;
          ctLatchFrames = 0;
        }
      } else {
        ctLatchFrames = 0;
      }
    }
#endif
    if( _gmRunningGameMode!=GM_NONE && !bMenuActive ) {
      // handle pretouching of textures and shadowmaps
      pdp->Unlock();
      _pGame->GameRedrawView( pdp, (_pGame->gm_csConsoleState!=CS_OFF || bMenuActive)?0:GRV_SHOWEXTRAS);
      pdp->Lock();
      _pGame->ComputerRender(pdp);
      pdp->Unlock();
      CDrawPort dpScroller(pdp, TRUE);
      dpScroller.Lock();
      if (Credits_Render(&dpScroller)==0) {
        Credits_Off();
      }
      dpScroller.Unlock();
      pdp->Lock();
    } else {
#ifdef PLATFORM_3DS
      if( sam3ds_bF1) CPrintF("SAM3DS F1 fill\n");
#endif
      pdp->Fill( _pGame->LCDGetColor(C_dGREEN|CT_OPAQUE, "bcg fill"));
    }

    // do menu
    if( bMenuRendering) {
      // clear z-buffer
#ifdef PLATFORM_3DS
      if( sam3ds_bF1) CPrintF("SAM3DS F1 fillz\n");
#endif
      pdp->FillZBuffer( ZBUF_BACK);
      // remember if we should render menus next tick
#ifdef PLATFORM_3DS
      if( sam3ds_bF1Menu) CPrintF("SAM3DS F1 menu-in\n");
      // patch 10/F3: a throwing menu frame degrades to the green Fill
      // background instead of reaching std::terminate (SE1 throws
      // char* on asset failures; DoGame has no other handler here)
      try {
        bMenuRendering = DoMenu(pdp);
      } catch (char *strError) {
        CPrintF("SAM3DS F1 DoMenu threw: %s\n", strError);
        bMenuRendering = FALSE;
        // SAM3DS B36 (patch 43, R1 -- class 75): the throw used
        // to leave bMenuActive latched TRUE with rendering off:
        // the view branch above requires !bMenuActive for the
        // world, so every later frame took the green Fill over
        // the live session -- B22's photo, permanently. A menu
        // that cannot render is not active: stop it here.
        StopMenus(FALSE);
        bMenuActive = FALSE;
        CPrintF("SAM3DS B36 R1 menu latch cleared after DoMenu throw\n");
      }
      if( sam3ds_bF1Menu) CPrintF("SAM3DS F1 menu-out\n");
#else
      bMenuRendering = DoMenu(pdp);
#endif
    }

    // print display mode info if needed
#ifdef PLATFORM_3DS
    if( sam3ds_bF1) CPrintF("SAM3DS F1 modeinfo\n");
    // patch 10/F3: same throw guard as DoMenu above
    try {
      PrintDisplayModeInfo();
    } catch (char *strError) {
      CPrintF("SAM3DS F1 PrintDisplayModeInfo threw: %s\n", strError);
    }
    if( sam3ds_bF1) CPrintF("SAM3DS F1 console\n");
#else
    PrintDisplayModeInfo();
#endif

    // render console
    _pGame->ConsoleRender(pdp);

    // done with all
    pdp->Unlock();

    // clear upper and lower parts of screen if in wide screen mode
    if( pdp==pdpWideScreen && pdpNormal->Lock()) {
      const PIX pixWidth  = pdpWideScreen->GetWidth();
      const PIX pixHeight = (pdpNormal->GetHeight() - pdpWideScreen->GetHeight()) /2;
      const PIX pixJOfs   = pixHeight + pdpWideScreen->GetHeight()-1;
      pdpNormal->Fill( 0, 0,       pixWidth, pixHeight, C_BLACK|CT_OPAQUE);
      pdpNormal->Fill( 0, pixJOfs, pixWidth, pixHeight, C_BLACK|CT_OPAQUE);
      pdpNormal->Unlock();
    }
    // show
#ifdef PLATFORM_3DS
    if( sam3ds_bF1) CPrintF("SAM3DS F1 swap\n");
    // SAM3DS B26: SWAP brackets the one call the flood never
    // re-enters -- its enter count vs TICK's is the frame's
    // completion ratio, readable from any heartbeat/OPEN.
    CTR_TracePush( SAM3DS_TRACE_SWAP);
    // SAM3DS B31: witness -- render is done; the swap is THE call
    // the flood never reaches, so the pair around it is the
    // witness's sharpest engine-layer edge.
    Sam3DSWitnessStamp( SAM3DS_WP_RENDER_END);
    Sam3DSWitnessStamp( SAM3DS_WP_SWAP_CALL);
#endif
    pvpViewPort->SwapBuffers();
#ifdef PLATFORM_3DS
    Sam3DSWitnessStamp( SAM3DS_WP_SWAP_RET);
    CTR_TracePop( SAM3DS_TRACE_SWAP);
#endif
  }
}

#ifdef PLATFORM_3DS
// SAM3DS B24 (patch 31, class 78): state snapshot for the frame
// watchdog in the CTR backend (Gfx_CTR.cpp). The watchdog fires
// from the draw path when draws continue but no frame completes
// for >2 s; the backend cannot see game state, so it asks here.
// The fields are the FRONTEND predicate set above plus the
// computer/console states and the player-action trail the player
// entity code maintains on the (shared, flavour-correct) world
// object: last marker action dispatched, drains, invoke pickups.
void Sam3DSWatchdogDescribe(char *pszBuf, int ctBuf)
{
  if (pszBuf == NULL || ctBuf <= 0) return;
  if (_pGame == NULL || _pNetwork == NULL) {
    snprintf(pszBuf, ctBuf, "mode=%d nogame", (int)_gmRunningGameMode);
    return;
  }
  // SAM3DS B26 (patch 33): part 1 of 2 -- the frontend predicates
  // only. The computer/console states and the PAA trail moved to
  // Sam3DSWatchdogTrail below: B25's single composed OPEN line
  // ran ~500 chars and the file lost everything past ~305, which
  // was exactly the trail (verdict build25 section 2).
  snprintf(pszBuf, ctBuf,
           "mode=%d menuactive=%d menurendering=%d gameon=%d",
           (int)_gmRunningGameMode, (int)bMenuActive,
           (int)bMenuRendering, (int)_pGame->gm_bGameOn);
}

// SAM3DS B26 (patch 33): part 2 of the watchdog state -- the
// computer/console states and the player-action trail, with the
// last dispatch's AGE in seconds (B24/B25 printed the raw tick,
// which no reader could age without the session's clock origin).
void Sam3DSWatchdogTrail(char *pszBuf, int ctBuf)
{
  if (pszBuf == NULL || ctBuf <= 0) return;
  if (_pGame == NULL || _pNetwork == NULL || _pTimer == NULL) {
    snprintf(pszBuf, ctBuf, "trail=nogame");
    return;
  }
  CWorld &wo = _pNetwork->ga_World;
  const FLOAT fAge = (wo.wo_tmSam3dsLastPAA >= 0.0f)
    ? (_pTimer->GetRealTimeTick() - wo.wo_tmSam3dsLastPAA) : -1.0f;
  snprintf(pszBuf, ctBuf,
           "computer=%d console=%d lastpaa=%d lastpaa_age=%.2fs "
           "drains=%d invokes=%d paachain=%d",
           (int)_pGame->gm_csComputerState,
           (int)_pGame->gm_csConsoleState,
           (int)wo.wo_iSam3dsLastPAA, fAge,
           (int)wo.wo_iSam3dsDrains, (int)wo.wo_iSam3dsInvokes,
           (int)wo.wo_iSam3dsPAAChain);
}

// SAM3DS B26 (patch 33, verdict build25 section 9.1(a)): the PAA
// trail for the heartbeat's HB2 companion line -- compact form of
// the same fields, so the last heartbeat before a flood carries
// the opening phase's most recent dispatch and its age.
void Sam3DSHeartbeatTrail(char *pszBuf, int ctBuf)
{
  if (pszBuf == NULL || ctBuf <= 0) return;
  if (_pGame == NULL || _pNetwork == NULL || _pTimer == NULL) {
    snprintf(pszBuf, ctBuf, "paa=nogame");
    return;
  }
  CWorld &wo = _pNetwork->ga_World;
  const FLOAT fAge = (wo.wo_tmSam3dsLastPAA >= 0.0f)
    ? (_pTimer->GetRealTimeTick() - wo.wo_tmSam3dsLastPAA) : -1.0f;
  snprintf(pszBuf, ctBuf, "paa=%d paaage=%.1fs dr=%d iv=%d chain=%d",
           (int)wo.wo_iSam3dsLastPAA, fAge,
           (int)wo.wo_iSam3dsDrains, (int)wo.wo_iSam3dsInvokes,
           (int)wo.wo_iSam3dsPAAChain);
}

// SAM3DS B30 (patch 37): the PREP hit accounting's phase test --
// has the current world's PAA (intro) chain completed? Reads the
// same latched flag the chain-end line prints from. No game or
// no network means there is no opening phase in progress, so
// the caller treats the hit as free play.
BOOL Sam3DSPrepChainDone(void)
{
  if (_pGame == NULL || _pNetwork == NULL) return TRUE;
  return _pNetwork->ga_World.wo_bSam3dsPAAChainDone;
}

// SAM3DS B34 (patch 41 section 6): the witness sampler's raw view
// of the PAA chain -- the same CWorld fields Sam3DSHeartbeatTrail
// formats for HB2, as plain INDEX reads the sampler (Gfx_CTR.cpp)
// can poll every sample without the stamp path. A chain advance
// is unambiguous forward progress of the opening script (a marker
// action dispatched), so the sampler's live= discriminator may
// count it as movement; mere WaitForever TENURE may not (patch 41
// section 6 gives the B31 EP3 counterexample). Returns -1/-1
// when there is no game/world yet. Plain aligned reads, written
// by the game thread -- the sampler's usual benign-race
// discipline, identical to its CTR_gLoadCounts reads.
void Sam3DSChainState( INDEX *piChain, INDEX *piLastPAA)
{
  if (_pGame == NULL || _pNetwork == NULL) {
    *piChain = -1;
    *piLastPAA = -1;
    return;
  }
  CWorld &wo = _pNetwork->ga_World;
  *piChain = wo.wo_iSam3dsPAAChain;
  *piLastPAA = wo.wo_iSam3dsLastPAA;
}
#endif


void TeleportPlayer(int iPosition)
{
  CTString strCommand;
  strCommand.PrintF( "cht_iGoToMarker = %d;", iPosition);
  _pShell->Execute(strCommand);
}


CTextureObject _toStarField;
static FLOAT _fLastVolume = 1.0f;
void RenderStarfield(CDrawPort *pdp, FLOAT fStrength)
{
  CTextureData *ptd = (CTextureData *)_toStarField.GetData();
  // skip if no texture
  if(ptd==NULL) return;

  PIX pixSizeI = pdp->GetWidth();
  PIX pixSizeJ = pdp->GetHeight();
  FLOAT fStretch = pixSizeI/640.0f;
  fStretch*=FLOAT(ptd->GetPixWidth())/ptd->GetWidth();

  PIXaabbox2D boxScreen(PIX2D(0,0), PIX2D(pixSizeI, pixSizeJ));
  MEXaabbox2D boxTexture(MEX2D(0, 0), MEX2D(pixSizeI/fStretch, pixSizeJ/fStretch));
  pdp->PutTexture(&_toStarField, boxScreen, boxTexture, LerpColor(C_BLACK, C_WHITE, fStrength)|CT_OPAQUE);
}


FLOAT RenderQuitScreen(CDrawPort *pdp, CViewPort *pvp)
{
  CDrawPort dpQuit(pdp, TRUE);
  CDrawPort dpWide;
  dpQuit.MakeWideScreen(&dpWide);
  // redraw the view
  if (!dpWide.Lock()) {
    return 0;
  }

  dpWide.Fill(C_BLACK|CT_OPAQUE);
  RenderStarfield(&dpWide, _fLastVolume);
  
  FLOAT fVolume = Credits_Render(&dpWide);
  _fLastVolume = fVolume;

  dpWide.Unlock();
  pvp->SwapBuffers();

  return fVolume;
}
void QuitScreenLoop(void)
{

  Credits_On(3);
  CSoundObject soMusic;
  try {
    _toStarField.SetData_t(CTFILENAME("Textures\\Background\\Night01\\Stars01.tex"));
    soMusic.Play_t(CTFILENAME("Music\\Credits.mp3"), SOF_NONGAME|SOF_MUSIC|SOF_LOOP);
  } catch (char *strError) {
    CPrintF("%s\n", strError);
  }
  // while it is still running
  FOREVER {
    FLOAT fVolume = RenderQuitScreen(pdp, pvpViewPort);
    if (fVolume<=0) {
      return;
    }
    // assure we can listen to non-3d sounds
    soMusic.SetVolume(fVolume, fVolume);
    _pSound->UpdateSounds();
    // while there are any messages in the message queue
    MSG msg;
    while(PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
      // if it is not a keyboard or mouse message
      if(msg.message==WM_LBUTTONDOWN||
         msg.message==WM_RBUTTONDOWN||
         msg.message==WM_KEYDOWN
#if defined(PLATFORM_PSVITA) || defined(PLATFORM_3DS)
         ||msg.message==WM_JOYBUTTONDOWN
#endif
        ) {
        return;
      }
    }

    //_pTimer->Sleep(5);

    #ifdef SINGLE_THREADED
      _pTimer->HandleTimerHandlers();
    #endif
  }
}


int SubMain( HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
  SAM3DS_BOOTMARK("M3-submain");
  (void)hPrevInstance;

  if( !Init( hInstance, nCmdShow, lpCmdLine )) return FALSE;

  // initialy, application is running and active, console and menu are off
  _bRunning    = TRUE;
  _bQuitScreen = TRUE;
  _pGame->gm_csConsoleState  = CS_OFF;
  _pGame->gm_csComputerState = CS_OFF;
//  bMenuActive    = FALSE;
//  bMenuRendering = FALSE;
#ifdef PLATFORM_3DS
  // SAM3DS B41 (patch 48): the init span's last bracket -- in B40
  // this loop was never entered and nothing said so.
  CPrintF("SAM3DS B41 INITSPAN main loop entry\n");
#endif
  // while it is still running
  while( _bRunning && _fnmModToLoad=="")
  {
    // while there are any messages in the message queue
    MSG msg;
    while( PeekMessage( &msg, NULL, 0, 0, PM_REMOVE)) {
#if defined(PLATFORM_PSVITA) || defined(PLATFORM_3DS)
      // snoop through joystick events and use them to control the menus, if any are up
      JoyMenuEvent(msg);
#endif

      // if it is not a mouse message
      if( !(msg.message>=WM_MOUSEFIRST && msg.message<=WM_MOUSELAST) ) {
        // if not system key messages
        if( !((msg.message==WM_KEYDOWN && msg.wParam==VK_F10)
            ||msg.message==WM_SYSKEYDOWN)) {
          // dispatch it
          TranslateMessage(&msg);
          DispatchMessage(&msg);
        }
      }

      // system commands (also send by the application itself)
#ifdef PLATFORM_WIN32
      if( msg.message==WM_SYSCOMMAND)
      {
        switch( msg.wParam & ~0x0F) {
        // if should minimize
        case SC_MINIMIZE:
          if( _bWindowChanging) break;
          _bWindowChanging  = TRUE;
          _bReconsiderInput = TRUE;
          // if allowed, not already paused and only in single player game mode
          if( sam_bPauseOnMinimize && !_pNetwork->IsPaused() && _gmRunningGameMode==GM_SINGLE_PLAYER) {
            // pause game
            _pNetwork->TogglePause();
          }
          // if in full screen
          if( sam_bFullScreenActive) {
            // reset display mode and minimize window
            _pGfx->ResetDisplayMode();
            ShowWindow(_hwndMain, SW_MINIMIZE);
          // if not in full screen
          } else {
            // just minimize the window
            ShowWindow(_hwndMain, SW_MINIMIZE);
          }
          break;
        // if should restore
        case SC_RESTORE:
          if( _bWindowChanging) break;
          _bWindowChanging  = TRUE;
          _bReconsiderInput = TRUE;
          // if in full screen
          if( sam_bFullScreenActive) {
            ShowWindow(_hwndMain, SW_SHOWNORMAL);
            // set the display mode once again
            StartNewMode( (GfxAPIType)sam_iGfxAPI, sam_iDisplayAdapter, sam_iScreenSizeI, sam_iScreenSizeJ,
                          (enum DisplayDepth)sam_iDisplayDepth, sam_bFullScreenActive);
          // if not in full screen
          } else {
            // restore window
            ShowWindow(_hwndMain, SW_SHOWNORMAL);
          }
          break;
        // if should maximize
        case SC_MAXIMIZE:
          if( _bWindowChanging) break;
          _bWindowChanging  = TRUE;
          _bReconsiderInput = TRUE;
          // go to full screen
          StartNewMode( (GfxAPIType)sam_iGfxAPI, sam_iDisplayAdapter, sam_iScreenSizeI, sam_iScreenSizeJ,
                        (enum DisplayDepth)sam_iDisplayDepth, TRUE);
          ShowWindow( _hwndMain, SW_SHOWNORMAL);
          break;
        }
      }
#else
      STUBBED("SDL2 can handle these events");
#endif

      // toggle full-screen on alt-enter
      if( msg.message==WM_SYSKEYDOWN && msg.wParam==VK_RETURN && !IsIconic(_hwndMain)) {
        // !!! FIXME: SDL doesn't need to rebuild the GL context here to toggle fullscreen.
        STUBBED("SDL doesn't need to rebuild the GL context here...");
        StartNewMode( (GfxAPIType)sam_iGfxAPI, sam_iDisplayAdapter, sam_iScreenSizeI, sam_iScreenSizeJ,
                      (enum DisplayDepth)sam_iDisplayDepth, !sam_bFullScreenActive);

        if (_pInput != NULL) // rcg02042003 hack for SDL vs. Win32.
          _pInput->ClearRelativeMouseMotion();
      }

      // if application should stop
      if( msg.message==WM_QUIT || msg.message==WM_CLOSE) {
#ifdef PLATFORM_3DS
        // Build 19 class-44: on 3DS this message is how a HOME
        // press arrives (SDL's n3ds pump pushes SDL_QUIT when
        // aptMainLoop() fails) -- capture which kind it is.
        Sam3DSCaptureExitKind( "WM_QUIT");
#endif
        // stop running
        _bRunning = FALSE;
        _bQuitScreen = FALSE;
      }

#ifdef PLATFORM_WIN32
      // if application is deactivated or minimized
      if( (msg.message==WM_ACTIVATE && (LOWORD(msg.wParam)==WA_INACTIVE || HIWORD(msg.wParam)))
       ||  msg.message==WM_CANCELMODE
       ||  msg.message==WM_KILLFOCUS
       || (msg.message==WM_ACTIVATEAPP && !msg.wParam)) {
        // if application is running and in full screen mode
        if( !_bWindowChanging && _bRunning) {
          // minimize if in full screen 
          if( sam_bFullScreenActive) PostMessage(NULL, WM_SYSCOMMAND, SC_MINIMIZE, 0);
          // just disable input if not in full screen 
          else _pInput->DisableInput();
        }
      }
      // if application is activated or minimized
      else if( (msg.message==WM_ACTIVATE && (LOWORD(msg.wParam)==WA_ACTIVE || LOWORD(msg.wParam)==WA_CLICKACTIVE))
            ||  msg.message==WM_SETFOCUS
            || (msg.message==WM_ACTIVATEAPP && msg.wParam)) {
        // enable input back again if needed
        _bReconsiderInput = TRUE;
      }
#endif

      if (msg.message==WM_KEYDOWN && msg.wParam==VK_ESCAPE && 
        (_gmRunningGameMode==GM_DEMO || _gmRunningGameMode==GM_INTRO)) {
        _pGame->StopGame();
        _gmRunningGameMode=GM_NONE;
      }

      if (_pGame->gm_csConsoleState==CS_TALK && msg.message==WM_KEYDOWN && msg.wParam==VK_ESCAPE) {
        if (_pInput != NULL) // rcg02042003 hack for SDL vs. Win32.
          _pInput->ClearRelativeMouseMotion();
        _pGame->gm_csConsoleState = CS_OFF;
        msg.message=WM_NULL;
      }

      BOOL bMenuForced = (_gmRunningGameMode==GM_NONE && 
        (_pGame->gm_csConsoleState==CS_OFF || _pGame->gm_csConsoleState==CS_TURNINGOFF));
      BOOL bMenuToggle = (msg.message==WM_KEYDOWN && msg.wParam==VK_ESCAPE 
        && (_pGame->gm_csComputerState==CS_OFF || _pGame->gm_csComputerState==CS_ONINBACKGROUND));
#ifdef PLATFORM_3DS
      // SAM3DS B36 (patch 43, R1 -- class 75): the keyboard-path
      // half of the NETRICSA-exit double-consumption. B23's
      // swallow covered the press arriving through JoyMenuEvent;
      // the same press can also arrive HERE as a raw Escape
      // keydown (the input layer's own mapping), after the fade
      // reached CS_OFF, and toggle the menus on over the live
      // session. If the polled exit's swallow marker is armed
      // and fresh, this Escape IS that press: consume it and
      // disarm. (The marker's button mask names pad buttons;
      // on this path any fresh marker + Escape is the exit
      // press by construction -- the computer was on when it
      // was armed and only the exit arms it.)
      if (bMenuToggle && _pGame->gm_tmNetricsaSwallowArm >= 0.0f) {
        const FLOAT tmAge = _pTimer->GetRealTimeTick()
                          - _pGame->gm_tmNetricsaSwallowArm;
        if (tmAge <= 2.0f) {
          CPrintF( "SAM3DS B36 R1 netricsa-exit-swallow key=escape dt=%.3f\n",
                   tmAge);
          _pGame->gm_tmNetricsaSwallowArm = -1.0f;
          _pGame->gm_ulNetricsaSwallowButtons = 0;
          msg.message = WM_NULL;
          bMenuToggle = FALSE;
        } else {
          _pGame->gm_tmNetricsaSwallowArm = -1.0f;
          _pGame->gm_ulNetricsaSwallowButtons = 0;
        }
      }
#endif
      if( !bMenuActive) {
        if( bMenuForced || bMenuToggle) {
          // if console is active
          if( _pGame->gm_csConsoleState==CS_ON || _pGame->gm_csConsoleState==CS_TURNINGON) {
            // deactivate it
            _pGame->gm_csConsoleState = CS_TURNINGOFF;
            _iAddonExecState = 0;
          }
          // delete key down message so menu would not exit because of it
          msg.message=WM_NULL;
          // start menu
          StartMenus();
        }
      } else {
        if (bMenuForced && bMenuToggle && pgmCurrentMenu->gm_pgmParentMenu == NULL) {
          // delete key down message so menu would not exit because of it
          msg.message=WM_NULL;
        }
      }

      // if neither menu nor console is running
      if (!bMenuActive && (_pGame->gm_csConsoleState==CS_OFF || _pGame->gm_csConsoleState==CS_TURNINGOFF)) {
        // if current menu is not root
        if (!IsMenusInRoot()) {
          // start current menu
          StartMenus();
        }
      }

      if (sam_bMenuSave) {
        sam_bMenuSave = FALSE;
        StartMenus("save");
      }
      if (sam_bMenuLoad) {
        sam_bMenuLoad = FALSE;
        StartMenus("load");
      }
      if (sam_bMenuControls) {
        sam_bMenuControls = FALSE;
        StartMenus("controls");
      }
      if (sam_bMenuHiScore) {
        sam_bMenuHiScore = FALSE;
        StartMenus("hiscore");
      }

      // interpret console key presses
      if (_iAddonExecState==0) {
        if (msg.message==WM_KEYDOWN) {
          _pGame->ConsoleKeyDown(msg);
          if (_pGame->gm_csConsoleState!=CS_ON) {
            _pGame->ComputerKeyDown(msg);
          }
        } else if (msg.message==WM_KEYUP) {
          // special handler for talk (not to invoke return key bind)
          if( msg.wParam==VK_RETURN && _pGame->gm_csConsoleState==CS_TALK)
          {
            if (_pInput != NULL) // rcg02042003 hack for SDL vs. Win32.
              _pInput->ClearRelativeMouseMotion();
            _pGame->gm_csConsoleState = CS_OFF;
          }
        } else if (msg.message==WM_CHAR) {
          _pGame->ConsoleChar(msg);
        }
        if (msg.message==WM_LBUTTONDOWN
          ||msg.message==WM_RBUTTONDOWN
          ||msg.message==WM_LBUTTONDBLCLK
          ||msg.message==WM_RBUTTONDBLCLK
          ||msg.message==WM_LBUTTONUP
          ||msg.message==WM_RBUTTONUP) {
          if (_pGame->gm_csConsoleState!=CS_ON) {
            _pGame->ComputerKeyDown(msg);
          }
        }
      }
      // if menu is active and no input on
      if( bMenuActive && !_pInput->IsInputEnabled()) {
        // pass keyboard/mouse messages to menu
        if(msg.message==WM_KEYDOWN) {
          MenuOnKeyDown( msg.wParam);
        } else if (msg.message==WM_LBUTTONDOWN || msg.message==WM_LBUTTONDBLCLK) {
          MenuOnKeyDown(VK_LBUTTON);
        } else if (msg.message==WM_RBUTTONDOWN || msg.message==WM_RBUTTONDBLCLK) {
          MenuOnKeyDown(VK_RBUTTON);
        } else if (msg.message==WM_MOUSEMOVE) {
          MenuOnMouseMove(LOWORD(msg.lParam), HIWORD(msg.lParam));
#ifndef WM_MOUSEWHEEL
 #define WM_MOUSEWHEEL 0x020A
#endif
        } else if (msg.message==WM_MOUSEWHEEL) {
          SWORD swDir = SWORD(UWORD(HIWORD(msg.wParam)));
          if (swDir>0) {
            MenuOnKeyDown(11);
          } else if (swDir<0) {
            MenuOnKeyDown(10);
          }
        } else if (msg.message==WM_CHAR) {
          MenuOnChar(msg);
        }
      }

      // if toggling console
      BOOL bConsoleKey = sam_bToggleConsole || msg.message==WM_KEYDOWN && 
            // !!! FIXME: rcg11162001 This sucks.
            // FIXME: DG: we could use SDL_SCANCODE_GRAVE ?
        #ifdef PLATFORM_UNIX
        (msg.wParam == SDLK_BACKQUOTE
        #else
        (MapVirtualKey(msg.wParam, 0)==41 // scan code for '~'
        #endif
        || msg.wParam==VK_F1 || (msg.wParam==VK_ESCAPE && _iAddonExecState==3));
      if(bConsoleKey && !_bDefiningKey)
      {
        sam_bToggleConsole = FALSE;
        if( _iAddonExecState==3) _iAddonExecState = 0;
        // if it is up, or pulling up
        if( _pGame->gm_csConsoleState==CS_OFF || _pGame->gm_csConsoleState==CS_TURNINGOFF) {
          // start it moving down and disable menu
          _pGame->gm_csConsoleState = CS_TURNINGON;
          // stop all IFeel effects
          IFeel_StopEffect(NULL);
          if( bMenuActive) {
            StopMenus(FALSE);
          }
        // if it is down, or dropping down
        } else if( _pGame->gm_csConsoleState==CS_ON || _pGame->gm_csConsoleState==CS_TURNINGON) {
          // start it moving up
          _pGame->gm_csConsoleState = CS_TURNINGOFF;
        }
      }

      if (_pShell->GetINDEX("con_bTalk") && _pGame->gm_csConsoleState==CS_OFF) {
        _pShell->SetINDEX("con_bTalk", FALSE);
        _pGame->gm_csConsoleState = CS_TALK;
      }

      // if pause pressed
      if (msg.message==WM_KEYDOWN && msg.wParam==VK_PAUSE) {
        // toggle pause
        _pNetwork->TogglePause();
      }

#ifdef PLATFORM_WIN32
      // if command sent from external application
      if (msg.message==WM_COMMAND) {
        // if teleport player
        if (msg.wParam==1001) {
          // teleport player
          TeleportPlayer(msg.lParam);
          // restore
          PostMessage(NULL, WM_SYSCOMMAND, SC_RESTORE, 0);
        }
      }
#endif

      // if demo is playing
      if (_gmRunningGameMode==GM_DEMO ||
          _gmRunningGameMode==GM_INTRO ) {
        // check if escape is pressed
        BOOL bEscape = (msg.message==WM_KEYDOWN && msg.wParam==VK_ESCAPE);
        // check if console-invoke key is pressed
        BOOL bTilde = (msg.message==WM_KEYDOWN && 
          (msg.wParam==VK_F1 ||
            // !!! FIXME: ugly.
            #ifdef PLATFORM_UNIX
              msg.wParam == SDLK_BACKQUOTE
            #else
              MapVirtualKey(msg.wParam, 0)==41 // scan code for '~'
            #endif
          ));
        // check if any key is pressed
        BOOL bAnyKey = (
          (msg.message==WM_KEYDOWN && (msg.wParam==VK_SPACE || msg.wParam==VK_RETURN))|| 
          msg.message==WM_LBUTTONDOWN||msg.message==WM_RBUTTONDOWN);

        // if escape is pressed
        if (bEscape) {
          // stop demo
          _pGame->StopGame();
          _bInAutoPlayLoop = FALSE;
          _gmRunningGameMode = GM_NONE;
        // if any other key is pressed except console invoking
        } else if (bAnyKey && !bTilde) {
          // if not in menu or in console
          if (!bMenuActive && !bMenuRendering && _pGame->gm_csConsoleState==CS_OFF) {
            // skip to next demo
            _pGame->StopGame();
            _gmRunningGameMode = GM_NONE;
            StartNextDemo();        
          }
        }
      }

    } // loop while there are messages

#ifdef PLATFORM_3DS
    // SAM3DS B32 (patch 39): witness -- the event pump has
    // drained; the span [PACING -> PUMP_DONE] was the loop
    // condition plus this pump (PeekMessage over the SDL shim).
    Sam3DSWitnessStamp( SAM3DS_WP_PUMP_DONE);
#endif
    // when all messages are removed, window has surely changed
    _bWindowChanging = FALSE;

    // get real cursor position
    if( _pGame->gm_csComputerState!=CS_OFF && _pGame->gm_csComputerState!=CS_ONINBACKGROUND) {
      POINT pt;
#ifdef PLATFORM_PSVITA
      // inject our fake mouse position
      _flMousePos[0] = Clamp(_flMousePos[0] + _flMouseDelta[0], 0.f, 960.f);
      _flMousePos[1] = Clamp(_flMousePos[1] + _flMouseDelta[1], 0.f, 544.f);
      pt.x = _flMousePos[0];
      pt.y = _flMousePos[1];
#else
      ::GetCursorPos(&pt);
      ::ScreenToClient(_hwndMain, &pt);
#endif
      _pGame->ComputerMouseMove(pt.x, pt.y);
    }
#ifdef PLATFORM_3DS
    // SAM3DS B33 (patch 40): witness -- housekeeping occupant 1
    // (cursor block + ComputerMouseMove; the block above runs
    // only while the computer is on) is done.
    Sam3DSWitnessStamp( SAM3DS_WP_HK_CURSOR);
#endif

    // if addon is to be executed
    if (_iAddonExecState==1) {
      // print header and start console
      CPrintF(TRANSV("---- Executing addon: '%s'\n"), (const char*)_fnmAddonToExec);
      sam_bToggleConsole = TRUE;
      _iAddonExecState = 2;
    // if addon is ready for execution
    } else if (_iAddonExecState==2 && _pGame->gm_csConsoleState == CS_ON) {
      // execute it
      CTString strCmd;
      strCmd.PrintF("include \"%s\"", (const char*)_fnmAddonToExec);
      _pShell->Execute(strCmd);
      CPrintF(TRANSV("Addon done, press Escape to close console\n"));
      _iAddonExecState = 3;
    }
#ifdef PLATFORM_3DS
    // SAM3DS B33 (patch 40): witness -- housekeeping occupant 2
    // (the addon-exec state machine) is done.
    Sam3DSWitnessStamp( SAM3DS_WP_HK_ADDON);
#endif

    // automaticaly manage input enable/disable toggling
    UpdateInputEnabledState();
    // automaticaly manage pause toggling
    UpdatePauseState();
#ifdef PLATFORM_3DS
    // SAM3DS B33 (patch 40): witness -- housekeeping occupant 3
    // (UpdateInputEnabledState + UpdatePauseState -- the
    // stretch's two unconditional calls) is done.
    Sam3DSWitnessStamp( SAM3DS_WP_HK_INPUTSTATE);
#endif
#ifdef PLATFORM_3DS
    // SAM3DS (patch 12): the stock bMenuForced -> StartMenus() gate
    // lives INSIDE the message pump above, and the SDL PeekMessage
    // shim only returns for real input events. On 3DS the queue sits
    // empty until the first keypress, so the main menu never started
    // at boot in Builds 3-5 -- it appeared only when Nate first
    // touched a control (crash-analysis-build5.md, Finding 2). On PC
    // messages flow constantly, so the gate effectively runs per
    // frame there. Evaluate the same gate once per frame here, with
    // the stock condition and the stock StartMenus() entry point --
    // no state is skipped, the menu comes up at boot as on PC.
    if( !bMenuActive && _gmRunningGameMode==GM_NONE
        && (_pGame->gm_csConsoleState==CS_OFF || _pGame->gm_csConsoleState==CS_TURNINGOFF)) {
      StartMenus();
      CPrintF( TRANS("SAM3DS B21 menus started (per-frame gate)\n"));
    }
    // SAM3DS B33 (patch 40): witness -- housekeeping occupant 4
    // (the per-frame StartMenus gate; inert in-game) is done.
    Sam3DSWitnessStamp( SAM3DS_WP_HK_MENUGATE);
#endif
#ifdef PLATFORM_3DS
    // SAM3DS TOUCHKB lane: bottom-screen touch keyboard/mouse
    // overlay (testing utility). Per-frame: poll touch, inject any
    // events (consumed by next frame's pump), draw the bottom
    // surface (STATUS or KB) inside the frame DoGame is about to
    // render -- the same seam discipline as the loading bar.
    TouchKB_Frame();
#endif
    // notify game whether menu is active
    _pGame->gm_bMenuOn = bMenuActive;

#ifdef PLATFORM_3DS
    // SAM3DS B33 (patch 40): witness -- housekeeping occupant 5
    // (TouchKB_Frame + the gm_bMenuOn store) is done. TouchKB is
    // the stretch's prime suspect (patch 40 section 4): a park
    // whose last stamp is HK_MENUGATE sits inside it.
    Sam3DSWitnessStamp( SAM3DS_WP_HK_TOUCHKB);
    // SAM3DS B32 (patch 39): witness -- the post-pump
    // housekeeping (cursor/computer mouse, addon exec,
    // UpdateInputEnabledState, UpdatePauseState, the per-frame
    // StartMenus gate, TouchKB_Frame) is done; the next stamp
    // inside is DoGame's own FRAME_BEGIN.
    Sam3DSWitnessStamp( SAM3DS_WP_INPUT_DONE);
#endif
    // do the main game loop and render screen
    DoGame();

#ifdef PLATFORM_3DS
    // SAM3DS B32 (patch 39): witness -- DoGame has returned. The
    // caller segment -- the segment Build 31's terminal park sat
    // in, unnamed (verdict-build31 section 7) -- starts here;
    // the span [SWAP_RET -> LOOP_HEAD] was DoGame's post-swap
    // tail alone.
    Sam3DSWitnessStamp( SAM3DS_WP_LOOP_HEAD);
#endif
    // limit current frame rate if neeeded
    LimitFrameRate();
#ifdef PLATFORM_3DS
    // SAM3DS B32 (patch 39): witness -- the frame pacer has
    // returned; the span [LOOP_HEAD -> PACING] was
    // LimitFrameRate alone (the segment's only computed sleep --
    // patch 39 names it the prime suspect, unfixed by design).
    Sam3DSWitnessStamp( SAM3DS_WP_PACING);
#endif

  } // end of main application loop

  _pInput->DisableInput();
  _pGame->StopGame();
  
  // invoke quit screen if needed
  if( _bQuitScreen && _fnmModToLoad=="") QuitScreenLoop();

#ifdef PLATFORM_3DS
  // SAM3DS (patch 22, Build 16): FREEGUARD v5 per-class uncapped
  // counters at exit (the state-done print is in CWorld::Load_t).
  // Printed here, before End() tears the engine/console down, so
  // the line actually reaches build19.log on a clean quit.
  Sam3DSPrintGuardCounts("exit");
#endif

  End();
  return TRUE;
}

void CheckModReload(void)
{
#ifdef PLATFORM_WIN32
  if (_fnmModToLoad!="") {
#ifndef NDEBUG
    CTString strDebug = "Debug\\";
#else
    CTString strDebug = "";
#endif
    CTString strCommand = _fnmApplicationPath+"Bin\\"+strDebug+"SeriousSam.exe";
    //+mod "+_fnmModToLoad.FileName()+"\"";
    CTString strMod = _fnmModToLoad.FileName();
    const char *argv[7];
    argv[0] = strCommand;
    argv[1] = "+game";
    argv[2] = strMod;
    argv[3] = NULL;
    if (_strModServerJoin!="") {
      argv[3] = "+connect";
      argv[4] = _strModServerJoin;
      argv[5] = "+quickjoin";
      argv[6] = NULL;
    }

    _execv(strCommand, argv);
    MessageBoxA(0, "Error launching the Mod!\n", "Serious Sam", MB_OK|MB_ICONERROR);
  }
#elif defined(PLATFORM_PSVITA)
  if (_fnmModToLoad!="") {
    const char *argv[7];
    CTString strMod = _fnmModToLoad.FileName();
    argv[0] = "+game";
    argv[1] = strMod;
    argv[2] = NULL;
    if (_strModServerJoin!="") {
      argv[2] = "+connect";
      argv[3] = _strModServerJoin;
      argv[4] = "+quickjoin";
      argv[5] = NULL;
    }
    sceAppMgrLoadExec("app0:/eboot.bin", (char **)argv, NULL);
  }
#else
    STUBBED("reload ourself?");
#endif
}

void CheckTeaser(void)
{
#ifdef PLATFORM_WIN32
  CTFileName fnmTeaser = _fnmApplicationPath+CTString("Bin\\AfterSam.exe");
  if (fopen(fnmTeaser, "r")!=NULL) {
    Sleep(500);
    _execl(fnmTeaser, "\""+fnmTeaser+"\"", NULL);
  }
#else
    STUBBED("load teaser");
#endif
}

void CheckBrowser(void)
{
  if (_strURLToVisit!="") {
    RunBrowser(_strURLToVisit);
  }
}


int CommonMainline( HINSTANCE hInstance, HINSTANCE hPrevInstance,
			LPSTR lpCmdLine, int nCmdShow)
{
  SAM3DS_BOOTMARK("M2-common");
  int iResult;
  CTSTREAM_BEGIN {
    iResult = SubMain(hInstance, hPrevInstance, lpCmdLine, nCmdShow);
  } CTSTREAM_END;
  
  CheckModReload();

  CheckTeaser();

  CheckBrowser();

  return iResult;
}



#ifdef PLATFORM_WIN32

int PASCAL WinMain( HINSTANCE hInstance, HINSTANCE hPrevInstance,
			LPSTR lpCmdLine, int nCmdShow)
{
  argv0 = new char[MAX_PATH];
  memset(argv0, '\0', sizeof (argv0));
  GetModuleFileName(NULL, argv0, MAX_PATH-1);
  const int rc = CommonMainline(hInstance, hPrevInstance, lpCmdLine, nCmdShow);
  delete[] argv0;
  argv0 = NULL;
  return rc;
}

#else


// !!! FIXME: rcg01052002 This should really get dumped to the game's
// !!! FIXME: rcg01052002  console so it's in the log file, too.
#ifdef BETAEXPIRE
static inline void check_beta(void)
{
  bool bail = false;

  setbuf(stderr, NULL);
  fprintf(stderr, "\n\n\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "*********************************************************\n");

  if ( time(NULL) > (BETAEXPIRE + 30 * 24 * 60 * 60) ) {
    fprintf(stderr,
            "Sorry, but this beta of the game has expired, and will no\n"
            " longer run. This is to prevent tech support on out-of-date\n"
            " and prerelease versions of the game. Please go to\n"
            " http://www.croteam.com/ for information on getting a release\n"
            " version that does not expire.\n");
    bail = true;
  } else {
    fprintf(stderr, "     Warning: This is a beta version of SERIOUS SAM.\n");
  }

  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "\n\n\n");

  if (bail) {
    _exit(0);
  }
} // check_beta
#endif


// !!! FIXME: rcg01102002 This should really get dumped to the game's
// !!! FIXME: rcg01102002  console so it's in the log file, too.
#ifdef PROFILING_ENABLED
static inline void warn_profiling(void)
{
  setbuf(stderr, NULL);
  fprintf(stderr, "\n\n\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "      Warning: Profiling is enabled in this binary!\n");
  fprintf(stderr, "         DO NOT SHIP A BINARY WITH THIS ENABLED!\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "*********************************************************\n");
  fprintf(stderr, "\n\n\n");
} // check_beta
#endif



#ifdef PLATFORM_3DS
unsigned int _sam3ds_uFpscrBoot = 0;   // B48: FPSCR as the kernel handed it over
#endif
int main(int argc, char **argv)
{
  // SAM3DS B19 LOADTIMER: boot mark -- first statement of main,
  // before everything (group-file mount happens much later, in
  // InitStreams during SE_InitEngine). The console does not exist
  // yet, so this call prints nothing; it establishes the t=0
  // baseline every later LOADTIMER / STAGE line is measured from.
  Sam3DSLoadMark("boot");
  SAM3DS_BOOTMARK("M1-main");
  SAM3DS_INSTALL_DEATH_CAPTURE();   // patch 09: name aborts in build19.log
#ifdef PLATFORM_3DS
  /* SAM3DS B48 (patch 55, item 3): VFP11 "RunFast". The ARM11's VFP
   * does not handle denormal numbers in hardware: each one traps to
   * the kernel's support code, hundreds of cycles per operation.
   * Flush-to-zero (FZ, bit 24) and default-NaN (DN, bit 25) keep
   * every float op in hardware; the rounding mode is left as is.
   * The old value is logged (B48 FPSCR) so the log shows whether
   * this changed anything. Main thread only (FPSCR is per thread). */
  {
    unsigned int uFpscr;
    __asm__ __volatile__( "vmrs %0, fpscr" : "=r"(uFpscr));
    const unsigned int uNew = uFpscr | (1u<<24) | (1u<<25);
    __asm__ __volatile__( "vmsr fpscr, %0" : : "r"(uNew));
    _sam3ds_uFpscrBoot = uFpscr;
  }
#endif
  #ifdef BETAEXPIRE
    // !!! FIXME: This is Unix-centric (at least, non-win32) if put in main().
    check_beta();
  #endif

  #ifdef PROFILING_ENABLED
    // !!! FIXME: This is Unix-centric (at least, non-win32) if put in main().
    warn_profiling();
  #endif

#ifdef PLATFORM_3DS
  // patch 08/F1: a CIA launch hands main() argc==0, argv==NULL
  // (libctru only fabricates argv for argument-carrying .3dsx
  // launches). Build 1 died on the stock line below: dumps 17/18
  // fault at SDL_main+0x10, `ldr r2, [r1]` with r1==NULL and
  // argc==0 -- argv[0] dereferenced a NULL argv before anything
  // else ran (see phase1/symbolication-build1.md).
  if (argc>0 && argv!=NULL && argv[0]!=NULL) {
    argv0 = argv[0];
  } else {
    argv0 = (char *) "ssam";
  }
#else
  argv0 = argv[0];
#endif

  CTString cmdLine;
  for (int i = 1; i < argc; i++) {
#ifdef PLATFORM_3DS
    if (argv==NULL || argv[i]==NULL) continue;  // patch 08/F1: never feed CTString a NULL
#endif
    cmdLine += " \"";
    cmdLine += argv[i];
    cmdLine += "\"";
  }

  return(CommonMainline(NULL, NULL, (char *) ((const char *) cmdLine), 0));
}

#endif


// try to start a new display mode
BOOL TryToSetDisplayMode( enum GfxAPIType eGfxAPI, INDEX iAdapter, PIX pixSizeI, PIX pixSizeJ,
                          enum DisplayDepth eColorDepth, BOOL bFullScreenMode)
{
  CDisplayMode dmTmp;
  dmTmp.dm_ddDepth = eColorDepth;
  CPrintF( TRANS("  Starting display mode: %dx%dx%s (%s)\n"),
           pixSizeI, pixSizeJ, (const char *) dmTmp.DepthString(),
           bFullScreenMode ? TRANS("fullscreen") : TRANS("window"));

  // mark to start ignoring window size/position messages until settled down
  _bWindowChanging = TRUE;
  
  // destroy canvas if existing
  _pGame->DisableLoadingHook();
  if( pvpViewPort!=NULL) {
    _pGfx->DestroyWindowCanvas( pvpViewPort);
    pvpViewPort = NULL;
    pdpNormal = NULL;
  }

  // close the application window
  CloseMainWindow();

  // try to set new display mode
  BOOL bSuccess;
  if( bFullScreenMode) {
#ifdef SE1_D3D
    if( eGfxAPI==GAT_D3D) OpenMainWindowFullScreen( pixSizeI, pixSizeJ);
#endif // SE1_D3D
    bSuccess = _pGfx->SetDisplayMode( eGfxAPI, iAdapter, pixSizeI, pixSizeJ, eColorDepth);
#ifdef PLATFORM_3DS
    // stock code opens the window only for GAT_OGL/GAT_D3D; with GAT_NONE
    // _hwndMain would stay NULL and CreateWindowCanvas(NULL) reads garbage.
    // SAM3DS (patch 12): GAT_CTR added -- StartNewMode upgrades GAT_NONE
    // to GAT_CTR before this call, so without it the reopen never fired
    // for the renderer: _hwndMain stayed NULL, the canvas viewport's
    // vp_hWnd was NULL, CViewPort::SwapBuffers() early-returned forever
    // and CTR_EndFrame never ran (Builds 3-5; crash-analysis-build5.md).
    if( bSuccess && (eGfxAPI==GAT_OGL || eGfxAPI==GAT_NONE || eGfxAPI==GAT_CTR)) OpenMainWindowFullScreen( pixSizeI, pixSizeJ);
#else
    if( bSuccess && eGfxAPI==GAT_OGL) OpenMainWindowFullScreen( pixSizeI, pixSizeJ);
#endif
  } else {
#ifdef SE1_D3D
    if( eGfxAPI==GAT_D3D) OpenMainWindowNormal( pixSizeI, pixSizeJ);
#endif // SE1_D3D
    bSuccess = _pGfx->ResetDisplayMode( eGfxAPI);
#ifdef PLATFORM_3DS
    if( bSuccess && (eGfxAPI==GAT_OGL || eGfxAPI==GAT_NONE || eGfxAPI==GAT_CTR)) OpenMainWindowNormal( pixSizeI, pixSizeJ);
#else
    if( bSuccess && eGfxAPI==GAT_OGL) OpenMainWindowNormal( pixSizeI, pixSizeJ);
#endif
#ifdef SE1_D3D
    if( bSuccess && eGfxAPI==GAT_D3D) ResetMainWindowNormal();
#endif // SE1_D3D
  }

  // if new mode was set
  if( bSuccess) {
    // create canvas
    ASSERT( pvpViewPort==NULL);
    ASSERT( pdpNormal==NULL);
    _pGfx->CreateWindowCanvas( _hwndMain, &pvpViewPort, &pdpNormal);
#ifdef PLATFORM_3DS
    // SAM3DS (patch 12): a NULL vp_hWnd makes CViewPort::SwapBuffers()
    // a no-op and silently kills frame pairing (Builds 3-5). Print the
    // handles so the state is on record in every future log.
    CPrintF( TRANS("SAM3DS B21 canvas: hwndMain=%p vp_hWnd=%p\n"),
             (void*)_hwndMain,
             (pvpViewPort!=NULL) ? (void*)pvpViewPort->vp_hWnd : NULL);
#endif

    // erase context of both buffers (for the sake of wide-screen)
    pdp = pdpNormal;
    if( pdp!=NULL && pdp->Lock()) {
      pdp->Fill(C_BLACK|CT_OPAQUE);
      pdp->Unlock();
      pvpViewPort->SwapBuffers();
      pdp->Lock();
      pdp->Fill(C_BLACK|CT_OPAQUE);
      pdp->Unlock();
      pvpViewPort->SwapBuffers();
    }

    // lets try some wide screen screaming :)
    const PIX pixYBegAdj = pdp->GetHeight() * 21/24;
    const PIX pixYEndAdj = pdp->GetHeight() * 3/24;
    const PIX pixXEnd    = pdp->GetWidth();
    pdpWideScreen = new CDrawPort( pdp, PIXaabbox2D( PIX2D(0,pixYBegAdj), PIX2D(pixXEnd, pixYEndAdj)));
    pdpWideScreen->dp_fWideAdjustment = 9.0f / 12.0f;
    if( sam_bWideScreen) pdp = pdpWideScreen;

    // initial screen fill and swap, just to get context running
    BOOL bSuccess = FALSE;
    if( pdp!=NULL && pdp->Lock()) {
      pdp->Fill(_pGame->LCDGetColor(C_dGREEN|CT_OPAQUE, "bcg fill"));
      pdp->Unlock();
      pvpViewPort->SwapBuffers();
      bSuccess = TRUE;
    }
    _pGame->EnableLoadingHook(pdp);

    // if the mode is not working, or is not accelerated
#ifdef PLATFORM_3DS
    // GAT_NONE never sets GLF_HASACCELERATION (it has no driver); on 3DS
    // the null backend is the intended mode, not a failure.
    if( !bSuccess || (eGfxAPI!=GAT_NONE && !_pGfx->IsCurrentModeAccelerated()))
#else
    if( !bSuccess || !_pGfx->IsCurrentModeAccelerated())
#endif
    { // report error
      CPrintF( TRANS("This mode does not support hardware acceleration.\n"));
      // destroy canvas if existing
      if( pvpViewPort!=NULL) {
        _pGame->DisableLoadingHook();
        _pGfx->DestroyWindowCanvas( pvpViewPort);
        pvpViewPort = NULL;
        pdpNormal = NULL;
      }
      // close the application window
      CloseMainWindow();
      // report failure
      return FALSE;
    }

    // remember new settings
    sam_bFullScreenActive = bFullScreenMode;
    sam_iScreenSizeI = pixSizeI;
    sam_iScreenSizeJ = pixSizeJ;
    sam_iDisplayDepth = eColorDepth;
    sam_iDisplayAdapter = iAdapter;
    sam_iGfxAPI = eGfxAPI;

    // report success
    return TRUE;
  // if couldn't set new mode
  } else {
    // close the application window
    CloseMainWindow();
    // report failure
    return FALSE;
  }
}


// list of possible display modes for recovery 
const INDEX aDefaultModes[][3] =
{ // color, API, adapter
#ifdef PLATFORM_3DS
  { DD_DEFAULT, GAT_NONE, 0},  // 3DS: the null backend IS the primary mode
#endif
  { DD_DEFAULT, GAT_OGL, 0},
  { DD_16BIT,   GAT_OGL, 0},
  { DD_16BIT,   GAT_OGL, 1}, // 3dfx Voodoo2
#ifdef SE1_D3D
  { DD_DEFAULT, GAT_D3D, 0},
  { DD_16BIT,   GAT_D3D, 0},
  { DD_16BIT,   GAT_D3D, 1},
#endif // SE1_D3D
};
const INDEX ctDefaultModes = ARRAYCOUNT(aDefaultModes);

// start new display mode
void StartNewMode( enum GfxAPIType eGfxAPI, INDEX iAdapter, PIX pixSizeI, PIX pixSizeJ,
                   enum DisplayDepth eColorDepth, BOOL bFullScreenMode)
{
#ifdef PLATFORM_3DS
  // SAM3DS (Phase 2): the null backend was Phase 1 scaffolding. A request
  // for GAT_NONE -- the compiled-in default, and the value baked into
  // PersistentSymbols.ini files written by Builds 1/2 -- is upgraded to
  // the citro3d renderer here, so every caller (boot, menu, mode
  // changes) lands on GAT_CTR. The recovery loop below still has its
  // GAT_NONE row as a fallback if the CTR mode-set ever fails.
  if( eGfxAPI==GAT_NONE) {
    eGfxAPI = GAT_CTR;
    CPrintF( TRANS("SAM3DS: GAT_NONE requested; upgrading to GAT_CTR (citro3d renderer)\n"));
  }
  // SAM3DS B21 MODELLOCK (utilization audit; session audit 5.4 belt):
  // the 3DS has exactly one display -- the native 400x240 CTR target.
  // Pin the API, the size and fullscreen here, at the choke point
  // every caller funnels through (boot, Video Options APPLY, console
  // ApplyVideoMode, scripts), so no settings path can tear the
  // renderer down into the null/OGL backend (the APPLY landmine) or
  // move the canvas off the native resolution (which today holds by
  // default-value luck, not by lock). Each coercion logs itself.
  if( eGfxAPI != GAT_CTR) {
    CPrintF( TRANS("SAM3DS B21 MODELLOCK api=%d -> GAT_CTR\n"), (int)eGfxAPI);
    eGfxAPI = GAT_CTR;
  }
  if( pixSizeI != 400 || pixSizeJ != 240) {
    CPrintF( TRANS("SAM3DS B21 MODELLOCK size=%dx%d -> 400x240\n"),
             (int)pixSizeI, (int)pixSizeJ);
    pixSizeI = 400;
    pixSizeJ = 240;
  }
  if( !bFullScreenMode) {
    CPrintF( TRANS("SAM3DS B21 MODELLOCK windowed -> fullscreen\n"));
    bFullScreenMode = TRUE;
  }
#endif // PLATFORM_3DS

  CPrintF( TRANS("\n* START NEW DISPLAY MODE ...\n"));

  // try to set the mode
  BOOL bSuccess = TryToSetDisplayMode( eGfxAPI, iAdapter, pixSizeI, pixSizeJ, eColorDepth, bFullScreenMode);

  // if failed
  if( !bSuccess)
  {
    // report failure and reset to default resolution
    _iDisplayModeChangeFlag = 2;  // failure
    CPrintF( TRANS("Requested display mode could not be set!\n"));
    pixSizeI = 640;
    pixSizeJ = 480;
    bFullScreenMode = TRUE;
    // try to revert to one of recovery modes
    for( INDEX iMode=0; iMode<ctDefaultModes; iMode++) {
      eColorDepth = (DisplayDepth)aDefaultModes[iMode][0];
      eGfxAPI     = (GfxAPIType)  aDefaultModes[iMode][1];
      iAdapter    =               aDefaultModes[iMode][2];
      CPrintF(TRANSV("\nTrying recovery mode %d...\n"), iMode);
      bSuccess = TryToSetDisplayMode( eGfxAPI, iAdapter, pixSizeI, pixSizeJ, eColorDepth, bFullScreenMode);
      if( bSuccess) break;
    }
    // if all failed
    if( !bSuccess) {
      FatalError(TRANS(
        "Cannot set display mode!\n"
        "Serious Sam was unable to find display mode with hardware acceleration.\n"
        "Make sure you install proper drivers for your video card as recommended\n"
        "in documentation and set your desktop to 16 bit (65536 colors).\n"
        "Please see ReadMe file for troubleshooting information.\n"));
    }

  // if succeeded
  } else {
    _iDisplayModeChangeFlag = 1;  // all ok
  }

  // apply 3D-acc settings
  ApplyGLSettings(FALSE);
#ifdef PLATFORM_3DS
  Sam3DSApplyVideoPreset(FALSE);   // see above: the 3DS PREFERENCES
#endif

  // remember time of mode setting
  _tmDisplayModeChanged = _pTimer->GetRealTimeTick();
}
