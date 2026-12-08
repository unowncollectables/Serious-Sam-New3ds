/* SAM3DS B36 (patch 43, L2): the pass-2 obtain split.
 * See ObtainSplit.h and phase2/load-obtain-split-spec.md.
 *
 * Mechanics (spec sections 3-6):
 *  - a thread-local stack of live guards (depth cap 32; deeper
 *    nests count as overflow and are not pushed);
 *  - file attribution reads thread-local CUMULATIVE counters at
 *    guard birth and death and credits the DIFFERENCE to the
 *    innermost guard only: the zip path's counters are Unzip's
 *    per-thread inflate/read split (patch 43 I1), opens and
 *    loose reads are counted by the hooks below (fed from
 *    Stream.cpp), upload ticks by the wrapper's counter
 *    (Sam3DSUploadTicks). A nested event's file work is inside
 *    its parent's window too, but only the innermost guard's
 *    delta is credited at ITS death -- the parent's delta is
 *    computed against ITS OWN baselines, so the same ticks are
 *    never double-credited: the parent's baseline predates the
 *    child, and the child's credited span is excluded from the
 *    parent by re-baselining the parent at child death... (no:
 *    simpler and exact -- at child death the child's deltas are
 *    SUBTRACTED from the parent's pending window by advancing
 *    the parent's baselines by the child's deltas. See the
 *    destructor.)
 *  - cells are credited under a LightLock; printing happens at
 *    End from a snapshot, outside the lock's hot path.
 */
#include "Engine/StdH.h"
#ifdef PLATFORM_3DS

#include <Engine/Base/ObtainSplit.h>
#include <Engine/Base/ParallelPreload.h>
#include <Engine/Base/Console.h>
#include <stdio.h>
#include <string.h>
#include <exception>
#include <3ds.h>

/* Feeds owned by other modules. */
extern void Sam3DSTlsUnzipSplit(unsigned long long *pullInflate,
                                unsigned long long *pullRead,
                                BOOL bReset);
extern unsigned long long Sam3DSUploadTicks(void);
extern void Sam3DSWitnessPrintf(const char *strFmt, ...);

INDEX Sam3DSObtainKind(const CTextureData *) { return SAM3DS_OBK_TEXTURE; }
INDEX Sam3DSObtainKind(const CModelData *)   { return SAM3DS_OBK_MODEL; }
INDEX Sam3DSObtainKind(const CSoundData *)   { return SAM3DS_OBK_SOUND; }
INDEX Sam3DSObtainKind(const CEntityClass *) { return SAM3DS_OBK_CLASS; }
INDEX Sam3DSObtainKind(const CMeshData *)    { return SAM3DS_OBK_MESH; }
INDEX Sam3DSObtainKind(const CSkeletonData *){ return SAM3DS_OBK_SKELETON; }
INDEX Sam3DSObtainKind(const CAnimSet *)     { return SAM3DS_OBK_ANIMSET; }
INDEX Sam3DSObtainKind(const CAnimData *)    { return SAM3DS_OBK_ANIMDATA; }
INDEX Sam3DSObtainKind(const CShader *)      { return SAM3DS_OBK_SHADER; }
INDEX Sam3DSObtainKind(const CSerial *)      { return SAM3DS_OBK_OTHER; }

static const char *Sam3DSObKindName(INDEX i)
{
  static const char *aNames[SAM3DS_OBK_NKINDS] = {
    "texture", "model", "sound", "class", "mesh",
    "skeleton", "animset", "animdata", "shader", "other" };
  return aNames[(i>=0 && i<SAM3DS_OBK_NKINDS) ? i : SAM3DS_OBK_OTHER];
}
static const char *Sam3DSObRouteName(INDEX i)
{
  static const char *aNames[SAM3DS_OBR_NROUTES] = {
    "hit", "create", "ensure-claim", "ensure-wait",
    "ensure-cycle", "ensure-create" };
  return aNames[(i>=0 && i<SAM3DS_OBR_NROUTES) ? i : 0];
}

/* ---------------- cells ---------------- */
struct Sam3DSObCell {
  unsigned long long ullTicks;
  INDEX ctEvents;
  unsigned long long ullInfTicks, ullZipReadTicks, ullUploadTicks;
  INDEX ctOpens;
  SLONG slZipBytes, slLooseBytes;
  unsigned long long ullLooseTicks;
};
static Sam3DSObCell Sam3DS_aRootCells[SAM3DS_OBK_NKINDS][SAM3DS_OBR_NROUTES];
static Sam3DSObCell Sam3DS_aAllCells[SAM3DS_OBK_NKINDS][SAM3DS_OBR_NROUTES];
static LightLock Sam3DS_lockCells;
static BOOL Sam3DS_bCellsInit = FALSE;
static volatile BOOL Sam3DS_bSplitActive = FALSE;
static volatile BOOL Sam3DS_bSplitArmed = FALSE;
static volatile INDEX Sam3DS_ctFailed = 0;
static volatile INDEX Sam3DS_ctOverflow = 0;
static volatile INDEX Sam3DS_ctForeign = 0;
static volatile INDEX Sam3DS_ctClockReads = 0;

/* Top files per kind (root events only), by ticks. */
#define SAM3DS_OB_TOPN 8
struct Sam3DSObTop { char strName[96]; unsigned long long ullTicks; };
static Sam3DSObTop Sam3DS_aTop[SAM3DS_OBK_NKINDS][SAM3DS_OB_TOPN];

static unsigned long long Sam3DSObNow(void)
{
  __sync_fetch_and_add(&Sam3DS_ctClockReads, 1);
  return svcGetSystemTick();
}
static INDEX Sam3DSObMs(unsigned long long ullTicks)
{
  return (INDEX)(ullTicks * 1000ULL / SYSCLOCK_ARM11);
}

/* ---------------- per-thread attribution ----------------
 * PLATFORM FACT (ThreadLocalStorage.h): devkitARM/newlib has
 * no TLS runtime on 3DS -- the engine's THREADLOCAL macro is a
 * plain global here. A single shared guard stack would corrupt
 * under the three load threads (interleaved pushes/pops), so
 * the contexts are keyed by libctru thread handle instead: a
 * fixed table of 8, claimed under the cells lock. Same for the
 * Unzip split counters and the ensure detail channel, which
 * use the same pattern in their own modules. */
struct Sam3DSObFrame {
  INDEX ctOpens;
  SLONG slZipBytes, slLooseBytes;
  unsigned long long ullLooseTicks;
};
struct Sam3DSObCtx {
  Thread thr;
  Sam3DSObFrame frame;
  Sam3DSObtainGuard *stack[32];
  INDEX depth;
};
static Sam3DSObCtx Sam3DS_aCtx[8];
static Sam3DSObCtx *Sam3DSObCtxForCurrent(void)
{
  const Thread thrMe = threadGetCurrent();
  for (INDEX i=0; i<8; i++) {
    if (Sam3DS_aCtx[i].thr == thrMe) return &Sam3DS_aCtx[i];
  }
  for (INDEX i=0; i<8; i++) {
    if (Sam3DS_aCtx[i].thr == NULL) {
      Sam3DS_aCtx[i].thr = thrMe;
      return &Sam3DS_aCtx[i];
    }
  }
  return NULL;  /* table full: instrumentation degrades off */
}

void Sam3DSObtainNoteOpen(BOOL bFromZip, SLONG slBytes)
{
  if (!Sam3DS_bSplitActive) return;
  Sam3DSObCtx *ctx = Sam3DSObCtxForCurrent();
  if (ctx==NULL || ctx->depth<=0) return;
  ctx->frame.ctOpens++;
  if (bFromZip) ctx->frame.slZipBytes += slBytes;
}
void Sam3DSObtainNoteLooseRead(SLONG slBytes,
                                unsigned long long ullTicks)
{
  if (!Sam3DS_bSplitActive) return;
  Sam3DSObCtx *ctx = Sam3DSObCtxForCurrent();
  if (ctx==NULL || ctx->depth<=0) return;
  ctx->frame.slLooseBytes += slBytes;
  ctx->frame.ullLooseTicks += ullTicks;
}

/* ---------------- window ---------------- */
void Sam3DSObtainSplitBegin(void)
{
  if (!Sam3DS_bCellsInit) {
    LightLock_Init(&Sam3DS_lockCells);
    Sam3DS_bCellsInit = TRUE;
  }
  LightLock_Lock(&Sam3DS_lockCells);
  memset(Sam3DS_aRootCells, 0, sizeof(Sam3DS_aRootCells));
  memset(Sam3DS_aAllCells, 0, sizeof(Sam3DS_aAllCells));
  memset(Sam3DS_aTop, 0, sizeof(Sam3DS_aTop));
  LightLock_Unlock(&Sam3DS_lockCells);
  Sam3DS_ctFailed = 0;
  Sam3DS_ctOverflow = 0;
  Sam3DS_ctForeign = 0;
  Sam3DS_ctClockReads = 0;
  /* The disarm switch (spec section 7's A/B): the marker file
   * leaves the window measured-but-inert -- guards construct
   * and destruct without pushing, so the pass runs at native
   * cost for the overhead comparison. */
  Sam3DS_bSplitArmed = TRUE;
  FILE *pf = fopen("sdmc:/sam3ds/no-obtsplit", "rb");
  if (pf != NULL) {
    fclose(pf);
    Sam3DS_bSplitArmed = FALSE;
  }
  Sam3DS_bSplitActive = TRUE;
  CPrintF("SAM3DS B36 LOADTIMER sub=pass2-obtain armed=%d\n",
          (int)Sam3DS_bSplitArmed);
}

BOOL Sam3DSObtainSplitActive(void) { return Sam3DS_bSplitActive; }

void Sam3DSObtainSplitEnd(BOOL bComplete)
{
  Sam3DS_bSplitActive = FALSE;
  Sam3DSObCell aRoot[SAM3DS_OBK_NKINDS][SAM3DS_OBR_NROUTES];
  Sam3DSObTop aTop[SAM3DS_OBK_NKINDS][SAM3DS_OB_TOPN];
  LightLock_Lock(&Sam3DS_lockCells);
  memcpy(aRoot, Sam3DS_aRootCells, sizeof(aRoot));
  memcpy(aTop, Sam3DS_aTop, sizeof(aTop));
  LightLock_Unlock(&Sam3DS_lockCells);

  unsigned long long ullD = 0;   /* create-route root total */
  unsigned long long ullF = 0;   /* all root totals */
  unsigned long long ullCW = 0;  /* ensure-wait root total */
  for (INDEX k=0; k<SAM3DS_OBK_NKINDS; k++) {
    for (INDEX r=0; r<SAM3DS_OBR_NROUTES; r++) {
      const Sam3DSObCell &c = aRoot[k][r];
      if (c.ctEvents<=0) continue;
      CPrintF("SAM3DS B36 LOADTIMER sub=pass2-obtain kind=%s route=%s"
              " ms=%d events=%d inflate_ms=%d zipread_ms=%d opens=%d"
              " zipbytes=%d loosebytes=%d looseread_ms=%d upload_ms=%d root=1\n",
              Sam3DSObKindName(k), Sam3DSObRouteName(r),
              Sam3DSObMs(c.ullTicks), (int)c.ctEvents,
              Sam3DSObMs(c.ullInfTicks), Sam3DSObMs(c.ullZipReadTicks),
              (int)c.ctOpens, (int)c.slZipBytes, (int)c.slLooseBytes,
              Sam3DSObMs(c.ullLooseTicks), Sam3DSObMs(c.ullUploadTicks));
      ullF += c.ullTicks;
      if (r==SAM3DS_OBR_CREATE || r==SAM3DS_OBR_ENSURE_CREATE) {
        ullD += c.ullTicks;
      }
      if (r==SAM3DS_OBR_ENSURE_WAIT) ullCW += c.ullTicks;
    }
  }
  for (INDEX k=0; k<SAM3DS_OBK_NKINDS; k++) {
    for (INDEX i=0; i<SAM3DS_OB_TOPN; i++) {
      if (aTop[k][i].ullTicks==0) continue;
      CPrintF("SAM3DS B36 LOADTIMER sub=pass2-obtain-top kind=%s file=%s ms=%d\n",
              Sam3DSObKindName(k), aTop[k][i].strName,
              Sam3DSObMs(aTop[k][i].ullTicks));
    }
  }
  /* The spec section 8 decision figures, printed for the gate
   * log to read mechanically: branch 3 (child-level delegation,
   * L5) fires iff D >= 25 s AND S_child >= 10 s, evaluated on
   * the LOWER of the Azahar and hardware figures. */
  const INDEX iDMs = Sam3DSObMs(ullD);
  const INDEX iFMs = Sam3DSObMs(ullF);
  const INDEX iCWMs = Sam3DSObMs(ullCW);
  const INDEX iSChildMs = (INDEX)(0.7 * (iFMs < iCWMs/2 ? iFMs : iCWMs/2));
  const INDEX iBranch = (iDMs>=25000 && iSChildMs>=10000) ? 3 : 0;
  CPrintF("SAM3DS B36 L2DECIDE D_ms=%d F_ms=%d CW_ms=%d S_child_ms=%d branch=%d\n",
          (int)iDMs, (int)iFMs, (int)iCWMs, (int)iSChildMs,
          (int)iBranch);
  CPrintF("SAM3DS B36 LOADTIMER sub=pass2-obtain-summary complete=%d"
          " foreign=%d overflow=%d failed=%d clock_reads=%d\n",
          (int)bComplete, (int)Sam3DS_ctForeign,
          (int)Sam3DS_ctOverflow, (int)Sam3DS_ctFailed,
          (int)Sam3DS_ctClockReads);
}

/* ---------------- the guard ---------------- */
Sam3DSObtainGuard::Sam3DSObtainGuard(INDEX _iKind,
                                     const CTFileName &fnm)
  : iKind(_iKind), iRoute(SAM3DS_OBR_HIT), bEnsureGone(FALSE),
    bPushed(FALSE), pCtx(NULL)
{
  strName[0] = 0;
  pCtx = Sam3DSObCtxForCurrent();
  if (Sam3DS_bSplitActive && Sam3DS_bSplitArmed && pCtx!=NULL) {
    Sam3DSObCtx *ctx = (Sam3DSObCtx *)pCtx;
    if (ctx->depth < 32) {
      ctx->stack[ctx->depth++] = this;
      bPushed = TRUE;
    } else {
      __sync_fetch_and_add(&Sam3DS_ctOverflow, 1);
    }
  }
  ullT0 = Sam3DSObNow();
  Sam3DSTlsUnzipSplit(&ullInfBase, &ullZipReadBase, FALSE);
  ullUploadBase = Sam3DSUploadTicks();
  Sam3DSObCtx *ctx = (Sam3DSObCtx *)pCtx;
  ctOpensBase = ctx!=NULL ? ctx->frame.ctOpens : 0;
  slZipBytesBase = ctx!=NULL ? ctx->frame.slZipBytes : 0;
  slLooseBytesBase = ctx!=NULL ? ctx->frame.slLooseBytes : 0;
  ullLooseTicksBase = ctx!=NULL ? ctx->frame.ullLooseTicks : 0;
  const char *str = fnm;
  if (str != NULL) {
    strncpy(strName, str, sizeof(strName)-1);
    strName[sizeof(strName)-1] = 0;
  }
}

void Sam3DSObtainGuard::NoteEnsure(INDEX iDetail)
{
  switch (iDetail) {
  case 1: /* claim */
    if (iRoute==SAM3DS_OBR_HIT || iRoute==SAM3DS_OBR_ENSURE_WAIT) {
      iRoute = SAM3DS_OBR_ENSURE_CLAIM;
    }
    break;
  case 2: /* wait */
    if (iRoute==SAM3DS_OBR_HIT) iRoute = SAM3DS_OBR_ENSURE_WAIT;
    break;
  case 3: /* cycle */
    iRoute = SAM3DS_OBR_ENSURE_CYCLE;
    break;
  case 4: /* gone: the caller loops and may create */
    bEnsureGone = TRUE;
    break;
  default:
    break;
  }
}

void Sam3DSObtainGuard::NoteCreate(void)
{
  iRoute = bEnsureGone ? SAM3DS_OBR_ENSURE_CREATE : SAM3DS_OBR_CREATE;
}

Sam3DSObtainGuard::~Sam3DSObtainGuard()
{
  const unsigned long long ullT1 = Sam3DSObNow();
  const BOOL bFailed = std::uncaught_exception();
  unsigned long long ullInf1, ullZipRead1;
  Sam3DSTlsUnzipSplit(&ullInf1, &ullZipRead1, FALSE);
  const unsigned long long ullUpload1 = Sam3DSUploadTicks();

  Sam3DSObCtx *ctx = (Sam3DSObCtx *)pCtx;
  Sam3DSObCell delta;
  memset(&delta, 0, sizeof(delta));
  delta.ullTicks = ullT1 - ullT0;
  delta.ctEvents = 1;
  /* The unzip split and upload counters are cumulative; a
   * cross-thread claim of the same slot between birth and
   * death can make a raw delta wrap -- clamp at zero rather
   * than credit a wrapped span (the cells stay honest; the
   * smear shows up as slightly under-credited file time). */
  delta.ullInfTicks = ullInf1>=ullInfBase ? ullInf1-ullInfBase : 0;
  delta.ullZipReadTicks = ullZipRead1>=ullZipReadBase
                        ? ullZipRead1-ullZipReadBase : 0;
  delta.ullUploadTicks = ullUpload1>=ullUploadBase
                       ? ullUpload1-ullUploadBase : 0;
  delta.ctOpens = ctx!=NULL ? ctx->frame.ctOpens - ctOpensBase : 0;
  delta.slZipBytes = ctx!=NULL ? ctx->frame.slZipBytes - slZipBytesBase : 0;
  delta.slLooseBytes = ctx!=NULL ? ctx->frame.slLooseBytes - slLooseBytesBase : 0;
  delta.ullLooseTicks = ctx!=NULL ? ctx->frame.ullLooseTicks - ullLooseTicksBase : 0;

  BOOL bIsRoot = FALSE;
  if (bPushed && ctx!=NULL) {
    if (ctx->depth>0 && ctx->stack[ctx->depth-1]==this) {
      ctx->depth--;
      bIsRoot = (ctx->depth==0);
    } else {
      /* Out-of-order destruction (a guard outliving its parent
       * across an exception path): count it foreign, unstack
       * defensively, still credit as non-root. */
      __sync_fetch_and_add(&Sam3DS_ctForeign, 1);
      for (INDEX i=0; i<ctx->depth; i++) {
        if (ctx->stack[i]==this) {
          for (INDEX j=i; j+1<ctx->depth; j++) {
            ctx->stack[j] = ctx->stack[j+1];
          }
          ctx->depth--;
          break;
        }
      }
    }
    /* Exclude this event's file work from the parent's window:
     * advance the parent's baselines by this event's deltas, so
     * file attribution stays innermost-only (spec section 4)
     * while the parent's TIME still includes the child. */
    if (ctx->depth>0) {
      Sam3DSObtainGuard *pParent = ctx->stack[ctx->depth-1];
      pParent->ullInfBase += delta.ullInfTicks;
      pParent->ullZipReadBase += delta.ullZipReadTicks;
      pParent->ullUploadBase += delta.ullUploadTicks;
      pParent->ctOpensBase += delta.ctOpens;
      pParent->slZipBytesBase += delta.slZipBytes;
      pParent->slLooseBytesBase += delta.slLooseBytes;
      pParent->ullLooseTicksBase += delta.ullLooseTicks;
    }
  }
  if (bFailed) __sync_fetch_and_add(&Sam3DS_ctFailed, 1);

  if (Sam3DS_bCellsInit) {
    LightLock_Lock(&Sam3DS_lockCells);
    Sam3DSObCell &all = Sam3DS_aAllCells[iKind][iRoute];
    all.ullTicks += delta.ullTicks;
    all.ctEvents += 1;
    if (bIsRoot) {
      Sam3DSObCell &root = Sam3DS_aRootCells[iKind][iRoute];
      root.ullTicks += delta.ullTicks;
      root.ctEvents += 1;
      root.ullInfTicks += delta.ullInfTicks;
      root.ullZipReadTicks += delta.ullZipReadTicks;
      root.ullUploadTicks += delta.ullUploadTicks;
      root.ctOpens += delta.ctOpens;
      root.slZipBytes += delta.slZipBytes;
      root.slLooseBytes += delta.slLooseBytes;
      root.ullLooseTicks += delta.ullLooseTicks;
      /* top files for this kind */
      INDEX iWorst = 0;
      for (INDEX i=1; i<SAM3DS_OB_TOPN; i++) {
        if (Sam3DS_aTop[iKind][i].ullTicks
            < Sam3DS_aTop[iKind][iWorst].ullTicks) iWorst = i;
      }
      if (delta.ullTicks > Sam3DS_aTop[iKind][iWorst].ullTicks) {
        strncpy(Sam3DS_aTop[iKind][iWorst].strName, strName, 95);
        Sam3DS_aTop[iKind][iWorst].strName[95] = 0;
        Sam3DS_aTop[iKind][iWorst].ullTicks = delta.ullTicks;
      }
    }
    LightLock_Unlock(&Sam3DS_lockCells);
  }
}

#endif // PLATFORM_3DS
