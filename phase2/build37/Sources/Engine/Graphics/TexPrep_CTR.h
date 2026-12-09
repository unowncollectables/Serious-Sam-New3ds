/* SAM3DS Build 29 (patch 36): gameplay texture-prep offload.
 * See phase2/patches/36-build29.md for the priced design.
 * SAM3DS Build 30 (patch 37): the enqueue set is widened -- see
 * phase2/patches/37-build30.md. B29 enqueued only the textures
 * whose .tex file flags already carried TEX_STATIC at Read_t;
 * hardware showed that set (11 textures) never intersects the
 * opening phase's first-bind population (38 first binds, 0
 * hits). B30 enqueues every not-yet-uploaded texture with
 * resident frames (the TEX_STATIC test is dropped), prunes an
 * item when its texture uploads inline anyway, and splits the
 * hit counter by phase (opening vs free play).
 *
 * A persistent worker thread (core 2, core 1 fallback) prepares
 * the swizzled staging buffers for textures whose upload is
 * deferred to first bind, using the upload path's own
 * conversion code, so a first bind in the walk can consume
 * byte-identical prepared bytes instead of computing them
 * inline. All entry points are PLATFORM_3DS-only and safe to
 * call when the worker does not exist (enqueue is bookkeeping;
 * start/stop are no-ops when already in the requested state).
 *
 * SAM3DS Build 34 (patch 41): THE LANE IS CLOSED. Four straight
 * hardware runs (B29/B31/B32/B33) prepared 162-164 textures and
 * scored hits=0 every time, against the same deterministic 38
 * inline binds; the B30 predicate is already the maximal
 * preparable set (non-effect, frames resident, not yet
 * uploaded), the inline population is mostly structurally
 * unpreparable (generated/probe/shadow/fog uploads whose pixels
 * do not exist before bind time), and the only hits ever seen
 * (9, in the B30 Azahar gate) live in post-chain free play,
 * a phase no hardware session has reached because every run
 * parked inside the cinematic first. The lane's total priced
 * upside was 0.34% of the walk (patch 36 section 1.2). The
 * full evidence and the decision record: patch 41 section 5.
 * SAM3DS_TEXPREP=0 (the default below) compiles the worker,
 * the item table and the claim path OUT and leaves the entry
 * points as no-op stubs, so core 2 belongs to the witness
 * sampler + shot thread alone. Re-open by building with
 * -DSAM3DS_TEXPREP=1 -- the machinery below the gate is
 * patches 36/37 unchanged; if the flood is ever fixed and
 * free play becomes routine, the gate evidence predicts the
 * lane's revival value at ~9 hits per session.
 */
#ifndef SE_INCL_TEXPREP_CTR_H
#define SE_INCL_TEXPREP_CTR_H

#ifndef SAM3DS_TEXPREP
  #define SAM3DS_TEXPREP 0
#endif

#ifdef PLATFORM_3DS

/* Record a not-yet-uploaded texture for speculative preparation.
 * Called from CTextureData::Read_t's tail and from
 * CTextureData::Force (B30: any context, any frame count --
 * for multi-frame textures slChainBytes is ONE frame's chain
 * and only frame 0's upload can ever claim the item, since the
 * claim key is the exact source pointer). pulFrames is the
 * frame base (level 0 + full mip chain, slChainBytes =
 * td_slFrameSize); bSingle is the single-mipmap flag
 * SetAsCurrent will compute for this texture. Cheap: no bytes
 * are copied here. Duplicates (same source pointer) are
 * ignored. */
void Sam3DSTexPrepEnqueue(ULONG *pulFrames, PIX pixW, PIX pixH,
                          SLONG slChainBytes, BOOL bSingle);

/* B30: drop a queued (state 1) or ready (state 3) item for this
 * source pointer -- called from CTextureData::SetAsCurrent once
 * the texture has actually been uploaded, so an inline upload
 * (e.g. the PARLOAD deferred-consume path) prunes its own prep
 * item instead of letting the worker prepare bytes nobody will
 * claim. An item the worker is building (state 2) is left
 * alone: it publishes as ready and is reclaimed by a later
 * cancel or by Sam3DSTexPrepStop. The pointer is used as a key
 * only, never dereferenced. */
void Sam3DSTexPrepCancel(ULONG *pulFrames);

/* Spawn the gameplay worker (called at the game-on mark in
 * WorldIO). No-op if already running or if no worker core is
 * proven -- gameplay then runs exactly as Build 28. */
void Sam3DSTexPrepStart(void);

/* Quiesce and join the gameplay worker and drop every queued /
 * prepared item (called at Sam3DSParPreload_t entry, before any
 * load window creates its own workers: the gameplay worker never
 * holds core 2 against a load window). No-op if not running. */
void Sam3DSTexPrepStop(void);

/* Receipt counters for the PREP heartbeat line (Gfx_CTR.cpp).
 * B30 adds: cumulative enqueues, cancellations, and the hit
 * split by phase (opening = the intro/first-view phase, from
 * worker start until the PAA chain completes or 600 s elapse;
 * free = free play after that). */
void Sam3DSTexPrepStats(INDEX *piCore, INDEX *piPrepared,
                        INDEX *piBytes, INDEX *piHits,
                        INDEX *piInline, INDEX *piQueued,
                        INDEX *piDiscarded, INDEX *piActive,
                        INDEX *piEnqueued, INDEX *piCancelled,
                        INDEX *piHitsOpening, INDEX *piHitsFree);

/* SAM3DS B37 (patch 44): backend-allocation receipt for the
 * frame-free guard in CTextureData::SetAsCurrent (Texture.cpp).
 * TRUE only when the CTR registry holds this texture name AND
 * its citro3d texture is allocated -- i.e. an upload actually
 * landed in the backend. When the engine's current API has no
 * CTR backend behind it (GAT_NONE, the B36 M3 case), the wrapper
 * is never entered, every name reads unallocated, and the
 * engine keeps the texture's frames instead of freeing its
 * only copy of the pixels. Defined in Gfx_wrapper_CTR.cpp. */
BOOL Sam3DSBackendTextureAllocated(ULONG ulTexObject);

#endif // PLATFORM_3DS
#endif // SE_INCL_TEXPREP_CTR_H
