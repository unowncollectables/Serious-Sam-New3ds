/* SAM3DS Build 21 -- core-parallel dictionary preload (patch 28).
 * See ParallelPreload.h for the design. Everything below is
 * PLATFORM_3DS-only; the file compiles to nothing elsewhere.
 *
 * SAM3DS Build 22 (patch 29) rework, from the Build 21 hardware
 * verdict (dump 32 convicted this file's phase-2 consumer):
 *  - The deferred-upload list is a plain growable pointer array
 *    (SParPtrList). Build 21 stored it in a
 *    CDynamicStackArray<CTextureData *>: that stock container's
 *    Clear() treats elements as OWNED objects -- it calls
 *    CTextureData::Clear() (Unbind + free frames) on every slot of
 *    the ALLOCATED capacity (256 slots from the first Push), not
 *    the used count, so the consumer's list teardown dereferenced
 *    255 never-written slots of recycled heap; the first wild
 *    value (0x2da38) faulted in Unbind(). The serial path has no
 *    such list at all (Read_t uploads inline). The new list owns
 *    nothing: Reset() frees only the pointer array.
 *  - Every element is sanity-bracketed before use (ParPtrSane):
 *    a rejected element logs loudly and truncates its list
 *    instead of being dereferenced.
 *  - Affinity is proven by raw svcCreateThread probes (cores 1
 *    and 2, Results logged, once per process). The mask readback
 *    is logged for the record and never interpreted.
 *  - The driver returns FALSE before touching stock state when
 *    no worker core is proven or every worker creation fails;
 *    DictionaryPreload_t then runs the verbatim pre-B21 serial
 *    body. The parallel path can no longer break the serial load.
 *  - Duplicate dictionary entries: phase 1 no longer treats a
 *    same-pass-created object as a settled Find-hit; the second
 *    entry becomes an alias (state 5) that resolves from the
 *    primary's outcome in the consumer, exactly as the serial
 *    loop's second Obtain_t would observe it.
 */

#include "Engine/StdH.h"

#ifdef PLATFORM_3DS

#include <string.h>
#include <3ds.h>

#include <Engine/Base/ParallelPreload.h>
#include <Engine/Graphics/TexPrep_CTR.h>  // SAM3DS B29 (patch 36)
#include <Engine/Base/Console.h>
#include <Engine/Base/Memory.h>
#include <Engine/Base/Stream.h>
#include <Engine/Base/Unzip.h>
#include <Engine/Base/ProgressHook.h>
#include <malloc.h>
#include <Engine/Base/Serial.h>
#include <Engine/Graphics/Texture.h>
#include <Engine/Models/Model.h>
#include <Engine/Network/LevelChange.h>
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
// Deferred-upload list (Build 22): a plain growable array of
// BORROWED texture pointers. It owns nothing -- Reset() frees only
// the pointer array and never touches an element. (Build 21 kept
// this list in a CDynamicStackArray<CTextureData *> whose Clear()
// "clears" the pointed-to objects across the whole allocated
// capacity; that is dump 32. See the file header.)

struct SParPtrList {
  CTextureData **aptd;
  INDEX ctUsed;
  INDEX ctAlloc;
  SParPtrList(void) : aptd(NULL), ctUsed(0), ctAlloc(0) {}
  ~SParPtrList(void) { Reset(); }
  void Add(CTextureData *ptd) {
    if (ctUsed >= ctAlloc) {
      INDEX ctNew = (ctAlloc > 0) ? ctAlloc*2 : 8;
      CTextureData **apNew = new CTextureData *[ctNew];
      for (INDEX i=0; i<ctUsed; i++) apNew[i] = aptd[i];
      delete[] aptd;
      aptd = apNew;
      ctAlloc = ctNew;
    }
    aptd[ctUsed++] = ptd;
  }
  void Reset(void) {
    delete[] aptd;
    aptd = NULL;
    ctUsed = 0;
    ctAlloc = 0;
  }
};

/////////////////////////////////////////////////////////////////////////////
// Heap-range sanity bracket (Build 22). The malloc heap's low end
// is dlmalloc's recorded sbrk base (the same symbol Memory.cpp's
// FREEGUARD uses, verified present in the ELF since Build 12).
// The title's whole grant is 178 MB, so every live engine object
// sits within 256 MB above that base; a "pointer" outside the
// window, unaligned, or NULL is not an object and must never be
// dereferenced. A rejection is loud, never silent.

extern "C" char *__malloc_sbrk_base;

static BOOL ParPtrSane(CTextureData *ptd, const char *strWhere,
                       INDEX iItem, INDEX iElem)
{
  ULONG ul = (ULONG)ptd;
  ULONG ulBase = (ULONG)__malloc_sbrk_base;
  BOOL bOK = (ptd != NULL)
    && ((ul & 3) == 0)
    && (ul >= ulBase)
    && (ul < ulBase + 0x10000000UL);
  if (!bOK) {
    CPrintF("SAM3DS B22 PARLOAD SANITY %s item=%d elem=%d value=%p "
            "REJECTED (heapbase=%p) -- rest of list skipped\n",
            strWhere, (int)iItem, (int)iElem, (void *)ptd,
            (void *)__malloc_sbrk_base);
  }
  return bOK;
}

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
//   5 alias        -- duplicate dictionary entry for an object a
//                     primary item (iAliasOf) is loading in this
//                     same pass; resolves from the primary's
//                     outcome in the consumer (Build 22)

struct SParItem {
  CTFileName *pfnm;
  CSerial *pser;
  INDEX iKind;            // 1 = texture, 2 = model, 0 = not preloaded
  volatile INDEX iState;
  Thread thrLoader;       // valid while iState == 1
  BOOL bCleaned;          // failure cleanup already performed
  INDEX iAliasOf;         // state 5 only: the primary item's index
  char strError[256];
  SParPtrList aDeferred;  // uploads owed, in order (borrowed ptrs)
  INDEX iRAToken;         // B23: readahead drop token, -1 = none
  INDEX iRAState;         // B23: 0 untried, 1 filled, 2 skipped, 4 dropped
};

static SParItem *_aParItems = NULL;
static INDEX _ctParItems = 0;
static volatile INDEX _iParNext = 0;
static volatile BOOL _bParActive = FALSE;
static Thread _thrParMain = NULL;   // SAM3DS B35: set at window open
static volatile BOOL _bParDefer = FALSE;
static volatile BOOL _bParGo = FALSE;   // Build 22: worker start gate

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
    pItem->aDeferred.Add(ptd);
    LightLock_Unlock(&_lockParCtx);
    return;
  }
  LightLock_Unlock(&_lockParCtx);
  // No current item (should not happen while the window is open):
  // upload immediately rather than lose the texture.
  /* SAM3DS B35 (patch 42, audit U5 tripwire): the acquittal of
   * the whole CTR upload backend (audit A13) rests on this
   * fallback never firing on a WORKER -- a worker always has a
   * current item, so it always takes the deferred path above.
   * If this line ever prints with worker=1, A13 is void and the
   * backend's statics are racy after all: the print makes that
   * discoverable from the log instead of by re-audit. */
  {
    static INDEX ctFallbackLogged = 0;
    if (ctFallbackLogged<8) {
      ctFallbackLogged++;
      CPrintF(TRANS("SAM3DS B35 PARLOAD deferred-upload fallback fired (worker=%d) -- audit A13 tripwire\n"),
              (int)(_thrParMain==NULL ? -1
                    : (threadGetCurrent()!=_thrParMain ? 1 : 0)));
    }
  }
  ptd->Sam3DSUploadIfWanted();
}

/////////////////////////////////////////////////////////////////////////////
// Loading one item. The claim (state 0 -> 1, thrLoader) happens in
// the claim helpers under _lockParClaim; this runs the load and
// publishes the outcome.

static void ParLoadItem(SParItem *pItem)
{
  // SAM3DS B21 gate tracing (kept in B22) (patch 28): name every item load so a
  // stall in the pipeline identifies its item and file in the log.
  CPrintF("SAM3DS B22 PARLOAD item %d kind=%d load begin file=%s\n",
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
  CPrintF("SAM3DS B22 PARLOAD item %d load end state=%d\n",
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

/* SAM3DS B36 (patch 43, L2 + L3): the ensure side channel and
 * the drain-while-waiting hook.
 *
 * The detail channel is the load-obtain-split spec section 3's
 * measure-only side channel: Sam3DSParEnsureLoaded records HOW
 * the ensure resolved (claim / wait / cycle / gone / settled)
 * plus the ticks this thread spent asleep in its wait loops;
 * Stock.cpp's guard reads it via Sam3DSParEnsureLastDetail
 * immediately after the call. Thread-keyed by libctru thread
 * handle (THREADLOCAL is a plain global on this platform, so a
 * single shared cell would smear the three load threads).
 *
 * L3(b): both wait loops DRAIN while they wait -- each pass
 * first tries a readahead fill (ParRATryAdvance, the pipeline's
 * deferred work) and only sleeps when no fill is available. */
static BOOL ParRATryAdvance(void);
struct SParEnsureTls { Thread thr; INDEX iDetail;
                       unsigned long long ullWaitTicks; };
static SParEnsureTls _aEnsureTls[8];
static SParEnsureTls *ParEnsureTlsForCurrent(void)
{
  const Thread thrMe = threadGetCurrent();
  for (INDEX i=0; i<8; i++) {
    if (_aEnsureTls[i].thr == thrMe) return &_aEnsureTls[i];
  }
  for (INDEX i=0; i<8; i++) {
    if (_aEnsureTls[i].thr == NULL) {
      _aEnsureTls[i].thr = thrMe;
      return &_aEnsureTls[i];
    }
  }
  return NULL;
}
#define SAM3DS_ENSURE_DETAIL_SETTLED 0
#define SAM3DS_ENSURE_DETAIL_CLAIM   1
#define SAM3DS_ENSURE_DETAIL_WAIT    2
#define SAM3DS_ENSURE_DETAIL_CYCLE   3
#define SAM3DS_ENSURE_DETAIL_GONE    4
INDEX Sam3DSParEnsureLastDetail(unsigned long long *pullWaitTicks)
{
  SParEnsureTls *pTls = ParEnsureTlsForCurrent();
  if (pTls == NULL) return 0;
  if (pullWaitTicks != NULL) *pullWaitTicks = pTls->ullWaitTicks;
  return pTls->iDetail;
}

INDEX Sam3DSParEnsureLoaded(CSerial *pser)
{
  SParEnsureTls *pTls = ParEnsureTlsForCurrent();
  if (pTls != NULL) {
    pTls->iDetail = SAM3DS_ENSURE_DETAIL_SETTLED;
    pTls->ullWaitTicks = 0;
  }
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
    if (pTls != NULL) pTls->iDetail = SAM3DS_ENSURE_DETAIL_GONE;
    while (ParIsCreating(pser)) {
      if (!ParRATryAdvance()) {
        const unsigned long long ullT0 = svcGetSystemTick();
        svcSleepThread(1000000);
        if (pTls != NULL) {
          pTls->ullWaitTicks += svcGetSystemTick() - ullT0;
        }
      }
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
        if (pTls != NULL) pTls->iDetail = SAM3DS_ENSURE_DETAIL_CLAIM;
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
    if (ParWouldCycle(pItem)) {
      if (pTls != NULL) pTls->iDetail = SAM3DS_ENSURE_DETAIL_CYCLE;
      return SAM3DS_ENSURE_CYCLE;
    }
    ParCtxSetWaiting(pItem);
    if (pTls != NULL
        && pTls->iDetail == SAM3DS_ENSURE_DETAIL_SETTLED) {
      pTls->iDetail = SAM3DS_ENSURE_DETAIL_WAIT;
    }
    if (!ParRATryAdvance()) {
      const unsigned long long ullT0 = svcGetSystemTick();
      svcSleepThread(1000000);
      if (pTls != NULL) {
        pTls->ullWaitTicks += svcGetSystemTick() - ullT0;
      }
    }
    ParCtxSetWaiting(NULL);
    __sync_synchronize();
  }
}

/////////////////////////////////////////////////////////////////////////////
// SAM3DS B23 (patch 30): readahead producer. The cache itself lives
// in Unzip.cpp; this side schedules the fills. The RA cursor hands
// out dictionary indices ahead of the claim cursor (bounded by the
// lookahead); any preload thread -- a worker between loads, or the
// consumer while it waits -- may perform a fill. A fill resolves
// the item's filename exactly as CTFileStream::Open_t does, opens
// the zip entry on its own handle, reads the whole entry (the one
// place inflate still happens for this file), and publishes the
// buffer. When the item's real load later opens the same entry,
// UNZIPReadBlock_t serves it from the buffer: no zip lock, no
// second inflate. Consume order and upload order are untouched --
// fills only move inflate earlier, onto whichever core is free.
// A fill failure (loose file, open/read error, bracket full) just
// marks the item skipped; its load then takes the stock path and
// reports any real error itself, exactly as before.

/* SAM3DS B25 (patch 32): lookahead depth 12 -> 48. The B24
 * hardware verdict (section 5) closed the bracket question -- the
 * 32 MB ceiling engaged in all four windows, oomskips/shrinks 0 --
 * and convicted the ITEM COUNT as the binding constraint:
 * residency peaked at 2.0-4.3 MB because only 12 unconsumed entries
 * can be in flight. Residency arithmetic for 48: B24's observed
 * mean inflated entry is ~0.36 MB (peakbytes 4,343,418 over the
 * 12-deep window), so 48 items project to ~17 MB peak -- inside
 * the 32 MB bracket with ~45% headroom. The byte bracket remains
 * the hard bound (Sam3DSRAHasRoom / Sam3DSRAPublish refuse past
 * it, and the OOM cap-halving is still armed), so if a window's
 * entries run larger than the B24 mean the depth degrades
 * gracefully to whatever fits: bytes, not count, become the
 * binding constraint, which is the shape the verdict asked for.
 * PAR_RA_MAXBUFFERS rises with the lookahead (a fill consumes one
 * buffer slot per published entry), and SAM3DS_RA_MAXSLOTS in
 * Unzip.cpp rises to 64 so the slot table never binds first. */
#define PAR_RA_LOOKAHEAD 48
#define PAR_RA_MAXBUFFERS 48
static volatile INDEX _iRANext = 0;
static volatile BOOL _bRAOpen = FALSE;
static volatile SLONG _slRAFillMs = 0;   // producer inflate ms (telemetry)
static INDEX _ctRABracketSkips = 0;

// Fill one item's entry into the readahead cache.
static void ParRAFillOne(INDEX iItem)
{
  SParItem *pItem = &_aParItems[iItem];
  pItem->iRAState = 2;   // skipped unless the publish below succeeds
  CTFileName fnmFull;
  INDEX iFile = ExpandFilePath(EFP_READ, *pItem->pfnm, fnmFull);
  if (iFile != EFP_MODZIP && iFile != EFP_BASEZIP) {
    return;   // loose file: nothing to inflate ahead
  }
  INDEX iHandle = -1;
  UBYTE *pub = NULL;
  try {
    iHandle = UNZIPOpen_t(fnmFull);
    if (Sam3DSRAHandleCached(iHandle)) {
      UNZIPClose(iHandle);
      return;   // already published (a shared entry); loads will hit it
    }
    SLONG slSize = UNZIPGetSize(iHandle);
    if (slSize <= 0) {
      UNZIPClose(iHandle);
      return;
    }
    if (!Sam3DSRAHasRoom(slSize)) {
      // SAM3DS B35 (patch 42, audit R12): atomic -- fillers run
      // on workers AND the main thread concurrently.
      __sync_fetch_and_add(&_ctRABracketSkips, 1);
      UNZIPClose(iHandle);
      return;
    }
    // SAM3DS B24 (patch 31): the fill buffer is plain malloc, NOT
    // the engine allocator: AllocMemory FATALS on OOM instead of
    // returning NULL, so a readahead fill at the bigger B24 bracket
    // could kill the process where B23's catch(...) could not save
    // it. On malloc failure the fill is skipped, the miss counted,
    // and the RA window cap halved (Sam3DSRANoteOOM) so later
    // windows run smaller. Published buffers stay engine-owned:
    // Sam3DSRAPublish adopts the pointer and Sam3DSRAFree frees it
    // with free() (see Unzip.cpp).
    pub = (UBYTE *)malloc(slSize);
    if (pub == NULL) {
      Sam3DSRANoteOOM();
      UNZIPClose(iHandle);
      return;
    }
    const SLONG slT0 = Sam3DSParNowMs();
    UNZIPReadBlock_t(iHandle, pub, 0, slSize);
    // SAM3DS B35 (patch 42, audit R12): atomic add (see above).
    __sync_fetch_and_add((volatile INDEX*)&_slRAFillMs,
                         (INDEX)(Sam3DSParNowMs() - slT0));
    INDEX iToken = Sam3DSRAPublish(iHandle, pub, slSize);
    UNZIPClose(iHandle);
    if (iToken >= 0) {
      pItem->iRAToken = iToken;
      pItem->iRAState = 1;
    } else {
      free(pub);   // refused (dup / bracket raced): we keep ownership (B24: malloc-owned)
    }
  } catch (...) {
    // the stock load path will re-report any real error for this
    // file; a readahead failure must never fail the preload
    if (pub != NULL) free(pub);   // B24: malloc-owned (see fill site)
    if (iHandle >= 0) {
      try { UNZIPClose(iHandle); } catch (...) {}
    }
  }
}

// Perform at most one fill. Unfillable entries (settled, alias,
// not preloaded, already claimed, already tried) are passed over
// inside the call: the second gate run showed why -- when a
// window's dictionary head is a long settled prefix (the previous
// window's loads), one-index-per-call advancement never reaches
// the fillable tail before the window ends (that run's second
// window filled nothing at all). Returns TRUE if a fill ran.
static BOOL ParRATryAdvance(void)
{
  if (!_bRAOpen) return FALSE;
  for (;;) {
    INDEX iLimit = _iParNext + PAR_RA_LOOKAHEAD;
    if (iLimit > _ctParItems) iLimit = _ctParItems;
    INDEX iItem = __sync_fetch_and_add(&_iRANext, 1);
    if (iItem >= iLimit) {
      __sync_fetch_and_add(&_iRANext, -1);
      return FALSE;
    }
    SParItem *pItem = &_aParItems[iItem];
    // Only an UNCLAIMED item (iState 0) can benefit from a fill: a
    // claimed item's load is already running (its stream may
    // already be open and inflating), and a finished item's load
    // is past. The first gate run filled without this check and
    // scored zero hits -- every published buffer belonged to an
    // item whose load had already slurped the same bytes the
    // stock way.
    if (pItem->iState != 0 || pItem->iKind == 0
        || pItem->iRAState != 0) {
      if (pItem->iRAState == 0) pItem->iRAState = 2;
      continue;
    }
    ParRAFillOne(iItem);
    return TRUE;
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
  // Build 22: workers are created BEFORE phase 1 -- so that a
  // total creation failure can still decline to the serial body
  // before any stock state exists -- but they must not claim an
  // item until phase 1 has registered every object and the
  // preload window is open.
  while (!_bParGo) {
    svcSleepThread(1000000);
  }
  for (;;) {
    // SAM3DS B23: feed the readahead cursor before claiming more
    // load work -- this core inflates an upcoming entry while the
    // other threads parse and upload from cache.
    ParRATryAdvance();
    INDEX iItem = ParClaimNext();
    if (iItem < 0) break;
    ParLoadItem(&_aParItems[iItem]);
    pWorker->ctItems++;
  }
}

/////////////////////////////////////////////////////////////////////////////
// Affinity probe (Build 22 -- the Jak B26 method): a core counts
// as granted only when a raw svcCreateThread on it succeeds and
// the probe thread actually runs. Probed once per process, every
// Result logged. The svcGetProcessAffinityMask readback is logged
// for the record and NEVER interpreted -- Build 21 read its bytes
// as per-core booleans ([3,0,0,0]) and created zero workers on
// hardware whose mask, read as a bitmask, granted core 1.

static BOOL _bParProbed = FALSE;
static BOOL _bParCoreGranted[3];
static volatile BOOL _bParProbeRan = FALSE;
static u8 _aParProbeStack[8192] __attribute__((aligned(8)));

static void ParProbeEntry(void *arg)
{
  (void)arg;
  _bParProbeRan = TRUE;
  svcExitThread();
}

static BOOL ParProbeCore(INDEX iCore, s32 iPrio)
{
  _bParProbeRan = FALSE;
  Handle h = 0;
  Result rc = svcCreateThread(&h, ParProbeEntry, 0,
    (u32 *)(_aParProbeStack + sizeof(_aParProbeStack)),
    iPrio, (s32)iCore);
  BOOL bGranted = (rc == 0 && h != 0);
  if (bGranted) {
    // bounded wait (1 s) for the probe thread to actually run
    for (INDEX iWait=0; iWait<1000 && !_bParProbeRan; iWait++) {
      svcSleepThread(1000000);
    }
    svcCloseHandle(h);
  }
  CPrintF("SAM3DS B22 PARLOAD probe core=%d rc=0x%08x %s ran=%d\n",
          (int)iCore, (unsigned)rc,
          bGranted ? "GRANTED" : "REFUSED", (int)_bParProbeRan);
  return bGranted;
}

INDEX Sam3DSParGrantedWorkers(void)
{
  if (!_bParProbed) {
    _bParProbed = TRUE;
    _bParCoreGranted[1] = FALSE;
    _bParCoreGranted[2] = FALSE;
    u8 aMask[4];
    memset(aMask, 0, sizeof(aMask));
    Result rcMask = svcGetProcessAffinityMask(aMask,
                        CUR_PROCESS_HANDLE, 4);
    s32 iIdeal = -1;
    svcGetProcessIdealProcessor(&iIdeal, CUR_PROCESS_HANDLE);
    s32 iPrio = -1;
    svcGetThreadPriority(&iPrio, CUR_THREAD_HANDLE);
    CPrintF("SAM3DS B22 PARLOAD affinity maskread rc=0x%08x "
            "bytes=[%d,%d,%d,%d] ideal=%d mainprio=0x%x "
            "(record only -- not interpreted; raw probes follow)\n",
            (unsigned)rcMask,
            (int)aMask[0], (int)aMask[1], (int)aMask[2], (int)aMask[3],
            (int)iIdeal, (unsigned)iPrio);
    _bParCoreGranted[1] = ParProbeCore(1, iPrio);
    _bParCoreGranted[2] = ParProbeCore(2, iPrio);
    CPrintF("SAM3DS B22 PARLOAD affinity proven workers=%d "
            "(core1=%d core2=%d)\n",
            (int)((_bParCoreGranted[1]?1:0) + (_bParCoreGranted[2]?1:0)),
            (int)_bParCoreGranted[1], (int)_bParCoreGranted[2]);
  }
  return (_bParCoreGranted[1] ? 1 : 0) + (_bParCoreGranted[2] ? 1 : 0);
}

BOOL Sam3DSParCoreGranted(INDEX iCore)
{
  Sam3DSParGrantedWorkers();
  if (iCore < 1 || iCore > 2) return FALSE;
  return _bParCoreGranted[iCore];
}

SLONG Sam3DSParNowMs(void)
{
  return (SLONG)(svcGetSystemTick() * 1000ULL / 268123480ULL);
}

/////////////////////////////////////////////////////////////////////////////
// The driver

BOOL Sam3DSParPreload_t(CDynamicArray<CTFileName> &afnm)
{
  // SAM3DS B29 (patch 36): a load window is opening -- quiesce
  // and join the gameplay prep worker FIRST, before this driver
  // creates its own core-1/2 workers. The prep worker therefore
  // never holds core 2 against a load window, by construction.
  Sam3DSTexPrepStop();

  INDEX ct = afnm.Count();
  if (ct <= 0) return FALSE;

  // Low-headroom transition: use the existing ordered serial body,
  // before making any stocks, worker stacks or deferred GPU uploads.
  // The serial worker decodes and uploads one texture before the
  // next, so its temporary CPU frames don't pile up concurrently.
  const size_t linear=linearSpaceFree();
  if (_lphCurrent==LCP_SIGNALLED && linear<28u*1024u*1024u) {
    CPrintF("SAM3DS PARLOAD serial-low-headroom linear=%u items=%d\n",(unsigned)linear,(int)ct);
    return FALSE;
  }

  // Build 22: decline BEFORE any stock state is touched when no
  // worker core is proven. The caller then runs the verbatim
  // pre-B21 serial body -- a workers=0 preload IS the serial
  // load, by construction (hardware-verdict-build21.md fix 2).
  if (Sam3DSParGrantedWorkers() <= 0) {
    CPrintF("SAM3DS B22 PARLOAD declined: no proven worker core "
            "-- serial body runs\n");
    return FALSE;
  }

  _aParItems = new SParItem[ct];
  _ctParItems = ct;
  _iParNext = 0;
  _bParGo = FALSE;

  // ---- create the workers BEFORE phase 1 (gated on _bParGo):
  // if every creation fails, nothing has been registered yet and
  // the serial body can still run the dictionary untouched.
  SParWorker aWorkers[2];
  INDEX ctWorkers = 0;
  s32 iPrio = 0x30;
  svcGetThreadPriority(&iPrio, CUR_THREAD_HANDLE);
  for (INDEX iCore=1; iCore<=2; iCore++) {
    if (!Sam3DSParCoreGranted(iCore)) {
      CPrintF("SAM3DS B22 PARLOAD thread core=%d NOT PROVEN -- skipped\n",
              (int)iCore);
      continue;
    }
    SParWorker &w = aWorkers[ctWorkers];
    w.iCore = iCore;
    w.ctItems = 0;
    w.thr = threadCreate(ParWorkerProc, &w, 1024*1024, (int)iPrio,
                         (int)iCore, false);
    if (w.thr == NULL) {
      CPrintF("SAM3DS B22 PARLOAD thread core=%d create=NULL\n",
              (int)iCore);
    } else {
      CPrintF("SAM3DS B22 PARLOAD thread core=%d handle=%p prio=0x%x\n",
              (int)iCore, (void *)w.thr, (unsigned)iPrio);
      ctWorkers++;
    }
  }
  if (ctWorkers <= 0) {
    CPrintF("SAM3DS B22 PARLOAD declined: all worker creations "
            "failed -- serial body runs\n");
    delete[] _aParItems;
    _aParItems = NULL;
    _ctParItems = 0;
    return FALSE;
  }

  // ---- phase 1 (serial, main thread): replicate Obtain_t's
  // find-or-create for every dictionary entry, WITHOUT loading.
  // Objects are registered in the stock before any load runs --
  // the ordering nested obtains depend on. (Line-by-line audit
  // against Obtain_t: patches/29-build22.md section 1.)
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
    item.iAliasOf = -1;
    item.strError[0] = 0;
    item.iRAToken = -1;
    item.iRAState = 0;
    CTString strExt = fnm.FileExt();
    if (strExt == ".tex") {
      item.iKind = 1;
      CTextureData *ptd = _pTextureStock->st_ntObjects.Find(fnm);
      if (ptd != NULL) {
        // Build 22: a Find-hit on an object THIS phase-1 pass
        // created (still pending, state 0) is a duplicate
        // dictionary entry, not a settled pre-existing object:
        // the serial loop's second Obtain_t would find it loaded
        // (or retry the load itself after a failure). Alias this
        // entry to the primary; the consumer resolves it from
        // the primary's outcome. MarkUsed and fnm_pserPreloaded
        // are deferred to that resolution -- setting them here
        // would leave fnm_pserPreloaded naming an object the
        // failure path may delete.
        INDEX iPrimary = -1;
        for (INDEX j=0; j<i; j++) {
          if (_aParItems[j].pser == (CSerial *)ptd
              && _aParItems[j].iState == 0) { iPrimary = j; break; }
        }
        if (iPrimary >= 0) {
          item.pser = ptd;
          item.iState = 5;
          item.iAliasOf = iPrimary;
        } else {
          ptd->MarkUsed();              // the preload reference
          item.pser = ptd;
          fnm.fnm_pserPreloaded = ptd;
        }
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
        INDEX iPrimary = -1;
        for (INDEX j=0; j<i; j++) {
          if (_aParItems[j].pser == (CSerial *)pmd
              && _aParItems[j].iState == 0) { iPrimary = j; break; }
        }
        if (iPrimary >= 0) {
          item.pser = pmd;
          item.iState = 5;
          item.iAliasOf = iPrimary;
        } else {
          pmd->MarkUsed();
          item.pser = pmd;
          fnm.fnm_pserPreloaded = pmd;
        }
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

  // ---- SAM3DS B36 (patch 43, L3a): dependency-first claim
  // order. The claim cursor walks the item array in order, and
  // the dictionary's order interleaves models with the textures
  // they depend on: a model claimed early stalls its loader on
  // ensure-waits for textures not yet loaded, while the workers
  // behind it hold claims the model needs. Stable-partition the
  // PENDING items so every texture (kind 1, the dependency)
  // precedes every model (kind 2, the dependent); settled and
  // alias items keep their relative order in a tail partition
  // (aliases resolve through iAliasOf, remapped below). Runs
  // before the RA window opens and before the workers are
  // released, so no cursor has consumed an index yet.
  {
    static SParItem *aSorted = NULL;
    static INDEX *aiOldToNew = NULL;
    aSorted = new SParItem[_ctParItems];
    aiOldToNew = new INDEX[_ctParItems];
    INDEX iDst = 0;
    for (INDEX pass=0; pass<3; pass++) {
      for (INDEX i=0; i<_ctParItems; i++) {
        const SParItem &it = _aParItems[i];
        const BOOL bPending = (it.iState == 0);
        const INDEX iClass = !bPending ? 2
                           : (it.iKind == 1 ? 0 : 1);
        if (iClass != pass) continue;
        aSorted[iDst] = it;
        aiOldToNew[i] = iDst;
        iDst++;
      }
    }
    for (INDEX i=0; i<_ctParItems; i++) {
      if (aSorted[i].iAliasOf >= 0) {
        aSorted[i].iAliasOf = aiOldToNew[aSorted[i].iAliasOf];
      }
    }
    memcpy(_aParItems, aSorted, sizeof(SParItem) * _ctParItems);
    delete[] aSorted;
    delete[] aiOldToNew;
    INDEX ctTexPending = 0, ctMdlPending = 0;
    for (INDEX i=0; i<_ctParItems; i++) {
      if (_aParItems[i].iState != 0) continue;
      if (_aParItems[i].iKind == 1) ctTexPending++;
      if (_aParItems[i].iKind == 2) ctMdlPending++;
    }
    CPrintF("SAM3DS B36 L3 claim order dependency-first: %d textures before %d models\n",
            (int)ctTexPending, (int)ctMdlPending);
  }

  // ---- SAM3DS B24: open the readahead window (patch 31). B23
  // sized the bracket from mallinfo's free figure in the UNGROWN
  // libc arena (4.2-6.0 MB at window open on hardware), so the
  // 32 MB ceiling never engaged anywhere: every window sat at the
  // 2 MB floor and both preloads ran SLOWER than B22's serial
  // baseline. B24 sizes from grant headroom instead: a quarter of
  // (APPMEMALLOC grant - measured heap high-water), clamped to
  // [2 MB, 32 MB]. The high-water is the engine allocator's own
  // sampled peak (Memory.cpp), ~24-27 MB at these load marks on
  // hardware, which puts the bracket at the 32 MB ceiling with
  // ~130 MB of grant still uncommitted behind it. The inputs are
  // logged so the gate log explains the bracket it ran with.
  if (_lphCurrent == LCP_SIGNALLED) {
    // During ChangeLevel_internal, the old world still occupies memory.
    // A cache hit still needs a second full buffer in Stream.cpp, so give
    // required texture allocations priority over speculative fills.
    CPrintF("SAM3DS PARLOAD readahead=off reason=level-transition\n");
  } else {
    extern SLONG Sam3DSHeapHighWater(void);
    struct mallinfo mi = mallinfo();
    const SLONG slGrant = 186646528;   // 178 MB APPMEMALLOC limit
    const SLONG slHW = Sam3DSHeapHighWater();
    SLONG slCapBytes = (slGrant - slHW) / 4;
#ifdef PLATFORM_3DS
    /* SAM3DS B51: the malloc heap is NOT the grant. B44 fixed it at
     * 64 MiB (__ctru_heap_size; the rest is linear), so (grant - hw)/4
     * always gave the 32 MB ceiling: up to 32 MB of readahead buffers
     * in a heap with ~33 MB free at the level-2 load (B50 died there
     * on ALLOCFAIL). Size from the real free space instead (mallinfo free plus
     * the heap the arena has not grown into yet): a third of it, between 2 MB and 12 MB (B49's level-2 window peaked
     * at 11.5 MB). */
    {
      const SLONG slHeap = 64*1024*1024;   // __ctru_heap_size (SeriousSam.cpp)
      SLONG slAvail = (SLONG)mi.fordblks;
      if ((SLONG)mi.arena < slHeap) slAvail += slHeap - (SLONG)mi.arena;
      // Leave contiguous heap space for the active decompressed
      // stream, its RGBA mip chain, and worker scratch. The cached
      // copy is still speculative and may never be consumed.
      slCapBytes = slAvail / 6;
      if (slCapBytes > 4*1024*1024) slCapBytes = 4*1024*1024;
    }
#endif
    if (slCapBytes < 2*1024*1024) slCapBytes = 2*1024*1024;
    if (slCapBytes > 32*1024*1024) slCapBytes = 32*1024*1024;
    _iRANext = 0;
    _slRAFillMs = 0;
    _ctRABracketSkips = 0;
    Sam3DSRAWindowBegin(PAR_RA_MAXBUFFERS, slCapBytes);
    _bRAOpen = TRUE;
    CPrintF("SAM3DS B24 PARLOAD readahead bracket buffers<=%d bytes<=%d (grant=%d highwater=%d mallinfo free=%d)\n",
            (int)PAR_RA_MAXBUFFERS, (int)slCapBytes, (int)slGrant,
            (int)slHW, (int)mi.fordblks);
  }

  // ---- SAM3DS B23: prime the pipeline before releasing the
  // workers. The main thread fills the head of the dictionary
  // while the workers are still gated on _bParGo, so the first
  // loads hit published buffers instead of racing their own fills
  // (the first gate run's zero-hit lesson). Bounded by the
  // lookahead and the bracket; the workers keep the cursor fed
  // from there.
  {
    INDEX ctPrime = 0;
    while (ctPrime < 64 && ParRATryAdvance()) {
      ctPrime++;
    }
    CPrintF("SAM3DS B23 PARLOAD readahead primed steps=%d\n",
            (int)ctPrime);
  }

  // ---- open the window and release the workers
  _thrParMain = threadGetCurrent();   // SAM3DS B35: A13 tripwire
  _bParActive = TRUE;
  _bParDefer = TRUE;
  __sync_synchronize();
  _bParGo = TRUE;
  CPrintF("SAM3DS B22 PARLOAD begin items=%d work=%d workers=%d\n",
          (int)ct, (int)ctWork, (int)ctWorkers);
  SLONG slT0 = Sam3DSParNowMs();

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
    if (item.iState == 5) {
      // Build 22: alias of an earlier item. The consumer is
      // in-order, so the primary (smaller index) is already
      // consumed and its outcome final.
      SParItem &pri = _aParItems[item.iAliasOf];
      if (pri.iState == 2) {
        // the serial second Obtain_t: Find-hit on the loaded
        // object -- one more preload reference, same result
        Sam3DSStockLock();
        item.pser->MarkUsed();
        Sam3DSStockUnlock();
        item.pfnm->fnm_pserPreloaded = item.pser;
        ctLoaded++;
      } else {
        // the primary failed and its object is deleted; the
        // serial loop would have retried and printed its own
        // error. The observable result -- NULL plus the line --
        // is identical. pri.pser is never dereferenced here.
        item.pfnm->fnm_pserPreloaded = NULL;
        CPrintF(TRANS("Cannot preload %s: %s\n"),
                (const char *)(CTString &)*item.pfnm, pri.strError);
        ctFailed++;
      }
      continue;
    }
    INDEX ctWaits = 0;
    while (item.iState < 2) {
      INDEX iHelp = ParClaimNext();
      if (iHelp >= 0) {
        ParLoadItem(&_aParItems[iHelp]);
        ctMainLoaded++;
      } else {
        // SAM3DS B23: while waiting, the main thread produces
        // readahead too -- its alternative is sleeping.
        if (!ParRATryAdvance()) {
          svcSleepThread(1000000);
        }
        // gate tracing: a waiting consumer names its item every ~2 s
        if ((++ctWaits % 2000) == 0) {
          CPrintF("SAM3DS B22 PARLOAD consumer wait i=%d state=%d loader=%p\n",
                  (int)i, (int)item.iState, (void *)item.thrLoader);
        }
      }
    }
    // SAM3DS B23: the item is consumed (loaded or failed) -- its
    // readahead buffer, if one was published for it, is released.
    if (item.iRAToken >= 0) {
      Sam3DSRADrop(item.iRAToken);
      item.iRAToken = -1;
      item.iRAState = 4;
    }
    if (item.iState == 2) {
      ctLoaded++;
      item.pfnm->fnm_pserPreloaded = item.pser;
      // Build 22: every element passes the heap-range sanity
      // bracket before it is dereferenced; a rejection truncates
      // this item's list (logged by ParPtrSane) instead of
      // aborting the load. Reset() frees only the pointer array
      // -- the elements are borrowed stock objects and are never
      // cleared or deleted through this list (dump 32).
      for (INDEX k=0; k<item.aDeferred.ctUsed; k++) {
        if (!ParPtrSane(item.aDeferred.aptd[k], "consume", i, k)) {
          break;
        }
        CPrintF("SAM3DS B22 PARLOAD consume i=%d upload %d/%d\n",
                (int)i, (int)k, (int)item.aDeferred.ctUsed);
        item.aDeferred.aptd[k]->Sam3DSUploadIfWanted();
      }
      item.aDeferred.Reset();
      CPrintF("SAM3DS B22 PARLOAD consume i=%d uploads done\n", (int)i);
      // the preload reference, mirroring Obtain_t's post-load mark
      Sam3DSStockLock();
      item.pser->MarkUsed();
      Sam3DSStockUnlock();
      CPrintF("SAM3DS B22 PARLOAD consume i=%d marked\n", (int)i);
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
  // SAM3DS B23: close the readahead window -- every reader has
  // joined, so the remaining buffers drop here.
  if (_bRAOpen) {
    Sam3DSRAPrintStats();
    CPrintF("SAM3DS B24 PARLOAD readahead fillms=%d bracketskips=%d oomskips=%d shrinks=%d\n",
            (int)_slRAFillMs, (int)_ctRABracketSkips,
            (int)Sam3DSRAOOMSkips(), (int)Sam3DSRAShrinkCount());
    Sam3DSRAWindowEnd();
    _bRAOpen = FALSE;
  }
  CPrintF("SAM3DS B22 PARLOAD end wall=%dms loaded=%d failed=%d "
          "byworkers=%d bymain=%d\n",
          (int)(Sam3DSParNowMs() - slT0), (int)ctLoaded, (int)ctFailed,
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
