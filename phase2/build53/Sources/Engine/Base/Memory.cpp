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

#include "Engine/StdH.h"

#include <Engine/Base/Memory.h>
#include <Engine/Base/Translation.h>

#include <Engine/Base/ErrorReporting.h>
#include <Engine/Base/Console.h>   // SAM3DS patch 18: CPrintF for the FreeMemory guard
#ifdef PLATFORM_3DS
#include <malloc.h>   // SAM3DS patch 23: struct mallinfo for the ALLOCFAIL report
#include <3ds.h>
#include <stdio.h>
#include <Engine/Base/Sam3DSBuild.h>
#endif

/* rcg10282005  "new.h" is deprecated in newer C++ standards... --ryan. */
#ifdef _MSC_VER
#include <new.h>
#else
#include <new>
#endif

FLOAT _bCheckAllAllocations = FALSE;

#ifdef PLATFORM_WIN32
/*
 * Declarations for setting up the 'new_handler'.
 */
_CRTIMP int __cdecl _query_new_mode( void );
_CRTIMP int __cdecl _set_new_mode( int );        

#ifndef _PNH_DEFINED
typedef int (__cdecl * _PNH)( size_t );
#define _PNH_DEFINED
#endif

/*_CRTIMP _PNH __cdecl _query_new_handler( void );
_CRTIMP _PNH __cdecl _set_new_handler( _PNH );*/

#ifndef NDEBUG
// include this for debug version of operator new
#pragma comment (lib, "msvcrtd.lib")
#endif

// include user32 library (because of message box)
#pragma comment (lib, "user32.lib")
#endif


#ifdef PLATFORM_3DS
[[noreturn]] static void Sam3DSAllocStop(const char *strSite, SLONG slSize,
                                        void *pvCaller);
#endif
static void Sam3DSNoteBigAlloc(SLONG slSize, void *pvCaller);

// if not enough memory
#ifdef _MSC_VER
int NewHandler(size_t size)
{
  // terminate program
  FatalError(TRANS("Not enough memory (%d bytes needed)!"), size);
  return 0;
}
#else
void NewHandler(void)
{
#ifdef PLATFORM_3DS
  Sam3DSAllocStop("new-handler", -1, __builtin_return_address(0));
#else
  FatalError(TRANS("Not enough memory!"));
#endif
}
#endif

/* Static class used for initializing memory handlers. */
static class CMemHandlerInit {
public:
  // constructor
  CMemHandlerInit(void);
} MemHandlerInit;

CMemHandlerInit::CMemHandlerInit(void)
{
  // set our not-enough-memory handler
  _set_new_handler(NewHandler);
  // make malloc use that handler
  #ifdef _MSC_VER
  _set_new_mode(1);
  #endif
}

#ifdef PLATFORM_3DS
/* SAM3DS B50 (patch 57): small-block pool.
 *
 * B45 and B49 both died the same way on the level-2 (Sand Canyon)
 * load: the brush stage started at level-1 speed and then slowed
 * steadily -- one load-bar step took ~2 s, then 10 s, then 25 s --
 * until progress stopped at 79% (B45) / 90% (B49). The level-2 load
 * starts on a heap left behind by level 1 (18 MB free in fragments,
 * mallinfo at the readahead bracket). newlib's malloc is dlmalloc
 * 2.6.x: free chunks of 512 bytes and up sit in size-sorted bins that
 * malloc and free walk linearly, so the cost of every allocation
 * grows with the number of fragments, and a brush load is hundreds
 * of thousands of small allocations.
 *
 * Every AllocMemory and every operator new of 16 KB or less now comes
 * from this pool instead: 36 size classes, 64 KB slabs cut from
 * one 24 MB region reserved at boot (B51; B50 used scattered 1 MB
 * chunks), a
 * free list per class. Alloc and free are O(1) and never walk
 * anything. Blocks bigger than 16 KB, and everything once the pool
 * is at its cap or the heap refuses a chunk, still go to malloc.
 * FreeMemory/operator delete tell pool blocks by address (a table
 * marks every 64 KB slab of the heap that the pool owns), so a pool
 * block never reaches free() and a malloc block never reaches the
 * pool. */
#define SAM3DS_POOL_SLAB_SHIFT 16
#define SAM3DS_POOL_SLAB       (1UL<<SAM3DS_POOL_SLAB_SHIFT)
#define SAM3DS_POOL_CHUNK      (1UL<<20)      // slabs come 16 at a time, 1 MB aligned
#define SAM3DS_POOL_MAXSIZE    16384
#define SAM3DS_POOL_NCLASSES   36
#define SAM3DS_POOL_WINDOW     0x08000000UL   // app heap base
#define SAM3DS_POOL_WINDOWSIZE 0x10000000UL   // slab table covers 256 MB from it
#define SAM3DS_POOL_NSLABS     (SAM3DS_POOL_WINDOWSIZE>>SAM3DS_POOL_SLAB_SHIFT)
#define SAM3DS_POOL_REGION     (24UL<<20)     // B51: one 24 MB region of the 64 MB heap
#define SAM3DS_POOL_FREEMAGIC  0x5A3DF5EEUL
static BOOL    sam3ds_bPoolInit = FALSE;
static BOOL    sam3ds_bPoolOn = FALSE;
static LightLock sam3ds_lkPool;
// class of each 64 KB slab of the heap window; 0xFF = not a pool slab
static UBYTE   sam3ds_aubPoolSlabClass[SAM3DS_POOL_NSLABS];
static ULONG   sam3ds_aulPoolClassSize[SAM3DS_POOL_NCLASSES];
static UBYTE   sam3ds_aubPoolSizeToClass[(SAM3DS_POOL_MAXSIZE>>4)+1];
static void   *sam3ds_apvPoolFree[SAM3DS_POOL_NCLASSES];
static UBYTE  *sam3ds_apubPoolCarve[SAM3DS_POOL_NCLASSES];
static ULONG   sam3ds_aulPoolCarveLeft[SAM3DS_POOL_NCLASSES];
static UBYTE  *sam3ds_pubPoolChunk = NULL;    // chunk slabs are being cut from
static INDEX   sam3ds_ctPoolChunkSlabsLeft = 0;
static INDEX   sam3ds_ctPoolChunks = 0;
static INDEX   sam3ds_ctPoolSlabs = 0;
static ULONG   sam3ds_ulPoolAllocs = 0, sam3ds_ulPoolFrees = 0;
static ULONG   sam3ds_ulPoolFallbacks = 0, sam3ds_ulPoolBad = 0;
static ULONG   sam3ds_ulPoolDouble = 0, sam3ds_ulPoolCut = 0;
static ULONG   sam3ds_ulPoolChunkFail = 0;
static ULONG   sam3ds_ulPoolLive = 0;   // bytes in live pool blocks (class sizes)

static void Sam3DSPoolInit(void)
{
  sam3ds_bPoolInit = TRUE;
  LightLock_Init( &sam3ds_lkPool);
  // size classes: 16..128 step 16, then 4 per doubling up to 16 KB
  INDEX ctClasses = 0;
  for( ULONG ul=16; ul<=128; ul+=16) sam3ds_aulPoolClassSize[ctClasses++] = ul;
  for( ULONG ulLo=128; ulLo<SAM3DS_POOL_MAXSIZE; ulLo*=2) {
    const ULONG ulStep = ulLo/4;
    for( INDEX i=1; i<=4; i++) sam3ds_aulPoolClassSize[ctClasses++] = ulLo + ulStep*i;
  }
  ASSERT( ctClasses==SAM3DS_POOL_NCLASSES);
  INDEX iCls = 0;
  for( ULONG iIdx=0; iIdx<=(SAM3DS_POOL_MAXSIZE>>4); iIdx++) {
    const ULONG ulSize = (iIdx==0) ? 16 : (iIdx<<4);
    while( sam3ds_aulPoolClassSize[iCls] < ulSize) iCls++;
    sam3ds_aubPoolSizeToClass[iIdx] = (UBYTE)iCls;
  }
  memset( sam3ds_aubPoolSlabClass, 0xFF, sizeof(sam3ds_aubPoolSlabClass));
  // SAM3DS B51: the whole pool region, in one piece, slab-aligned
  UBYTE *pub = (UBYTE *)malloc( SAM3DS_POOL_REGION + SAM3DS_POOL_SLAB);
  if( pub==NULL) { sam3ds_ulPoolChunkFail++; return; }
  UBYTE *pubBase = (UBYTE *)(((ULONG)pub + SAM3DS_POOL_SLAB-1) & ~(SAM3DS_POOL_SLAB-1));
  const ULONG ulOff = (ULONG)pubBase - SAM3DS_POOL_WINDOW;
  if( ulOff >= SAM3DS_POOL_WINDOWSIZE || ulOff+SAM3DS_POOL_REGION > SAM3DS_POOL_WINDOWSIZE) {
    free( pub);   // outside the table's window: pool stays off
    sam3ds_ulPoolChunkFail++;
    return;
  }
  sam3ds_pubPoolChunk = pubBase;
  sam3ds_ctPoolChunkSlabsLeft = (INDEX)(SAM3DS_POOL_REGION/SAM3DS_POOL_SLAB);
  sam3ds_ctPoolChunks = (INDEX)(SAM3DS_POOL_REGION>>20);
  sam3ds_bPoolOn = TRUE;
}

static inline BOOL Sam3DSPoolOwns( const void *pv )
{
  const ULONG ulOff = (ULONG)pv - SAM3DS_POOL_WINDOW;
  return sam3ds_bPoolOn && ulOff < SAM3DS_POOL_WINDOWSIZE
      && sam3ds_aubPoolSlabClass[ulOff >> SAM3DS_POOL_SLAB_SHIFT] != 0xFF;
}

// is pv the start of a block of class iCls? (free-list link check)
static inline BOOL Sam3DSPoolValidBlock( const void *pv, INDEX iCls )
{
  const ULONG ulOff = (ULONG)pv - SAM3DS_POOL_WINDOW;
  if( ulOff >= SAM3DS_POOL_WINDOWSIZE) return FALSE;
  if( sam3ds_aubPoolSlabClass[ulOff >> SAM3DS_POOL_SLAB_SHIFT] != (UBYTE)iCls) return FALSE;
  return ((ulOff & (SAM3DS_POOL_SLAB-1)) % sam3ds_aulPoolClassSize[iCls]) == 0;
}

// a fresh 64 KB slab for class iCls, or NULL (lock held).
// SAM3DS B51: slabs come from ONE region reserved at the first
// allocation (static init, empty heap), so it sits at the bottom of
// the heap in one piece. B50 took 1 MB chunks with memalign whenever
// a class ran dry; 15 of them ended up scattered through the 64 MB
// heap, pinning it into pieces, and the level-2 texture preload died
// with 22 MB free but no 349 KB block (ALLOCFAIL). When the region is
// used up, small blocks go to malloc like everything else.
static UBYTE *Sam3DSPoolNewSlab( INDEX iCls )
{
  if( sam3ds_ctPoolChunkSlabsLeft==0) return NULL;
  UBYTE *pubSlab = sam3ds_pubPoolChunk;
  sam3ds_pubPoolChunk += SAM3DS_POOL_SLAB;
  sam3ds_ctPoolChunkSlabsLeft--;
  sam3ds_aubPoolSlabClass[((ULONG)pubSlab - SAM3DS_POOL_WINDOW) >> SAM3DS_POOL_SLAB_SHIFT] = (UBYTE)iCls;
  sam3ds_ctPoolSlabs++;
  return pubSlab;
}

static void *Sam3DSPoolAlloc( SLONG slSize )
{
  if( !sam3ds_bPoolInit) Sam3DSPoolInit();
  if( !sam3ds_bPoolOn || slSize > SAM3DS_POOL_MAXSIZE) return NULL;
  if( slSize < 1) slSize = 1;
  const INDEX iCls = sam3ds_aubPoolSizeToClass[(slSize+15)>>4];
  const ULONG ulCls = sam3ds_aulPoolClassSize[iCls];
  void *pv = NULL;
  LightLock_Lock( &sam3ds_lkPool);
  if( sam3ds_apvPoolFree[iCls]!=NULL) {
    ULONG *pul = (ULONG *)sam3ds_apvPoolFree[iCls];
    void *pvNext = (void *)pul[0];
    if( pvNext!=NULL && !Sam3DSPoolValidBlock( pvNext, iCls)) {
      // a stray write hit a free block's link: drop the rest of the
      // list (leaked, not reused) instead of handing out garbage
      sam3ds_ulPoolCut++;
      pvNext = NULL;
    }
    sam3ds_apvPoolFree[iCls] = pvNext;
    pul[1] = 0;
    pv = pul;
  } else {
    if( sam3ds_aulPoolCarveLeft[iCls]==0) {
      UBYTE *pubSlab = Sam3DSPoolNewSlab( iCls);
      if( pubSlab!=NULL) {
        sam3ds_apubPoolCarve[iCls] = pubSlab;
        sam3ds_aulPoolCarveLeft[iCls] = SAM3DS_POOL_SLAB / ulCls;
      }
    }
    if( sam3ds_aulPoolCarveLeft[iCls]>0) {
      pv = sam3ds_apubPoolCarve[iCls];
      sam3ds_apubPoolCarve[iCls] += ulCls;
      sam3ds_aulPoolCarveLeft[iCls]--;
    }
  }
  if( pv!=NULL) { sam3ds_ulPoolAllocs++; sam3ds_ulPoolLive += ulCls; }
  else sam3ds_ulPoolFallbacks++;
  LightLock_Unlock( &sam3ds_lkPool);
  return pv;
}

// TRUE if pv was a pool block (handled here); FALSE: not ours, use free()
static BOOL Sam3DSPoolFree( void *pv )
{
  if( !Sam3DSPoolOwns( pv)) return FALSE;
  const ULONG ulOff = (ULONG)pv - SAM3DS_POOL_WINDOW;
  const UBYTE ubCls = sam3ds_aubPoolSlabClass[ulOff >> SAM3DS_POOL_SLAB_SHIFT];
  LightLock_Lock( &sam3ds_lkPool);
  if( !Sam3DSPoolValidBlock( pv, ubCls)) {
    sam3ds_ulPoolBad++;          // not a block start: leak it, never link it
  } else if( ((ULONG *)pv)[1]==SAM3DS_POOL_FREEMAGIC) {
    sam3ds_ulPoolDouble++;       // already free: a second link would hand it out twice
  } else {
    ((ULONG *)pv)[0] = (ULONG)sam3ds_apvPoolFree[ubCls];
    ((ULONG *)pv)[1] = SAM3DS_POOL_FREEMAGIC;
    sam3ds_apvPoolFree[ubCls] = pv;
    sam3ds_ulPoolFrees++;
    sam3ds_ulPoolLive -= sam3ds_aulPoolClassSize[ubCls];
  }
  LightLock_Unlock( &sam3ds_lkPool);
  return TRUE;
}

static ULONG Sam3DSPoolBlockSize( const void *pv )
{
  const ULONG ulOff = (ULONG)pv - SAM3DS_POOL_WINDOW;
  const UBYTE ubCls = sam3ds_aubPoolSlabClass[ulOff >> SAM3DS_POOL_SLAB_SHIFT];
  return (ubCls==0xFF) ? 0 : sam3ds_aulPoolClassSize[ubCls];
}

volatile ULONG _sam3ds_ulLoadGen = 1;

void Sam3DSPoolReport( const char *strTag )
{
  CPrintF( "SAM3DS B50 POOL tag=%s chunks=%d slabs=%d live=%lu allocs=%lu frees=%lu fallback=%lu chunkfail=%lu bad=%lu double=%lu cut=%lu\n",
           strTag, (int)sam3ds_ctPoolChunks, (int)sam3ds_ctPoolSlabs,
           (unsigned long)sam3ds_ulPoolLive, (unsigned long)sam3ds_ulPoolAllocs,
           (unsigned long)sam3ds_ulPoolFrees, (unsigned long)sam3ds_ulPoolFallbacks,
           (unsigned long)sam3ds_ulPoolChunkFail, (unsigned long)sam3ds_ulPoolBad,
           (unsigned long)sam3ds_ulPoolDouble, (unsigned long)sam3ds_ulPoolCut);
}
#endif // PLATFORM_3DS

#undef AllocMemory

// SAM3DS (patch 20, Build 14): forward declaration -- the registry
// itself is defined with FreeMemory below; AllocMemory only needs to
// tag fresh blocks while the load window is open.
static void Sam3DSRegNoteAlloc( void *pmem, SLONG memsize, void *pvCaller );

void *AllocMemory( SLONG memsize )
{
  void *pmem;
  ASSERTMSG(memsize>0, "AllocMemory: Block size is less or equal zero.");
  if (_bCheckAllAllocations) {
    _CrtCheckMemory();
  }
#ifdef PLATFORM_3DS
  // SAM3DS B50: small blocks from the pool (no registry/guard: those
  // read dlmalloc chunk headers, which pool blocks do not have)
  pmem = Sam3DSPoolAlloc( memsize);
  if( pmem!=NULL) return pmem;
#endif
  pmem = malloc( memsize);
  // memory handler asures no null results here?!
  if (pmem==NULL) {
    _CrtCheckMemory();
#ifdef PLATFORM_3DS
    Sam3DSAllocStop("AllocMemory", memsize, __builtin_return_address(0));
#else
    FatalError(TRANS("Not enough memory (%d bytes needed)!"), memsize);
#endif
  }
  Sam3DSNoteBigAlloc( memsize, __builtin_return_address(0));
  Sam3DSRegNoteAlloc( pmem, memsize, __builtin_return_address(0));
  return pmem;
}


#ifdef PLATFORM_3DS
// Large FRMS buffers may fail on a fragmented malloc heap while linear
// memory still has ample room. Only the texture frame allocator may
// borrow this space, with a hard cap and a reserve for actual GPU data.
static LightLock Sam3DSTexFrameSpillLock;
static struct Sam3DSTexSpillLockInit {
  Sam3DSTexSpillLockInit() { LightLock_Init(&Sam3DSTexFrameSpillLock); }
} sam3ds_texSpillLockInit;
static struct { void *pv; SLONG size; BOOL transitionReserve; } sam3ds_atFrameSpills[8];
static unsigned sam3ds_ctFrameSpills = 0;
static size_t sam3ds_slFrameSpills = 0;
static size_t sam3ds_slTransitionSpills = 0;
static unsigned sam3ds_ctTextureTransitions = 0;

bool Sam3DSIsTextureTransition(void)
{
  return __atomic_load_n(&sam3ds_ctTextureTransitions,__ATOMIC_ACQUIRE)!=0;
}

void Sam3DSTextureTransitionBegin(void)
{
  __atomic_add_fetch(&sam3ds_ctTextureTransitions,1,__ATOMIC_RELEASE);
}
void Sam3DSTextureTransitionEnd(void)
{
  __atomic_sub_fetch(&sam3ds_ctTextureTransitions,1,__ATOMIC_RELEASE);
}

// The ordinary 32 MiB floor remains outside a cross-level load.
// A fragmented general heap can reject 1.33 MiB although the
// Tomb texture loader still has >32 MiB linear free. Permit at
// most 4 MiB of additionally reserved CPU frames during an
// actual transition, preserving a separate 24 MiB GPU floor.
static bool Sam3DSCanSpillFrame(size_t freeLinear,size_t requested,
                                size_t total,size_t emergency,bool transitioning,
                                bool &usesTransitionReserve)
{
  constexpr size_t MiB=1024*1024;
  usesTransitionReserve=false;
  if (requested>12*MiB || total>12*MiB-requested || freeLinear<requested) return false;
  const size_t remaining=freeLinear-requested;
  if (remaining>=32*MiB) return true;
  if (!transitioning || remaining<24*MiB || requested>4*MiB || emergency>4*MiB-requested) return false;
  usesTransitionReserve=true;
  return true;
}

void *Sam3DSAllocTextureFrames(SLONG size)
{
  if (size<384*1024 || size>4*1024*1024) return AllocMemory(size);
  void *pv = malloc(size);
  if (pv!=NULL) {
    Sam3DSNoteBigAlloc(size, __builtin_return_address(0));
    Sam3DSRegNoteAlloc(pv,size,__builtin_return_address(0));
    return pv;
  }

  LightLock_Lock(&Sam3DSTexFrameSpillLock);
  const size_t before = linearSpaceFree();
  bool transitionReserve=false;
  if (Sam3DSCanSpillFrame(before,(size_t)size,sam3ds_slFrameSpills,
        sam3ds_slTransitionSpills,__atomic_load_n(&sam3ds_ctTextureTransitions,__ATOMIC_ACQUIRE)!=0,
        transitionReserve)) {
    for (unsigned i=0; i<ARRAYCOUNT(sam3ds_atFrameSpills); ++i) {
      if (sam3ds_atFrameSpills[i].pv!=NULL) continue;
      pv=linearAlloc(size);
      if (pv) {
        sam3ds_atFrameSpills[i].pv=pv;
        sam3ds_atFrameSpills[i].size=size;
        sam3ds_atFrameSpills[i].transitionReserve=transitionReserve;
        sam3ds_slFrameSpills+=size;
        if (transitionReserve) sam3ds_slTransitionSpills+=size;
        __atomic_add_fetch(&sam3ds_ctFrameSpills,1,__ATOMIC_RELEASE);
      }
      break;
    }
  }
  LightLock_Unlock(&Sam3DSTexFrameSpillLock);
  if (!pv) Sam3DSAllocStop("TextureFrames",size,__builtin_return_address(0));
  CPrintF("SAM3DS TEXSPILL size=%d linfree_before_kb=%u transition_reserve=%d\n",
          (int)size,(unsigned)(before>>10),(int)transitionReserve);
  return pv;
}

static SLONG Sam3DSTextureFrameSize(void *pv, BOOL bRelease)
{
  if (!pv || !__atomic_load_n(&sam3ds_ctFrameSpills,__ATOMIC_ACQUIRE)) return 0;
  SLONG size=0;
  LightLock_Lock(&Sam3DSTexFrameSpillLock);
  for (unsigned i=0; i<ARRAYCOUNT(sam3ds_atFrameSpills); ++i) {
    if (sam3ds_atFrameSpills[i].pv!=pv) continue;
    size=sam3ds_atFrameSpills[i].size;
    if (bRelease) {
      Sam3DSTexUntag(pv);
      linearFree(pv);
      sam3ds_atFrameSpills[i].pv=NULL;
      sam3ds_atFrameSpills[i].size=0;
      if (sam3ds_atFrameSpills[i].transitionReserve)
        sam3ds_slTransitionSpills-=size;
      sam3ds_atFrameSpills[i].transitionReserve=FALSE;
      sam3ds_slFrameSpills-=size;
      __atomic_sub_fetch(&sam3ds_ctFrameSpills,1,__ATOMIC_RELEASE);
    }
    break;
  }
  LightLock_Unlock(&Sam3DSTexFrameSpillLock);
  return size;
}

void Sam3DSFreeTextureFrames(void *pv)
{
  if (!Sam3DSTextureFrameSize(pv,TRUE)) FreeMemory(pv);
}

void Sam3DSGrowTextureFrames(void **ppv, SLONG size)
{
  const SLONG old=Sam3DSTextureFrameSize(*ppv,FALSE);
  if (!old) {
    GrowMemory(ppv,size);
    return;
  }
  void *pv=Sam3DSAllocTextureFrames(size);
  memcpy(pv,*ppv,(size_t)(size<old ? size : old));
  Sam3DSFreeTextureFrames(*ppv);
  *ppv=pv;
}
#endif

#ifdef _MSC_VER
#ifndef NDEBUG
void *_debug_AllocMemory( SLONG memsize, int iType, const char *strFile, int iLine)
{
  void *pmem;
  ASSERTMSG(memsize>0, "AllocMemory: Block size is less or equal zero.");

  if (_bCheckAllAllocations) {
    _CrtCheckMemory();
  }
  pmem = _malloc_dbg( memsize, iType, strFile, iLine);
  // memory handler asures no null results here?!
  if (pmem==NULL) {
    _CrtCheckMemory();
    FatalError(TRANS("Not enough memory (%d bytes needed)!"), memsize);
  }
  return pmem;
}
#endif
#endif

void *AllocMemoryAligned( SLONG memsize, SLONG slAlignPow2)
{
  ASSERT(slAlignPow2 >= (sizeof (void*) * 2));
  size_t ulMem = (size_t)AllocMemory(memsize+slAlignPow2*2);
  size_t ulMemAligned = ((ulMem+slAlignPow2-1) & ~(slAlignPow2-1)) + slAlignPow2;
  ((size_t *)ulMemAligned)[-1] = ulMem;
  return (void*)ulMemAligned;
}
void FreeMemoryAligned( void *memory)
{
  FreeMemory((void*) ( ( (size_t*)memory )[-1] ) );
}

// SAM3DS (patch 19): newlib's sbrk (declared in <sys/unistd.h> as
// void *sbrk(ptrdiff_t); redeclared here so FreeMemory does not
// depend on what StdH.h happens to pull in) and dlmalloc's recorded
// sbrk base -- the exact low end of the malloc heap. Both symbols
// verified present in the Build 12 ELF (__malloc_sbrk_base is a
// data symbol exported by this toolchain's dlmalloc; _sbrk_r/sbrk
// come from libctru's syscalls).
extern "C" void *sbrk(ptrdiff_t incr);
extern "C" char *__malloc_sbrk_base;
// SAM3DS (patch 22, Build 16): dlmalloc's allocator state struct.
// A free chunk sitting at the head or tail of a dlmalloc bin has one
// of fd/bk pointing at a bin head INSIDE this struct (the bin
// sentinel) -- Build 15's NEIGHBOUR check judged that pointer
// against the heap window and tripped on legitimate frees (the
// known bin-head/tail false-positive class, measured by Build 15's
// NEIGHBOUR count). The symbol is identified exactly the way the
// heap base is: it is a data symbol exported by this toolchain's
// dlmalloc (verified in the Build 15 ELF: __malloc_av_ sits right
// after __malloc_sbrk_base). Only its address is used, never its
// contents, so a char declaration is sufficient.
extern "C" char __malloc_av_;
// Span exempted around __malloc_av_: struct malloc_state holds
// max_fast + 7 words, the 103 bin heads (2 words each), the binmap
// and the top/sbrk bookkeeping -- well under 1 KB on this 32-bit
// dlmalloc; 2 KB covers it with margin and stays far away from any
// .data vtable (dump 29's fake fd was >10 KB from this address).
#define SAM3DS_AV_SPAN 0x800UL
static BOOL Sam3DSIsMallocAvSentinel( ULONG ulPtr )
{
  const ULONG ulAv = (ULONG)&__malloc_av_;
  return (ulPtr >= ulAv) && (ulPtr < ulAv + SAM3DS_AV_SPAN);
}

// SAM3DS (patch 20, Build 14; crash-analysis-build13.md): FREEGUARD v3
// + allocation registry. Dump 28 (Build 13) died in _free_r again --
// PC _free_r+0x88, `str r5,[r1,#12]`, FAR 0x1100000C -- on a free whose
// header passed every patch-19 check. The header was size field
// 0x00000014, prev_size 0x00000013: the patch-19 guard masked the size
// with ~7 (yielding a legal-looking 16) while _free_r masks only bit
// 0 (yielding 20, not a multiple of 8), and the guard tested flag
// bit 1 (IS_MMAPPED) but not bit 2 (NON_MAIN_ARENA, set in 0x14) --
// neither can ever be set in this sbrk-only, single-arena dlmalloc.
// _free_r then backward-consolidated through prev_size=0x13 to a
// "previous chunk" whose fd/bk were sprayed data (0x11000000 /
// 0x12000000) and faulted writing through fd. The 25-line log cap
// was exonerated by the source: it gates only the CPrintF, the skip
// itself is unconditional -- the killing free was never judged
// insane at all. v3 therefore validates the header exactly as
// _free_r will interpret it, plus the prev_size word when
// PREV_INUSE is clear (it is then a real chunk size and must be
// 8-aligned, >= 16 and no larger than the heap below this chunk).
//
// The registry is the sprayer tripwire: while CWorld::Load_t has the
// window open, every AllocMemory result is tagged (pointer, size
// field as written by malloc, requested size, allocating caller) in
// a static side table -- the pointers themselves are unchanged. A
// live chunk's size field (modulo the PREV_INUSE bit, which
// dlmalloc legitimately flips when the predecessor changes state)
// NEVER changes between allocation and free, so at FreeMemory time
// any difference between the registered field and the current field
// is proof the header was overwritten after allocation: the free is
// skipped and the line names both fields and both callers. A
// registry miss is NOT an error (blocks allocated before the window
// opened may be freed inside it) -- it falls back to the v3 header
// checks alone and is only counted/logged for visibility.
// ResizeMemory gets the same treatment: realloc() trusts the old
// header exactly like free() does (Lane A-verify found it reachable
// on CTString buffers via GrowMemory in operator+= / InsertChar and
// on the stream buffer), so an insane or registry-mismatched old
// block is never handed to realloc; a fresh buffer is allocated,
// the registered payload copied, and the poisoned block leaked.

#define SAM3DS_REG_N 65536
#define SAM3DS_REG_TOMB ((ULONG)0xFFFFFFFFUL)
static ULONG sam3ds_regPtr[SAM3DS_REG_N];
static ULONG sam3ds_regField[SAM3DS_REG_N];   // size field & ~1 at allocation
static ULONG sam3ds_regReq[SAM3DS_REG_N];     // requested size
static ULONG sam3ds_regCaller[SAM3DS_REG_N];  // allocating return address
static BOOL  sam3ds_bRegActive = FALSE;
static BOOL  sam3ds_bRegOverflow = FALSE;
static INDEX sam3ds_ctRegLive = 0;
static INDEX sam3ds_ctRegPeak = 0;
static INDEX sam3ds_ctRegHit = 0;
static INDEX sam3ds_ctRegMiss = 0;
static INDEX sam3ds_ctRegMismatch = 0;
static INDEX sam3ds_ctRegMissLogged = 0;
static INDEX sam3ds_ctRegMismatchLogged = 0;
static INDEX sam3ds_ctRegrowSaved = 0;
static INDEX sam3ds_ctRegrowLogged = 0;
static INDEX ctB16FreeGuardSkipped = 0;       // all insane frees skipped
static INDEX ctB16FreeGuardLogged = 0;
static INDEX ctB16NeighbourLogged = 0;        // patch 21: NEIGHBOUR lines printed
// SAM3DS (patch 22, Build 16): FREEGUARD v5 economics. Build 15's
// Azahar load completed with "freeguard skipped=20693" but only
// ~128 catch lines were printed (logging is capped per class), so
// nobody could tell how much of the 20,693 was real corruption and
// how much was the v4 NEIGHBOUR bin-sentinel false-positive class.
// These per-class counters are NEVER capped and NEVER reset (they
// accumulate for the whole process lifetime, unlike the registry
// window stats) and are printed by Sam3DSPrintGuardCounts() at
// "LOAD state done" and at exit. REGMISS is counted as an event
// class alongside the skip classes (a REGMISS free itself still
// proceeds after the header checks, as in v3/v4).
static INDEX ctB16SkipInsane = 0;             // header-insane skips
static INDEX ctB16SkipRegsize = 0;            // registry size-mismatch skips
static INDEX ctB16SkipNeighbour = 0;          // v4/v5 neighbour skips (+realloc bypasses)
static INDEX ctB16CtRegmiss = 0;              // registry misses (event, not a skip)

INDEX Sam3DSFreeGuardSkipped(void)
{
  return ctB16FreeGuardSkipped;
}

// SAM3DS B21 (patch 28): registry synchronisation for the parallel
// preload. During a load window the registry is now consulted from
// up to three threads (two preload workers + the main thread), and
// it was written for one. One recursive lock guards every table
// access below, taken with TRY-LOCK semantics only: a contended
// operation degrades that single check to the header-only path and
// bumps sam3ds_ctRegLockSkip (printed on the REGWINDOW close
// line). No thread ever BLOCKS inside the allocator path, so the
// CPrintF -> AllocMemory -> registry cycle cannot deadlock, and
// uncontended (single-threaded) behaviour is bit-identical: the
// try always succeeds. Failure directions are all toward skips and
// stale entries -- the guard's safe side.
#ifdef PLATFORM_3DS
static RecursiveLock sam3ds_lockReg;
static volatile INDEX sam3ds_ctRegLockSkip = 0;
static struct Sam3DSRegLockInit {
  Sam3DSRegLockInit(void) { RecursiveLock_Init(&sam3ds_lockReg); }
} sam3ds_regLockInit;
static BOOL Sam3DSRegTryLock(void)
{
  if (RecursiveLock_TryLock(&sam3ds_lockReg) == 0) return TRUE;
  __sync_fetch_and_add(&sam3ds_ctRegLockSkip, 1);
  return FALSE;
}
static void Sam3DSRegUnlock(void) { RecursiveLock_Unlock(&sam3ds_lockReg); }
#else
static INDEX sam3ds_ctRegLockSkip = 0;
static BOOL Sam3DSRegTryLock(void) { return TRUE; }
static void Sam3DSRegUnlock(void) {}
#endif
// RAII form: the guard blocks below contain returns.
struct Sam3DSRegGuard {
  BOOL pm_bHeld;
  Sam3DSRegGuard(void) : pm_bHeld(Sam3DSRegTryLock()) {}
  ~Sam3DSRegGuard(void) { if (pm_bHeld) Sam3DSRegUnlock(); }
  BOOL Held(void) const { return pm_bHeld; }
};

void Sam3DSPrintGuardCounts( const char *strTag )
{
  CPrintF( "SAM3DS B21 FREEGUARD v5 counts (%s): insane=%d regsize=%d regmiss=%d neighbour=%d total-skipped=%d\n",
           (strTag != NULL) ? strTag : "?",
           (int)ctB16SkipInsane, (int)ctB16SkipRegsize,
           (int)ctB16CtRegmiss, (int)ctB16SkipNeighbour,
           (int)ctB16FreeGuardSkipped);
}

// SAM3DS (patch 23, Build 17): allocation-failure forensics + the
// game-on stage tracker. The stage string is set by Sam3DSStage()
// markers at the game-on stage boundaries (StartSession_t S0/S1/
// S3/S4, first tick, first view) so the failure report names the
// stage as well as the allocation. The big-alloc ring records the
// last allocations >= 256 KB (size + caller) from BOTH AllocMemory
// and the interposed operator new: if the heap dies full, the ring
// names the burst that filled it even when the failing request
// itself is small.
static const char *sam3ds_strStage = "boot";
#define SAM3DS_BIG_N 8
#define SAM3DS_BIG_MIN (256*1024)
static ULONG sam3ds_bigSize[SAM3DS_BIG_N];
static ULONG sam3ds_bigCaller[SAM3DS_BIG_N];
static INDEX sam3ds_bigHead = 0;
static INDEX sam3ds_ctBigAllocs = 0;
static ULONG sam3ds_ulBigLargest = 0;
static ULONG sam3ds_ulBigLargestCaller = 0;

// SAM3DS B19: forward declaration -- defined with the load timers
// immediately below Sam3DSStage.
SLONG Sam3DSLoadElapsedMs(void);

// SAM3DS B21 telemetry state (utilization audit; the sampler and
// the IO counter live with the LOADTIMER block below).
static SLONG sam3ds_slHeapHighWater = 0;
static SLONG sam3ds_slHeapNow = 0;
static void Sam3DSSampleHeap(void);

void Sam3DSStage( const char *strStage )
{
  sam3ds_strStage = (strStage != NULL) ? strStage : "?";
  // SAM3DS B19: ms suffix -- elapsed since the load-timer baseline
  // (Sam3DSLoadElapsedMs below starts the baseline on first use).
  CPrintF( "SAM3DS B21 STAGE %s t=%dms\n", sam3ds_strStage,
           (int)Sam3DSLoadElapsedMs());
#ifdef PLATFORM_3DS
  // SAM3DS B21 telemetry (utilization audit): the game-on heap line,
  // printed at the session's first tick (the S5 stage).
  if( strStage != NULL && strncmp( strStage, "S5", 2) == 0) {
    Sam3DSSampleHeap();
    CPrintF( "SAM3DS B21 LOADTIMER heap tag=game-on hw=%d now=%d\n",
             (int)sam3ds_slHeapHighWater, (int)sam3ds_slHeapNow);
  }
#endif
}

// SAM3DS B19 (load-profiling audit, hardware-verdict-build18.md
// Build 19 item 3): LOADTIMER + guard sub-timers. Through Build 18
// the log contained NO wall-clock data at all, so the load's cost
// split was unmeasurable. The tick source is libctru's
// svcGetSystemTick() (ms = tick*1000/SYSCLOCK_ARM11) -- NOT the
// engine Timer's ReadTSC, which has no 3DS path. Sam3DSLoadMark()
// is declared extern at each call site (WorldIO / Stream /
// SeriousSam) rather than in Memory.h, keeping this lane's edits
// inside its file domain. The first mark establishes the baseline;
// CPrintF is a no-op before the console exists, so the "boot" mark
// in main() sets the baseline silently and later marks print real
// elapsed times.
static unsigned long long sam3ds_ullLoadT0 = 0;
static unsigned long long sam3ds_ullLoadLast = 0;
static BOOL sam3ds_bLoadTimerStarted = FALSE;

static unsigned long long Sam3DSNowTick(void)
{
#ifdef PLATFORM_3DS
  return (unsigned long long)svcGetSystemTick();
#else
  return 0;
#endif
}

static unsigned long long Sam3DSTicksToMs( unsigned long long ullTicks )
{
#ifdef PLATFORM_3DS
  return (ullTicks * 1000ULL) / (unsigned long long)SYSCLOCK_ARM11;
#else
  (void)ullTicks;
  return 0;
#endif
}

// ms since the first load-timer mark (starts the baseline if this
// is the first call). Does not move the "last mark" stamp.
SLONG Sam3DSLoadElapsedMs(void)
{
  const unsigned long long ullNow = Sam3DSNowTick();
  if( !sam3ds_bLoadTimerStarted) {
    sam3ds_bLoadTimerStarted = TRUE;
    sam3ds_ullLoadT0 = ullNow;
    sam3ds_ullLoadLast = ullNow;
    return 0;
  }
  return (SLONG)Sam3DSTicksToMs( ullNow - sam3ds_ullLoadT0);
}

// SAM3DS B21 telemetry (utilization audit): heap high-water + IO
// throughput, in the LOADTIMER family. Through Build 19 no log
// carried either figure, which blocked evidence-based use of the
// proven 178 MB headroom. The heap figure is newlib mallinfo()
// uordblks (the C heap AllocMemory wraps; the VRAM and linear pools
// are not in it), sampled at every load mark. The IO counter is fed
// by Sam3DSIONoteRead() from the two payload read funnels -- the
// zip inflate reads in Unzip.cpp and loose-file reads in
// CTFileStream::Read_t; archive header/directory reads are not
// counted, so the figure is payload throughput off the SD card.
static unsigned long long sam3ds_ullIOBytesTotal = 0;
static unsigned long long sam3ds_ullIOBytesLastMark = 0;

void Sam3DSIONoteRead( SLONG slBytes )
{
  if( slBytes > 0) {
    /* SAM3DS B35 (patch 42, scratch audit R9): the loose-file
     * call site (CTFileStream::Read_t) is not serialised by
     * the zip lock, so two workers' += used to lose counts.
     * Atomic add; the zip-path callers were already serialised
     * and are unaffected. */
    __sync_fetch_and_add( &sam3ds_ullIOBytesTotal,
                          (unsigned long long)slBytes);
  }
}

static void Sam3DSSampleHeap(void)
{
#ifdef PLATFORM_3DS
  struct mallinfo mi = mallinfo();
  sam3ds_slHeapNow = (SLONG)mi.uordblks;
  if( sam3ds_slHeapNow > sam3ds_slHeapHighWater) {
    sam3ds_slHeapHighWater = sam3ds_slHeapNow;
  }
#endif
}

// SAM3DS B24 (patch 31): exported heap high-water for the readahead
// bracket (ParallelPreload.cpp). Samples first so the value is
// never staler than the last load mark.
SLONG Sam3DSHeapHighWater(void)
{
  Sam3DSSampleHeap();
  return sam3ds_slHeapHighWater;
}

#ifdef PLATFORM_3DS
// SAM3DS B33 (patch 40): flood-witness external emit (defined in
// Gfx_CTR.cpp, declared in Engine/Graphics/Witness_CTR.h;
// extern-declared here under the same local-declaration pattern
// Sam3DSLoadMark itself uses at its call sites).
extern void Sam3DSWitnessPrintf( const char *strFormat, ...);
// SAM3DS B36 (patch 43, L1): STREAMTIMER at every LOADTIMER mark --
// Sam3DSPrintStreamStats lives in Stream.cpp, Sam3DSPrintInflateSplit
// (the I1 decode/refill/lockwait split) in Unzip.cpp. Both are pure
// counter reads, safe at any mark.
extern void Sam3DSPrintStreamStats( const char *strTag );
extern void Sam3DSPrintInflateSplit( const char *strTag );
#endif

void Sam3DSLoadMark( const char *strStage )
{
#ifdef PLATFORM_3DS
  const unsigned long long ullNow = Sam3DSNowTick();
  if( !sam3ds_bLoadTimerStarted) {
    sam3ds_bLoadTimerStarted = TRUE;
    sam3ds_ullLoadT0 = ullNow;
    sam3ds_ullLoadLast = ullNow;
  }
  const int iDtMs = (int)Sam3DSTicksToMs( ullNow - sam3ds_ullLoadLast);
  CPrintF( "SAM3DS B21 LOADTIMER stage=%s t=%d dt=%d\n",
           (strStage != NULL) ? strStage : "?",
           (int)Sam3DSTicksToMs( ullNow - sam3ds_ullLoadT0),
           iDtMs);
  // SAM3DS B33 (patch 40): witness mirror of the phase mark.
  // Every LOADTIMER stage (boot/archives/gfx-init/menu and the
  // WorldIO load phases: load-begin, brushes-done,
  // preload-textures/-brushes/-terrains, state-preload,
  // entities-created, state-done) is a load-phase boundary, and
  // the load they belong to is exactly the stretch the stamp
  // path cannot see (verdict-build32 s.5 item 3). Mirroring here,
  // in the one helper every mark funnels through, covers all
  // present and future marks with a single site. Before the
  // sampler is live the line falls back to CPrintF (the
  // WitnessPrintf contract), so boot-stage marks print once in
  // the engine log and never vanish.
  Sam3DSWitnessPrintf( "W31LOAD stage=%s t=%d dt=%d",
                       (strStage != NULL) ? strStage : "?",
                       (int)Sam3DSTicksToMs( ullNow - sam3ds_ullLoadT0),
                       iDtMs);
  // SAM3DS B36 (patch 43, L1): the stream/inflate counters ride
  // every mark, so any load window (precache included -- L4's
  // branch evidence) can be priced from the marks alone instead
  // of only at state-done.
  Sam3DSPrintStreamStats( (strStage != NULL) ? strStage : "?");
  Sam3DSPrintInflateSplit( (strStage != NULL) ? strStage : "?");
  Sam3DSPoolReport( (strStage != NULL) ? strStage : "?");   // SAM3DS B50
  // SAM3DS B51: world-load generation (render caches drop on change)
  // and linear-heap headroom (data for the heap/linear split).
  { extern volatile ULONG _sam3ds_ulLoadGen; _sam3ds_ulLoadGen++; }
  { struct mallinfo miL = mallinfo();
    CPrintF( "SAM3DS B51 MEM tag=%s linfree=%uKB heapfree=%dKB heapinuse=%dKB\n",
             (strStage != NULL) ? strStage : "?",
             (unsigned)(linearSpaceFree()>>10), (int)(miL.fordblks>>10), (int)(miL.uordblks>>10)); }
  // SAM3DS B21 telemetry: per-stage IO throughput + heap sample.
  Sam3DSSampleHeap();
  {
    const unsigned long long ullIO =
      sam3ds_ullIOBytesTotal - sam3ds_ullIOBytesLastMark;
    sam3ds_ullIOBytesLastMark = sam3ds_ullIOBytesTotal;
    const double dMbps = (iDtMs > 0)
      ? ((double)ullIO / 1048576.0) / ((double)iDtMs / 1000.0) : 0.0;
    CPrintF( "SAM3DS B21 IOTIMER stage=%s bytes=%lld dt=%d mbps=%.2f\n",
             (strStage != NULL) ? strStage : "?",
             (long long)ullIO, iDtMs, dMbps);
    if( strStage != NULL && strcmp( strStage, "state-done") == 0) {
      CPrintF( "SAM3DS B21 LOADTIMER heap tag=load-end hw=%d now=%d\n",
               (int)sam3ds_slHeapHighWater, (int)sam3ds_slHeapNow);
    }
  }
  sam3ds_ullLoadLast = ullNow;
#else
  (void)strStage;
#endif
}

// SAM3DS B19 sub-timers: raw tick accumulators + call counts for
// (a) the FreeMemory guard block, (b) Sam3DSRegNoteAlloc and
// (c) the Sam3DSTexUntag scan, printed on the REGWINDOW close line
// and reset at window open (per-load values). The scoped timer
// adds its delta on EVERY exit path, so the timed functions' own
// control flow -- and every FREEGUARD check -- is untouched.
static unsigned long long sam3ds_ullGuardTicks = 0;
static INDEX sam3ds_ctGuardCalls = 0;
static unsigned long long sam3ds_ullAllocRegTicks = 0;
static INDEX sam3ds_ctAllocRegCalls = 0;
static unsigned long long sam3ds_ullTexUntagTicks = 0;
static INDEX sam3ds_ctTexUntagCalls = 0;

struct Sam3DSSubTimer {
  unsigned long long *pm_pAcc;
  INDEX *pm_pCt;
  unsigned long long pm_ullT0;
  Sam3DSSubTimer( unsigned long long *pAcc, INDEX *pCt )
    : pm_pAcc(pAcc), pm_pCt(pCt), pm_ullT0(Sam3DSNowTick()) {}
  ~Sam3DSSubTimer() {
    *pm_pAcc += Sam3DSNowTick() - pm_ullT0;
    (*pm_pCt)++;
  }
};

static void Sam3DSNoteBigAlloc( SLONG slSize, void *pvCaller )
{
  if( slSize < SAM3DS_BIG_MIN) return;
  /* SAM3DS B35 (patch 42, scratch audit R8): this ring is fed
   * from every allocation on every thread (AllocMemory + the
   * interposed operator new) and used to be written with no
   * lock at all -- concurrent notes interleaved the head/slot
   * updates, garbling exactly the forensic record the OOM
   * report reads. It now rides the registry's try-lock (the
   * Sam3DSRegGuard idiom above): contention SKIPS the note
   * rather than blocking inside the allocator path, so the
   * no-block invariant that keeps CPrintF -> AllocMemory
   * deadlock-free is preserved, and uncontended behaviour is
   * unchanged. */
  if( !Sam3DSRegTryLock()) return;
  sam3ds_bigSize[sam3ds_bigHead] = (ULONG)slSize;
  sam3ds_bigCaller[sam3ds_bigHead] = (ULONG)pvCaller;
  sam3ds_bigHead = (sam3ds_bigHead+1) % SAM3DS_BIG_N;
  sam3ds_ctBigAllocs++;
  if( (ULONG)slSize > sam3ds_ulBigLargest) {
    sam3ds_ulBigLargest = (ULONG)slSize;
    sam3ds_ulBigLargestCaller = (ULONG)pvCaller;
  }
  Sam3DSRegUnlock();
}

#ifdef PLATFORM_3DS
// FatalError can return under reentry, and ordinary engine logging itself
// allocates. Never call either when malloc has already failed.
[[noreturn]] static void Sam3DSAllocStop(const char *strSite, SLONG slSize,
                                        void *pvCaller)
{
  static int iReporter = 0;
  if (__atomic_exchange_n(&iReporter, 1, __ATOMIC_ACQ_REL) != 0) {
    // Give the first reporter a bounded chance to write the receipt.
    svcSleepThread(250000000LL);
    svcExitProcess();
  }

  // The allocator has released its lock by the time it reports failure.
  const struct mallinfo mi = mallinfo();
  char acReport[256];
  const int iChars = snprintf(acReport, sizeof(acReport),
    "SAM3DS ALLOCFAIL stop site=%s size=%d caller=%p "
    "arena=%d inuse=%d freearena=%d keepcost=%d\n",
    strSite, (int)slSize, pvCaller, (int)mi.arena, (int)mi.uordblks,
    (int)mi.fordblks, (int)mi.keepcost);
  if (iChars > 0) {
    const u32 ulSize = iChars < (int)sizeof(acReport) ? (u32)iChars
                                                    : sizeof(acReport)-1;
    svcOutputDebugString(acReport, (s32)ulSize);
    // Use FS directly: no CTString, buffered stdio stream, or console lock.
    extern int _sam3ds_iSecondEncounter;
    const char *strPath = _sam3ds_iSecondEncounter
      ? "/sam3ds-tse/" SAM3DS_BUILD_LOG_STEM "-oom.log"
      : "/sam3ds/" SAM3DS_BUILD_LOG_STEM "-oom.log";
    Handle hFile;
    if (R_SUCCEEDED(FSUSER_OpenFileDirectly(&hFile, ARCHIVE_SDMC,
        fsMakePath(PATH_EMPTY, ""), fsMakePath(PATH_ASCII, strPath),
        FS_OPEN_WRITE | FS_OPEN_CREATE, 0))) {
      u32 ulWritten = 0;
      if (R_SUCCEEDED(FSFILE_Write(hFile, &ulWritten, 0, acReport, ulSize,
                                  FS_WRITE_FLUSH)) && ulWritten == ulSize) {
        FSFILE_SetSize(hFile, ulWritten);
      }
      FSFILE_Close(hFile);
    }
  }
  // SAM3DS B53 (patch 59): engine log lines are written by a writer
  // thread from the menu on; give it a bounded moment to put the
  // queued lines (the ones leading up to this stop) on the card.
  // Lock-free and allocation-free (Console.cpp).
  extern void Sam3DSLogWaitDrained(INDEX iMaxMs);
  Sam3DSLogWaitDrained(300);
  svcExitProcess();
}
#endif

#ifdef PLATFORM_3DS
// SAM3DS (patch 23, Build 17): operator new/new[] interposition.
// libstdc++'s operator new is a weak symbol pulled from the archive
// only if undefined; defining it here (a direct object in the link)
// wins for every TU in the executable, exactly like the engine's
// own AllocMemory discipline. On failure we can finally print the
// requested size and the CALLER (return address 0 is the new
// expression's own call site -- or a libstdc++ internal caller,
// which addr2line resolves just as well) before the no-return 3DS
// emergency shutdown. operator delete
// forwards to free(), which is precisely what libstdc++'s delete
// did, so FREEGUARD's view of the heap is unchanged (it hooks the
// engine's FreeMemory function, never operator delete). The
// nothrow variants keep their stock contract (NULL on failure).
void *operator new(std::size_t size)
{
  void *pv = Sam3DSPoolAlloc( (SLONG)size);   // SAM3DS B50
  if( pv != NULL) return pv;
  pv = malloc( (size>0) ? size : 1);
  if( pv == NULL) {
    Sam3DSAllocStop("operator new", (SLONG)size, __builtin_return_address(0));
  }
  Sam3DSNoteBigAlloc( (SLONG)size, __builtin_return_address(0));
  return pv;
}
void *operator new[](std::size_t size)
{
  void *pv = Sam3DSPoolAlloc( (SLONG)size);   // SAM3DS B50
  if( pv != NULL) return pv;
  pv = malloc( (size>0) ? size : 1);
  if( pv == NULL) {
    Sam3DSAllocStop("operator new[]", (SLONG)size, __builtin_return_address(0));
  }
  Sam3DSNoteBigAlloc( (SLONG)size, __builtin_return_address(0));
  return pv;
}
void *operator new(std::size_t size, const std::nothrow_t &) noexcept
{
  void *pv = Sam3DSPoolAlloc( (SLONG)size);   // SAM3DS B50
  if( pv != NULL) return pv;
  return malloc( (size>0) ? size : 1);
}
void *operator new[](std::size_t size, const std::nothrow_t &) noexcept
{
  void *pv = Sam3DSPoolAlloc( (SLONG)size);   // SAM3DS B50
  if( pv != NULL) return pv;
  return malloc( (size>0) ? size : 1);
}
void operator delete(void *pv) noexcept
{
  if( Sam3DSPoolFree( pv)) return;   // SAM3DS B50
  free( pv);
}
void operator delete[](void *pv) noexcept
{
  if( Sam3DSPoolFree( pv)) return;   // SAM3DS B50
  free( pv);
}
#if __cpp_sized_deallocation
void operator delete(void *pv, std::size_t) noexcept
{
  if( Sam3DSPoolFree( pv)) return;   // SAM3DS B50
  free( pv);
}
void operator delete[](void *pv, std::size_t) noexcept
{
  if( Sam3DSPoolFree( pv)) return;   // SAM3DS B50
  free( pv);
}
#endif
#endif // PLATFORM_3DS

// SAM3DS (patch 21, Build 15; build16/sprayer-source-audit.md):
// TEXHIT range tags. Lane B's audit convicted the 256-byte records
// behind the FREEGUARD catches as texture pixel data: the CTR upload
// path works in 8x8 RGBA8 tiles of exactly 256 B, its staging
// buffers (pubLin / pubStage in Gfx_wrapper_CTR.cpp) are dlmalloc
// allocations, and CTextureData::td_pulFrames rows are 256 B at
// 64-wide mips -- and uploads fire DURING the state read
// (upload-at-load, Texture.cpp SetAsCurrent at the end of Read_t).
// While the registry window is open, the allocation sites tag their
// buffers here (base, size, label); a FreeMemory guard catch then
// tests the bad pointer against the table and prints
// TEXHIT=<label>+0x<offset> off%256=<n>, which either convicts the
// texture family in one run or kills the theory in one run.
// Entries are removed when the buffer is freed (FreeMemory sees the
// td_pulFrames frees itself; the wrapper untags its raw free()s) or
// refreshed when the same base is re-tagged; entries still live at
// window close are marked stale, so a later hit is labelled as one.
#define SAM3DS_TEX_N 4096
#define SAM3DS_TEX_LABEL 64
static ULONG sam3ds_texBase[SAM3DS_TEX_N];
static ULONG sam3ds_texSize[SAM3DS_TEX_N];
static char  sam3ds_texLabel[SAM3DS_TEX_N][SAM3DS_TEX_LABEL];
static UBYTE sam3ds_texStale[SAM3DS_TEX_N];
static INDEX sam3ds_ctTexLive = 0;
static INDEX sam3ds_ctTexOverflow = 0;
static BOOL  sam3ds_bTexOverflowLogged = FALSE;

void Sam3DSTexTag( void *pvBase, SLONG slSize, const char *strLabel )
{
  if( !sam3ds_bRegActive || pvBase==NULL || slSize<=0) return;
  if( Sam3DSPoolOwns( pvBase)) return;   // SAM3DS B50: pool blocks are never untagged
  // SAM3DS B21 (patch 28): try-lock; a contended tag is skipped
  // (the buffer stays untagged -- TEXHIT just won't name it).
  Sam3DSRegGuard sam3ds_regGuard;
  if( !sam3ds_regGuard.Held()) return;
  const ULONG ulBase = (ULONG)pvBase;
  INDEX iFree = -1;
  for( INDEX i=0; i<SAM3DS_TEX_N; i++) {
    if( sam3ds_texBase[i] == ulBase) {
      // refresh in place (realloc / re-upload of the same buffer)
      sam3ds_texSize[i] = (ULONG)slSize;
      sam3ds_texStale[i] = 0;
      strncpy( sam3ds_texLabel[i], strLabel ? strLabel : "?",
               SAM3DS_TEX_LABEL-1);
      sam3ds_texLabel[i][SAM3DS_TEX_LABEL-1] = 0;
      return;
    }
    if( iFree<0 && sam3ds_texBase[i]==0) iFree = i;
  }
  if( iFree<0) {
    // table full: count and stop tagging, never break the load
    sam3ds_ctTexOverflow++;
    if( !sam3ds_bTexOverflowLogged) {
      sam3ds_bTexOverflowLogged = TRUE;
      CPrintF( "SAM3DS B21 TEXFULL live=%d -- texture tagging stopped, guard continues\n",
               (int)sam3ds_ctTexLive);
    }
    return;
  }
  sam3ds_texBase[iFree] = ulBase;
  sam3ds_texSize[iFree] = (ULONG)slSize;
  sam3ds_texStale[iFree] = 0;
  strncpy( sam3ds_texLabel[iFree], strLabel ? strLabel : "?",
           SAM3DS_TEX_LABEL-1);
  sam3ds_texLabel[iFree][SAM3DS_TEX_LABEL-1] = 0;
  sam3ds_ctTexLive++;
}

void Sam3DSTexUntag( void *pvBase )
{
  if( pvBase==NULL) return;
  // SAM3DS B19 sub-timer (c): the untag scan (see Sam3DSSubTimer).
  // Constructed before the early-out so the call count is ALL
  // untag calls; after WIN 1 the accumulated ms should sit at ~0
  // whenever the table is empty, which is exactly the proof.
  Sam3DSSubTimer sam3ds_subTexUntag( &sam3ds_ullTexUntagTicks,
                                     &sam3ds_ctTexUntagCalls);
  // SAM3DS B19 WIN 1 (load-profiling audit): early-out on an empty
  // TEXHIT table. Semantics-identical -- with zero live tags no
  // entry can match, so the scan below could only fall through --
  // but the scan is 4,096 entries and this runs on EVERY free
  // (>=128,955 frees per load window in the audit's ledger).
  if( sam3ds_ctTexLive==0) return;
  // SAM3DS B21 (patch 28): try-lock (after the empty-table
  // early-out, so the hot path stays lock-free); a contended
  // untag leaves a stale entry, which the TEXHIT labelling
  // already knows how to describe.
  Sam3DSRegGuard sam3ds_regGuard;
  if( !sam3ds_regGuard.Held()) return;
  const ULONG ulBase = (ULONG)pvBase;
  for( INDEX i=0; i<SAM3DS_TEX_N; i++) {
    if( sam3ds_texBase[i] == ulBase) {
      sam3ds_texBase[i] = 0;
      sam3ds_texSize[i] = 0;
      sam3ds_texStale[i] = 0;
      sam3ds_ctTexLive--;
      return;
    }
  }
}

// Describe where a pointer lands relative to the tagged texture
// ranges, for the guard catch lines. Writes "none" or
// "<label>+0x<off> off%256=<n>" (plus " stale" for a stale entry).
static void Sam3DSTexDescribe( void *memory, char *strBuf, size_t ctBuf )
{
  const ULONG ulAddr = (ULONG)memory;
  for( INDEX i=0; i<SAM3DS_TEX_N; i++) {
    const ULONG ulBase = sam3ds_texBase[i];
    if( ulBase!=0 && ulAddr>=ulBase && ulAddr<ulBase+sam3ds_texSize[i]) {
      const ULONG ulOff = ulAddr - ulBase;
      snprintf( strBuf, ctBuf, "%s+0x%x off%%256=%d%s",
                sam3ds_texLabel[i], (unsigned)ulOff,
                (int)(ulOff % 256), sam3ds_texStale[i] ? " stale" : "");
      return;
    }
  }
  strncpy( strBuf, "none", ctBuf);
  strBuf[ctBuf-1] = 0;
}

// SAM3DS (patch 21, Build 15): read-context globals. Plain writes
// from the state reader (no formatting until a catch prints):
// CWorld::ReadState_new_t sets the entity ordinal per pass-2
// iteration (and resets it to -1 at entry); CEntity::
// ReadProperties_t sets class / property / destination before each
// found-branch STRING and STRINGTRANS read -- the exact reads whose
// operator>> free has died in dumps 26-29.
static INDEX       sam3ds_iReadCtxEnt = -1;
static const char *sam3ds_strReadCtxClass = "?";
static const char *sam3ds_strReadCtxProp = "?";
static void       *sam3ds_pvReadCtxDst = NULL;

void Sam3DSSetReadEntity( INDEX iEntity )
{
  sam3ds_iReadCtxEnt = iEntity;
  // SAM3DS (patch 22, Build 16; night-shift/trigger-message-audit.md
  // section 3): clear the rest of the read context at entity start.
  // Build 15's one non-Trigger catch (ent=60 class=Light prop=Name)
  // was stale context: the ordinal had advanced to entity 60 while
  // class/prop/dst still held entity 59's last string read. The
  // pass-2 loop calls this before each entity's Read_t, so a catch
  // can now only ever name context set during THIS entity's read.
  sam3ds_strReadCtxClass = "?";
  sam3ds_strReadCtxProp  = "?";
  sam3ds_pvReadCtxDst    = NULL;
}

void Sam3DSSetReadCtx( const char *strClass, const char *strProp, void *pvDst )
{
  sam3ds_strReadCtxClass = (strClass != NULL) ? strClass : "?";
  sam3ds_strReadCtxProp  = (strProp  != NULL) ? strProp  : "?";
  sam3ds_pvReadCtxDst    = pvDst;
}

void Sam3DSNoteFileNameRead( void *pvDst )
{
#ifdef PLATFORM_3DS
  /* SAM3DS B35 (patch 42, scratch audit R11): while a PARLOAD
   * window is open, every worker's filename reads land here --
   * the context became "whichever worker read a filename
   * last", re-opening the exact misattribution patch 22 built
   * this mechanism to eliminate, through the parallel door.
   * During a window the context is therefore NOT updated:
   * filename reads inside a preload are dictionary loads, not
   * entity property reads, and a guard catch in the window
   * keeps the last entity context (or "?") instead of a random
   * worker's filename. Entity reads resume updating it the
   * moment the window closes. */
  {
    extern BOOL Sam3DSParActive(void);
    if( Sam3DSParActive()) return;
  }
#endif
  // SAM3DS (patch 22, Build 16): the CTFileName stream reader
  // (Engine/Base/FileName.cpp operator>>) names itself here, so a
  // guard catch during a model-object / texture filename read --
  // Build 15's entity-60 free, caller operator>>(CTFileName&) --
  // names its real owner instead of the previous entity's last
  // property. The class is deliberately left as-is: at entity start
  // it is "?" (cleared by Sam3DSSetReadEntity), inside
  // ReadProperties_t it is the entity's class.
  sam3ds_strReadCtxProp = "CTFileName";
  sam3ds_pvReadCtxDst   = pvDst;
}

static ULONG Sam3DSHeapBase(void)
{
  static ULONG ulSam3DSHeapBase = 0;
  if( ulSam3DSHeapBase==0) {
    ulSam3DSHeapBase = (__malloc_sbrk_base != NULL)
                     ? (ULONG)__malloc_sbrk_base : 0x08000000UL;
  }
  return ulSam3DSHeapBase;
}

// Validate a would-be-freed block's dlmalloc header exactly as
// _free_r will interpret it. Reads only the block's own two header
// words, and only after the pointer itself is proven in-window and
// 8-aligned. Returns TRUE if the header is insane. Outputs the raw
// size field, the raw prev_size word and the current break.
static BOOL Sam3DSHeaderInsane( void *memory,
                                ULONG &ulSizeField,
                                ULONG &ulPrevSize,
                                ULONG &ulBreak )
{
  const ULONG ulAddr = (ULONG)memory;
  const ULONG ulChunk = ulAddr - 8;   // dlmalloc chunk header start
  ulBreak = (ULONG)sbrk(0);
  ulSizeField = 0;
  ulPrevSize = 0;
  if( (ulAddr < 0x08000000UL) || (ulAddr >= 0x20000000UL)
   || ((ulAddr & 7UL) != 0)) {
    return TRUE;
  }
  const ULONG ulHeapBase = Sam3DSHeapBase();
  const BOOL bBreakKnown = (ulBreak >= 0x08000000UL)
                        && (ulBreak <  0x20000000UL);
  ulSizeField = ((const ULONG *)memory)[-1];
  ulPrevSize  = ((const ULONG *)memory)[-2];
  // the size as _free_r sees it: only the PREV_INUSE bit is masked
  const ULONG ulSizeRT = ulSizeField & ~1UL;
  const ULONG ulNext = ulChunk + ulSizeRT;
  BOOL bInsane = ((ulSizeField & 6UL) != 0)   // IS_MMAPPED|NON_MAIN_ARENA: impossible here
              || (ulSizeRT < 16) || (ulSizeRT > 0x10000000UL)
              || ((ulSizeRT & 7UL) != 0)      // _free_r's size must be 8-aligned
              || (ulNext < 0x08000000UL) || (ulNext >= 0x20000000UL)
              || (bBreakKnown && (ulChunk < ulHeapBase
                               || ulChunk >= ulBreak
                               || ulSizeRT > (ulBreak - ulChunk)));
  // when PREV_INUSE is clear the previous chunk is free and
  // prev_size is that chunk's size: a real chunk size, bounded by
  // the heap below this chunk.
  if( !bInsane && ((ulSizeField & 1UL) == 0)) {
    bInsane = ((ulPrevSize & 7UL) != 0)
           || (ulPrevSize < 16)
           || (ulPrevSize > (ulChunk - ulHeapBase));
  }
  return bInsane;
}

// SAM3DS (patch 21, Build 15): the TEXHIT + CTX suffix shared by
// every guard catch line (FREEGUARD / REGSIZE / REGMISS /
// NEIGHBOUR). Formatted only on a catch, never on the hot path.
static void Sam3DSGuardSuffix( void *memory, char *strBuf, size_t ctBuf )
{
  // SAM3DS B21 (patch 28): the suffix reads both tables; under
  // contention it degrades to a named placeholder rather than
  // racing the scans. (When the caller already holds the registry
  // lock the recursive try succeeds instantly.)
  Sam3DSRegGuard sam3ds_regGuard;
  if( !sam3ds_regGuard.Held()) {
    snprintf( strBuf, ctBuf, "lockskip");
    return;
  }
  char strTex[96];
  Sam3DSTexDescribe( memory, strTex, sizeof(strTex));
  snprintf( strBuf, ctBuf, "TEXHIT=%s CTX ent=%d class=%s prop=%s dst=%p",
            strTex, (int)sam3ds_iReadCtxEnt,
            sam3ds_strReadCtxClass, sam3ds_strReadCtxProp,
            sam3ds_pvReadCtxDst);
}

// SAM3DS (patch 21, Build 15; crash-analysis-build14.md): FREEGUARD
// v4 neighbour sanity. Dump 29's killer free passed every v3 check:
// its own header was fully legal (size field 0x29), and _free_r died
// one hop further out -- forward consolidation unlinked the NEXT
// chunk, whose "size" was 0x100, fd was _ZTV17CModelDestruction+8
// (a live C++ object's vptr, in .data) and bk was the integer 5;
// the second unlink store wrote fd to bk+8 = 0xD (FAR 0xD, DFSR
// write). A guard that inspects only the freed block is structurally
// blind to this shape, so after the freed block's own header passes
// v3, examine the next chunk -- but ONLY along the exact path
// _free_r will walk, and only with bounds checks BEFORE every
// dereference beyond the size words:
//   next      = chunk + (size field & ~1)     (v3 proved next<=break)
//   nextsize  = next chunk's size word & ~3   (read only if next+8<=break)
//   afternext = next + nextsize               (validated only if
//                                              afternext+8<=break;
//                                              afternext==break is the
//                                              top chunk: _free_r
//                                              merges into top without
//                                              unlinking, so skip)
// Forward consolidation engages iff afternext's PREV_INUSE bit is
// clear. Only then are the next chunk's fd/bk judged: both must be
// 8-aligned and inside [heap base, break). Dump 29's fake fails
// both tests (fd is a .data vtable at 0x0054BA40, bk is 5). Any
// out-of-window step skips neighbour validation entirely rather
// than faulting. Returns TRUE (with next/fd/bk in the out params)
// when the neighbour is insane and the free must be skipped.
static BOOL Sam3DSNeighbourInsane( void *memory, ULONG ulSizeField,
                                   ULONG ulBreak,
                                   ULONG &ulNextOut, ULONG &ulFdOut,
                                   ULONG &ulBkOut )
{
  ulNextOut = 0; ulFdOut = 0; ulBkOut = 0;
  const ULONG ulChunk = (ULONG)memory - 8;
  const ULONG ulNext = ulChunk + (ulSizeField & ~1UL);
  ulNextOut = ulNext;
  if( ulNext + 8 > ulBreak) return FALSE;   // size word not readable
  const ULONG ulNextSize = ((const ULONG *)ulNext)[1] & ~3UL;
  const ULONG ulAfterNext = ulNext + ulNextSize;
  if( ulAfterNext < ulNext || ulAfterNext + 8 > ulBreak) return FALSE;
  const ULONG ulAfterSizeField = ((const ULONG *)ulAfterNext)[1];
  if( (ulAfterSizeField & 1UL) != 0) return FALSE;  // next chunk in use
  // forward consolidation would unlink the next chunk: judge fd/bk
  const ULONG ulFd = ((const ULONG *)ulNext)[2];
  const ULONG ulBk = ((const ULONG *)ulNext)[3];
  ulFdOut = ulFd; ulBkOut = ulBk;
  const ULONG ulHeapBase = Sam3DSHeapBase();
  // SAM3DS (patch 22, Build 16): FREEGUARD v5 -- a fd/bk pointing at
  // the __malloc_av_ bin sentinel is EXEMPT: a legitimate free chunk
  // at a bin head/tail has exactly one of fd/bk aimed there, and v4
  // skipped (leaked) those frees. The sentinel pointer is exempt
  // from both the alignment and the heap-window tests (bin heads
  // inside the struct are word-aligned, not necessarily 8-aligned).
  // Everything else is judged exactly as v4 judged it.
  const BOOL bFdBad = !Sam3DSIsMallocAvSentinel(ulFd)
                   && (((ulFd & 7UL) != 0)
                   || (ulFd < ulHeapBase) || (ulFd >= ulBreak));
  const BOOL bBkBad = !Sam3DSIsMallocAvSentinel(ulBk)
                   && (((ulBk & 7UL) != 0)
                   || (ulBk < ulHeapBase) || (ulBk >= ulBreak));
  return (bFdBad || bBkBad);
}

static ULONG Sam3DSRegHome( ULONG ulPtr )
{
  ULONG h = ulPtr >> 3;
  h ^= h >> 13;
  h *= 0x9E3779B1UL;
  return (h >> 16) & (SAM3DS_REG_N - 1);
}

// Lookup: probe past tombstones, stop at the first never-used slot.
static INDEX Sam3DSRegLookup( ULONG ulPtr )
{
  ULONG ulStart = Sam3DSRegHome( ulPtr);
  for( ULONG i=0; i<256; i++) {
    ULONG ulSlot = (ulStart + i) & (SAM3DS_REG_N - 1);
    ULONG ulCur = sam3ds_regPtr[ulSlot];
    if( ulCur == ulPtr) return (INDEX)ulSlot;
    if( ulCur == 0) return -1;
  }
  return -1;
}

static void Sam3DSRegInsert( ULONG ulPtr, ULONG ulField, ULONG ulReq, ULONG ulCaller )
{
  if( sam3ds_bRegOverflow) return;
  INDEX iSlot = Sam3DSRegLookup( ulPtr);
  if( iSlot < 0) {
    if( sam3ds_ctRegLive > (SAM3DS_REG_N * 9 / 10)) {
      sam3ds_bRegOverflow = TRUE;
      CPrintF( "SAM3DS B21 REGFULL live=%d -- registry degraded to header checks only\n",
               (int)sam3ds_ctRegLive);
      return;
    }
    // first tombstone or never-used slot on the probe chain
    ULONG ulStart = Sam3DSRegHome( ulPtr);
    for( ULONG i=0; i<256 && iSlot < 0; i++) {
      ULONG ulCand = (ulStart + i) & (SAM3DS_REG_N - 1);
      ULONG ulCur = sam3ds_regPtr[ulCand];
      if( ulCur == 0 || ulCur == SAM3DS_REG_TOMB) iSlot = (INDEX)ulCand;
    }
    if( iSlot < 0) {
      sam3ds_bRegOverflow = TRUE;
      CPrintF( "SAM3DS B21 REGFULL probe exhausted -- registry degraded to header checks only\n");
      return;
    }
    sam3ds_ctRegLive++;
    if( sam3ds_ctRegLive > sam3ds_ctRegPeak) sam3ds_ctRegPeak = sam3ds_ctRegLive;
  }
  sam3ds_regPtr[iSlot] = ulPtr;
  sam3ds_regField[iSlot] = ulField;
  sam3ds_regReq[iSlot] = ulReq;
  sam3ds_regCaller[iSlot] = ulCaller;
}

// SAM3DS B19 WIN 2 (load-profiling audit): remove by slot. A
// caller that already paid Sam3DSRegLookup (FreeMemory's registry
// cross-check, ResizeMemory's bypass path) hands the found slot
// straight here instead of Sam3DSRegRemove re-running the full
// probe -- identical semantics (same tombstone, same live count),
// half the probe cost on every hit free.
static void Sam3DSRegRemoveSlot( INDEX iSlot )
{
  if( iSlot >= 0) {
    sam3ds_regPtr[iSlot] = SAM3DS_REG_TOMB;
    sam3ds_ctRegLive--;
  }
}

static void Sam3DSRegRemove( ULONG ulPtr )
{
  Sam3DSRegRemoveSlot( Sam3DSRegLookup( ulPtr));
}

static void Sam3DSRegNoteAlloc( void *pmem, SLONG memsize, void *pvCaller )
{
  if( !sam3ds_bRegActive) return;
  // SAM3DS B19 sub-timer (b): registry note-alloc (insert path).
  Sam3DSSubTimer sam3ds_subAllocReg( &sam3ds_ullAllocRegTicks,
                                     &sam3ds_ctAllocRegCalls);
  // SAM3DS B21 (patch 28): try-lock; a contended insert is skipped
  // (the block is then simply unregistered -- header checks only).
  Sam3DSRegGuard sam3ds_regGuard;
  if( !sam3ds_regGuard.Held()) return;
  Sam3DSRegInsert( (ULONG)pmem, ((const ULONG *)pmem)[-1] & ~1UL,
                   (ULONG)memsize, (ULONG)pvCaller);
}

void Sam3DSRegWindow( BOOL bOpen )
{
  if( bOpen) {
    memset( sam3ds_regPtr, 0, sizeof(sam3ds_regPtr));
    // SAM3DS (patch 21): TEXHIT table starts empty with each window
    memset( sam3ds_texBase, 0, sizeof(sam3ds_texBase));
    memset( sam3ds_texSize, 0, sizeof(sam3ds_texSize));
    memset( sam3ds_texStale, 0, sizeof(sam3ds_texStale));
    sam3ds_ctTexLive = 0;
    sam3ds_ctTexOverflow = 0;
    sam3ds_bTexOverflowLogged = FALSE;
    sam3ds_bRegOverflow = FALSE;
    sam3ds_ctRegLive = 0;
    sam3ds_ctRegPeak = 0;
    sam3ds_ctRegHit = 0;
    sam3ds_ctRegMiss = 0;
    sam3ds_ctRegMismatch = 0;
    sam3ds_ctRegMissLogged = 0;
    sam3ds_ctRegMismatchLogged = 0;
    sam3ds_ctRegrowSaved = 0;
    sam3ds_ctRegrowLogged = 0;
    // SAM3DS B19: sub-timers are per-window -- reset with the rest.
    sam3ds_ullGuardTicks = 0;
    sam3ds_ctGuardCalls = 0;
    sam3ds_ullAllocRegTicks = 0;
    sam3ds_ctAllocRegCalls = 0;
    sam3ds_ullTexUntagTicks = 0;
    sam3ds_ctTexUntagCalls = 0;
    // SAM3DS B21: registry lock contention is per-window too.
    sam3ds_ctRegLockSkip = 0;
    sam3ds_bRegActive = TRUE;
    CPrintF( "SAM3DS B21 REGWINDOW open\n");
  } else {
    sam3ds_bRegActive = FALSE;
    // SAM3DS (patch 21): texture buffers outlive the window
    // (td_pulFrames is stock-held), but no site refreshes their
    // tags outside it -- mark every surviving entry stale so a
    // later TEXHIT is labelled as one.
    for( INDEX i=0; i<SAM3DS_TEX_N; i++) {
      if( sam3ds_texBase[i] != 0) sam3ds_texStale[i] = 1;
    }
    CPrintF( "SAM3DS B21 REGWINDOW close: live=%d peak=%d hit=%d miss=%d mismatch=%d regrow=%d overflow=%d tex=%d texoverflow=%d "
             "B19SUB guard_ms=%d guard_ct=%d allocreg_ms=%d allocreg_ct=%d texuntag_ms=%d texuntag_ct=%d B21SUB lockskip=%d\n",
             (int)sam3ds_ctRegLive, (int)sam3ds_ctRegPeak,
             (int)sam3ds_ctRegHit, (int)sam3ds_ctRegMiss,
             (int)sam3ds_ctRegMismatch, (int)sam3ds_ctRegrowSaved,
             sam3ds_bRegOverflow ? 1 : 0,
             (int)sam3ds_ctTexLive, (int)sam3ds_ctTexOverflow,
             (int)Sam3DSTicksToMs( sam3ds_ullGuardTicks),
             (int)sam3ds_ctGuardCalls,
             (int)Sam3DSTicksToMs( sam3ds_ullAllocRegTicks),
             (int)sam3ds_ctAllocRegCalls,
             (int)Sam3DSTicksToMs( sam3ds_ullTexUntagTicks),
             (int)sam3ds_ctTexUntagCalls,
             (int)sam3ds_ctRegLockSkip);
  }
}

void FreeMemory( void *memory )
{
  ASSERTMSG(memory!=NULL, "FreeMemory: NULL pointer input.");
  if( memory==NULL) return;
#ifdef PLATFORM_3DS
  // SAM3DS B50: pool blocks go back to the pool, never to free()
  if( Sam3DSPoolFree( memory)) return;
#endif
  // SAM3DS (patch 18, crash-analysis-build11.md): heap-chain guard.
  // Build 11 died inside _free_r during CWorld::ReadState: the chunk
  // being freed (a CTString buffer out of operator>>) carried a size
  // field of 0x3C0000 and the following chunk header was garbage, so
  // free() computed a wild next-chunk pointer (0x8EAE41E4) and faulted
  // reading its size field. No audited path writes that garbage, so
  // this guard converts any recurrence into a named log line instead
  // of a silent Luma dump: validate the dlmalloc chunk header before
  // handing the pointer to free(), and if it is insane, log it and
  // SKIP the free (a bounded leak beats a dead heap chain). Checks:
  // pointer inside the application memory window and 8-aligned
  // (tested BEFORE any dereference), then the size field (flags in
  // the low 3 bits): not mmapped (this toolchain's dlmalloc is
  // sbrk-only), masked size in [16, 256MB], and the computed
  // next-chunk address still inside the window -- Build 11's wild
  // address fell outside it. A header that passes all of this can
  // still be wrong in principle; the guard targets the observed
  // failure class, and its log line names the first insane free with
  // its caller.
  //
  // SAM3DS (patch 19, Build 13): heap-break-relative bounds. Dump 27
  // (Build 12) recurred with a size field of 0x08EEABA0: masked size
  // 0x08EEABA0 (~143 MB) sits inside the [16, 256 MB] band and the
  // computed next chunk 0x11DD5898 sits inside the app window, so
  // both patch-18 checks passed on garbage and _free_r faulted
  // reading [0x11DD5898+4] (FAR 0x11DD589C). The missing invariant is
  // relative, not absolute: a legitimate chunk lives between the
  // heap base and the CURRENT program break, and its size cannot
  // reach past that break. So now, additionally: chunk >= heap base
  // (dlmalloc's __malloc_sbrk_base, falling back to the window
  // floor), chunk < sbrk(0), and masked size <= break - chunk
  // (equivalently chunk + size <= break). Against dump 27: chunk =
  // 0x11DD5898 - 0x08EEABA0 = 0x08EEACF8, so the size test needs a
  // break >= 0x11DD5898, i.e. >= 143 MB of sbrk growth PAST a chunk
  // already sitting in the 0x08EE.... heap-pointer cluster -- the
  // actual break during ReadState sits in that same cluster (the
  // level's allocations are a small fraction of 143 MB), so
  // size (0x08EEABA0) > break - chunk by roughly two orders of
  // magnitude and the free is skipped. Also added, defence-in-depth
  // only: the masked size must be 8-aligned (dlmalloc chunk sizes
  // are; 0x08EEABA0 IS 8-aligned, so this check alone would NOT
  // have caught dump 27 -- it guards the class, not this instance).
  // If sbrk(0) ever returns something outside the app window the
  // break checks are skipped rather than risk false positives.
  // SAM3DS (patch 20, Build 14): FREEGUARD v3 -- the validation now
  // lives in Sam3DSHeaderInsane() above and judges the header
  // exactly as _free_r will (see the patch-20 block comment). The
  // skip below remains unconditional; only the log line is capped.
  {
    // SAM3DS B19 sub-timer (a): the whole guard block below, on
    // every exit path (scoped destructor). Observation only -- no
    // check, order or skip behaviour changes.
    Sam3DSSubTimer sam3ds_subGuard( &sam3ds_ullGuardTicks,
                                    &sam3ds_ctGuardCalls);
    ULONG ulSizeField = 0, ulPrevSize = 0, ulBreak = 0;
    if( Sam3DSHeaderInsane( memory, ulSizeField, ulPrevSize, ulBreak)) {
      ctB16FreeGuardSkipped++;
      ctB16SkipInsane++;   // patch 22: v5 per-class counter (uncapped)
      if( ctB16FreeGuardLogged<64) {
        ctB16FreeGuardLogged++;
        char strSuffix[224];
        Sam3DSGuardSuffix( memory, strSuffix, sizeof(strSuffix));
        CPrintF( "SAM3DS B21 FREEGUARD insane chunk mem=%p sizefield=0x%08x prevsize=0x%08x caller=%p break=%p %s -- free skipped\n",
                 memory, (unsigned)ulSizeField, (unsigned)ulPrevSize,
                 __builtin_return_address(0), (void *)ulBreak, strSuffix);
      }
      return;
    }
    // registry cross-check: a block allocated inside the load
    // window must still carry the size field malloc wrote for it.
    // SAM3DS B21 (patch 28): the whole cross-check runs under the
    // registry try-lock (the RAII guard covers this block's
    // returns); a contended free skips the cross-check and is
    // judged by the header + neighbour checks alone.
    if( sam3ds_bRegActive) {
      Sam3DSRegGuard sam3ds_regGuard;
      if( sam3ds_regGuard.Held()) {
      INDEX iSlot = Sam3DSRegLookup( (ULONG)memory);
      if( iSlot >= 0) {
        if( sam3ds_regField[iSlot] != (ulSizeField & ~1UL)) {
          sam3ds_ctRegMismatch++;
          ctB16FreeGuardSkipped++;
          ctB16SkipRegsize++;   // patch 22: v5 per-class counter (uncapped)
          if( sam3ds_ctRegMismatchLogged<32) {
            sam3ds_ctRegMismatchLogged++;
            char strSuffix[224];
            Sam3DSGuardSuffix( memory, strSuffix, sizeof(strSuffix));
            CPrintF( "SAM3DS B21 REGSIZE mem=%p regfield=0x%08x nowfield=0x%08x alloccaller=%p freecaller=%p %s -- free skipped\n",
                     memory, (unsigned)sam3ds_regField[iSlot],
                     (unsigned)ulSizeField,
                     (void *)sam3ds_regCaller[iSlot],
                     __builtin_return_address(0), strSuffix);
          }
          // SAM3DS B19 WIN 2: reuse the slot this lookup found.
          Sam3DSRegRemoveSlot( iSlot);
          return;
        }
        sam3ds_ctRegHit++;
        // SAM3DS B19 WIN 2: reuse the slot this lookup found.
        Sam3DSRegRemoveSlot( iSlot);
      } else {
        sam3ds_ctRegMiss++;
        ctB16CtRegmiss++;   // patch 22: v5 per-class counter (uncapped)
        if( sam3ds_ctRegMissLogged<8) {
          sam3ds_ctRegMissLogged++;
          char strSuffix[224];
          Sam3DSGuardSuffix( memory, strSuffix, sizeof(strSuffix));
          CPrintF( "SAM3DS B21 REGMISS mem=%p caller=%p %s (pre-window block; header checks only)\n",
                   memory, __builtin_return_address(0), strSuffix);
        }
      }
      } // SAM3DS B21: registry try-lock scope
    }
    // SAM3DS (patch 21, Build 15): FREEGUARD v4 neighbour sanity --
    // the freed block's own header passed v3 and the registry, but
    // dump 29 proved the insanity can live in the NEXT chunk, whose
    // fd/bk _free_r unlinks during forward consolidation. If the
    // neighbour fails Sam3DSNeighbourInsane(), skip the free (the
    // skip is counted with the other guard skips; a skipped bad
    // free on the string path is healed by the read itself, which
    // writes the new buffer pointer into the field).
    {
      ULONG ulNext = 0, ulFd = 0, ulBk = 0;
      if( Sam3DSNeighbourInsane( memory, ulSizeField, ulBreak,
                                 ulNext, ulFd, ulBk)) {
        ctB16FreeGuardSkipped++;
        ctB16SkipNeighbour++;   // patch 22: v5 per-class counter (uncapped)
        if( ctB16NeighbourLogged<64) {
          ctB16NeighbourLogged++;
          char strSuffix[224];
          Sam3DSGuardSuffix( memory, strSuffix, sizeof(strSuffix));
          CPrintF( "SAM3DS B21 FREEGUARD NEIGHBOUR mem=%p next=%p fd=0x%08x bk=0x%08x %s -- free skipped\n",
                   memory, (void *)ulNext, (unsigned)ulFd,
                   (unsigned)ulBk, strSuffix);
        }
        return;
      }
    }
    // a tagged texture buffer freed for real: drop its TEXHIT tag
    Sam3DSTexUntag( memory);
  }
  free( (char *)memory);
}

void ResizeMemory( void **ppv, SLONG slSize )
{
#ifdef PLATFORM_3DS
  // SAM3DS B50: a pool block moves to a new block (pool or malloc)
  if( *ppv!=NULL && Sam3DSPoolOwns( *ppv)) {
    void *pvNew = AllocMemory( slSize);
    SLONG slCopy = (SLONG)Sam3DSPoolBlockSize( *ppv);
    if( slCopy > slSize) slCopy = slSize;
    if( slCopy > 0) memcpy( pvNew, *ppv, slCopy);
    FreeMemory( *ppv);
    *ppv = pvNew;
    return;
  }
#endif
  if (_bCheckAllAllocations) {
    _CrtCheckMemory();
  }
  // SAM3DS (patch 20, Build 14): realloc() trusts the old block's
  // header exactly like free() does, and GrowMemory/ResizeMemory is
  // reachable on CTString buffers (operator+=, InsertChar) and the
  // stream buffer during the state read (Lane A-verify, Build 14).
  // While the load window is open, never hand realloc() a block
  // whose header is insane or whose registered size field changed:
  // allocate a fresh buffer, copy the registered payload, leak the
  // poisoned block. For an unregistered insane block the true
  // payload length is unknowable; copying slSize bytes stays inside
  // the mapped heap in practice and is strictly safer than
  // realloc()'s certain walk of the same header.
  if( sam3ds_bRegActive && *ppv != NULL) {
    // SAM3DS B21 (patch 28): registry try-lock for the whole
    // block (covers the lookup, the field reads and the WIN-2
    // slot removal, including on the bypass return). Contended:
    // iSlot stays -1 and the header/neighbour checks judge alone.
    Sam3DSRegGuard sam3ds_regGuard;
    ULONG ulSizeField = 0, ulPrevSize = 0, ulBreak = 0;
    BOOL bInsane = Sam3DSHeaderInsane( *ppv, ulSizeField, ulPrevSize, ulBreak);
    INDEX iSlot = sam3ds_regGuard.Held() ? Sam3DSRegLookup( (ULONG)*ppv) : -1;
    BOOL bMismatch = (iSlot >= 0)
                  && (sam3ds_regField[iSlot] != (ulSizeField & ~1UL));
    // SAM3DS (patch 21, Build 15): realloc() consolidates exactly
    // like free(), so the v4 neighbour check applies here too --
    // a sane own header with an insane next chunk (dump 29's
    // shape) must never reach realloc() either.
    ULONG ulNbNext = 0, ulNbFd = 0, ulNbBk = 0;
    BOOL bNeighbour = !bInsane
      && Sam3DSNeighbourInsane( *ppv, ulSizeField, ulBreak,
                                ulNbNext, ulNbFd, ulNbBk);
    if( bNeighbour) ctB16SkipNeighbour++;   // patch 22: v5 counter (uncapped)
    if( bNeighbour && ctB16NeighbourLogged<64) {
      ctB16NeighbourLogged++;
      char strSuffix[224];
      Sam3DSGuardSuffix( *ppv, strSuffix, sizeof(strSuffix));
      CPrintF( "SAM3DS B21 FREEGUARD NEIGHBOUR mem=%p next=%p fd=0x%08x bk=0x%08x %s -- realloc bypassed\n",
               *ppv, (void *)ulNbNext, (unsigned)ulNbFd,
               (unsigned)ulNbBk, strSuffix);
    }
    if( bInsane || bMismatch || bNeighbour) {
      void *pvNew = AllocMemory( slSize);
      SLONG slCopy = slSize;
      if( iSlot >= 0 && (SLONG)sam3ds_regReq[iSlot] < slCopy) {
        slCopy = (SLONG)sam3ds_regReq[iSlot];
      }
      if( slCopy > 0) memcpy( pvNew, *ppv, slCopy);
      sam3ds_ctRegrowSaved++;
      if( sam3ds_ctRegrowLogged < 16) {
        sam3ds_ctRegrowLogged++;
        CPrintF( "SAM3DS B21 REGROW old=%p sizefield=0x%08x regfield=0x%08x newsize=%d copied=%d caller=%p -- realloc bypassed, old block leaked\n",
                 *ppv, (unsigned)ulSizeField,
                 (unsigned)(iSlot >= 0 ? sam3ds_regField[iSlot] : 0),
                 (int)slSize, (int)slCopy, __builtin_return_address(0));
      }
      // SAM3DS B19 WIN 2: reuse the slot the lookup above found.
      if( iSlot >= 0) Sam3DSRegRemoveSlot( iSlot);
      *ppv = pvNew;
      return;
    }
  }
  void *pvOld = *ppv;
  void *pv = realloc(*ppv, slSize);
  // memory handler asures no null results here?!
  if (pv==NULL) {
    _CrtCheckMemory();
#ifdef PLATFORM_3DS
    Sam3DSAllocStop("ResizeMemory", slSize, __builtin_return_address(0));
#else
    FatalError(TRANS("Not enough memory (%d bytes needed)!"), slSize);
#endif
  }
  *ppv = pv;
  if( sam3ds_bRegActive) {
    // SAM3DS B21 (patch 28): try-lock; contended leaves the old
    // entry stale rather than racing the remove+insert pair.
    Sam3DSRegGuard sam3ds_regGuard;
    if( sam3ds_regGuard.Held()) {
      if( pvOld != NULL) Sam3DSRegRemove( (ULONG)pvOld);
      Sam3DSRegInsert( (ULONG)pv, ((const ULONG *)pv)[-1] & ~1UL,
                       (ULONG)slSize, (ULONG)__builtin_return_address(0));
    }
  }
  // SAM3DS (patch 21): if the resized block was a tagged texture
  // buffer, move its TEXHIT tag to the new address (realloc may
  // have moved it; Sam3DSTexTag refreshes in place when it didn't).
  if( pvOld != NULL && pv != NULL) {
    // SAM3DS B21 (patch 28): the scan reads the TEX table
    // directly; try-lock it (the Untag/Tag calls inside re-take
    // the recursive lock). Contended: the tag move is skipped.
    Sam3DSRegGuard sam3ds_regGuard;
    if( sam3ds_regGuard.Held())
    for( INDEX i=0; i<SAM3DS_TEX_N; i++) {
      if( sam3ds_texBase[i] == (ULONG)pvOld) {
        char strLabel[SAM3DS_TEX_LABEL];
        strncpy( strLabel, sam3ds_texLabel[i], SAM3DS_TEX_LABEL-1);
        strLabel[SAM3DS_TEX_LABEL-1] = 0;
        Sam3DSTexUntag( pvOld);
        Sam3DSTexTag( pv, slSize, strLabel);
        break;
      }
    }
  }
}

void GrowMemory( void **ppv, SLONG newSize )
{
  ResizeMemory(ppv, newSize);
}

void ShrinkMemory( void **ppv, SLONG newSize )
{
  ResizeMemory(ppv, newSize);
}


/*
 * Allocate a copy of a string. - fatal error if not enough memory.
 */
char *StringDuplicate(const char *strOriginal) {
  // get the size
  SLONG slSize = strlen(strOriginal)+1;
  // allocate that much memory
  char *strCopy = (char *)AllocMemory(slSize);
  // copy it there
  memcpy(strCopy, strOriginal, slSize);
  // result is the pointer to the copied string
  return strCopy;
}



// return position where we encounter zero byte or iBytes
INDEX FindZero( UBYTE *pubMemory, INDEX iBytes)
{
  for( INDEX i=0; i<iBytes; i++) if( pubMemory[i]==0) return i;
  return iBytes;
}
