# Patch 59 — Serious Sam Build 53 (v1.53.0): async SD logging, SPIKE/FRAME lines, optional low-cost effect textures

Status: **source only, not compiled.** Written in a cloud session that has
no devkitARM (its network blocks the devkitPro package hosts) and no copy
of the pinned upstream engine (a separate repository outside this session's
access), so the overlay has
not been built, packaged, gated in Azahar or run on hardware. The new log
ring was unit-tested on a desktop compiler against pthread stand-ins for
libctru (order preserved across 60,000 lines from three threads, ring-full
fallback exercised, ThreadSanitizer clean). Build and test it with the
1.53.0 card: builds/test-card-build53.md.

Base: main at 67510fb (1.52.0, "Build 52 Dot QA0"). Every other file rides
unchanged from its newest overlay copy.

## Why

Nate on 1.52.0 (Dec 15): "works fantastic … except for the odd stutter and
some low fps spots". No hardware log for 1.52.0 was available.

Every engine log line goes through CConsole::PutString, which did
`fprintf` + `fflush` on the SD card on the printing thread. In play that is
the main thread, mid-frame. CTR_EndFrame prints a heartbeat burst every 300
frames (HB, HB2, PHASE, PHASE2) and Gfx_wrapper/Render print STAGECOHERENCE,
RSPLIT and RSPLIT2 on the same cadence, so about every 10 s the game thread
waits on 7–9 synchronous SD flushes in a row. That matches a periodic
"odd stutter" in otherwise smooth play. Dot's 1.52.0 already removed the
per-press INPUT lines for the same reason; this patch removes the cost for
every remaining line without removing any line.

## Changes (phase2/build53/Sources)

1. **Engine/Base/Console.cpp — async log writer.** A 64 KB single-producer
   ring (PutString is already serialised by con_csConsole) drained by one
   writer thread on core 2 (else core 1; else core 0 at two priority steps
   below the game). The writer coalesces for ~4 ms, `fwrite`s, then
   `fflush`es once per batch. Every touch of the FILE is under one LightLock
   and the tail only moves under it, so the fallback path (ring full, async
   off, shutdown) drains the ring before writing: line order is preserved.
   Async starts at the first presented frame (the menu mark), so boot and the
   first load keep the per-line flush. CloseLog (FatalError), the destructor
   and an atexit hook stop the writer and drain. Marker
   `sdmc:/sam3ds/synclog.txt` keeps the old per-line flush for a whole run.
   Trade-off: after the menu, a hard crash can lose the last few ms of lines.
2. **Engine/Base/Memory.cpp — OOM stop drains the log.** Sam3DSAllocStop waits
   up to 300 ms (lock-free, allocation-free) for queued lines to be flushed
   before svcExitProcess, so the lines leading up to an OOM still land.
3. **Engine/Graphics/Gfx_CTR.cpp — SPIKE and FRAME lines.**
   - `SAM3DS B53 SPIKE` prints when a frame takes ≥50 ms and ≥2× the running
     average of normal frames, at most once a second (others counted in
     `skipped=`), never within 90 frames of a loading-bar frame. It names the
     frame's ms, the B28 trace phases' share, texture uploads (count/ms) and
     effect-texture re-renders (count/ms) in that frame.
   - `SAM3DS B53 FRAME` on the heartbeat: the window's upload and effect
     costs, spike count, running average, writer core (`logcore=-1` means
     synchronous) and `ringfull` count.
   - Sam3DSLogAsyncStart is called from the menu-mark block.
4. **Engine/Graphics/Texture.cpp — effect-texture cost and optional cap.**
   Effect textures (water, fire, lava, plasma) re-render on the CPU every game
   tick while visible. Their animate, render and mipmap/filter time is
   accumulated for the lines above. Marker `sdmc:/sam3ds/fxlow.txt` caps `tex_iEffectSize` at 6
   (64×64, about a quarter of the work); default unchanged.
5. **Engine/Base/Sam3DSBuild.h** → 53 (log `build53-dotqa0.log`, CIA raw
   version 1872 = 1.53.0 via the unchanged packaging script).

## Review of the 1.52.0 changes

Read the build52 diffs against their previous copies: Gfx_wrapper_CTR.cpp
(paged vertex buffers, one-word GPU command path, texture-bind cache off),
Gfx_CTR.cpp, Render.cpp and RenCache.pass5.cpp (underwater haze), Game.cpp,
Menu.cpp and SeriousSam.cpp (aim sensitivity), SoundLibrary.cpp (gain).
No defect found. Checked in particular: page index rebasing stays inside
0..65535 and BufInfo is rebound on every non-page path; the gain curve is
monotonic and cannot exceed full scale; the aim menu only writes settings
the player moved.

## Not done / next

- Inline first-bind texture uploads (TEX_STATIC beyond the 12 MB preload
  cap) are the other likely hitch source. SPIKE lines with a high `upl=`
  will say whether they matter before anything is changed there.
- Sound mixing still runs on the main thread (untraced share).

## What Nathan's Build 52 log shows (Dec 16)

`build52-dotqa0.log` (saved outside the repo) covers boot and about 40 s on the
main menu. No level was loaded, so it has no gameplay frame data.

- The only slow window is the first one after the menu appears: frame-time
  p95 = 84 ms and p99 = 218 ms, while that window wrote 1626 log lines
  (TEXCHK, DEEPCHK and 120 per-frame "endframe" lines), each flushed to SD on
  the main thread.
- Every later window wrote 5-6 lines and ran at a flat 8/8/8-9 ms.

So the one hitch the log can show lines up with synchronous log writes, which is
what Build 53's async writer moves off the main thread. Gameplay stutter still
needs a Build 53 log from inside a level, where the new SPIKE lines will name
the cause of each slow frame.
