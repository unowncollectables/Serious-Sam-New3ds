/* Witness_CTR.h -- Serious Sam New 3DS, Build 31 (patch 38): the
 * flood witness logger (class 78). Design: phase2/flood-reproduction3.md
 * section 5 (the witness spec) + phase2/patches/38-build31.md.
 *
 * WHY THIS EXISTS: seven flooded hardware runs (B23-B29) never
 * narrated the terminal park. WDSTALL (B28) is polled BY the parked
 * thread, on a 2 s threshold, through the same buffered console log
 * whose tail the lock eats -- B29's flushed tail ends 0.2 s into the
 * stall. The witness inverts every one of those properties:
 *
 *   1. A lock-free snapshot CELL in ordinary memory. Engine code only
 *      stamps it: plain volatile stores + a sequence bump, no locks,
 *      no formatting, no I/O. Cost on the hot path is a few stores
 *      and one osGetTime() per stamp -- deliberately the same clock
 *      as the tree's other instruments, so witness times and dwells
 *      cross-reference the engine log exactly.
 *   2. A SAMPLER on its own thread (core 2, the PREP worker's core --
 *      core-2 threads provably outlive the park: B29's PREP worker
 *      drained its queue and idled through that flood) wakes every
 *      250 ms, reads the cell, and does ALL the formatting itself.
 *   3. TWO output channels, same sequence numbers:
 *      - PRIMARY: live UDP stream off the console (Nate's steer:
 *        "im sure there is a better way to get a log then a simple
 *        .txt"). The instant the engine parks, the last records are
 *        already on the PC -- there is no tail to lose. Target from
 *        sdmc:/sam3ds/witness.cfg (ip= / port=); default subnet
 *        broadcast, port 39731. Fire-and-forget, non-blocking; a
 *        failed send never stalls the sampler or the game.
 *      - FALLBACK / record of truth: a private FILE* with an fflush
 *        per line, build31-witness.log beside the engine log.
 *
 * GATING (dev instrumentation): SAM3DS_WITNESS compiles the witness
 * in; SAM3DS_WITNESS_NET additionally compiles the socket channel
 * (the port's first socInit -- registry class 47; logging only).
 * Both default ON for this dev build; a release build strips the
 * witness with -DSAM3DS_WITNESS=0, which compiles out the cell,
 * the sampler and the socket code, leaving only the three empty
 * entry points below (so every call site -- including the ones
 * reached through local extern declarations, the port's house
 * pattern -- still links, at the cost of an empty call).
 */
#ifndef SE_INCL_WITNESS_CTR_H
#define SE_INCL_WITNESS_CTR_H

#ifndef SAM3DS_WITNESS
  #define SAM3DS_WITNESS 1
#endif
#ifndef SAM3DS_WITNESS_NET
  #define SAM3DS_WITNESS_NET 1
#endif

#ifdef PLATFORM_3DS

/* Waypoint ids stamped into the cell. Two layers:
 *   engine frame loop (SeriousSam.cpp DoGame): the frame's own
 *     skeleton -- FRAME_BEGIN -> RENDER_START -> RENDER_END ->
 *     SWAP_CALL -> SWAP_RET. In the flood the loop never gets from
 *     RENDER_START back to SWAP_CALL; the sampler's engdwell field
 *     is the age of the newest of these stamps.
 *   submission choke points (the CTR backend): BEGINFRAME, SUBMIT
 *     (per engine draw), UPLOAD (per texture level submit), REWIND,
 *     FENCE_IN / FENCE_OUT (the ring fence's bounded wait), ENDFRAME.
 *     In the flood these keep stamping while the engine layer is
 *     frozen -- the contrast between the two layers' stamps IS the
 *     discrimination flood-reproduction3.md section 5.4 asks for. */
#define SAM3DS_WP_FRAME_BEGIN  1
#define SAM3DS_WP_RENDER_START 2
#define SAM3DS_WP_RENDER_END   3
#define SAM3DS_WP_SWAP_CALL    4
#define SAM3DS_WP_SWAP_RET     5
#define SAM3DS_WP_BEGINFRAME   6
#define SAM3DS_WP_SUBMIT       7
#define SAM3DS_WP_UPLOAD       8
#define SAM3DS_WP_REWIND       9
#define SAM3DS_WP_FENCE_IN     10
#define SAM3DS_WP_FENCE_OUT    11
#define SAM3DS_WP_ENDFRAME     12

/* Stamp the cell (defined in Gfx_CTR.cpp). Plain stores only --
 * safe at every call site named above, including inside the ring
 * fence and the draw path. With SAM3DS_WITNESS=0 the definition is
 * an empty function (see the gating note at the top). */
void Sam3DSWitnessStamp( INDEX iWaypoint);
/* Start/stop the sampler thread (defined in Gfx_CTR.cpp; called
 * from InitDriver_CTR / EndDriver_CTR). Init is idempotent. */
void Sam3DSWitnessInit(void);
void Sam3DSWitnessShutdown(void);

#endif // PLATFORM_3DS

#endif // SE_INCL_WITNESS_CTR_H
