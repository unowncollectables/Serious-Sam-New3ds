# Sam Build 5 verdict — frame pairing + menu gate root-caused (Dec 3, 2026)

Nate's report: "loaded to a green screen, then after a bit I pressed
DOWN on the d-pad" — and (follow-up) "the green started flickering
like it was trying to load something but couldn't render it." No crash
dump this time: Build 5 did NOT die. The B5 frame discipline did its
job (no queue-guard death, no gx-budget resets, no BREAK lines) — and
by not dying, it exposed the underlying defect in pure form: 3,856
stale-frame lines, one at (nearly) every frame begin, gxsub 1–3,
and ZERO `endframe` lines and ZERO heartbeats in 4,500 log lines.

## Finding 1 — CTR_EndFrame never runs. The window was never reopened.

CTR_EndFrame has exactly two callers in the Build 5 ELF (verified by
disassembly): CGfxLibrary::SwapBuffers (its CTR branch) and
EndDriver_CTR. Zero endframe prints means SwapBuffers' CTR branch was
never reached in the entire run. The chain, all source-verified:

1. `StartNewMode` (SeriousSam.cpp:1963) upgrades GAT_NONE → GAT_CTR
   *before* calling TryToSetDisplayMode — the Phase 2 auto-upgrade.
2. `TryToSetDisplayMode` first calls `CloseMainWindow()`:
   SDL_DestroyWindow, `_hwndMain = NULL`.
3. `SetDisplayMode(GAT_CTR)` succeeds.
4. The window-reopen call is gated, in BOTH the fullscreen and the
   windowed PLATFORM_3DS branches, on
   `(eGfxAPI==GAT_OGL || eGfxAPI==GAT_NONE)` — a guard written in
   Phase 1 whose own comment says it exists because "with GAT_NONE
   _hwndMain would stay NULL and CreateWindowCanvas(NULL) reads
   garbage." After the upgrade, eGfxAPI is GAT_CTR, the guard is
   FALSE, and **OpenMainWindowFullScreen is never called**. The
   upgrade outran the guard.
5. `CreateWindowCanvas(_hwndMain = NULL, ...)` builds a CViewPort
   whose vp_hWndParent is NULL; OpenCanvas (non-Win32) sets
   `vp_hWnd = vp_hWndParent = NULL`. (The canvas still came out
   400×240: SDL's n3ds backend answers the drawable-size query
   without needing the window, which is why drawing worked at all.)
6. Every frame, `CViewPort::SwapBuffers()` hits its first line —
   `if( vp_hWnd==NULL) return;` — and returns. CGfxLibrary::
   SwapBuffers and CTR_EndFrame are unreachable code for the whole
   run. (The alternative early return in CGfxLibrary::SwapBuffers,
   pvp != gl_pvpActive, is exonerated: SetCurrentViewport_CTR sets
   gl_pvpActive from the same raster's viewport every Lock, and the
   canvas log marker added in Build 6 will confirm vp_hWnd directly.)

So the ONLY C3D_FrameEnd calls in Builds 3–5 were the stale-end
self-heal (Build 5), the budget force-cycles (never needed), and
Build 4's F0 recovery inside CTR_OpenFrame. This is also the
retrospective root cause of the Build 3 AND Build 4 queue-guard
deaths: with no EndFrame at swap, citro3d frames stayed open across
engine frames and GX submissions accumulated toward the 32-entry
guard — Build 3 died at the first Fill (no recovery at all), Build 4
survived frame 1 via F0's FrameEnd+retry and died later in a window
its markers couldn't see. Build 5's self-heal ended every stale
frame at the next begin (gxsub 1–3, never near 32), converting the
crash into a presentation defect: **frames reached the screen only
as a side effect of the NEXT frame's begin, one frame late, at Lock
time instead of at swap** — and any extra Lock cycle in an iteration
(a second drawport lock, the console render, the widescreen block)
could stale-end a frame mid-draw and split its presentation. That
is the flicker mechanism: green Fill and content presented in
pieces, never atomically at swap.

The two stale lines before "Automatic 3D-board preferences
adjustment" in the log are the two Lock cycles inside
TryToSetDisplayMode itself (initial double fill+swap): each swap was
already a no-op. Consistent to the line.

## Finding 2 — the menu was never started until Nate pressed a key.

DoGame renders the menu only when `bMenuRendering` is TRUE, which
only StartMenus() sets (Menu.cpp:792, together with bMenuActive).
With sam_bAutoPlayDemos compiled FALSE, startup calls
StartNextDemo(), which returns immediately; _gmRunningGameMode
stays GM_NONE and StartMenus is NOT called at init.

The only remaining caller is the message pump in SubMain: the
`bMenuForced` gate (GM_NONE + console off → StartMenus) lives
INSIDE `while( PeekMessage(...) )`. The SDL PeekMessage shim
(SDLEvents.cpp) returns TRUE only for real SDL events (keys, mouse,
joy buttons/axes, window-exposed, quit). On the 3DS nothing
generates spontaneous messages — no mouse, no paint traffic — so
with an empty queue the gate never executes, frame after frame.
On PC this is invisible because messages flow constantly.

The log proves the gate fired exactly once, mid-run: through line
~2567 every frame is identical (one draw, vtx104 idx156 = the
mode-info text's 26 glyph quads; gxsub = 2 = begin-clear + Fill).
At line 2568 the character changes permanently: gxsub rises to 3 on
menu frames (begin-clear + Fill + FillZBuffer — the FillZBuffer is
DoGame's menu-branch call), and the draw stream becomes a repeating
~21-draw menu-shaped burst (single quads, text strings of 4–29
glyph quads, one 360-vert batch), repeating identically for the
rest of the logged window. That is DoMenu rendering. The trigger
was the first pumped message — Nate's D-pad press (an
SDL_JOYBUTTONDOWN, snooped by JoyMenuEvent and then hitting the
bMenuForced gate in the same pump pass). Input was never broken;
the engine was IN the menu from that press onward, navigating —
what he saw was the menu's draws being presented through Finding
1's broken pairing, untextured (Finding 3), hence "green flickering
like it was trying to load something but couldn't render it."

(His press landing exactly at the pattern change cannot be
timestamp-proven from the log — it has no clock — but code
structure + log discontinuity + his report are three-way
consistent, and no other StartMenus caller exists in the boot
state.)

## Finding 3 — zero texture uploads in the entire run (open, named).

`SAM3DS F1 upload` appears 0 times in Build 5's log (and 0 in
Build 4's). Text and menu geometry submit every frame, but no
texture ever uploads through UploadTexture_CTR. Static analysis
exonerated: the SetAsCurrent → gfxSetTexture (CTR branch present) →
CTR_SetTexture → CTR_FindTex chain, the generate/bind registry
(ctr_GenerateTexture / CTR_CreateTexEntry), the GAT_NONE no-op
generate (leaves names NONE, so draw-time generate should fire),
and texture probing (gl_bAllowProbing defaults FALSE and
InitDriver_CTR doesn't change it). The break is inside this chain
at runtime — candidates: uploads early-returning on
CTR_apBoundTex==NULL (bind not landing), or SetAsCurrent's
generate/upload block never being entered for these textures
(name pre-assigned a value our registry never issued). Not
provable from Build 5's evidence; Build 6 carries capped one-shot
markers at each of those exact points (generate, bind-known,
bind-unknown, upload-dropped) so the next log names it. Symptom
fit: untextured draws take the vertex-colour path — green glyph
quads (the mode-info text colour is C_GREEN) on the dark-green
Fill are effectively invisible, which matches "green screen" with
no legible text in both Builds 4 and 5.

## Build 6 fix (patch 12)

1. **Reopen the window for GAT_CTR** (SeriousSam.cpp,
   TryToSetDisplayMode): GAT_CTR added to both PLATFORM_3DS
   OpenMainWindow conditions. The engine's own logic, one enum
   wider — the guard's stated purpose (never CreateWindowCanvas
   on a NULL _hwndMain) now covers the API the upgrade produces.
   Plus a 3DS canvas log line after CreateWindowCanvas printing
   _hwndMain and pvpViewPort->vp_hWnd — NULL can never again pass
   silently.
2. **Evaluate the menu gate per frame on 3DS** (SeriousSam.cpp,
   SubMain): after the message pump, before DoGame, a
   PLATFORM_3DS-only block evaluates the stock bMenuForced
   condition (GM_NONE + console off/turning-off + !bMenuActive)
   and calls the stock StartMenus(). No state is skipped: the
   same gate, the same entry point, just no longer hostage to an
   empty message queue. Other platforms unchanged. The menu now
   comes up at boot, as it does on PC.
3. **Discrimination markers**: one-shot swap-skip log in
   CGfxLibrary::SwapBuffers (pvp != gl_pvpActive, 3DS only); the
   Finding-3 texture-chain markers above; B5 strings rebranded B6.
   Healthy Build 6 signature: `endframe N` lines present, ZERO
   stale-frame lines, menus-started line at boot, upload lines
   (or a named upload/binding break).
4. The B5 self-heal + GX budget stay in place as a safety net —
   with pairing fixed they should never fire; if a stale line
   appears in build6.log it is itself the next diagnosis.
5. Identity: banner "SAM3DS BUILD 6", engine log build6.log, and
   the Console.cpp first-line string fixed (it still said
   "Build 4" through Builds 5's run — a Build 5 identity miss).
   Packaging: CTR-P-SAM7, UniqueId 0x53A07, title
   0x00040000053A0700.
