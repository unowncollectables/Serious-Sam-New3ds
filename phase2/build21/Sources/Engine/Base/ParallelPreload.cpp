/* SAM3DS Build 21 -- core-parallel dictionary preload (patch 28).
 * See ParallelPreload.h for the design. Everything below is
 * PLATFORM_3DS-only; the file compiles to nothing elsewhere.
 */

#include "Engine/StdH.h"

#ifdef PLATFORM_3DS

#include <string.h>
#include <3ds.h>

#include <Engine/Base/ParallelPreload.h>
#include <Engine/Base/Console.h>
#include <Engine/Base/ProgressHook.h>
#include <Engine/Base/Serial.h>
#include <Engine/Graphics/Texture.h>
#include <Engine/Models/Model.h>
#include <Engine/Templates/Stock_CTextureData.h>
#include <Engine/Templates/Stock_CModelData.h>
#include <Engine/Templates/DynamicArray.cpp>
#include <Engine/Templates/DynamicStackArray.cpp>
// the stock containers' Add/Remove for CTextureData/CModelData are
// only instantiated in Stock.cpp, which includes this .cpp for
// them (link error otherwise) -- same pattern here
#include <Engine/Templates/DynamicContainer.cpp>

// SAM3DS B21: bottom-bar load counts. Layout-identical local
// declaration of CTR_LoadCounts (Gfx_CTR.h) + the CTR_gLoadCounts
// extern -- the same pattern WorldIO.cpp and LoadingHook.cpp use,
// avoiding a <3ds.h>-pulling include in this TU. Keep in sync.
struct CTR_LoadCounts {
  FLOAT fCompleted;
  INDEX iDone;
  INDEX iTotal;
  BOOL  bCountsValid;
  INDEX iKind;               // 0 = none, 1 = files, 2 = entities
  char  szDescription[64];
};
extern CTR_LoadCounts CTR_gLoadCounts;

/////////////////////////////////////////////////////////////////////////////
// Item table
//
// One entry per dictionary filename. States:
//   0 pending      -- registered in the stock, not yet loaded
//   1 in flight    -- a thread claimed it and is inside Load_t
//   2 done ok
//   3 done failed  -- strError holds the copied exception text; the
//                     consumer performs the stock cleanup, mirroring
//                     Obtain_t's failure path
//   4 settled      -- pre-existing stocked object (or a file the
//                     serial loop would not preload at all)

struct SParItem {
  CTFileName *pfnm;
  CSerial *pser;
  INDEX iKind;            // 1 = texture, 2 = model, 0 = not preloaded
  volatile INDEX iState;
  Thread thrLoader;       // valid while iState == 1
  BOOL bCleaned;          // failure cleanup already performed
  char strError[256];
  CDynamicStackArray<CTextureData *> aDeferred;  // uploads owed, in order
};

static SParItem *_aParItems = NULL;
static INDEX _ctParItems = 0;
static volatile INDEX _iParNext = 0;
static volatile BOOL _bParActive = FALSE;
static volatile BOOL _bParDefer = FALSE;

static LightLock _lockParClaim;   // item claim + create-note table
static LightLock _lockParCtx;     // per-thread context table

// Obtain_t create-path loads in progress (not dictionary items).
// Bounded by the thread count in practice; 16 slots is generous.
#define PAR_MAX_CREATING 16
static CSerial *_aParCreating[PAR_MAX_CREATING];

/////////////////////////////////////////////////////////////////////////////
// The one global stock lock (recursive: a destructor run under
// FreeUnused may Release into another stock, and the consumer's
// cleanup path re-enters through delete).

static RecursiveLock _lockStockAll;

void Sam3DSStockLock(void)   { RecursiveLock_Lock(&_lockStockAll); }
void Sam3DSStockUnlock(void) { RecursiveLock_Unlock(&_lockStockAll); }

/////////////////////////////////////////////////////////////////////////////
// Per-thread context: a small stack of items the thread is currently
// loading (steals nest), plus the item it is waiting on (for the
// cycle check in Sam3DSParEnsureLoaded).

#define PAR_MAX_THREADS 8
#define PAR_MAX_DEPTH 8

struct SParCtx {
  Thread thr;
  SParItem *aStack[PAR_MAX_DEPTH];
  INDEX iDepth;
  SParItem *pWaitingOn;
};

static SParCtx _aParCtx[PAR_MAX_THREADS];

static SParCtx *ParCtxFind(Thread thr, BOOL bCreate)
{
  for (INDEX i=0; i<PAR_MAX_THREADS; i++) {
    if (_aParCtx[i].thr == thr) return &_aParCtx[i];
  }
  if (bCreate) {
    for (INDEX i=0; i<PAR_MAX_THREADS; i++) {
      if (_aParCtx[i].thr == NULL) {
        _aParCtx[i].thr = thr;
        _aParCtx[i].iDepth = 0;
        _aParCtx[i].pWaitingOn = NULL;
        return &_aParCtx[i];
      }
    }
  }
  return NULL;
}

static void ParCtxPush(SParItem *pItem)
{
  LightLock_Lock(&_lockParCtx);
  SParCtx *pCtx = ParCtxFind(threadGetCurrent(), TRUE);
  if (pCtx != NULL && pCtx->iDepth < PAR_MAX_DEPTH) {
    pCtx->aStack[pCtx->iDepth++] = pItem;
  }
  LightLock_Unlock(&_lockParCtx);
}

static void ParCtxPop(SParItem *pItem)
{
  LightLock_Lock(&_lockParCtx);
  SParCtx *pCtx = ParCtxFind(threadGetCurrent(), FALSE);
  if (pCtx != NULL && pCtx->iDepth > 0
      && pCtx->aStack[pCtx->iDepth-1] == pItem) {
    pCtx->iDepth--;
  }
  LightLock_Unlock(&_lockParCtx);
}

static SParItem *ParCtxWaitingOn(Thread thr)
{
  LightLock_Lock(&_lockParCtx);
  SParCtx *pCtx = ParCtxFind(thr, FALSE);
  SParItem *pItem = (pCtx != NULL) ? pCtx->pWaitingOn : NULL;
  LightLock_Unlock(&_lockParCtx);
  return pItem;
}

static void ParCtxSetWaiting(SParItem *pItem)
{
  LightLock_Lock(&_lockParCtx);
  SParCtx *pCtx = ParCtxFind(threadGetCurrent(), TRUE);
  if (pCtx != NULL) pCtx->pWaitingOn = pItem;
  LightLock_Unlock(&_lockParCtx);
}

/////////////////////////////////////////////////////////////////////////////
// Public probes

BOOL Sam3DSParActive(void)       { return _bParActive; }
BOOL Sam3DSParDeferUploads(void) { return _bParDefer; }

void Sam3DSParRecordDeferred(CTextureData *ptd)
{
  LightLock_Lock(&_lockParCtx);
  SParCtx *pCtx = ParCtxFind(threadGetCurrent(), FALSE);
  SParItem *pItem = (pCtx != NULL && pCtx->iDepth > 0)
    ? pCtx->aStack[pCtx->iDepth-1] : NULL;
  if (pItem != NULL) {
    // The item's loader is the only thread that appends to its
    // list, and the consumer reads it only after the done state is
    // published, so the append itself needs no further locking.
    pItem->aDeferred.Push() = ptd;
    LightLock_Unlock(&_lockParCtx);
    return;
  }
  LightLock_Unlock(&_lockParCtx);
  // No current item (should not happen while the window is open):
  // upload immediately rather than lose the texture.
  ptd->Sam3DSUploadIfWanted();
}

/////////////////////////////////////////////////////////////////////////////
// Loading one item. The claim (state 0 -> 1, thrLoader) happens in
// the claim helpers under _lockParClaim; this runs the load and
// publishes the outcome.

static void ParLoadItem(SParItem *pItem)
{
  // SAM3DS B21 gate tracing (patch 28): name every item load so a
  // stall in the pipeline identifies its item and file in the log.
  CPrintF("SAM3DS B21 PARLOAD item %d kind=%d load begin file=%s\n",
          (int)(pItem - _aParItems), (int)pItem->iKind,
          (const char *)(const CTString &)*pItem->pfnm);
  ParCtxPush(pItem);
  char *strErr = NULL;
  BOOL bOther = FALSE;
  try {
    pItem->pser->Load_t(*pItem->pfnm);
  } catch (char *strError) {
    strErr = strError;
  } catch (...) {
    // The serial loop catches char* only and would let anything
    // else kill the process; on a worker thread that would wedge
    // the consumer, so name it as a failure instead.
    bOther = TRUE;
  }
  ParCtxPop(pItem);
  if (strErr != NULL) {
    strncpy(pItem->strError, strErr, sizeof(pItem->strError)-1);
    pItem->strError[sizeof(pItem->strError)-1] = 0;
  } else if (bOther) {
    strcpy(pItem->strError, "non-string exception during preload");
  }
  __sync_synchronize();
  pItem->iState = (strErr != NULL || bOther) ? 3 : 2;
  CPrintF("SAM3DS B21 PARLOAD item %d load end state=%d\n",
          (int)(pItem - _aParItems), (int)pItem->iState);
}

// Claim the next pending item from the shared index stream.
// Returns the item index, or -1 when no claimable work remains.
static INDEX ParClaimNext(void)
{
  for (;;) {
    INDEX iItem = __sync_fetch_and_add(&_iParNext, 1);
    if (iItem >= _ctParItems) return -1;
    SParItem *pItem = &_aParItems[iItem];
    if (pItem->iState == 4) continue;   // settled in phase 1
    LightLock_Lock(&_lockParClaim);
    if (pItem->iState == 0) {
      pItem->iState = 1;
      pItem->thrLoader = threadGetCurrent();
      LightLock_Unlock(&_lockParClaim);
      return iItem;
    }
    LightLock_Unlock(&_lockParClaim);
    // claimed by a stealer first; keep scanning
  }
}

/////////////////////////////////////////////////////////////////////////////
// Ensure-loaded: the nested-obtain bridge.

static SParItem *ParFindItem(CSerial *pser)
{
  for (INDEX i=0; i<_ctParItems; i++) {
    if (_aParItems[i].pser == pser) return &_aParItems[i];
  }
  return NULL;
}

static BOOL ParIsCreating(CSerial *pser)
{
  LightLock_Lock(&_lockParClaim);
  BOOL bFound = FALSE;
  for (INDEX i=0; i<PAR_MAX_CREATING; i++) {
    if (_aParCreating[i] == pser) { bFound = TRUE; break; }
  }
  LightLock_Unlock(&_lockParClaim);
  return bFound;
}

void Sam3DSParNoteCreateBegin(CSerial *pser)
{
  LightLock_Lock(&_lockParClaim);
  for (INDEX i=0; i<PAR_MAX_CREATING; i++) {
    if (_aParCreating[i] == NULL) { _aParCreating[i] = pser; break; }
  }
  LightLock_Unlock(&_lockParClaim);
}

void Sam3DSParNoteCreateEnd(CSerial *pser)
{
  LightLock_Lock(&_lockParClaim);
  for (INDEX i=0; i<PAR_MAX_CREATING; i++) {
    if (_aParCreating[i] == pser) { _aParCreating[i] = NULL; break; }
  }
  LightLock_Unlock(&_lockParClaim);
}

// Would waiting for pItem deadlock through this thread? Walk the
// loader -> waiting-on chain; if it reaches an item this thread is
// loading, waiting would close a cycle. The serial engine resolves
// such cycles by returning the in-flight object, and so do we.
static BOOL ParWouldCycle(SParItem *pItem)
{
  Thread thrMe = threadGetCurrent();
  SParItem *pCur = pItem;
  for (INDEX iDepth=0; iDepth<PAR_MAX_THREADS+2; iDepth++) {
    Thread thrLoader = pCur->thrLoader;
    if (thrLoader == NULL) return FALSE;
    if (thrLoader == thrMe) return TRUE;
    SParItem *pNext = ParCtxWaitingOn(thrLoader);
    if (pNext == NULL) return FALSE;  // loader is working, not waiting
    pCur = pNext;
  }
  return TRUE;  // longer than any real chain: break rather than hang
}

BOOL Sam3DSParNeedsLoad(CSerial *pser)
{
  if (!_bParActive) return FALSE;
  SParItem *pItem = ParFindItem(pser);
  if (pItem != NULL) {
    return (pItem->iState == 0 || pItem->iState == 1);
  }
  return ParIsCreating(pser);
}

INDEX Sam3DSParEnsureLoaded(CSerial *pser)
{
  if (!_bParActive) return SAM3DS_ENSURE_SETTLED;
  SParItem *pItem = ParFindItem(pser);
  if (pItem == NULL) {
    // Not a dictionary item: an Obtain_t create-path load on
    // another thread. Wait for it to finish, then report GONE --
    // the caller's re-Find sees either the loaded object or, if
    // the create failed and deleted it, takes the create path
    // itself (the serial obtain in that spot created and loaded
    // the object, throwing its own error if the file is bad).
    if (!ParIsCreating(pser)) return SAM3DS_ENSURE_SETTLED;
    while (ParIsCreating(pser)) {
      svcSleepThread(1000000);
    }
    return SAM3DS_ENSURE_GONE;
  }
  for (;;) {
    INDEX iState = pItem->iState;
    if (iState == 2 || iState == 4) return SAM3DS_ENSURE_SETTLED;
    if (iState == 3) {
      // The load already failed; the serial obtain in this position
      // would have thrown the same text out of the nested load.
      throw (char *)pItem->strError;
    }
    if (iState == 0) {
      // Claim and load it here (the steal).
      LightLock_Lock(&_lockParClaim);
      if (pItem->iState == 0) {
        pItem->iState = 1;
        pItem->thrLoader = threadGetCurrent();
        LightLock_Unlock(&_lockParClaim);
        ParLoadItem(pItem);
        continue;
      }
      LightLock_Unlock(&_lockParClaim);
      continue;
    }
    // In flight on another thread: wait, unless waiting closes a
    // reference cycle through this thread -- then the caller
    // returns the in-flight object, exactly as the serial
    // Find-hit path does.
    if (ParWouldCycle(pItem)) return SAM3DS_ENSURE_CYCLE;
    ParCtxSetWaiting(pItem);
    svcSleepThread(1000000);
    ParCtxSetWaiting(NULL);
    __sync_synchronize();
  }
}

/////////////////////////////////////////////////////////////////////////////
// Workers

struct SParWorker {
  Thread thr;
  INDEX iCore;
  volatile INDEX ctItems;
};

static void ParWorkerProc(void *pvArg)
{
  SParWorker *pWorker = (SParWorker *)pvArg;
  for (;;) {
    INDEX iItem = ParClaimNext();
    if (iItem < 0) break;
    ParLoadItem(&_aParItems[iItem]);
    pWorker->ctItems++;
  }
}

/////////////////////////////////////////////////////////////////////////////
// Affinity probe: granted vs declared, logged once per process.

static u8 _aParGranted[4];
static BOOL _bParProbed = FALSE;

static void ParProbeAffinity(void)
{
  if (_bParProbed) return;
  _bParProbed = TRUE;
  memset(_aParGranted, 0, sizeof(_aParGranted));
  Result rc = svcGetProcessAffinityMask(_aParGranted, CUR_PROCESS_HANDLE, 4);
  s32 iIdeal = -1;
  svcGetProcessIdealProcessor(&iIdeal, CUR_PROCESS_HANDLE);
  s32 iPrio = -1;
  svcGetThreadPriority(&iPrio, CUR_THREAD_HANDLE);
  CPrintF("SAM3DS B21 PARLOAD affinity rc=0x%08x granted=[%d,%d,%d,%d] "
          "ideal=%d mainprio=0x%x\n",
          (unsigned)rc,
          (int)_aParGranted[0], (int)_aParGranted[1],
          (int)_aParGranted[2], (int)_aParGranted[3],
          (int)iIdeal, (unsigned)iPrio);
}

static SLONG ParNowMs(void)
{
  return (SLONG)(svcGetSystemTick() * 1000ULL / 268123480ULL);
}

/////////////////////////////////////////////////////////////////////////////
// The driver

BOOL Sam3DSParPreload_t(CDynamicArray<CTFileName> &afnm)
{
  INDEX ct = afnm.Count();
  if (ct <= 0) return FALSE;

  ParProbeAffinity();

  _aParItems = new SParItem[ct];
  _ctParItems = ct;
  _iParNext = 0;

  // ---- phase 1 (serial, main thread): replicate Obtain_t's
  // find-or-create for every dictionary entry, WITHOUT loading.
  // Objects are registered in the stock before any load runs --
  // the ordering nested obtains depend on.
  INDEX ctWork = 0;
  Sam3DSStockLock();
  for (INDEX i=0; i<ct; i++) {
    SParItem &item = _aParItems[i];
    CTFileName &fnm = afnm[i];
    item.pfnm = &fnm;
    item.pser = NULL;
    item.iKind = 0;
    item.iState = 4;
    item.thrLoader = NULL;
    item.bCleaned = FALSE;
    item.strError[0] = 0;
    CTString strExt = fnm.FileExt();
    if (strExt == ".tex") {
      item.iKind = 1;
      CTextureData *ptd = _pTextureStock->st_ntObjects.Find(fnm);
      if (ptd != NULL) {
        ptd->MarkUsed();              // the preload reference
        item.pser = ptd;
        fnm.fnm_pserPreloaded = ptd;
      } else {
        ptd = new CTextureData;
        ptd->ser_FileName = fnm;
        _pTextureStock->st_ctObjects.Add(ptd);
        _pTextureStock->st_ntObjects.Add(ptd);
        item.pser = ptd;
        item.iState = 0;
        ctWork++;
      }
    } else if (strExt == ".mdl") {
      item.iKind = 2;
      CModelData *pmd = _pModelStock->st_ntObjects.Find(fnm);
      if (pmd != NULL) {
        pmd->MarkUsed();
        item.pser = pmd;
        fnm.fnm_pserPreloaded = pmd;
      } else {
        pmd = new CModelData;
        pmd->ser_FileName = fnm;
        _pModelStock->st_ctObjects.Add(pmd);
        _pModelStock->st_ntObjects.Add(pmd);
        item.pser = pmd;
        item.iState = 0;
        ctWork++;
      }
    }
  }
  Sam3DSStockUnlock();

  // ---- spawn workers for the granted cores among {1, 2}
  SParWorker aWorkers[2];
  INDEX ctWorkers = 0;
  s32 iPrio = 0x30;
  svcGetThreadPriority(&iPrio, CUR_THREAD_HANDLE);
  _bParActive = TRUE;
  _bParDefer = TRUE;
  __sync_synchronize();
  if (ctWork > 0) {
    for (INDEX iCore=1; iCore<=2; iCore++) {
      if (!_aParGranted[iCore]) {
        CPrintF("SAM3DS B21 PARLOAD thread core=%d NOT GRANTED -- skipped\n",
                (int)iCore);
        continue;
      }
      SParWorker &w = aWorkers[ctWorkers];
      w.iCore = iCore;
      w.ctItems = 0;
      w.thr = threadCreate(ParWorkerProc, &w, 1024*1024, (int)iPrio,
                           (int)iCore, false);
      if (w.thr == NULL) {
        CPrintF("SAM3DS B21 PARLOAD thread core=%d create=NULL -- "
                "main thread covers its share\n", (int)iCore);
      } else {
        CPrintF("SAM3DS B21 PARLOAD thread core=%d handle=%p prio=0x%x\n",
                (int)iCore, (void *)w.thr, (unsigned)iPrio);
        ctWorkers++;
      }
    }
  }
  CPrintF("SAM3DS B21 PARLOAD begin items=%d work=%d workers=%d\n",
          (int)ct, (int)ctWork, (int)ctWorkers);
  SLONG slT0 = ParNowMs();

  // Publish the stage's file counts for the bottom bar: the same
  // accounting as the progress fraction the consumer reports
  // (dictionary entries consumed / dictionary entries), labelled
  // FILES. Cleared at driver exit so no stale counts ride under
  // the next stage's label (WorldIO's discipline).
  CTR_gLoadCounts.iDone = 0;
  CTR_gLoadCounts.iTotal = ct;
  CTR_gLoadCounts.iKind = 1;
  CTR_gLoadCounts.bCountsValid = TRUE;

  // ---- phase 2: consume in dictionary order. The main thread
  // uploads each item's deferred textures as the item completes
  // (dictionary order == the serial build's upload order) and
  // helps with the loading itself while it waits.
  INDEX ctLoaded = 0, ctFailed = 0, ctMainLoaded = 0;
  for (INDEX i=0; i<ct; i++) {
    CTR_gLoadCounts.iDone = i;   // consumed count, same frame as the hook
    CallProgressHook_t(FLOAT(i)/ct);
    SParItem &item = _aParItems[i];
    if (item.iState == 4) continue;
    INDEX ctWaits = 0;
    while (item.iState < 2) {
      INDEX iHelp = ParClaimNext();
      if (iHelp >= 0) {
        ParLoadItem(&_aParItems[iHelp]);
        ctMainLoaded++;
      } else {
        svcSleepThread(1000000);
        // gate tracing: a waiting consumer names its item every ~2 s
        if ((++ctWaits % 2000) == 0) {
          CPrintF("SAM3DS B21 PARLOAD consumer wait i=%d state=%d loader=%p\n",
                  (int)i, (int)item.iState, (void *)item.thrLoader);
        }
      }
    }
    if (item.iState == 2) {
      ctLoaded++;
      item.pfnm->fnm_pserPreloaded = item.pser;
      for (INDEX k=0; k<item.aDeferred.Count(); k++) {
        CPrintF("SAM3DS B21 PARLOAD consume i=%d upload %d/%d\n",
                (int)i, (int)k, (int)item.aDeferred.Count());
        item.aDeferred[k]->Sam3DSUploadIfWanted();
      }
      item.aDeferred.Clear();
      CPrintF("SAM3DS B21 PARLOAD consume i=%d uploads done\n", (int)i);
      // the preload reference, mirroring Obtain_t's post-load mark
      Sam3DSStockLock();
      item.pser->MarkUsed();
      Sam3DSStockUnlock();
      CPrintF("SAM3DS B21 PARLOAD consume i=%d marked\n", (int)i);
    } else {
      ctFailed++;
      if (!item.bCleaned) {
        // mirror Obtain_t's failure path
        Sam3DSStockLock();
        if (item.iKind == 1) {
          _pTextureStock->st_ctObjects.Remove((CTextureData *)item.pser);
          _pTextureStock->st_ntObjects.Remove((CTextureData *)item.pser);
        } else if (item.iKind == 2) {
          _pModelStock->st_ctObjects.Remove((CModelData *)item.pser);
          _pModelStock->st_ntObjects.Remove((CModelData *)item.pser);
        }
        Sam3DSStockUnlock();
        if (item.iKind == 1) delete (CTextureData *)item.pser;
        else if (item.iKind == 2) delete (CModelData *)item.pser;
        item.bCleaned = TRUE;
      }
      item.pfnm->fnm_pserPreloaded = NULL;
      CPrintF(TRANS("Cannot preload %s: %s\n"),
              (const char *)(CTString &)*item.pfnm, item.strError);
    }
  }

  CTR_gLoadCounts.bCountsValid = FALSE;
  _bParDefer = FALSE;
  _bParActive = FALSE;
  __sync_synchronize();

  INDEX ctWorkerItems = 0;
  for (INDEX i=0; i<ctWorkers; i++) {
    threadJoin(aWorkers[i].thr, U64_MAX);
    threadFree(aWorkers[i].thr);
    ctWorkerItems += aWorkers[i].ctItems;
  }
  CPrintF("SAM3DS B21 PARLOAD end wall=%dms loaded=%d failed=%d "
          "byworkers=%d bymain=%d\n",
          (int)(ParNowMs() - slT0), (int)ctLoaded, (int)ctFailed,
          (int)ctWorkerItems, (int)ctMainLoaded);

  delete[] _aParItems;
  _aParItems = NULL;
  _ctParItems = 0;
  return TRUE;
}

/////////////////////////////////////////////////////////////////////////////
// Static init: the locks must be ready before any thread exists.

static struct SParStaticInit {
  SParStaticInit(void) {
    LightLock_Init(&_lockParClaim);
    LightLock_Init(&_lockParCtx);
    RecursiveLock_Init(&_lockStockAll);
    memset(_aParCreating, 0, sizeof(_aParCreating));
    memset(_aParCtx, 0, sizeof(_aParCtx));
  }
} _parStaticInit;

#endif // PLATFORM_3DS
