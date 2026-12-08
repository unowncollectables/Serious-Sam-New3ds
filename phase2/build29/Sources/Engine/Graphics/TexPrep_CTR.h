/* SAM3DS Build 29 (patch 36): gameplay texture-prep offload.
 * See phase2/patches/36-build29.md for the priced design.
 *
 * A persistent worker thread (core 2, core 1 fallback) prepares
 * the swizzled staging buffers for static textures whose upload
 * is deferred to first bind, using the upload path's own
 * conversion code, so a first bind in the walk can consume
 * byte-identical prepared bytes instead of computing them
 * inline. All entry points are PLATFORM_3DS-only and safe to
 * call when the worker does not exist (enqueue is bookkeeping;
 * start/stop are no-ops when already in the requested state).
 */
#ifndef SE_INCL_TEXPREP_CTR_H
#define SE_INCL_TEXPREP_CTR_H

#ifdef PLATFORM_3DS

/* Record a not-yet-resident texture for speculative preparation.
 * Called from CTextureData::Read_t's tail (main thread, any
 * context) for single-frame static non-effect textures only.
 * pulFrames is the frame base (level 0 + full mip chain,
 * slChainBytes = td_slFrameSize); bSingle is the single-mipmap
 * flag SetAsCurrent will compute for this texture. Cheap: no
 * bytes are copied here. Duplicates (same source pointer) are
 * ignored. */
void Sam3DSTexPrepEnqueue(ULONG *pulFrames, PIX pixW, PIX pixH,
                          SLONG slChainBytes, BOOL bSingle);

/* Spawn the gameplay worker (called at the game-on mark in
 * WorldIO). No-op if already running or if no worker core is
 * proven -- gameplay then runs exactly as Build 28. */
void Sam3DSTexPrepStart(void);

/* Quiesce and join the gameplay worker and drop every queued /
 * prepared item (called at Sam3DSParPreload_t entry, before any
 * load window creates its own workers: the gameplay worker never
 * holds core 2 against a load window). No-op if not running. */
void Sam3DSTexPrepStop(void);

/* Receipt counters for the PREP heartbeat line (Gfx_CTR.cpp). */
void Sam3DSTexPrepStats(INDEX *piCore, INDEX *piPrepared,
                        INDEX *piBytes, INDEX *piHits,
                        INDEX *piInline, INDEX *piQueued,
                        INDEX *piDiscarded, INDEX *piActive);

#endif // PLATFORM_3DS
#endif // SE_INCL_TEXPREP_CTR_H
