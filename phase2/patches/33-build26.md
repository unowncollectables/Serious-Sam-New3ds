# Patch 33 — Build 26: class 78 round 3 (§9 instruments + sub-state trace)

Scope: hardware-verdict-build25.md §9 in full. Item 1 = every §9
instrument. Item 2 = the render sub-state census + transition trace,
with each candidate wait condition audited against the port's known
stubs. Item 3 = B25 carried whole (fence, depth-48 readahead,
watchdog brackets). No speculative fix: the census below convicts
nothing from source, so B26 ships the trace and says so (§4).

Frozen identity: title 0x00040000053A1300 / CTR-P-SAM19, CIA
version 1.26.0 (-ver 1440). TMD parse-back verified on the shipped
CIA (title 0x00040000053A1300, version raw 1440 → 1.26.0; the same
parser reads B25's CIA as 1424 → 1.25.0).
CIA: builds/sam3ds-BUILD26-178.cia, 4,037,568 B,
md5 dcbb49cc394b45d8fc79121f7500d596.
POST_BUILD class-77 gate: `sam3ds-check-dtors: OK -- no
weak-undefined SAMMP_ destructors`.

Build note (environment): the census ecc binary
(phase0/census-build/.../ecc) dies with SIGILL on this VM's current
vCPU — it fails identically on the UNMODIFIED B25 Player.es, so the
fault is the host, not the source. ecc was rebuilt from the tree's
own Sources/Ecc with the host g++ (phase2/build26/tools/ecc-build/)
and pointed at via -DECC. Equivalence check: regenerating the
unmodified B25 Player.es with the local ecc and diffing against the
shipped B25 Player.cpp (names/#line paths normalised) leaves a
6-line diff — the generators agree; only Player.es and
EntitiesMP/Player.es regenerate in this build (every other .cpp in
the copied tree is newer than its .es).

## 1. §9 instruments (verdict build25 §9.1, all four)

(a) **PAA trail in the heartbeat.** New frontend hook
`Sam3DSHeartbeatTrail` (SeriousSam.cpp) formats
`paa=<idx> paaage=<s> dr=<drains> iv=<invokes> chain=<n>` from the
world trail; Gfx_CTR.cpp's CTR_EndFrame prints it on a new
companion line `SAM3DS B26 HB2 t=<ms> <trail> trace <trace>` at the
heartbeat cadence. The trail rides the line class that provably
survives, on its OWN line (B25's OPEN truncation is what one long
line risks). The watchdog trail hook also reports the dispatch AGE
(`lastpaa_age=%.2fs`) instead of B24/B25's raw tick.

(b) **Watchdog OPEN hooked into the fence entry.** CTR_WatchdogCheck
is now CTR_WatchdogPoll(via) with shared file-scope episode state
and two callers: the budget check (via=budget, as before) and
CTR_WatchdogFenceEntry() (via=fence), called as the FIRST statement
of CTR_StageSyncBounded — the path B25 proved executes inside flood
tails (three RINGFENCE enters printed there). Same >2 s threshold,
same episode semantics; the OPEN line names which poll fired it.

(c) **OPEN-payload truncation fixed.** The describe hook is split:
Sam3DSWatchdogDescribe now carries only the frontend predicates
(mode/menuactive/menurendering/gameon); a new Sam3DSWatchdogTrail
carries computer/console/lastpaa/lastpaa_age/drains/invokes/
paachain. The OPEN prints as five short lines — OPEN (machine
state), WDOPEN2 (ring/fence state), WDSTATE, WDTRAIL, WDTRACE —
each < ~210 chars, so the log writer's chunk loss can cost at most
one line and the trail has its own. (Mechanism note: B25's OPEN
composed to ~500 chars and the file lost everything past ~305,
mid-word, with the FEVT header concatenated onto the stump — a
dropped chunk in the write path, the class-7 pattern. Short lines
bound the loss; the HB2 heartbeat copy is the second channel.)

(d) **Timestamps on tail line classes.** t= (osGetTime ms) added to:
gx-budget reset, cmdsplit, RINGFENCE enter, RINGFENCE TIMEOUT,
RING rewind, watchdog OPEN/CLOSE, HB2. A future tail's duration is
now measurable, so verdict-§2 reading (a) ("the surviving tail
spans <2 s") becomes decidable from the log alone.

**Every-marker dispatch logging (§9.1(a), second half).** Both
Player.es flavours: at the DoAutoActions dispatch point (after the
B24 trail write, BEFORE the branch chain suspends on the marker —
so a marker whose sub-procedure never returns is still named), the
first 160 dispatches of a world print
`SAM3DS B26 PAA dispatch #<n> action=<idx> (<name>) t=<s>` with the
name from PlayerAutoAction_enum.NameForValue. A dispatch that
advances the marker to NULL prints, once per world,
`SAM3DS B26 PAA chain end after <n> dispatches`. The intro's next
marker after STARTCOMPUTER (18) will be named by the next TFE log
for the first time. Counter + done flag live on CWorld
(wo_iSam3dsPAAChain / wo_bSam3dsPAAChainDone) so both flavours
share them, like the rest of the trail.

## 2. The sub-state trace (Item 2)

A push/pop census in the CTR backend (Gfx_CTR.h/Gfx_CTR.cpp):
CTR_TracePush/Pop(iState) maintain a depth-8 stack, per-state
enter/exit counts, current-state entry time and per-state max
dwell. No logging, no allocation — two counter writes and a stack
slot per transition, safe at draw-path call sites. Snapshot format
(`cur=<id> age=<ms> open=<n> ent=<7 counts> maxms=<7 dwells>`)
prints in full on the watchdog's WDTRACE line and in compact form
(ent counts only) on every HB2 heartbeat. States:

| id | state | brackets |
|----|-------|----------|
| 1 | TICK | DoGame's GameMainLoop/GameInactive call (SeriousSam.cpp) |
| 2 | VIEW | CGame::GameRedrawView (GameMP/Game.cpp) |
| 3 | SCENE | CRenderer::Render (Engine/Rendering/Render.cpp) |
| 4 | WALK | RenderScene (Engine/Graphics/DrawPort_RenderScene.cpp) |
| 5 | SHADOW | CalculateNonDirectionalShadows call in RenderView |
| 6 | MIRROR | the mirror recursion's nested CRenderer::Render |
| 7 | SWAP | DoGame's SwapBuffers call |

Reading a flood with this trace: the last HB2 before the park
shows ent[TICK] vs ent[SWAP] (frames started vs completed) and the
state open at that heartbeat; the OPEN's WDTRACE shows the state
open AT the stall with its age and the per-state enter counts —
the parked sub-state is named, not inferred.

## 3. Census: render sub-states that can iterate without reaching SwapBuffers

Everything between the tick (which printed DISARM/DRAIN) and
DoGame's SwapBuffers, audited in the B26 tree. "Iterates" = has a
loop whose continuation is not a plain data-count bound.

1. **The frontend loop itself** (SubMain → DoGame). Acquitted for
   the flood: DISARM/DRAIN print from the tick INSIDE a DoGame
   call and the flood's first budget reset is the NEXT line — the
   park is inside that same call, downstream of the tick. The
   message pump before DoGame (PeekMessage drain) can spin only
   if the SDL shim keeps generating messages; it submits no draws,
   so it cannot produce the flood signature. Audited, not traced
   as a state (TICK brackets its inner half).
2. **The world tick / DoAutoActions** (inside TICK). The marker
   loop is a linked-list walk over m_penTarget — a cyclic marker
   chain would spin the TICK, but the tick submits no draws;
   B24/B25's floods draw. Its waits (autowait/autocall suspensions)
   are entity-state waits resumed by ETimer-class events from the
   tick quantum — the timer source is the engine's own
   CTimer (SDL ticks on this port), which demonstrably advances
   (autowaits complete all session). The PAA_SHOWSTATS in-entity
   wait (ETimer/EReceiveScore/ECenterMessage) is the same class.
   Verdict §3 already acquitted the computer-flag family: nothing
   polls a computer-produced flag (the undrained arm's two globals
   are consumed once, CS_OFF-forced when the player pointer is
   NULL). Covered by the dispatch log + chain-end line, §1.
3. **VIEW (GameRedrawView)** — straight-line dispatch: per-viewer
   loop bounded by the split-screen viewer count (≤4+observers),
   prescan input block, CAM_Render or RenderGameView per viewer.
   SE_PretouchIfNeeded is a Win32-only body (acquitted B25). No
   wait condition.
4. **SCENE (CRenderer::Render)** — straight-line per call:
   Initialize → AddInitialSectors → ScanForOtherSectors →
   DrawToScreen, all container-bounded (FORDELETELIST/FOREACH over
   finite entity/sector/polygon sets). The portal walk
   (ScanEdges) is scanline-bounded. Mirror recursion is bounded
   by re_iIndex<MAX_RENDERERS-1. No wait condition. One data-
   dependent hazard class remains: the screen-polygon lists are
   built per frame from portal traversal — see (5).
5. **WALK (RenderScene)** — THE draw-producing walks. Polygons
   are grouped (RSBinToGroups: array/count bounded) and drawn
   group by group (DrawAllElements and the burst segmentation
   walk `spo_pspoSucc` chains and DRAW per element). A cyclic
   succ chain in a group list would iterate forever WHILE
   DRAWING — binds firing, budget cycles turning, no frame end:
   the flood signature exactly, and viewpoint-dependent (the
   chains are rebuilt per frame from the current portal
   traversal), which fits all three entry doors (TFE post-drain
   camera view, TSE plain early play, B22 computer-exit). NOT
   convicted: no log or source line proves a cycle exists; the
   chains are built by RenderAdding from sector polygon sets and
   no double-add was found by reading. This is the trace's prime
   suspect by shape, and WALK's enter/exit split (ent[4] vs
   exits, open age at OPEN) is the instrument that convicts or
   clears it on the next flood.
6. **SHADOW (CalculateNonDirectionalShadows)** — FORDELETELIST
   over the queued shadow-map list; per map, a bounded upload
   path. The gfx probing deferral (ProbeMode burst budget) can
   DEFER uploads across frames but always progresses (the burst
   budget refills at every SwapBuffers... and at every budget
   force-cycle's FrameBegin — in a flood the budget cycles keep
   refilling it). No spin.
7. **DrawPort Lock / CTR frame begin.** CDrawPort::Lock →
   CTR_OpenFrame → C3D_FrameBegin(SYNCDRAW) waits vblank + queue
   drain. It demonstrably FIRES during floods (each budget
   force-cycle completes a FrameEnd+Begin pair; B25's fence waits
   also completed). Acquitted as the park.
8. **The ring fence (CTR_StageSyncBounded)** — bounded 500 ms by
   construction, timeouts counted (FORCED). B25: fired 3× inside
   the flood, zero timeouts. Acquitted.
9. **Staging alloc (CTR_StageAlloc/Ensure)** — oversize single
   allocs return NULL; no retry loop. Acquitted.
10. **Texture upload (UploadTexture_CTR / Texture.cpp)** — the
    only loops are the mip-count clamp and file parsing; uploads
    are single submissions. The B23-photo colour question (class
    42) is a sampling question, not a wait. Acquitted as a park.
11. **Sound completion** — _pSound->UpdateSounds runs in SubMain
    AFTER DoGame returns; nothing in the render half waits on a
    sound callback (the NDSP mix is clock-driven per class 49's
    rule, and no render code reads a mix-completion flag).
    Acquitted.
12. **The loading hook** (GameMP/LoadingHook.cpp) — a per-call
    pump with its own SwapBuffers at each call; load-time only,
    and every call presents. Not reachable from the in-game
    render half. Acquitted for the flood.

**Conviction: none from source.** Every true wait condition in
the render half either demonstrably fires during floods (7, 8) or
is bounded by construction (3, 4, 6, 9, 10); the only unbounded
iteration that also draws is the WALK group-chain walk (5), which
is a data hazard, not a wait on an undeliverable event — no SDL
event class, timer source, network/computer flag, or
sound-completion callback gates any render-half loop. Per the
brief, B26 therefore ships the trace (§2) and the dispatch census
(§1) and names no fix. The next flood log decides: WDTRACE cur=
plus ent[] splits separate WALK (cur=4, ent[4]≫exits) from SCENE
(cur=3, ent[4] balanced) from a TICK-side park (cur=1, chain-end
absent).

## 4. State-preload regression (B25: 93,564 ms) — noted, not chased

Visible in the depth-48 change, as suspected in verdict §5: the
readahead parameters are global to the preload driver, so window 2
(state-preload) inherited LOOKAHEAD 12→48 and the 48-buffer pool.
Window 2's B25 census: fills=122, hits=92, misses=219,
peakbuffers=15 — its working set never needed depth, but the
deeper lookahead lets the filler run up to 48 entries down the
dictionary order while the consumer's order disagrees (219 misses
= fills the consumer never used), so a larger share of window 2's
wall time is speculative fills ahead of a consumer that is
read-bound on a different order. Window 1 (texture-preload) wanted
exactly that depth (110,853 ms, best of the readahead builds).
Named here per the brief; not chased in B26.

## 5. Files touched

- Sources/Engine/Graphics/Gfx_CTR.h (trace + fence-entry decls)
- Sources/Engine/Graphics/Gfx_CTR.cpp (trace impl; watchdog poll
  refactor + split OPEN + CLOSE/OPEN t=; HB2 heartbeat line;
  budget-reset/cmdsplit t=)
- Sources/Engine/Graphics/Gfx_wrapper_CTR.cpp (fence-entry poll;
  RINGFENCE/RING t= stamps)
- Sources/SeriousSam/SeriousSam.cpp (describe split + trail +
  heartbeat-trail hooks; TICK/SWAP trace brackets; log rename)
- Sources/SeriousSam/BootMark3DS.cpp (log rename)
- Sources/Engine/World/World.{h,cpp} (PAA chain counter + done flag)
- Sources/Entities/Player.es, Sources/EntitiesMP/Player.es
  (dispatch log + chain end)
- Sources/GameMP/Game.cpp (VIEW trace bracket)
- Sources/Engine/Rendering/Render.cpp (SCENE/MIRROR/SHADOW brackets)
- Sources/Engine/Graphics/DrawPort_RenderScene.cpp (WALK bracket)
- phase2/build26/{packaging/build-cia-build26.sh,
  packaging/sam3ds-build26-178.rsf, azahar-gate.sh} (retargeted)
- phase2/build26/tools/ecc-build/ (host ecc rebuild — see build note)

B25 carried whole otherwise: fence, depth-48 readahead, watchdog
brackets, class-76/77 fixes untouched.

## 6. Gate evidence

Azahar gate (display :97, qt-config pre-seeded from
~/.config/azahar-emu/, absolute --out paths), B26 script:

- **load (TFE)** — phase2/build26/gate-load/
  evidence-20261205-211402/: selector → TFE → New Game →
  Hatshepsut; **"LOAD state done / game on" seen after ~345 s of
  polling**. Depth-48 readahead carried whole: PARLOAD window
  peakbuffers=48, peakbytes=12,264,200 (byte-identical to B25's
  gate), fills=77/hits=76; preload-textures dt=15,348 ms
  (emulator-relative; B25 gate 13,973). No mid-frame rewind in
  the window (0 RINGFENCE enters, 0 timeouts), no watchdog
  episode. B26 instruments live in the log: 9 HB2 heartbeats
  (TICK/SWAP enter counts advancing in lockstep through the menu
  phase; cur=7 age≈3 ms — the heartbeat samples inside
  SwapBuffers, as designed), and after game-on the dispatch log
  named the intro chain's markers (StartIntroScroll →
  WaitForever → StopScroller ↔ WaitForever oscillation under the
  gate's repeated skip presses, 25 dispatches, DISARM re-arming
  per press). The gate's post-game-on window ended inside the
  intro watch/skip cycle, so STARTCOMPUTER itself was not
  dispatched in the gate — that read is the hardware card's.
  (GATE_EXIT=1 is the script tail's known artifact class, as
  B25's; the run's own targets all printed.)
- **tsenew (TSE)** — phase2/build26/gate-tsenew/
  evidence-20261205-212416/: selector → TSE → New Game →
  "In the last episode"; **"S5 first-tick" seen after ~105 s of
  polling**. LIBRES routing holds (Entities→EntitiesMP,
  Game→GameMP, flavour=tse); the session-start FILTER ran (two
  named coop destroys) with **zero CLASS77 lines** — class 77
  holds in the B26 binary on the emulator path as well as the
  POST_BUILD gate. 0 RINGFENCE timeouts. TSE dispatch log live:
  #1 WaitForever, #2/#3 ReleasePlayer (the TSE intro chain).

One cosmetic note: on Azahar the absolute t= stamps print as
large negative values — the emulator's osGetTime base exceeds
2^31 ms, so the (int) cast wraps. All ages/differences are
computed in u64 before casting and are exact; on hardware
osGetTime is ms since boot and the stamps read plainly.

The emulator has never reproduced the flood (B23–B25 hardware
verdicts stand); the gate proves the build boots, loads and
plays through both real menu paths with every B26 instrument
firing. The flood verdict is the hardware card's:
builds/test-card-build26.md.
