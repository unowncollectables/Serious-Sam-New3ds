/* SAM3DS B36 (patch 43, L2): the pass-2 obtain split.
 *
 * Implements phase2/load-obtain-split-spec.md: every
 * CStock_TYPE::Obtain_t call during the instrumented window is
 * one event, classified by (kind, route) and timed; file work
 * inside the event (zip opens, inflate ticks, loose reads,
 * texture-upload ticks) is attributed to the INNERMOST active
 * event on the calling thread. Root events (stack depth 0->1)
 * feed the decision cells the spec's section 8 reads.
 *
 * PLATFORM_3DS only; the whole module compiles to nothing
 * elsewhere. Overhead contract (spec section 7): the armed
 * pass-2 must cost <=1% and <=250 ms against the disarmed run;
 * the disarm switch is the marker file
 * sdmc:/sam3ds/no-obtsplit (checked once at Begin).
 */
#ifndef SE_INCL_OBTAINSPLIT_H
#define SE_INCL_OBTAINSPLIT_H
#ifdef PLATFORM_3DS

#include <Engine/Base/Types.h>

/* Kinds (spec section 2). */
#define SAM3DS_OBK_TEXTURE   0
#define SAM3DS_OBK_MODEL     1
#define SAM3DS_OBK_SOUND     2
#define SAM3DS_OBK_CLASS     3
#define SAM3DS_OBK_MESH      4
#define SAM3DS_OBK_SKELETON  5
#define SAM3DS_OBK_ANIMSET   6
#define SAM3DS_OBK_ANIMDATA  7
#define SAM3DS_OBK_SHADER    8
#define SAM3DS_OBK_OTHER     9
#define SAM3DS_OBK_NKINDS    10

/* Routes (spec section 2). */
#define SAM3DS_OBR_HIT           0
#define SAM3DS_OBR_CREATE        1
#define SAM3DS_OBR_ENSURE_CLAIM  2
#define SAM3DS_OBR_ENSURE_WAIT   3
#define SAM3DS_OBR_ENSURE_CYCLE  4
#define SAM3DS_OBR_ENSURE_CREATE 5
#define SAM3DS_OBR_NROUTES       6

class CTextureData;
class CModelData;
class CSoundData;
class CEntityClass;
class CMeshData;
class CSkeletonData;
class CAnimSet;
class CAnimData;
class CShader;
class CSerial;

/* Kind by overload resolution at the Stock.cpp template site:
 * each stock TU's TYPE picks its own overload at compile time. */
INDEX Sam3DSObtainKind(const CTextureData *);
INDEX Sam3DSObtainKind(const CModelData *);
INDEX Sam3DSObtainKind(const CSoundData *);
INDEX Sam3DSObtainKind(const CEntityClass *);
INDEX Sam3DSObtainKind(const CMeshData *);
INDEX Sam3DSObtainKind(const CSkeletonData *);
INDEX Sam3DSObtainKind(const CAnimSet *);
INDEX Sam3DSObtainKind(const CAnimData *);
INDEX Sam3DSObtainKind(const CShader *);
INDEX Sam3DSObtainKind(const CSerial *);

/* Window control (WorldIO's pass 2 brackets the window). */
void Sam3DSObtainSplitBegin(void);
void Sam3DSObtainSplitEnd(BOOL bComplete);
BOOL Sam3DSObtainSplitActive(void);

/* File-work hooks (Stream.cpp / the upload path). All no-ops
 * when no event is active on the calling thread. */
void Sam3DSObtainNoteOpen(BOOL bFromZip, SLONG slBytes);
void Sam3DSObtainNoteLooseRead(SLONG slBytes,
                                unsigned long long ullTicks);

/* The RAII event guard. Constructed at Obtain_t entry (3DS
 * branch); route notes refine the classification as the call
 * resolves; the destructor credits the cells. Exception-safe:
 * an unwinding destructor still credits, flagged failed. */
class Sam3DSObtainGuard {
public:
  Sam3DSObtainGuard(INDEX iKind, const CTFileName &fnm);
  ~Sam3DSObtainGuard();
  /* iDetail: Sam3DSParEnsureLastDetail's vocabulary
   * (1 claim / 2 wait / 3 cycle / 4 gone). */
  void NoteEnsure(INDEX iDetail);
  void NoteCreate(void);
private:
  INDEX iKind;
  INDEX iRoute;
  BOOL  bEnsureGone;
  BOOL  bPushed;
  void *pCtx;   /* Sam3DSObCtx for the constructing thread */
  unsigned long long ullT0;
  unsigned long long ullInfBase, ullZipReadBase, ullUploadBase;
  INDEX ctOpensBase;
  SLONG slZipBytesBase, slLooseBytesBase;
  unsigned long long ullLooseTicksBase;
  char  strName[96];
};

#endif // PLATFORM_3DS
#endif
