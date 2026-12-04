# Patch 25 — Build 19: CONVERGENCE (bounded ring sync + mip clamp + load timers + bottom loading bar)

Build 19 (frozen identity: UniqueId 0x53A13, CTR-P-SAM19,
title 0x00040000053A1300, CIA version 1.19.0 — installs
OVER Build 18 as an update; see
phase2/build19/packaging-directive.md). Input evidence:
phase2/hardware-verdict-build18.md (the verdict + the
Build 19 scope in its four items) and
phase2/build19/texture-engine-investigation.md §4.

Three lanes landed disjointly before convergence (their
notes are the design record): LOCK
(lane-lock-notes.md — bounded rewind sync), LOAD
(lane-load-notes.md — LOADTIMER + two guard wins), BAR
(lane-bar-notes.md — bottom-screen loading bar). This
patch is the convergence pass: the deferred seams wired,
the texture fixes + discriminators, the numbering, and
the residuals assessed. Nothing was disabled; every lane
piece is in the shipped build.

## 1. Deferred seams wired (convergence)

a. **LOADTIMER marks** (Gfx_CTR.cpp): `gfx-init` at the
   end of `InitDriver_CTR` (after `CTR_bC3DInit = TRUE`),
   `menu` at the first `CTR_EndFrame` (one-shot static in
   CTR_EndFrame). Helper `Sam3DSLoadMark` (Memory.cpp)
   extern-declared at both sites, the LOAD lane's pattern.
b. **Heartbeat ring state** (Gfx_CTR.h + Gfx_CTR.cpp):
   the LOCK lane's eight accessor declarations added to
   Gfx_CTR.h verbatim; the `SAM3DS HB` line gains
   `ringoff= ringtotal= rewinds= syncs= synclastms=
   synctimeouts=` from those getters.
c. **BAR counter write-sites** (WorldIO.cpp): both
   entity loops in `ReadState_new_t` publish into
   `CTR_gLoadCounts` beside the existing
   CallProgressHook_t markers — before each loop
   `iTotal = ctEntities, iDone = 0, bCountsValid = TRUE`,
   inside `iDone = iEntity`, after each loop's
   `CallProgressHook_t(1.0f)` validity is cleared so no
   stale count shows under the next stage's label.
   WorldIO uses the BAR lane's layout-identical local
   declaration pattern (no Gfx_CTR.h include in that TU).
   Texture stage ("loading world textures",
   ReadBrushes_t): validity explicitly cleared — the
   stage's total is not honestly knowable before it runs
   (its work units are the wrapper's uploads), so the bar
   shows label + fraction only there. No total invented.
d. **LOCK recovery hardening**: the timeout recovery's
   re-open no longer goes through CTR_BeginFrame's
   SYNCDRAW begin (which waits on the same vblank
   counters). New `CTR_ReopenFrameNonBlock()` (Gfx_CTR.cpp,
   declared in Gfx_CTR.h): `CTR_OpenFrame` was refactored
   to `CTR_OpenFrameFlags(bClear, flags)`; the NONBLOCK
   variant (`C3D_FRAME_NONBLOCK`, present in this tree's
   citro3d renderqueue.h) gets no SYNCDRAW retry — on
   failure the frame stays closed (a
   `RINGSYNC recovery: NONBLOCK begin failed` line names
   it) and the next engine CTR_BeginFrame re-opens
   normally. The wrapper's recovery calls it instead of
   CTR_BeginFrame(). Accepted delta, as in the lane
   notes: the re-open clears (bClear=TRUE), like the old
   CTR_BeginFrame path.

## 2. Texture fixes + discriminators

a. **MIP FIX** (Gfx_wrapper_CTR.cpp, UploadTexture_CTR):
   on a level-size cross-check mismatch at level >0 —
   the point where the walk breaks, leaving the remaining
   allocated levels uninitialised — the texture's LOD
   maxLevel is clamped to the last level actually written
   (`ptx->tex.maxLevel = iLevel-1`; this citro3d has no
   C3D_TexSetLodParam function — maxLevel is the lodParam
   union field C3D_TexInitWithParams itself sets). Each
   upload first resets maxLevel to the full allocated
   chain, so the clamp is per-upload; a fully-completing
   walk is byte-identical to Build 18. Logged once per
   texture: `SAM3DS B19 MIPCLAMP name=<ulName> dims=
   levels-alloc= levels-written= maxlevel=` (the wrapper's
   name for a texture is its engine object name — the
   file name is not reachable at this seam).
b. **ORIENT stale-bind fix** (CTR_OrientProbe): the
   engine's unit-0 bind is saved at entry and restored
   (pointer + C3D_TexBind) on every exit, including the
   quads=0 early return.
c. **CHECKSUM BRACKET** (investigation §4; FNV-1a 32-bit,
   one identical static implementation per TU): (1)
   Texture.cpp end of FRMS handling in Read_t —
   `TEXCHK post-frms` (name, ptr, framesize, chk, c00,
   ccc); (2) Texture.cpp SetAsCurrent immediately before
   the gfxUploadTexture calls — `TEXCHK at-upload` (name,
   ptr, dims, td_iFirstMipLevel, td_ulFlags, chk, c00,
   ccc); (3) Gfx_wrapper_CTR.cpp at the level-0 capture in
   UploadTexture_CTR — the stored capture gains
   `ulSrcChk/bHasSrcChk` over the source buffer and
   prints `TEXCHK at-capture` (object name, dims, chk,
   c00, ccc). All three capped at 128 prints.
d. **FETCH DISCRIMINATORS** (one line each, capped):
   WORLDCLIP gains staged `uv1=`/`uv2=` (vertices 1 and
   2), `texmod=` (GFX_iTexModulation[0]), `blend=src/dst`
   and the stored `chk=`; new `SAM3DS B19 EMITSTATE`
   line for the first 8 world draws (gated on
   CTR_bWorldClipArmed; the WORLDCLIP state block moved
   above CTR_EmitState so it can read it): bound
   texture's ulName, tex.data pointer, pixAllocW/H,
   lodParam word, maxLevel, iLevels, texmod, blend.

## 3. Known residuals (assessed, deliberately not bound)

The other unbounded `C3D_FrameSync()` sites, same defect
class, left as-is:
- `ctr_Finish()` (Gfx_wrapper_CTR.cpp) — the glFinish
  equivalent; waiting is its contract, and it is not on
  the world renderer's burst path.
- The two patch-10/F2 first-frame syncs (draw path +
  upload path) — one-shot, first frame only, before any
  streaming burst exists. Routing them through
  CTR_StageSyncBounded would falsify its ring telemetry
  and its timeout recovery (a frame cycle) is wrong
  mid-first-draw. If a future log ever tails on one, it
  gets its own bounded variant then.

## 4. Numbering + packaging

All `SAM3DS B18` markers rebranded B19 (ELF: 78×
`SAM3DS B19` strings, 0× `SAM3DS B18`); banner
`SAM3DS BUILD 19 (convergence: …)`; engine log
`build19.log`; console first line "Serious Sam 3DS
Build 19". Packaging per the frozen-identity directive:
RSF unchanged identity (UniqueId 0x53A13, CTR-P-SAM19),
makerom `-ver 1328` → CIA version field 1.19.0
((1<<10)|(19<<4)|0). Verified in-file (see §5).
TOOL BUG found here: the vendored makerom's src/version.h
defines VER_MAJOR/VER_MINOR as its own app-version macros
(0/19), colliding with the title-version enum indices in
user_settings.c — the minor write lands at
titleVersion[19] (out of bounds), so a stock-makerom CIA
always comes out x.0.0 (Build 19's first pack read
1.0.0). The shipped CIA was packed with a macro-renamed
makerom build (APP_VER_* in version.h + its one usage)
built out-of-tree in /tmp; the packaging script documents
the workaround and takes it via MAKEROM=. The vendored
tool in-tree is NOT modified.

## 5. Verification

Full build via the Phase 1 CMake tree
(phase1/build2/engine-build, devkitARM): `ssam` target
linked clean (only the pre-existing enum-size linker
warnings). ELF preserved at
phase2/runs/ssam-tfe-BUILD19.elf; CTR_StageSyncBounded,
CTR_ReopenFrameNonBlock, CTR_DrawBottomLoading,
Sam3DSLoadMark all present (T). CIA + .3dsx in builds/.
Azahar smoke result in the Build 19 work-log entry.

## 6. Class-44 fold-in (programme-support/audit-class44.md §1)

Exit-path unbounded waits, folded in at convergence with
the same priority as the mip fix. Sam's quit path carried
the unconditional teardown trio with no park check and no
clean-exit line — a teardown hang would die mute.

- **Exit-kind capture** (SeriousSam.cpp): `Sam3DS
  CaptureExitKind(site)` evaluates `aptMainLoop()`
  (false ⇒ parked), stores it via `CTR_SetExitParked`
  (flag + accessors in Gfx_CTR.cpp, declared in
  Gfx_CTR.h), and prints a flushed `EXIT: kind=` line.
  Called at QuitGame, at the WM_QUIT/WM_CLOSE handler
  (how a HOME press arrives, via SDL's SDL_QUIT), and
  again at the top of End() — the End() capture wins.
- **Parked exit** (EndDriver_CTR): skips whole, one
  flushed SKIPPED line each — CTR_EndFrame,
  C3D_RenderTargetDelete (top), C3D_RenderTargetDelete
  (bottom), the font C3D_TexDelete, C3D_Fini, and
  EndDriver's own gfxExit (S4, only if CTR_bOwnsGfx).
  CPU-side state still freed: staging ring + texture
  structs via the new `CTR_ShutdownBackendCPUSide()`
  (no C3D_TexDelete), the bar vertex buffer (linearFree),
  the DVLB (DVLB_Free). Sites S1–S3 of the audit map to
  the two target deletes and C3D_Fini.
- **S5 (SDL_Quit → N3DS_VideoQuit → gfxExit)**: NOT
  skipped — the vendored SDL calls gfxExit
  unconditionally and exposes no state to pre-mark its
  GFX as exited without editing SDL, and calling gfxExit
  ourselves first would be the very wait being avoided.
  No SDL edit was made. Instead End() prints a flushed
  naming line immediately before SDL_Quit on the parked
  path ("SDL_Quit next (parked) — S5 gfxExit … if the
  log ends here, that is the hang"), so a hang there is
  named in the log. Documented residual, mitigated by
  naming.
- **Unparked exit**: full teardown kept, bracketed with
  flushed `EXIT: teardown begin (voluntary)` /
  `EXIT: teardown done` lines in EndDriver_CTR.
- **Clean-exit marker**: `SAM3DS B19 EXIT: clean exit --
  End() complete (kind=…)` at the very end of End() —
  Sam's first; every future exit is classifiable from
  the log tail.
- **Flush**: every EXIT line is CPrintF, and the console
  path (CConsole::PutString, Console.cpp) fflushes the
  log file on every line — flushed at print time by
  construction, no extra flush call needed.
- **S6 residual (out of scope, per the audit)**: vendored
  SDL's `SDL_SYS_WaitThread` → `threadJoin(U64_MAX)` for
  its audio/timer threads during SDL_Quit. Noted here as
  a known residual; the threads are signalled first and
  this is not the convicted shape.
- Also fixed by the first Azahar smoke of this patch:
  TEXCHK seam 1 (post-frms) printed an empty texture
  name (the stock assigns GetName() after Read_t
  returns); it now prints the stream's description —
  the .tex file being read — which the at-upload seam's
  names confirm.
- WORLDCLIP2 split (third smoke catch): the extended
  single WORLDCLIP line (~340 chars) was silently
  truncated in the log — CTString::VPrintF formats into
  a static buffer that only grows on a -1 return (MSVC
  semantics), while newlib's vsnprintf returns the
  needed length, so over-long lines lose their tails
  (the cut point varied with the buffer's growth
  history). The Build 19 fields (uv1/uv2, texmod,
  blend, chk) now print on a separate WORLDCLIP2 line;
  both lines stay well under the truncation threshold.
  The patched makerom build used for packaging is kept
  at phase2/build19/makerom-b19/ (see §4).
