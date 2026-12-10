/* Witness_CTR.h -- Serious Sam New 3DS, Build 31 (patch 38): the
 * flood witness logger (class 78). Design: phase2/flood-reproduction3.md
 * section 5 (the witness spec) + phase2/patches/38-build31.md.
 *
 * B33 (patch 40) adds: the independent heartbeat (the sampler reads
 * raw engine memory -- backend counters + CTR_gLoadCounts -- every
 * sample, bypassing the stamp path, and emits it on the new W31LIVE
 * line with an in-band live= discriminator: FLOW / LOAD / MOVE /
 * STILL, mapping to the app's WORKING / LOADING / WITNESS STALE /
 * ENGINE FROZEN); the load-coverage stamps (waypoint 22 in
 * LoadingHook_t, W31LOAD brackets at CGame::NewGame/LoadGame/
 * JoinGame and at the LOADTIMER/LOADSTATE phase boundaries); the
 * per-occupant housekeeping stamps 17-21 inside the indicted
 * PUMP_DONE -> INPUT_DONE stretch; and the screenshot sender's
 * frame economics (one full-res park frame per park EPISODE, paced
 * chunk bursts, req/sent/dropped counters in W31SHOTSTAT). Why:
 * phase2/hardware-verdict-build32.md + phase2/flood-pump-research.md
 * section 6. Instruments only -- no flood fix, per the freeze.
 *
 * B34 (patch 41) adds: THE FIX for the conviction B33 landed
 * (the terminal park stopped at HK_MENUGATE, inside
 * TouchKB_Frame's SYNCDRAW frame-open -- registry class 80):
 * the bottom-UI frame-open is now bounded, and the W31 line
 * gains fbtimo=/fbmaxwait= so a run shows whether the wait
 * still starves and what the fix did about it. Auto-discovery:
 * W31DISC lines bracket adoption/revert of the app's W2BEACON
 * source as the unicast target (disc= on every W31;
 * witness.cfg is an optional override only -- the normal path
 * needs no config). The PAA chain signal: chain=/paa= on
 * W31LIVE, and a chain advance counts as heartbeat movement.
 * No new waypoints -- 1-22 stand as B33 left them.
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
 *        the ACTIVE flavour's witness.cfg -- sdmc:/sam3ds/witness.cfg
 *        for TFE, sdmc:/sam3ds-tse/witness.cfg for TSE (the path
 *        follows the mounted data root; B34 fixed the code, this
 *        comment is the T1 regression watch's other half);
 *        (ip= / port=); default subnet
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
 *
 * B32 (patch 39) adds: the four caller-segment waypoints (13-16,
 * below) and Sam3DSWitnessPrintf, the locked external emit. The
 * wire format is UNCHANGED: line kinds stay W31/W31HEAD/W31RING/
 * W31NET/W31END (they are protocol tokens, keyed on literally by
 * every receiver; the build's identity rides the SAM/<n> tag and
 * the W31HEAD build= field), so no receiver changes.
 *
 * B32 also adds the protocol-v2 SCREENSHOT SENDER
 * (witness-protocol.md section 6: W2SHOT header + W2CHUNK
 * packets), gated by SAM3DS_WITNESS_SHOT (default: follows
 * SAM3DS_WITNESS_NET -- chunks only exist on the socket channel).
 * A dedicated shot thread (never the game thread, never the
 * sampler itself, so a wedged GPU copy can cost the pictures but
 * never the lines) display-transfers the top-left render target
 * to a linear staging buffer, remaps it to landscape RGB565,
 * and chunks it out: half-res 200x120 every ~5 s while frames
 * flow, one full-res 400x240 per park episode. The W2SHOT header
 * is an ordinary witness line (filed in both channels); the
 * binary chunks go ONLY to the socket and never touch the line
 * counters, so the receivers' loss accounting stays exact.
 */
#ifndef SE_INCL_WITNESS_CTR_H
#define SE_INCL_WITNESS_CTR_H

#ifndef SAM3DS_WITNESS
  #define SAM3DS_WITNESS 1
#endif
#ifndef SAM3DS_WITNESS_NET
  #define SAM3DS_WITNESS_NET 1
#endif
#ifndef SAM3DS_WITNESS_SHOT
  #define SAM3DS_WITNESS_SHOT SAM3DS_WITNESS_NET
#endif
/* SAM3DS B35 (patch 42): the protocol-v3 VIDEO sender (W2VID /
 * W2VCHUNK, LIVE-VIEW-DESIGN.md section 5 + witness-protocol.md
 * section 7). A sub-gate of the screenshot sender: it reuses the
 * shot thread, the shot staging buffer and the one bound socket,
 * and adds exactly two 48,000-byte linear buffers (the ACKed delta
 * base + the last-sent picture). Default: follows the shot gate. */
#ifndef SAM3DS_WITNESS_VIDEO
  #define SAM3DS_WITNESS_VIDEO SAM3DS_WITNESS_SHOT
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
 *     discrimination flood-reproduction3.md section 5.4 asks for.
 *
 * SAM3DS B32 (patch 39): the CALLER segment (SeriousSam.cpp
 * SubMain) -- the main loop's between-frames work, SWAP_RET ->
 * FRAME_BEGIN. Build 31's hardware verdict (section 7) put the
 * terminal park in this segment (DoGame never re-entered) and
 * acquitted everything inside the frame; these four stamps split
 * the segment's occupants so the next park names its occupant:
 *   LOOP_HEAD  -- immediately after DoGame() returns (the span
 *     [SWAP_RET -> LOOP_HEAD] is DoGame's own post-swap tail).
 *   PACING     -- immediately after LimitFrameRate() returns
 *     ([LOOP_HEAD -> PACING] is the frame pacer alone).
 *   PUMP_DONE  -- immediately after the PeekMessage drain
 *     ([PACING -> PUMP_DONE] is the loop condition + the pump).
 *   INPUT_DONE -- after the post-pump housekeeping (cursor /
 *     computer mouse, addon exec, UpdateInputEnabledState,
 *     UpdatePauseState, the per-frame StartMenus gate,
 *     TouchKB_Frame, the gm_bMenuOn store), immediately before
 *     the DoGame() call ([INPUT_DONE -> FRAME_BEGIN] is DoGame's
 *     prologue). The caller stamps count as ENGINE layer for the
 *     sampler's engwp/engdwell: they are main-loop stamps, and a
 *     park inside the segment must narrate the occupant's name,
 *     not a stale SWAP_RET. */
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
#define SAM3DS_WP_LOOP_HEAD    13
#define SAM3DS_WP_PACING       14
#define SAM3DS_WP_PUMP_DONE    15
#define SAM3DS_WP_INPUT_DONE   16
/* SAM3DS B33 (patch 40): the post-pump HOUSEKEEPING stretch
 * (PUMP_DONE -> INPUT_DONE), one stamp per occupant, in
 * SeriousSam.cpp SubMain order. Build 32's hardware run parked
 * terminally with last stamp PUMP_DONE (verdict-build32 section
 * 2, episode 4): the pacer and the pump are both cleared, and
 * this stretch -- the only caller-segment span with no internal
 * stamps -- is what remains. The stamps count as ENGINE layer
 * (same argument as 13-16 in Sam3DSWitnessStamp): a park inside
 * the stretch must name its occupant via engwp, not sit on a
 * stale PUMP_DONE. Convention (as everywhere in this witness):
 * the last stamp names the last occupant that COMPLETED; the
 * park sits in the span after it.
 *   HK_CURSOR    -- after the cursor block + ComputerMouseMove
 *     (the block itself runs only while the computer is on).
 *   HK_ADDON     -- after the addon-exec state machine (both
 *     branches are transition-only; state 0/3 is inert).
 *   HK_INPUTSTATE-- after UpdateInputEnabledState +
 *     UpdatePauseState (the stretch's two unconditional calls).
 *   HK_MENUGATE  -- after the per-frame StartMenus gate (inert
 *     in-game: its condition needs GM_NONE).
 *   HK_TOUCHKB   -- after TouchKB_Frame + the gm_bMenuOn store.
 *     TouchKB_Frame was the prime suspect (patch 40 section 4):
 *     via CTR_BottomUIBegin it OPENS the next citro3d frame
 *     (CTR_BeginFrame -> C3D_FrameBegin, C3D_FRAME_SYNCDRAW --
 *     an unbounded wait for GPU draw completion) on every single
 *     iteration, the stretch's only wait of any kind.
 *     CONVICTED by B33's hardware run (the terminal park's last
 *     stamp was HK_MENUGATE, no BEGINFRAME after it) and FIXED
 *     in B34 (patch 41, registry class 80): the open is now a
 *     bounded non-blocking poll (8 ms budget, skip-on-timeout)
 *     via CTR_BeginFrameForBottomUI. */
#define SAM3DS_WP_HK_CURSOR    17
#define SAM3DS_WP_HK_ADDON     18
#define SAM3DS_WP_HK_INPUTSTATE 19
#define SAM3DS_WP_HK_MENUGATE  20
#define SAM3DS_WP_HK_TOUCHKB   21
/* SAM3DS B33 (patch 40): the loading hook's render entry
 * (GameMP/LoadingHook.cpp, after its 0.2 s throttle commits to a
 * render). ANY layer on purpose -- NOT engine layer: during a
 * load the engine layer is legitimately dark (the load runs
 * synchronously inside the pump's key handler,
 * flood-pump-research.md M1), and if hook renders refreshed
 * engdwell the discriminator would lose exactly the signal the
 * W31LIVE line exists to carry. The hook stamp proves the load
 * is rendering; CTR_gLoadCounts (read raw by the sampler) proves
 * it is progressing. */
#define SAM3DS_WP_LOADING_HOOK 22
/* SAM3DS B35 (patch 42): the IN-TICK falsifier sub-stamps
 * (phase2/intick-falsifier-spec.md). Waypoints 23-30 name the
 * rooms inside one GameMainLoop tick -- the segment the B33
 * episodes froze in, which the frame skeleton (1-5) and the
 * caller segment (13-21) bracket but never subdivided. Like
 * LOADING_HOOK they are ANY layer: Sam3DSWitnessStamp records
 * them as the cell's newest stamp and in the transition ring,
 * and additionally in the dedicated TK cell fields (iTkWaypoint /
 * tmTkMs), but they must NOT touch iEngWaypoint / tmEngMs -- a
 * tick that runs long is not an engine-layer park, and letting
 * TK stamps refresh engdwell would blind the discriminator to
 * exactly the episodes this family exists to read. Deliberate
 * convention deviation (spec section 2): TK_PAA / TK_UPLOAD /
 * TK_READ stamp on ENTRY, not on completion -- they name rooms
 * a stall can be inside of; the W31TK release line carries the
 * completed profile, so no information is lost. */
#define SAM3DS_WP_TK_ENT    23
#define SAM3DS_WP_TK_EXIT   24
#define SAM3DS_WP_TK_NET    25
#define SAM3DS_WP_TK_PAA    26
#define SAM3DS_WP_TK_UPLOAD 27
#define SAM3DS_WP_TK_READ   28
#define SAM3DS_WP_TK_WORLD  29
#define SAM3DS_WP_TK_SND    30
/* SAM3DS B37 (E1 falsifier, b37-mechanism-research.md section E1):
 * the [TK_NET -> TK_WORLD] span subdivided. Waypoints 31-33 are
 * ANY layer like the rest of the TK family: they record in the
 * dedicated TK cell fields and in tkLastWp while a tick is open,
 * and must NOT touch iEngWaypoint / tmEngMs. Convention: all
 * three stamp on ENTRY (they name rooms a stall can be inside
 * of); their COMPLETED durations are accumulated by the paired
 * Span notes (Gfx_CTR.cpp) and carried on the W31TK line as
 * sstr=/sthk=/sprd=, so no information is lost by the deviation
 * (intick spec section 2's standing argument). */
#define SAM3DS_WP_TK_STREAM 31
#define SAM3DS_WP_TK_THINK  32
#define SAM3DS_WP_TK_PRED   33
/* SAM3DS B41 (patch 48): the INIT-SPAN family + the arbitration
 * bracket. B40 parked on hardware for 444.8 s inside the span
 * [TSFIX receipt -> first presented frame] with wp frozen at
 * UPLOAD: the span carried no stamps at all, and the one B40
 * functional change inside its far end (the TouchKB arbitration)
 * left zero trace -- the verdict could rank suspects but the
 * stream could not name the line (hardware-verdict-build40.md
 * section 4). Waypoints 34-39 close that hole. Layer treatment:
 * ANY layer like LOADING_HOOK -- they record in the cell + ring
 * only and never touch iEngWaypoint/tmEngMs. The init span has
 * no engine session to narrate; ARB_IN/ARB_OUT subdivide the
 * HK_MENUGATE -> HK_TOUCHKB stretch (which keeps the engine
 * layer) without disturbing it.
 *   BEGINFRAME_IN -- ENTRY of CTR_OpenFrameFlags (every begin).
 *     BEGINFRAME (6) remains the completion stamp; a park inside
 *     a begin now reads wp=BEGINFRAME_IN, not a stale UPLOAD.
 *   INIT_VIEWPORT -- SetCurrentViewport_CTR's init branch, after
 *     InitDriver_CTR returned, before the first CTR_BeginFrame.
 *   INIT_POSTMODE -- SeriousSam Init(), after StartNewMode.
 *   INIT_M3DONE   -- after the M3 pre-upload block (menu + LCD).
 *   ARB_IN/ARB_OUT -- bracketing TouchKB_Frame's SELECT
 *     arbitration block itself, every frame it runs. */
#define SAM3DS_WP_BEGINFRAME_IN 34
#define SAM3DS_WP_INIT_VIEWPORT 35
#define SAM3DS_WP_INIT_POSTMODE 36
#define SAM3DS_WP_INIT_M3DONE   37
#define SAM3DS_WP_ARB_IN        38
#define SAM3DS_WP_ARB_OUT       39

/* Stamp the cell (defined in Gfx_CTR.cpp). Plain stores only --
 * safe at every call site named above, including inside the ring
 * fence and the draw path. With SAM3DS_WITNESS=0 the definition is
 * an empty function (see the gating note at the top). */
void Sam3DSWitnessStamp( INDEX iWaypoint);
/* Emit ONE caller-formatted line on the witness's own channels
 * (defined in Gfx_CTR.cpp; SAM3DS B32, patch 39). The line is
 * prefixed with the witness tag ("SAM/<build> ") by this
 * function; the body is printf-style. Emission is serialised
 * with the sampler's own lines behind the witness lock, and the
 * bytes are identical on both channels (private file, fflush per
 * line; one UDP datagram) -- so a line emitted from engine code
 * can neither interleave with a sampler line nor die in a
 * buffered tail. First user: the B24 PAA step trace, whose
 * CPrintF channel + drain-conditional arming produced zero
 * lines in Build 31 (verdict-build31 section 7.5). Before the
 * sampler is up (channels not yet open) the line falls back to
 * CPrintF, so it is never silently dropped. With
 * SAM3DS_WITNESS=0 the definition is an empty function. */
void Sam3DSWitnessPrintf( const char *strFormat, ...);
/* SAM3DS B33 (patch 40): the load brackets. Called at entry/exit
 * of the three synchronous session starts in GameMP/Game.cpp
 * (CGame::NewGame / LoadGame / JoinGame -- all three run the
 * whole world load inside the call, inside the pump's message
 * handler). Each call emits its W31LOAD line through
 * Sam3DSWitnessPrintf AND records the bracket in sampler-visible
 * state, so the sampler's W31LIVE discriminator can say LOAD
 * from ground truth (a bracket is open) instead of inferring it.
 * strDetail is a short printable tag (world/save filename; may
 * be ""). Nesting is depth-counted. With SAM3DS_WITNESS=0 both
 * definitions are empty functions. */
void Sam3DSWitnessLoadBegin( const char *strFn, const char *strDetail);
void Sam3DSWitnessLoadEnd( const char *strFn, BOOL bOk);
/* SAM3DS B35 (patch 42): the in-tick falsifier ledger
 * (phase2/intick-falsifier-spec.md sections 3-4). The working
 * registers and the in-tick flag are witness-owned (Gfx_CTR.cpp);
 * the tick sites in SeriousSam.cpp bracket GameMainLoop with
 * TickBegin/TickEnd, and the funnels (first-use UploadTexture_CTR,
 * CTFileStream::Read_t, the think-timer dispatch, DoAutoActions)
 * accumulate through the Note* entry points. Every Note* begins
 * with the in-tick flag check: one volatile read outside the
 * window, zero timing calls, zero formatting -- the load path
 * (flag never set there) pays nothing. TickEnd folds the deltas
 * into the cell ledger, updates tkmax, clears the flag, and
 * emits the W31TK release line for any tick >= 2000 ms.
 * Sam3DSWitnessTickNoteSnd is the TK_SND one-shot: called at
 * every UpdateSounds in the game loop; it stamps waypoint 30
 * exactly once, the first time it is called after a load
 * bracket has opened and closed (i.e. with a game on).
 * With SAM3DS_WITNESS=0 every definition is an empty function. */
void Sam3DSWitnessTickBegin( INDEX iChainAtEnt);
void Sam3DSWitnessTickEnd( INDEX iChainAtExit);
BOOL Sam3DSWitnessInTick(void);
void Sam3DSWitnessTickNoteUpload( INDEX ctBytes, INDEX iMs);
void Sam3DSWitnessTickNoteRead( INDEX ctBytes, INDEX iMs);
// Count tiny, already-resident zip copies without timing each memcpy.
void Sam3DSWitnessTickNoteTinyResidentRead( INDEX ctBytes);
void Sam3DSWitnessTickNoteThink(void);
void Sam3DSWitnessTickNotePAA(void);
void Sam3DSWitnessTickNoteSnd(void);
/* SAM3DS B37 (E1): the world-span subdivision. Span Begin notes
 * stamp their waypoint (31-33) and open a span accumulator; the
 * End notes close it. Counter notes increment one register.
 * Every note begins with the in-tick flag check -- one volatile
 * read outside the window. TickNoteStreamTm is called by the
 * TK_NET / TK_WORLD stamp sites in Network.cpp with the session
 * state's ses_tmLastProcessedTick, giving TickEnd the tick's
 * internal stream-time delta (see the design doc section 5). */
void Sam3DSWitnessTickNoteStreamBegin(void);
void Sam3DSWitnessTickNoteStreamEnd(void);
void Sam3DSWitnessTickNoteThinkBegin(void);
void Sam3DSWitnessTickNoteThinkEnd(void);
void Sam3DSWitnessTickNotePredBegin(void);
void Sam3DSWitnessTickNotePredEnd(void);
void Sam3DSWitnessTickNoteIter(void);
void Sam3DSWitnessTickNoteThinkAll(void);
void Sam3DSWitnessTickNoteEvent(void);
void Sam3DSWitnessTickNoteStreamTm( BOOL bAtNet, FLOAT tmStream);
/* SAM3DS B35 (patch 42, samplerchk-spec section 4): the
 * SAMPLERCHK readback request. The probe in Gfx_wrapper_CTR.cpp
 * calls this from its EndFrame seam; it only sets a request --
 * the witness shot thread executes the capture out-of-frame and
 * completes it through CTR_SamplerChkFinishReadback (Gfx_CTR.h).
 * In configurations without the shot thread the definition
 * completes the probe immediately with a NULL staging pointer
 * (verdict NOREAD). With SAM3DS_WITNESS=0 it is empty. */
void Sam3DSWitnessSamplerChkRequest(void);
/* Start/stop the sampler thread (defined in Gfx_CTR.cpp; called
 * from InitDriver_CTR / EndDriver_CTR). Init is idempotent. */
void Sam3DSWitnessInit(void);
void Sam3DSWitnessShutdown(void);

#endif // PLATFORM_3DS

#endif // SE_INCL_WITNESS_CTR_H
