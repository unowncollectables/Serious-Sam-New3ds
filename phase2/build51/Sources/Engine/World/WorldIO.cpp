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

#include <Engine/StdH.h>

#include <Engine/Base/Console.h>   // SAM3DS patch 17: CPrintF for the LOAD markers
#include <Engine/Graphics/TexPrep_CTR.h>  // SAM3DS B29 (patch 36): prep worker spawn
#include <Engine/Base/Memory.h>    // SAM3DS patch 20: Sam3DSRegWindow / Sam3DSFreeGuardSkipped
#include <Engine/Base/Stream.h>
#ifdef PLATFORM_3DS
#include <Engine/Base/ReadWindow_CTR.h>
#endif
#include <Engine/Math/Float.h>
#include <Engine/World/World.h>
#include <Engine/World/WorldEditingProfile.h>
#include <Engine/World/WorldSettings.h>
#include <Engine/Entities/EntityClass.h>
#include <Engine/Entities/Precaching.h>
#include <Engine/Templates/DynamicContainer.cpp>
#include <Engine/Brushes/BrushArchive.h>
#include <Engine/Terrain/TerrainArchive.h>
#include <Engine/Base/ProgressHook.h>
#include <Engine/Network/Network.h>
#include <Engine/Templates/StaticArray.cpp>
#include <Engine/Terrain/Terrain.h>
#ifdef PLATFORM_3DS
#include <Engine/Graphics/Texture.h>
#include <Engine/Templates/Stock_CTextureData.h>
#include <Engine/Network/LevelChange.h>
extern void Sam3DSStockLock(void);
extern void Sam3DSStockUnlock(void);
extern BOOL Sam3DSCanTrimLevelTextures(void);
extern ULONG Sam3DSLevelTextureFreeKB(void);
extern void Sam3DSClearSaveSeed38();
extern void Sam3DSRememberSaveSeed38(const CTFileName &, SLONG, CTStream &);
#endif


// SAM3DS B19 (load-profiling audit): LOADTIMER marks + sub-timer
// printers. Sam3DSLoadMark / Sam3DSLoadElapsedMs are defined in
// Engine/Base/Memory.cpp, Sam3DSPrintUploadStats in
// Engine/Graphics/Gfx_wrapper_CTR.cpp (accumulator inside
// UploadTexture_CTR) and Sam3DSPrintStreamStats in
// Engine/Base/Stream.cpp (accumulator inside CTFileStream::Open_t);
// all declared extern here to keep this lane inside its file domain.
extern void Sam3DSLoadMark( const char *strStage );
extern SLONG Sam3DSLoadElapsedMs(void);
#ifdef PLATFORM_3DS
// SAM3DS B33 (patch 40): flood-witness external emit (defined in
// Gfx_CTR.cpp, declared in Engine/Graphics/Witness_CTR.h) -- the
// LOADSTATE sub-stage mirrors below ride it, so the load's
// internal phase boundaries reach the witness channels with the
// same dt values the engine log gets. (The LOADTIMER marks are
// mirrored centrally in Sam3DSLoadMark itself.)
extern void Sam3DSWitnessPrintf( const char *strFormat, ...);
#endif
extern void Sam3DSPrintUploadStats( const char *strTag );
extern void Sam3DSPrintStreamStats( const char *strTag );
#ifdef PLATFORM_3DS
// SAM3DS B36 (patch 43, L2): the obtain-split window control
// (Engine/Base/ObtainSplit.cpp).
extern void Sam3DSObtainSplitBegin(void);
extern void Sam3DSObtainSplitEnd(BOOL bComplete);
#endif

#ifdef PLATFORM_3DS
// SAM3DS B19 (lane BAR convergence write-sites): bottom-bar load
// counters. Layout-identical local declaration of CTR_LoadCounts
// (Gfx_CTR.h) + the CTR_gLoadCounts extern -- the same pattern
// GameMP/LoadingHook.cpp uses, avoiding a <3ds.h> include in this
// TU (Gfx_CTR.h pulls <3ds.h>, whose PrintConsole typedef is a
// known clash risk in engine TUs). Keep in sync with Gfx_CTR.h.
struct CTR_LoadCounts {
  FLOAT fCompleted;
  INDEX iDone;
  INDEX iTotal;
  BOOL  bCountsValid;
  INDEX iKind;               // SAM3DS B21: 0 = none, 1 = files, 2 = entities
  char  szDescription[64];
};
extern CTR_LoadCounts CTR_gLoadCounts;
#endif // PLATFORM_3DS

#define WORLDSTATEVERSION_NOCLASSCONTAINER 9
#define WORLDSTATEVERSION_MULTITEXTURING 8
#define WORLDSTATEVERSION_SHADOWSPERMIP 7
#define WORLDSTATEVERSION_CURRENT WORLDSTATEVERSION_NOCLASSCONTAINER

CWorld *_pwoCurrentLoading = NULL;  // world that is currently loading
BOOL _bReadEntitiesByID = FALSE;

extern BOOL _bPortalSectorLinksPreLoaded;
extern BOOL _bEntitySectorLinksPreLoaded;
extern BOOL _bFileReplacingApplied;

/*
 * Save entire world (both brushes  current state).
 */
void CWorld::Save_t(const CTFileName &fnmWorld) // throw char *
{
  // create the file
  CTFileStream strmFile;
  strmFile.Create_t(fnmWorld);

  // save engine build
  _pNetwork->WriteVersion_t(strmFile);

  // write the world to the file
  Write_t(&strmFile);
}

/*
 * Load entire world (both brushes and current state).
 */
void CWorld::Load_t(const CTFileName &fnmWorld) // throw char *
{
  // SAM3DS patch 17 (Build 11, lane-b-level-audit.md marker d1): LOAD
  // brackets -- a New Game attempt must be provable from the log
  // whichever way it ends (success below, throw -> LOAD FAILED).
  CPrintF( TRANS("SAM3DS B21 LOAD begin world=%s\n"), (const char *)fnmWorld);
  // SAM3DS B19 LOADTIMER: load-begin mark (t is since the boot mark).
  Sam3DSLoadMark("load-begin");
  // SAM3DS (patch 20, Build 14): open the allocation-registry window
  // for the whole load (brushes + dictionary + entity creation +
  // state read) so FreeMemory/ResizeMemory can cross-check every
  // block the load allocates against the header malloc wrote for it.
  Sam3DSRegWindow(TRUE);
  try {

#ifdef PLATFORM_3DS
  if (_pNetwork && this==&_pNetwork->ga_World) Sam3DSClearSaveSeed38();
#endif
  // remember the file
  wo_fnmFileName = fnmWorld;
  // open the file
#ifdef PLATFORM_3DS
  Sam3DSWindowedFileReader strmFile;
#else
  CTFileStream strmFile;
#endif
  strmFile.Open_t(fnmWorld);
#ifdef PLATFORM_3DS
  // ZIP streams have a complete in-memory entry already: leave
  // that path on the existing direct-copy implementation.
  CTFileName physical;
  if (ExpandFilePath(EFP_READ,fnmWorld,physical)==EFP_FILE)
    strmFile.EnableWindow();
#endif

  // check engine build allowing reinit
  BOOL bNeedsReinit;
  _pNetwork->CheckVersion_t(strmFile, TRUE, bNeedsReinit);

  // read the world from the file
  Read_t(&strmFile);

#ifdef PLATFORM_3DS
  if (strmFile.IsWindowed())
    CPrintF("SAM3DS WORLDWINDOW pages=%u logicalbytes=%llu world=%s\n",
        strmFile.FillCount(),strmFile.CopiedBytes(),(const char*)fnmWorld);
#endif
  // close the file
  strmFile.Close();

  // if reinit is needed
  if (bNeedsReinit) {
    // reinitialize
    SetProgressDescription(TRANS("converting from old version"));
    CallProgressHook_t(0.0f);
    ReinitializeEntities();
    CallProgressHook_t(1.0f);
    // reinitialize
    SetProgressDescription(TRANS("saving converted file"));
    CallProgressHook_t(0.0f);
    Save_t(fnmWorld);
    CallProgressHook_t(1.0f);
  }

  Sam3DSRegWindow(FALSE);
  CPrintF( TRANS("SAM3DS B21 LOAD state done / game on (freeguard skipped=%d)\n"),
           (int)Sam3DSFreeGuardSkipped());
  // SAM3DS (patch 22, Build 16): FREEGUARD v5 per-class uncapped
  // counters at state done (the exit print is in SubMain).
  Sam3DSPrintGuardCounts("LOAD state done");
  // SAM3DS B19 LOADTIMER: state-done mark + the upload and stream
  // sub-timer totals for the whole load (the memory sub-timers rode
  // the REGWINDOW close line printed by Sam3DSRegWindow above).
  Sam3DSLoadMark("state-done");
  Sam3DSPrintUploadStats("state-done");
  Sam3DSPrintStreamStats("state-done");
#ifdef PLATFORM_3DS
  // SAM3DS B29 (patch 36): gameplay begins -- spawn the texture
  // prep worker (core 2). It is joined again at the entry of the
  // next Sam3DSParPreload_t load window, so it never contends
  // with the ParallelPreload pair.
  Sam3DSTexPrepStart();
#endif

  } catch (char *strError) {
    Sam3DSRegWindow(FALSE);
    CPrintF( TRANS("SAM3DS B21 LOAD FAILED: %s\n"), strError);
    throw;
  }
}

/*
 * Write entire world (both brushes and current state).
 */
void CWorld::Write_t(CTStream *postrm) // throw char *
{
  // need high FPU precision
  CSetFPUPrecision FPUPrecision(FPT_53BIT);

  // delete all predictor entities before saving
  UnmarkForPrediction();
  DeletePredictors();

  // lock all arrays and containers
  LockAll();

  postrm->WriteID_t("WRLD"); // 'world'
  // write the world brushes to the file
  WriteBrushes_t(postrm);
  // write current world state to the file
  WriteState_t(postrm);
  postrm->WriteID_t("WEND"); // 'world end'

  // unlock all arrays and containers
  UnlockAll();
}


/*
 * Read entire world (both brushes and current state).
 */
void CWorld::Read_t(CTStream *pistrm) // throw char *
{
  _pfWorldEditingProfile.IncrementAveragingCounter();
  _bFileReplacingApplied = FALSE;

  // need high FPU precision
  CSetFPUPrecision FPUPrecision(FPT_53BIT);

  // clear eventual old data in the world
  Clear();

  // lock all arrays and containers
  LockAll();

  pistrm->ExpectID_t("WRLD"); // 'world'
  // read the world brushes from the file
  ReadBrushes_t(pistrm);
  // SAM3DS patch 17: brushes are in (the memory-risk phase is past)
  CPrintF( TRANS("SAM3DS B21 LOAD brushes done\n"));
  // SAM3DS B19 LOADTIMER: brushes-done mark + upload sub-timers so
  // far (most load-window uploads happen by this point).
  Sam3DSLoadMark("brushes-done");
  Sam3DSPrintUploadStats("brushes-done");
  // read current world state from the file
  ReadState_t(pistrm);
  pistrm->ExpectID_t("WEND"); // 'world end'

  // unlock all arrays and containers
  UnlockAll();

  if( _bFileReplacingApplied)
    WarningMessage("Some of files needed to load world have been replaced while loading");
}

/*
 * Load just world brushes from a file with entire world information.
 */
void CWorld::LoadBrushes_t(const CTFileName &fnmWorld) // throw char *
{
#ifdef PLATFORM_3DS
  if (_pNetwork && this==&_pNetwork->ga_World) Sam3DSClearSaveSeed38();
#endif
  // remember the file
  wo_fnmFileName = fnmWorld;
  // open the file
#ifdef PLATFORM_3DS
  Sam3DSWindowedFileReader strmFile;
#else
  CTFileStream strmFile;
#endif
  strmFile.Open_t(fnmWorld);
#ifdef PLATFORM_3DS
  CTFileName physical;
  if (ExpandFilePath(EFP_READ,fnmWorld,physical)==EFP_FILE)
    strmFile.EnableWindow();
#endif

  // check engine build disallowing reinit
  BOOL bNeedsReinit;
  _pNetwork->CheckVersion_t(strmFile, FALSE, bNeedsReinit);
  ASSERT(!bNeedsReinit);

  strmFile.ExpectID_t("WRLD"); // 'world'
  // read the world brushes from the file
  ReadBrushes_t(&strmFile);
#ifdef PLATFORM_3DS
  if (strmFile.IsWindowed())
    CPrintF("SAM3DS QUICKLOAD brush reads=%u bytes=%llu world=%s\n",
      strmFile.FillCount(),strmFile.CopiedBytes(),(const char *)fnmWorld);
#endif
}

#ifdef PLATFORM_3DS
// File layout: the brush dictionary's DEND is followed by the state
// section's DPOS. Inspect only bounded plain dictionaries; old worlds
// and imported state dictionaries keep the existing brush-only policy.
// This pass reads names only, never obtains or creates an asset.
static INDEX Sam3DSPinNextStateTextures(CTStream &stream,
                                        CTextureData **pins, INDEX &ctKept)
{
  const SLONG saved=stream.GetPos_t();
  const SLONG end=stream.GetStreamSize();
  const SLONG next=stream.strm_slDictionaryPos;
  const INDEX first=ctKept;
  BOOL complete=FALSE;
  if (next<=saved || next>end-8) return 0;
  try {
    stream.SetPos_t(next);
    if (stream.GetID_t()==CChunkID("DPOS")) {
      SLONG off=0;
      stream>>off;
      if (off>next && off<=end-12) {
        stream.SetPos_t(off);
        if (stream.GetID_t()==CChunkID("DICT")) {
          INDEX names=0;
          stream>>names;
          if (names>=0 && names<=1024) {
            BOOL valid=TRUE;
            for (INDEX i=0; i<names; ++i) {
              if (stream.GetPos_t()>end-8 || stream.GetID_t()!=CChunkID("DFNM")) {
                valid=FALSE; break;
              }
              SLONG len=0;
              stream>>len;
              char name[512];
              if (len<0 || len>=(SLONG)sizeof(name) || len>end-stream.GetPos_t()) {
                valid=FALSE; break;
              }
              if (len) stream.Read_t(name,len);
              name[len]=0;
              if (len<4 || strcasecmp(name+len-4,".tex")!=0) continue;
              CTString originalName(name);
              CTFileName fnm(originalName);
              CTextureData *tex=_pTextureStock->st_ntObjects.Find(fnm);
              if (tex!=NULL && !tex->IsUsed()) {
                tex->MarkUsed();
                pins[ctKept++]=tex;
              }
            }
            complete=valid && stream.GetPos_t()<=end-4
                           && stream.GetID_t()==CChunkID("DEND");
          }
        }
      }
    }
  } catch (char *) {
    // The normal reader remains responsible for detecting bad files.
  }
  stream.SetPos_t(saved);
  if (!complete) while(ctKept>first) pins[--ctKept]->MarkUnused();
  return ctKept-first;
}
#endif

/*
 * Read world brushes from stream.
 */
void CWorld::ReadBrushes_t( CTStream *istrm)// throw char *
{
  _pfWorldEditingProfile.StartTimer(CWorldEditingProfile::PTI_READBRUSHES);

  // must be in 53bit mode when managing brushes
  CSetFPUPrecision FPUPrecision(FPT_53BIT);
  
  ReadInfo_t(istrm, FALSE);

  SetProgressDescription(TRANS("loading world textures"));
#ifdef PLATFORM_3DS
  // SAM3DS B19 BAR: texture stage counts are NOT published -- the
  // stage's real work units are texture uploads (the LOAD lane's
  // accumulator in UploadTexture_CTR), but no honest total is
  // knowable before the stage runs, so bCountsValid stays FALSE
  // and the bar shows label + fraction only for this stage. No
  // total is invented.
  CTR_gLoadCounts.bCountsValid = FALSE;
#endif
  CallProgressHook_t(0.0f);
  // read the brushes from the file
  _pwoCurrentLoading = this;
  istrm->DictionaryReadBegin_t();
#ifdef PLATFORM_3DS
  // Old world references have been released by Read_t. Protect the
  // next brush dictionary's resident textures before trimming; that
  // avoids the broad trim's immediate shared texture reload surge.
  const ULONG ulBefore = Sam3DSLevelTextureFreeKB();
  const INDEX ctIncoming = istrm->strm_afnmDictionary.Count();
  if (_pTextureStock!=NULL && _lphCurrent==LCP_SIGNALLED && ulBefore<32*1024
      && ctIncoming>0 && ctIncoming<=1024) {
    Sam3DSTexPrepStop();
    if (Sam3DSCanTrimLevelTextures()) {
      CTextureData *aptdPins[2048];
      INDEX ctKept=0;
      Sam3DSStockLock();
      for( INDEX i=0; i<ctIncoming; ++i) {
        CTextureData *ptd = _pTextureStock->st_ntObjects.Find(istrm->strm_afnmDictionary[i]);
        if (ptd!=NULL && !ptd->IsUsed()) {
          ptd->MarkUsed();
          aptdPins[ctKept++] = ptd;
        }
      }
      const INDEX ctPinned = ctKept;
      const INDEX ctStatePinned = Sam3DSPinNextStateTextures(*istrm,aptdPins,ctKept);
      _pTextureStock->FreeUnused();
      while (ctKept>0) aptdPins[--ctKept]->MarkUnused();
      Sam3DSStockUnlock();
      CPrintF("SAM3DS LEVELTEX brush trim linearkb=%u->%u pins=%d statepins=%d\n",
              (unsigned)ulBefore, (unsigned)Sam3DSLevelTextureFreeKB(), (int)ctPinned, (int)ctStatePinned);
    }
  }
#endif
  istrm->DictionaryPreload_t();
  CallProgressHook_t(1.0f);
  // SAM3DS B19 LOADTIMER: brush-dictionary preload (textures) done.
  Sam3DSLoadMark("preload-textures");
  SetProgressDescription(TRANS("loading brushes"));
  CallProgressHook_t(0.0f);
  wo_baBrushes.Read_t(istrm);
  CallProgressHook_t(1.0f);
  // SAM3DS B19 LOADTIMER: brushes read.
  Sam3DSLoadMark("preload-brushes");

  // if there are some terrains in world
  if(istrm->PeekID_t()==CChunkID("TRAR")) { // 'terrain archive'
    SetProgressDescription(TRANS("loading terrains"));
    CallProgressHook_t(0.0f);
    wo_taTerrains.Read_t(istrm);
    CallProgressHook_t(1.0f);
    // SAM3DS B19 LOADTIMER: terrains read (mark only when present).
    Sam3DSLoadMark("preload-terrains");
  }

  istrm->DictionaryReadEnd_t();
  _pwoCurrentLoading = NULL;
  _pfWorldEditingProfile.StopTimer(CWorldEditingProfile::PTI_READBRUSHES);
}

/*
 * Write world brushes to stream.
 */
void CWorld::WriteBrushes_t( CTStream *ostrm) // throw char *
{
  WriteInfo_t(ostrm);

  // write the brushes to the file
  ostrm->DictionaryWriteBegin_t(CTString(""), 0);
  wo_baBrushes.Write_t(ostrm);
  wo_taTerrains.Write_t(ostrm);
  ostrm->DictionaryWriteEnd_t();
}

/*
 * Read current world state from stream.
 */
void CWorld::ReadState_t( CTStream *istr) // throw char *
{
  _pfWorldEditingProfile.StartTimer(CWorldEditingProfile::PTI_READSTATE);
  // must be in 24bit mode when managing entities
  CSetFPUPrecision FPUPrecision(FPT_24BIT);

  CTmpPrecachingNow tpn;
  _bReadEntitiesByID = FALSE;

  SetProgressDescription(TRANS("loading models"));
  CallProgressHook_t(0.0f);
#ifdef PLATFORM_3DS
  const bool liveWorld=_pNetwork && this==&_pNetwork->ga_World;
  if (liveWorld) Sam3DSClearSaveSeed38();
  // Only a real base .wld's own dictionary can seed a future save.
  // Loading an existing save uses the normal import path.
  const bool seed=liveWorld && CTFileName(istr->GetDescription()).FileExt()==".wld"
    && istr->PeekID_t()==CChunkID("DPOS");
#endif
  wo_slStateDictionaryOffset = istr->DictionaryReadBegin_t();
#ifdef PLATFORM_3DS
  if (seed) Sam3DSRememberSaveSeed38(wo_fnmFileName,wo_slStateDictionaryOffset,*istr);
#endif
  istr->DictionaryPreload_t();
  CallProgressHook_t(1.0f);
  // SAM3DS B19 LOADTIMER: state-dictionary preload done.
  Sam3DSLoadMark("state-preload");
  istr->ExpectID_t("WSTA"); // world state

  // read the version number
  INDEX iSavedVersion;
  (*istr)>>iSavedVersion;
  // if the version number is the newest
  if(iSavedVersion==WORLDSTATEVERSION_CURRENT) {
    // read current version
    ReadState_new_t(istr);

  // if the version number is not the newest
  } else {

    // if the version can be converted
    if(iSavedVersion==WORLDSTATEVERSION_CURRENT-1) {
      // show warning
//      WarningMessage(
//        "World state version was %d (old).\n"
//        "Auto-converting to version %d.",
//        iSavedVersion, WORLDSTATEVERSION_CURRENT);
      // read previous version
      ReadState_old_t(istr);
    // if the version can be converted
    } else if(iSavedVersion==WORLDSTATEVERSION_CURRENT-2) {
      // show warning
      WarningMessage(
        TRANS("World state version was %d (very old).\n"
        "Auto-converting to version %d."),
        iSavedVersion, WORLDSTATEVERSION_CURRENT);
      // read previous version
      ReadState_veryold_t(istr);
    } else {
      // report error
      ThrowF_t(
        TRANS("World state version is %d (unsupported).\n"
        "Current supported version is %d."),
        iSavedVersion, WORLDSTATEVERSION_CURRENT);
    }
  }
  // SAM3DS B23 LOADSTATE (patch 30): the last sub-stage of the
  // LOAD-state segment -- dictionary close-out plus the entity
  // precache -- timed on its own (see ReadState_new_t for the
  // other sub-stages). Measure only; nothing here changes.
  {
    const SLONG slPrecacheStartMs = Sam3DSLoadElapsedMs();
    istr->DictionaryReadEnd_t();

    SetProgressDescription(TRANS("precaching"));
    CallProgressHook_t(0.0f);
    // precache data needed by entities
    if( gam_iPrecachePolicy==PRECACHE_SMART) {
      PrecacheEntities_t();
    }
    CallProgressHook_t(1.0f);
    CPrintF("SAM3DS B23 LOADSTATE sub=precache dt=%d\n",
            (int)(Sam3DSLoadElapsedMs()-slPrecacheStartMs));
#ifdef PLATFORM_3DS
    // SAM3DS B33: witness mirror (see the extern block above).
    Sam3DSWitnessPrintf( "W31LOAD sub=precache dt=%d",
                         (int)(Sam3DSLoadElapsedMs()-slPrecacheStartMs));
#endif
  }

  _pfWorldEditingProfile.StopTimer(CWorldEditingProfile::PTI_READSTATE);
}

/*
 * Read current world state from stream -- preprevious version.
 */
void CWorld::ReadState_veryold_t( CTStream *istr) // throw char *
{
  // read the world description
  (*istr)>>wo_strDescription;
  // read the world background color
  (*istr)>>wo_colBackground;

  INDEX ienBackgroundViewer = -1;
  // if background viewer entity is saved here
  if (istr->PeekID_t() == CChunkID("BGVW")) {
    // read background viewer entity index
    istr->ExpectID_t("BGVW"); // background viewer
    (*istr)>>ienBackgroundViewer;
  } else {
    BOOL bUseBackgroundTexture;
    (*istr)>>(SLONG &)bUseBackgroundTexture;

    // read the world background texture name
    CTString strBackgroundTexture;
    (*istr)>>strBackgroundTexture;   // saved as string to bypass dependency catcher
    // skip the 6 dummy texture names used for dependencies
    CTFileName fnmDummy;
    (*istr)>>fnmDummy>>fnmDummy>>fnmDummy
           >>fnmDummy>>fnmDummy>>fnmDummy;
  }

  // if backdrop image data is saved here
  if (istr->PeekID_t() == CChunkID("BRDP")) {
    // read backdrop image data
    istr->ExpectID_t("BRDP"); // backdrop
    (*istr)>>wo_strBackdropUp;
    (*istr)>>wo_strBackdropFt;
    (*istr)>>wo_strBackdropRt;
    (*istr)>>wo_fUpW>>wo_fUpL>>wo_fUpCX>>wo_fUpCZ;
    (*istr)>>wo_fFtW>>wo_fFtH>>wo_fFtCX>>wo_fFtCY;
    (*istr)>>wo_fRtL>>wo_fRtH>>wo_fRtCZ>>wo_fRtCY;
  }

  // if backdrop object name is saved here
  if (istr->PeekID_t() == CChunkID("BDRO")) {
    // read backdrop object name
    istr->ExpectID_t("BDRO"); // backdrop object
    (*istr)>>wo_strBackdropObject;
  }

  // if viewer position should be loaded
  if (istr->PeekID_t() == CChunkID("VWPS")) {
    istr->ExpectID_t("VWPS"); // viewer position
    (*istr)>>wo_plFocus;
    (*istr)>>wo_fTargetDistance;
  }

  istr->ExpectID_t("SHAN"); // shadow animations
  // for all anim objects
  {for(INDEX iao=0; iao<256; iao++) {
    // skip animation object
    CAnimObject ao;
    ao.Read_t(istr);
  }}

  istr->ExpectID_t("ECLs"); // entity classes
  // read number of entity classes
  INDEX ctEntityClasses;
  (*istr)>>ctEntityClasses;

  CStaticArray<CTFileName> cecClasses;
  cecClasses.New(ctEntityClasses);
  // for each entity class
  {for(INDEX iEntityClass=0; iEntityClass<ctEntityClasses; iEntityClass++) {
    // load filename
    (*istr)>>cecClasses[iEntityClass];
  }}

  /* NOTE: Entities must be loaded in two passes, since all entities must be created
   * before any entity pointer properties can be loaded.
   */
  istr->ExpectID_t("ENTs"); // entities
  // read number of entities
  INDEX ctEntities;
  (*istr)>>ctEntities;

  // for each entity
  {for(INDEX iEntity=0; iEntity<ctEntities; iEntity++) {
    INDEX iEntityClass;
    CPlacement3D plPlacement;
    // read entity class index and entity placement
    (*istr)>>iEntityClass>>plPlacement;
    // create an entity of that class
    /* CEntity *penNew = */ CreateEntity_t(plPlacement, cecClasses[iEntityClass]);
  }}

  // for each entity
  {for(INDEX iEntity=0; iEntity<ctEntities; iEntity++) {
    // deserialize entity from stream
    wo_cenAllEntities[iEntity].Read_t(istr);
  }}

  // after all entities have been read, set the background viewer entity
  if (ienBackgroundViewer==-1) {
    SetBackgroundViewer(NULL);
  } else {
    SetBackgroundViewer(wo_cenAllEntities.Pointer(ienBackgroundViewer));
  }

  // for each entity
  {for(INDEX iEntity=0; iEntity<ctEntities; iEntity++) {
    CEntity &en = wo_cenAllEntities[iEntity];
    // if the entity is destroyed
    if (en.en_ulFlags&ENF_DELETED) {
      // remove the reference made by itself
      ASSERT(en.en_ctReferences>1); // must be referenced by someone else too
      en.RemReference();
      wo_cenEntities.Remove(&en);
    }
  }}

  // after all entities have been read and brushes are connected to entities,
  // calculate bounding boxes of all brushes
  wo_baBrushes.CalculateBoundingBoxes();
  // after all bounding boxes and BSP trees are created,
  // create links between portals and sectors on their other side
  wo_baBrushes.LinkPortalsAndSectors();
  wo_bPortalLinksUpToDate = TRUE;
  // create links between sectors and non-zoning entities in sectors
  LinkEntitiesToSectors();
}

/*
 * Read current world state from stream -- previous version.
 */
void CWorld::ReadState_old_t( CTStream *istr) // throw char *
{
  // read the world description
  (*istr)>>wo_strDescription;
  // read the world background color
  (*istr)>>wo_colBackground;

  INDEX ienBackgroundViewer = -1;
  // read background viewer entity index
  istr->ExpectID_t("BGVW"); // background viewer
  (*istr)>>ienBackgroundViewer;

  // read backdrop image data
  istr->ExpectID_t("BRDP"); // backdrop
  (*istr)>>wo_strBackdropUp;
  (*istr)>>wo_strBackdropFt;
  (*istr)>>wo_strBackdropRt;
  (*istr)>>wo_fUpW>>wo_fUpL>>wo_fUpCX>>wo_fUpCZ;
  (*istr)>>wo_fFtW>>wo_fFtH>>wo_fFtCX>>wo_fFtCY;
  (*istr)>>wo_fRtL>>wo_fRtH>>wo_fRtCZ>>wo_fRtCY;

  // read backdrop object name
  istr->ExpectID_t("BDRO"); // backdrop object
  (*istr)>>wo_strBackdropObject;

  istr->ExpectID_t("VWPS"); // viewer position
  (*istr)>>wo_plFocus;
  (*istr)>>wo_fTargetDistance;

  // if thumbnail saving position should be loaded
  if (istr->PeekID_t() == CChunkID("TBPS")) {
    istr->ExpectID_t("TBPS"); // thumbnail position
    (*istr)>>wo_plThumbnailFocus;
    (*istr)>>wo_fThumbnailTargetDistance;
  }

  istr->ExpectID_t("SHAN"); // shadow animations
  // for all anim objects
  {for(INDEX iao=0; iao<256; iao++) {
    // skip animation object
    CAnimObject ao;
    ao.Read_t(istr);
  }}

  istr->ExpectID_t("ECLs"); // entity classes
  // read number of entity classes
  INDEX ctEntityClasses;
  (*istr)>>ctEntityClasses;

  CStaticArray<CTFileName> cecClasses;
  cecClasses.New(ctEntityClasses);
  // for each entity class
  {for(INDEX iEntityClass=0; iEntityClass<ctEntityClasses; iEntityClass++) {
    // load filename
    (*istr)>>cecClasses[iEntityClass];
  }}

  /* NOTE: Entities must be loaded in two passes, since all entities must be created
   * before any entity pointer properties can be loaded.
   */
  istr->ExpectID_t("ENTs"); // entities
  // read number of entities
  INDEX ctEntities;
  (*istr)>>ctEntities;

  // for each entity
  {for(INDEX iEntity=0; iEntity<ctEntities; iEntity++) {
    INDEX iEntityClass;
    CPlacement3D plPlacement;
    // read entity class index and entity placement
    (*istr)>>iEntityClass>>plPlacement;
    // create an entity of that class
    /* CEntity *penNew = */ CreateEntity_t(plPlacement, cecClasses[iEntityClass]);
  }}

  // for each entity
  {for(INDEX iEntity=0; iEntity<ctEntities; iEntity++) {
    // deserialize entity from stream
    wo_cenAllEntities[iEntity].Read_t(istr);
  }}

  // after all entities have been read, set the background viewer entity
  if (ienBackgroundViewer==-1) {
    SetBackgroundViewer(NULL);
  } else {
    SetBackgroundViewer(wo_cenAllEntities.Pointer(ienBackgroundViewer));
  }

  // for each entity
  {for(INDEX iEntity=0; iEntity<ctEntities; iEntity++) {
    CEntity &en = wo_cenAllEntities[iEntity];
    // if the entity is destroyed
    if (en.en_ulFlags&ENF_DELETED) {
      // remove the reference made by itself
      ASSERT(en.en_ctReferences>1); // must be referenced by someone else too
      en.RemReference();
      wo_cenEntities.Remove(&en);
    }
  }}

  // after all entities have been read and brushes are connected to entities,
  // calculate bounding boxes of all brushes
  wo_baBrushes.CalculateBoundingBoxes();
  // after all bounding boxes and BSP trees are created,
  // create links between portals and sectors on their other side if needed
  if (!_bPortalSectorLinksPreLoaded) {
    wo_baBrushes.LinkPortalsAndSectors();
  }
  wo_bPortalLinksUpToDate = TRUE;
  _bPortalSectorLinksPreLoaded = FALSE;
  // create links between sectors and non-zoning entities in sectors
  LinkEntitiesToSectors();
}

/*
 * Read current world state from stream -- current version.
 */
void CWorld::ReadState_new_t( CTStream *istr) // throw char *
{
#ifdef PLATFORM_3DS
  // SAM3DS B36 (patch 43, L2): the obtain-split window is this
  // function -- the spec's pass 2. Begin resets the cells; End
  // (at the tail, after prepare-world) prints the split and
  // the section 8 decision figures.
  Sam3DSObtainSplitBegin();
#endif
  // SAM3DS (patch 21, Build 15): reset the FreeMemory guard's
  // read-context entity ordinal; the pass-2 loop below sets it per
  // entity so a guard catch names the entity being read.
  Sam3DSSetReadEntity(-1);
  // read the world info
  ReadInfo_t(istr, TRUE);

  // read the world background color
  (*istr)>>wo_colBackground;

  // read entity ID counter
  if (istr->PeekID_t()==CChunkID("NFID")) {
    istr->ExpectID_t("NFID");
    (*istr)>>wo_ulNextEntityID;
  } else {
    wo_ulNextEntityID = 1;
  }

  INDEX ienBackgroundViewer = -1;
  // read background viewer entity index
  istr->ExpectID_t("BGVW"); // background viewer
  (*istr)>>ienBackgroundViewer;

  // read backdrop image data
  istr->ExpectID_t("BRDP"); // backdrop
  (*istr)>>wo_strBackdropUp;
  (*istr)>>wo_strBackdropFt;
  (*istr)>>wo_strBackdropRt;
  (*istr)>>wo_fUpW>>wo_fUpL>>wo_fUpCX>>wo_fUpCZ;
  (*istr)>>wo_fFtW>>wo_fFtH>>wo_fFtCX>>wo_fFtCY;
  (*istr)>>wo_fRtL>>wo_fRtH>>wo_fRtCZ>>wo_fRtCY;

  // read backdrop object name
  istr->ExpectID_t("BDRO"); // backdrop object
  (*istr)>>wo_strBackdropObject;

  istr->ExpectID_t("VWPS"); // viewer position
  (*istr)>>wo_plFocus;
  (*istr)>>wo_fTargetDistance;

  // if thumbnail saving position should be loaded
  if (istr->PeekID_t() == CChunkID("TBPS")) {
    istr->ExpectID_t("TBPS"); // thumbnail position
    (*istr)>>wo_plThumbnailFocus;
    (*istr)>>wo_fThumbnailTargetDistance;
  }

  /* NOTE: Entities must be loaded in two passes, since all entities must be created
   * before any entity pointer properties can be loaded.
   */
  if (istr->PeekID_t()== CChunkID("ENTs")) {
    istr->ExpectID_t("ENTs"); // entities
  } else {
    istr->ExpectID_t("ENs2"); // entities v2
    _bReadEntitiesByID = TRUE;
  }
  // read number of entities
  INDEX ctEntities;
  (*istr)>>ctEntities;

  SetProgressDescription(TRANS("creating entities"));
  CallProgressHook_t(0.0f);
#ifdef PLATFORM_3DS
  // SAM3DS B19 BAR: publish real entity counts for the bottom bar.
  CTR_gLoadCounts.iTotal = ctEntities;
  CTR_gLoadCounts.iDone = 0;
  CTR_gLoadCounts.iKind = 2;
  CTR_gLoadCounts.bCountsValid = TRUE;
#endif
  // for each entity
  {for(INDEX iEntity=0; iEntity<ctEntities; iEntity++) {
    // read entity id if needed
    ULONG ulID = 0;
    if (_bReadEntitiesByID) {
      (*istr)>>ulID;
    }
    // read entity class and entity placement
    CTFileName fnmClass;
    CPlacement3D plPlacement;
    (*istr)>>fnmClass>>plPlacement;
    // create an entity of that class
    CEntity *penNew = CreateEntity_t(plPlacement, fnmClass);
    // adjust id if needed
    if (_bReadEntitiesByID) {
      wo_ulNextEntityID--;
      penNew->en_ulID = ulID;
    }
    CallProgressHook_t(FLOAT(iEntity)/ctEntities);
#ifdef PLATFORM_3DS
    CTR_gLoadCounts.iDone = iEntity;
#endif
  }}
  CallProgressHook_t(1.0f);
#ifdef PLATFORM_3DS
  CTR_gLoadCounts.bCountsValid = FALSE;   // no stale counts under the next stage's label
#endif
#ifdef PLATFORM_3DS
  // All entities exist now and no IDs change in this read pass.
  // Build the auxiliary index only for the lifetime of this decode.
  extern BOOL Sam3DSBuildWorldIdIndex(CWorld *);
  extern void Sam3DSEndWorldIdIndex(void);
  struct WorldIdScope {
    BOOL active;
    ~WorldIdScope() { if(active) Sam3DSEndWorldIdIndex(); }
  } worldIds{_bReadEntitiesByID && Sam3DSBuildWorldIdIndex(this)};
  extern BOOL Sam3DSBeginFileExistsMemo(void);
  extern void Sam3DSEndFileExistsMemo(void);
  struct FileMemoScope {
    BOOL active;
    ~FileMemoScope() { if (active) Sam3DSEndFileExistsMemo(); }
  } fileMemo{Sam3DSBeginFileExistsMemo()};
#endif
  // SAM3DS B19 LOADTIMER: pass 1 complete -- all entities created.
  Sam3DSLoadMark("entities-created");

  SetProgressDescription(TRANS("loading entities"));
  CallProgressHook_t(0.0f);
#ifdef PLATFORM_3DS
  // SAM3DS B19 BAR: same real counts for the loading pass.
  CTR_gLoadCounts.iTotal = ctEntities;
  CTR_gLoadCounts.iDone = 0;
  CTR_gLoadCounts.iKind = 2;
  CTR_gLoadCounts.bCountsValid = TRUE;
#endif
  // SAM3DS (patch 18, crash-analysis-build11.md): Build 11 died in
  // this loop (a CTString free inside ReadProperties_t) with no
  // position information. Bracket the loop and stamp progress so a
  // recurrence names its neighbourhood. Patch 19 (Build 13): dump 27
  // died between the 128 and 256 stamps, a 128-entity blind window;
  // stamp every 32 entities for entities 0..511 and every 128
  // thereafter (~24 lines for a 1585-entity world -- volume stays
  // sane while the early danger window narrows 4x).
  CPrintF( TRANS("SAM3DS B21 LOAD state begin entities=%d\n"), (int)ctEntities);
  // SAM3DS B19: dt stamp for the throttled entity marker below --
  // ms since the previous marker print (first marker: since this
  // loop began). Read via Sam3DSLoadElapsedMs, which does not
  // disturb the LOADTIMER last-mark stamp.
  SLONG sam3ds_slLastEntMarkMs = Sam3DSLoadElapsedMs();
  // SAM3DS B23 LOADSTATE (patch 30): sub-stage breakdown of the
  // LOAD-state segment (entities-created -> state-done on the
  // LOADTIMER), which Build 22 measured at 201 s with no internal
  // split. Three sub-stages are timed here -- pass2-read (this
  // loop), post-read (viewer/sweep/ENOR), prepare-world (bbox,
  // portal and sector links) -- plus precache in ReadState_t.
  // Measure only: no behaviour changes in this build.
  const SLONG sam3ds_slPass2StartMs = sam3ds_slLastEntMarkMs;
  // for each entity
  {for(INDEX iEntity=0; iEntity<ctEntities; iEntity++) {
    if( (iEntity<512) ? ((iEntity&31)==0) : ((iEntity&127)==0)) {
      const SLONG slNowMs = Sam3DSLoadElapsedMs();
      CPrintF( TRANS("SAM3DS B21 LOAD state entity %d/%d dt=%dms\n"),
               (int)iEntity, (int)ctEntities,
               (int)(slNowMs - sam3ds_slLastEntMarkMs));
      sam3ds_slLastEntMarkMs = slNowMs;
    }
    // SAM3DS (patch 21, Build 15): read-context ordinal for the
    // FreeMemory guard's CTX print (dump 29 died at entity #401
    // with only the /32 markers to bracket it).
    Sam3DSSetReadEntity(iEntity);
    // deserialize entity from stream
    wo_cenAllEntities[iEntity].Read_t(istr);
    CallProgressHook_t(FLOAT(iEntity)/ctEntities);
#ifdef PLATFORM_3DS
    CTR_gLoadCounts.iDone = iEntity;
#endif
  }}
  // SAM3DS B23 LOADSTATE: pass-2 total.
  const SLONG sam3ds_slPostReadStartMs = Sam3DSLoadElapsedMs();
  CPrintF("SAM3DS B23 LOADSTATE sub=pass2-read dt=%d entities=%d\n",
          (int)(sam3ds_slPostReadStartMs - sam3ds_slPass2StartMs),
          (int)ctEntities);
#ifdef PLATFORM_3DS
  // SAM3DS B33: witness mirror (see the extern block above).
  // pass2-read is the load's longest bare phase (210 s of B32's
  // 544 s load) -- its closing bracket is the line that proves
  // the phase ended, on a channel that cannot lose its tail.
  Sam3DSWitnessPrintf( "W31LOAD sub=pass2-read dt=%d entities=%d",
                       (int)(sam3ds_slPostReadStartMs - sam3ds_slPass2StartMs),
                       (int)ctEntities);
#endif
  CallProgressHook_t(1.0f);
#ifdef PLATFORM_3DS
  CTR_gLoadCounts.bCountsValid = FALSE;   // clear after the loop, as in pass 1
#endif

  // after all entities have been read, set the background viewer entity
  if (ienBackgroundViewer==-1) {
    SetBackgroundViewer(NULL);
  } else {
    CEntity *penBcg;
    if (_bReadEntitiesByID) {
      penBcg = EntityFromID(ienBackgroundViewer);
    } else {
      penBcg = wo_cenAllEntities.Pointer(ienBackgroundViewer);
    }
    SetBackgroundViewer(penBcg);
  }

  wo_cenEntities.Unlock();
  // for each entity
  {for(INDEX iEntity=0; iEntity<ctEntities; iEntity++) {
    CEntity &en = wo_cenAllEntities[iEntity];
    // if the entity is destroyed
    if (en.en_ulFlags&ENF_DELETED) {
      // remove the reference made by itself
      ASSERT(en.en_ctReferences>1); // must be referenced by someone else too
      en.RemReference();
      wo_cenEntities.Remove(&en);
    }
  }}
  wo_cenEntities.Lock();

  // if version with entity order
  if (istr->PeekID_t()==CChunkID("ENOR")) { // entity order
    istr->ExpectID_t(CChunkID("ENOR")); // entity order
    INDEX ctEntities;
    *istr>>ctEntities;
    wo_cenEntities.Clear();
    // for each non-deleted entity
    for(INDEX i=0; i<ctEntities; i++) {
      ULONG ulID;
      *istr>>ulID;
      wo_cenEntities.Add(EntityFromID(ulID));
    }
  }

  // SAM3DS B23 LOADSTATE: post-read total (background viewer,
  // deleted-entity sweep, ENOR order pass).
  const SLONG sam3ds_slPrepareStartMs = Sam3DSLoadElapsedMs();
  CPrintF("SAM3DS B23 LOADSTATE sub=post-read dt=%d\n",
          (int)(sam3ds_slPrepareStartMs - sam3ds_slPostReadStartMs));
#ifdef PLATFORM_3DS
  // SAM3DS B33: witness mirror (see the extern block above).
  Sam3DSWitnessPrintf( "W31LOAD sub=post-read dt=%d",
                       (int)(sam3ds_slPrepareStartMs - sam3ds_slPostReadStartMs));
#endif

  // some shadow layers might not have light sources, remove such to prevent crashes
  wo_baBrushes.RemoveDummyLayers();

  SetProgressDescription(TRANS("preparing world"));
  CallProgressHook_t(0.0f);
  // after all entities have been read and brushes are connected to entities,
  // calculate bounding boxes of all brushes
  wo_baBrushes.CalculateBoundingBoxes();
  CallProgressHook_t(0.3f);
  // after all bounding boxes and BSP trees are created,
  // create links between portals and sectors on their other side if needed
  if (!_bPortalSectorLinksPreLoaded) {
    wo_baBrushes.LinkPortalsAndSectors();
  }
  wo_bPortalLinksUpToDate = TRUE;
  // create links between sectors and non-zoning entities in sectors
  wo_baBrushes.ReadEntitySectorLinks_t(*istr);
  CallProgressHook_t(0.6f);
  LinkEntitiesToSectors();
  CallProgressHook_t(1.0f);
  _bPortalSectorLinksPreLoaded = FALSE;
  _bEntitySectorLinksPreLoaded = FALSE;
  // SAM3DS B23 LOADSTATE: prepare-world total (dummy layers, brush
  // bounding boxes, portal links, sector links).
  CPrintF("SAM3DS B23 LOADSTATE sub=prepare-world dt=%d\n",
          (int)(Sam3DSLoadElapsedMs() - sam3ds_slPrepareStartMs));
#ifdef PLATFORM_3DS
  // SAM3DS B33: witness mirror (see the extern block above).
  Sam3DSWitnessPrintf( "W31LOAD sub=prepare-world dt=%d",
                       (int)(Sam3DSLoadElapsedMs() - sam3ds_slPrepareStartMs));
  // SAM3DS B36 (patch 43, L2): close the obtain-split window.
  Sam3DSObtainSplitEnd(TRUE);
#endif
}

/*
 * Write current world state to stream.
 */
void CWorld::WriteState_t( CTStream *ostr, BOOL bImportDictionary /* = FALSE */) // throw char *
{
  // must be in 24bit mode when managing entities
  CSetFPUPrecision FPUPrecision(FPT_24BIT);

  // all predictors must be deleted
  ASSERT(
    wo_cenPredicted.Count()==0 && 
    wo_cenPredictor.Count()==0 && 
    wo_cenWillBePredicted.Count()==0);

  if (bImportDictionary) {
    ostr->DictionaryWriteBegin_t(wo_fnmFileName, wo_slStateDictionaryOffset);
  } else {
    ostr->DictionaryWriteBegin_t(CTString(""), 0);
  }
  (*ostr).WriteID_t("WSTA"); // world state
  // write the world version
  (*ostr)<<INDEX(WORLDSTATEVERSION_CURRENT);

  // write the world description
  WriteInfo_t(ostr);

  // write the world background color
  (*ostr)<<wo_colBackground;

  // write entity ID counter
  ostr->WriteID_t("NFID");
  (*ostr)<<wo_ulNextEntityID;

  // write background viewer entity if any
  ostr->WriteID_t("BGVW"); // background viewer
  CEntity *penBackgroundViewer = GetBackgroundViewer();
  if (penBackgroundViewer==NULL) {
    (*ostr)<<INDEX(-1);
  } else {
    (*ostr)<<penBackgroundViewer->en_ulID;
  }

  // write backdrop image data
  ostr->WriteID_t("BRDP"); // backdrop
  (*ostr)<<wo_strBackdropUp;
  (*ostr)<<wo_strBackdropFt;
  (*ostr)<<wo_strBackdropRt;
  (*ostr)<<wo_fUpW<<wo_fUpL<<wo_fUpCX<<wo_fUpCZ;
  (*ostr)<<wo_fFtW<<wo_fFtH<<wo_fFtCX<<wo_fFtCY;
  (*ostr)<<wo_fRtL<<wo_fRtH<<wo_fRtCZ<<wo_fRtCY;

  // write backdrop object name
  ostr->WriteID_t("BDRO"); // backdrop object
  (*ostr)<<wo_strBackdropObject;

  // write viewer position
  ostr->WriteID_t("VWPS"); // viewer placement
  (*ostr)<<wo_plFocus;
  (*ostr)<<wo_fTargetDistance;
  // write thumbnail position
  ostr->WriteID_t("TBPS"); // thumbnail placement
  (*ostr)<<wo_plThumbnailFocus;
  (*ostr)<<wo_fThumbnailTargetDistance;

  /* NOTE: Entities must be saved in two passes, so that they can be loaded in two passes,
   * since all entities must be created before any entity pointer properties can be loaded.
   */
  ostr->WriteID_t("ENs2"); // entities
  // write number of entities
  (*ostr)<<wo_cenAllEntities.Count();
  // for each entity
  {FOREACHINDYNAMICCONTAINER(wo_cenAllEntities, CEntity, iten) {
    CEntity &en = *iten;
    // write the id, class and its placement
    (*ostr)<<en.en_ulID<<en.en_pecClass->GetName()<<en.en_plPlacement;
  }}
  // for each entity
  {FOREACHINDYNAMICCONTAINER(wo_cenAllEntities, CEntity, iten) {
    // remember stream position
    SLONG slOffset = ostr->GetPos_t();
    // serialize entity into stream
    iten->Write_t(ostr);
    // save the size of data in start chunk, after chunkid and entity id
    SLONG slOffsetAfter = ostr->GetPos_t();
    ostr->SetPos_t(slOffset+2*sizeof(SLONG));
    *ostr<<SLONG(slOffsetAfter-slOffset-3*sizeof(SLONG));
    ostr->SetPos_t(slOffsetAfter);
  }}

  ostr->WriteID_t(CChunkID("ENOR")); // entity order
  *ostr<<wo_cenEntities.Count();
  // for each non-deleted entity
  {FOREACHINDYNAMICCONTAINER(wo_cenEntities, CEntity, iten) {
    // write its id
    *ostr<<iten->en_ulID;
  }}

  wo_baBrushes.WriteEntitySectorLinks_t(*ostr);

  ostr->DictionaryWriteEnd_t();
}

// read/write world information (description, name, flags...)
void CWorld::ReadInfo_t(CTStream *strm, BOOL bMaybeDescription) // throw char *
{
  // if version with world info
  if (strm->PeekID_t()==CChunkID("WLIF")) { // world info
    strm->ExpectID_t(CChunkID("WLIF")); // world info

    // skip eventual translation chunk
    if (strm->PeekID_t()==CChunkID("DTRS")) {
      strm->ExpectID_t("DTRS");
    }
    // read the name
    (*strm)>>wo_strName;
    // read the flags
    (*strm)>>wo_ulSpawnFlags;
    // read the world description
    (*strm)>>wo_strDescription;

  // if version with description only
  } else if (bMaybeDescription) {
    // read the world description
    (*strm)>>wo_strDescription;
  }
}

void CWorld::WriteInfo_t(CTStream *strm) // throw char *
{
  strm->WriteID_t(CChunkID("WLIF"));  // world info
  // write the name
  strm->WriteID_t(CChunkID("DTRS"));
  (*strm)<<wo_strName;
  // write the flags
  (*strm)<<wo_ulSpawnFlags;
  // write the world description
  (*strm)<<wo_strDescription;
}
