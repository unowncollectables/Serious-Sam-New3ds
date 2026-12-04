# Patch 12 — Build 6: window reopen + per-frame menu gate

Executed as in-tree edits (the phase2 pattern: this file +
phase2/work-log.md + the regenerated cumulative fgs-working-tree.patch
are the record). Diagnosis: phase2/crash-analysis-build5.md.

## The two defects being fixed

1. **Frame pairing (Builds 3–5).** StartNewMode upgrades
   GAT_NONE → GAT_CTR before TryToSetDisplayMode, but the
   PLATFORM_3DS window-reopen in TryToSetDisplayMode only fired for
   GAT_OGL/GAT_NONE. CloseMainWindow() had already destroyed the SDL
   window, so _hwndMain stayed NULL, CreateWindowCanvas(NULL) built
   a viewport with vp_hWnd == NULL, and CViewPort::SwapBuffers()
   early-returned on every frame — CTR_EndFrame was unreachable.
   Frames presented only via the next begin's stale-end (Build 5) or
   accumulated into the GX queue guard (Builds 3/4 deaths).
2. **Menu gate.** The stock bMenuForced → StartMenus() check lives
   inside SubMain's PeekMessage pump; the SDL shim only returns for
   real input events, and the 3DS generates none spontaneously — so
   the main menu never started until Nate's first D-pad press
   (Build 5 log pattern change at line ~2568 + his flicker report).

## Changes

1. **SeriousSam.cpp — TryToSetDisplayMode.** GAT_CTR added to both
   PLATFORM_3DS OpenMainWindow conditions (fullscreen SetDisplayMode
   branch, windowed ResetDisplayMode branch), with the reasoning in
   a comment. Plus a 3DS-only log line after CreateWindowCanvas:
   `SAM3DS B6 canvas: hwndMain=%p vp_hWnd=%p` — a NULL handle can
   never pass silently again.
2. **SeriousSam.cpp — SubMain.** PLATFORM_3DS-only block after the
   message pump, before DoGame: if `!bMenuActive &&
   _gmRunningGameMode==GM_NONE && console CS_OFF/CS_TURNINGOFF`,
   call the stock StartMenus() and log
   `SAM3DS B6 menus started (per-frame gate)`. The engine's own
   gate and entry point; no state skipped; other platforms
   untouched. (The pump's own bMenuForced path still exists and
   still fires first when messages do flow.)
3. **GfxLibrary.cpp — SwapBuffers.** PLATFORM_3DS one-shot log if
   the pvp != gl_pvpActive early return ever fires:
   `SAM3DS B6 swap skipped: pvp not the active viewport`.
4. **Gfx_wrapper_CTR.cpp — texture-chain markers** (Finding 3: zero
   uploads in Builds 4/5, break point not statically provable):
   capped logs in ctr_GenerateTexture (`SAM3DS B6 texgen name=%u`,
   ×10), CTR_SetTexture (`SAM3DS B6 bind unresolved tex name=%u`,
   ×10), and UploadTexture_CTR's two early returns
   (`SAM3DS B6 upload dropped: ...`, ×5 shared).
5. **Gfx_CTR.cpp.** B5 marker strings rebranded B6 (stale-frame,
   beginframe-false, gx-budget, endframe); a header note records
   that the pairing fix lives upstream and the Build 5 discipline
   (self-heal + GX budget + svcBreak capture) remains as a safety
   net that should never fire.
6. **Identity.** Banner "SAM3DS BUILD 6 (window reopen + per-frame
   menu gate)" (boot.log), `_strLogFile = "build6"`,
   Sam3dsDeathLog → build6.log, and Console.cpp's first-line
   string corrected to "Serious Sam 3DS Build 6" (it still said
   Build 4 — a Build 5 identity miss, visible as Build 5's log
   header). Packaging: CTR-P-SAM7, UniqueId 0x53A07, title
   0x00040000053A0700, phase2/build6/packaging/.

Healthy Build 6 log signature: canvas line with two non-NULL
handles; `SAM3DS B6 menus started` at boot; `SAM3DS B6 endframe N`
lines; ZERO stale-frame lines; `F1 upload` lines (or a named
texture-chain break from the new markers).
