/* SAM3DS Build 21 -- core-parallel dictionary preload (patch 28).
 * Build 22 (patch 29) rework: see the header note in
 * ParallelPreload.cpp. The deferred-upload list is no longer an
 * owning stock container, affinity is proven by raw svcCreateThread
 * probes, and the driver declines (returns FALSE) whenever no
 * worker core is proven -- the caller then runs the verbatim
 * pre-B21 serial body.
 *
 * The B19 LOADTIMER ladder (see phase2/hardware-utilization-audit.md)
 * showed the two CTStream::DictionaryPreload_t passes dominating the
 * level load (~73 s brush-dictionary + ~66 s state-dictionary on
 * hardware) while only ~5.5 s of the whole load is GPU upload: the
 * rest is CPU-side per-file work (inflate, parse, mip generation,
 * colour adjustment) that ran entirely on core 0. This module fans
 * that per-file work out to worker threads on cores 1 and 2.
 *
 * Design constraints (all derived from reading the serial code):
 *  - Stock Obtain_t registers a new object in the stock name table
 *    BEFORE Load_t runs, so nested obtains can find in-flight
 *    objects. The parallel driver reproduces that ordering exactly:
 *    phase 1 (main thread) find-or-creates every dictionary entry;
 *    phase 2 loads them in parallel; a nested Obtain_t that finds a
 *    registered-but-unloaded object claims and loads it itself, or
 *    waits for its loader (Sam3DSParEnsureLoaded).
 *  - GPU uploads (CTextureData::SetAsCurrent) are citro3d command
 *    submission and stay on the main thread. While the window is
 *    open, CTextureData::Read_t records would-be uploads into the
 *    current item's deferred list instead; the main thread performs
 *    them in dictionary order as items complete, so the upload
 *    order -- and therefore every observable GPU-side effect -- is
 *    identical to the serial build.
 *  - Everything the fan-out touches that was written for one thread
 *    gets a narrow lock (see ParallelPreload.cpp and the patched
 *    Stock.cpp / Unzip.cpp / Stream.cpp / Memory.cpp sites). The
 *    FREEGUARD registry in Memory.cpp uses try-lock semantics only:
 *    under contention a single registry op degrades to the
 *    header-only checks, so no thread ever blocks inside the
 *    allocator path (deadlock freedom by construction).
 *  - Affinity is verified, never assumed: the granted processor
 *    mask is read back with svcGetProcessAffinityMask and every
 *    threadCreate result is logged (PARLOAD lines). A core that is
 *    not granted, or whose create fails, is skipped loudly -- the
 *    main thread then simply does that share of the work itself.
 *
 * The whole module is PLATFORM_3DS-only; on any other platform the
 * header is empty and DictionaryPreload_t runs its serial body.
 */
#ifndef SE_INCL_PARALLELPRELOAD_H
#define SE_INCL_PARALLELPRELOAD_H

#ifdef PLATFORM_3DS

#include <Engine/Base/FileName.h>
#include <Engine/Templates/DynamicArray.h>

class CSerial;
class CTextureData;

/* Is a parallel preload window open right now? (cheap atomic read;
 * consulted on the Obtain_t find-hit path only while loading) */
BOOL Sam3DSParActive(void);

/* Are texture uploads being deferred into per-item lists?
 * Consulted by CTextureData::Read_t at its upload tail. */
BOOL Sam3DSParDeferUploads(void);

/* Record a texture whose upload was deferred. Called from
 * CTextureData::Read_t on whichever thread is loading the item that
 * (transitively) produced the texture. Falls back to uploading
 * immediately if the calling thread has no current item. */
void Sam3DSParRecordDeferred(CTextureData *ptd);

/* Outcomes of Sam3DSParEnsureLoaded. */
#define SAM3DS_ENSURE_SETTLED 0  /* loaded (or never tracked): proceed */
#define SAM3DS_ENSURE_GONE    1  /* object was removed: look again */
#define SAM3DS_ENSURE_CYCLE   2  /* in flight on a thread in this
                                  * thread's own wait chain: the
                                  * serial engine returns the
                                  * in-flight object here, so do we */

/* TRUE while pser still needs its load: a pending or in-flight
 * preload item, or an object mid-create in another Obtain_t.
 * Cheap; safe to call under the stock lock. */
BOOL Sam3DSParNeedsLoad(CSerial *pser);

/* If pser is a dictionary object that is registered but not yet
 * loaded (or is mid-load on another thread), bring it to loaded
 * state: claim and load it on this thread, or wait for its loader.
 * Throws char* with the stored preload error if its load failed --
 * the same exception the serial Obtain_t would have produced.
 * MUST be called without the stock lock held (it may wait). */
INDEX Sam3DSParEnsureLoaded(CSerial *pser); // throw char *

/* SAM3DS B36 (patch 43, L2): the ensure's thread-local detail
 * channel -- how the LAST Sam3DSParEnsureLoaded on this thread
 * resolved (0 settled / 1 claim / 2 wait / 3 cycle / 4 gone)
 * and the ticks this thread spent asleep inside its waits.
 * Measure-only; see ParallelPreload.cpp. */
INDEX Sam3DSParEnsureLastDetail(unsigned long long *pullWaitTicks);

/* Note that an Obtain_t create-path load is starting/finishing for
 * pser, so a concurrent Obtain_t of the same file can wait for it
 * via Sam3DSParEnsureLoaded instead of double-creating. */
void Sam3DSParNoteCreateBegin(CSerial *pser);
void Sam3DSParNoteCreateEnd(CSerial *pser);

/* The one global stock lock (recursive). Stock.cpp's Obtain_t /
 * Release / FreeUnused and this module's driver share it. It is
 * never held across a Load_t or across Sam3DSParEnsureLoaded. */
void Sam3DSStockLock(void);
void Sam3DSStockUnlock(void);

/* Affinity by raw probe (Build 22, Jak B26 method): attempts a
 * real svcCreateThread on cores 1 and 2, once per process, and
 * logs each Result. The affinity-mask readback is logged for the
 * record only and is NEVER interpreted (Build 21's probe read the
 * mask buffer as per-core booleans and created zero workers on
 * hardware whose mask likely granted core 1). */
INDEX Sam3DSParGrantedWorkers(void);   /* proven cores in {1,2}: 0..2 */
BOOL Sam3DSParCoreGranted(INDEX iCore);

/* Millisecond clock shared by the PARLOAD lines and the audio
 * lifecycle bracket (SoundLibrary.cpp AUDIOLIFE lines), so one log
 * orders audio create/destroy against the preload window. */
SLONG Sam3DSParNowMs(void);

/* The driver. Runs the parallel preload over the stream's
 * dictionary array, with exactly the serial loop's observable
 * behaviour (fnm_pserPreloaded results, "Cannot preload" lines,
 * progress-hook fractions). Returns TRUE only when it handled the
 * dictionary with at least one proven worker core. Returns FALSE
 * -- before any stock state is touched -- when the dictionary is
 * empty, when no worker core is proven, or when every worker
 * creation fails; the caller then runs the verbatim pre-B21 serial
 * body, so a workers=0 run IS the serial load, by construction. */
BOOL Sam3DSParPreload_t(CDynamicArray<CTFileName> &afnmDictionary);

#endif // PLATFORM_3DS
#endif // SE_INCL_PARALLELPRELOAD_H
