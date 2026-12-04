# Build 19 — Lane LOAD notes (load timers + two guard wins)

Scope implemented exactly per the load-profiling audit summary in
`phase2/hardware-verdict-build18.md` (Build 19 item 3). Pristine
copies of every edited file are in `phase2/build19/pristine/load/`
(Memory.cpp, Stream.cpp, WorldIO.cpp, SeriousSam.cpp, Network.cpp,
Gfx_wrapper_CTR.cpp — Network.cpp was snapshotted but in the end
needed no edit, see §1).

All five edited translation units compile clean with the Phase 1
CMake tree (`phase1/build2/engine-build`, devkitARM): Memory.obj,
Stream.obj, WorldIO.obj, Gfx_wrapper.obj, SeriousSam.obj all built;
`Sam3DSLoadMark`, `Sam3DSLoadElapsedMs`, `Sam3DSPrintUploadStats`,
`Sam3DSPrintStreamStats` verified present (T) in the objects.
A full `ssam` link was NOT completed by this lane: the Game target
currently fails in `GameMP/LoadingHook.cpp` — that is the BAR
lane's in-progress Build 19 seam (its own comment documents a
`<3ds.h>` PrintConsole collision it is working around), not a file
in this lane's domain. Convergence should re-run the full build
once the BAR lane lands.

## 1. LOADTIMER (Engine/Base/Memory.cpp)

- `Memory.cpp:25` — `#include <3ds.h>` under `PLATFORM_3DS`
  (svcGetSystemTick / SYSCLOCK_ARM11). The engine Timer's ReadTSC
  is not used anywhere (no 3DS path), per spec.
- `Memory.cpp:319/367` — `SLONG Sam3DSLoadElapsedMs(void)`: ms since
  the first load-timer mark; starts the baseline on first use and
  does NOT move the last-mark stamp (used by the entity-marker dt).
- `Memory.cpp:379` — `void Sam3DSLoadMark(const char *stage)` beside
  Sam3DSStage. Prints
  `SAM3DS B19 LOADTIMER stage=<name> t=<ms since first mark> dt=<ms since last mark>`.
  First call establishes t0. Non-3DS builds: body is a no-op.
  Declared via local `extern` at each call site (WorldIO.cpp:42,
  Stream.cpp:53, SeriousSam.cpp:22) instead of editing Memory.h,
  which is outside this lane's file domain.
- `Memory.cpp:326` — Sam3DSStage print now
  `SAM3DS B19 STAGE %s t=%dms`. This is the S0..S6 ms suffix: it is
  applied centrally in the Sam3DSStage definition, so it covers the
  Network.cpp call sites (S0 :1048, S1 :1064, S3 :1086, S4 :1117 —
  Network.cpp itself unchanged) AND S5/S6 in GameMP/Game.cpp, which
  is outside this lane's domain and would otherwise have been a
  deferred seam. NOTE for convergence/log tooling: the line's tag
  changed from `B18 STAGE` to `B19 STAGE ... t=<n>ms`.

Marks landed:
- `boot` — SeriousSam.cpp:1794, first statement of `main()`, before
  the group mount (which happens later in InitStreams during
  SE_InitEngine). The console does not exist yet and CPrintF is a
  no-op then, so this call prints nothing — it establishes the t=0
  baseline. (SubMain was not also marked: main → CommonMainline →
  SubMain is the only 3DS entry path, and a second "boot" call
  would just move the dt stamp.)
- `archives` — Stream.cpp:275, in InitStreams right after the
  .gro group-file loops + UNZIPReadDirectoriesReverse_t complete.
  (The group mount lives in Stream.cpp, not SeriousSam.cpp;
  Stream.cpp was added to this lane's domain by the task.)
- `load-begin` — WorldIO.cpp:85, immediately after the existing
  `LOAD begin` print in CWorld::Load_t.
- `preload-textures` — WorldIO.cpp:248 (after DictionaryPreload_t /
  CallProgressHook_t(1.0f) in ReadBrushes_t).
- `preload-brushes` — WorldIO.cpp:254 (after wo_baBrushes.Read_t).
- `preload-terrains` — WorldIO.cpp:263 (after wo_taTerrains.Read_t;
  only fires when a TRAR archive is present).
- `brushes-done` — WorldIO.cpp:194, after the existing
  `LOAD brushes done` print in Read_t; also prints the upload
  sub-timer snapshot there (see §2).
- `state-preload` — WorldIO.cpp:303 (after the state dictionary
  DictionaryPreload_t in ReadState_t).
- `entities-created` — WorldIO.cpp:692 (after pass-1 creation loop
  in ReadState_new_t).
- `state-done` — WorldIO.cpp:132, in Load_t after
  Sam3DSRegWindow(FALSE) + Sam3DSPrintGuardCounts; also prints the
  upload and stream sub-timer totals there.
- Entity marker dt — WorldIO.cpp:709-717: the existing throttled
  print is now `SAM3DS B18 LOAD state entity %d/%d dt=%dms`, dt =
  ms since the previous marker in the same pass-2 loop (local
  stamp seeded at loop entry; Sam3DSLoadElapsedMs does not disturb
  the LOADTIMER dt chain).

### Deferred to convergence (seams outside this lane's domain)

- `gfx-init` — seam is in Engine/Graphics/Gfx_CTR.cpp (CTR init) /
  Engine/Engine.cpp M12-gfxinit; neither file is in this lane's
  domain. Ready snippet for the convergence pass (helper is a plain
  extern, no header change needed):
  ```cpp
  // in Gfx_CTR.cpp, after successful CTR renderer init:
  extern void Sam3DSLoadMark( const char *strStage );
  Sam3DSLoadMark("gfx-init");
  ```
- `menu` — first CTR_EndFrame (Gfx_CTR.cpp, CTR_EndFrame at ~:234,
  lifetime counter CTR_ctFramesEnded already exists there):
  ```cpp
  if( CTR_ctFramesEnded == 1) {
    extern void Sam3DSLoadMark( const char *strStage );
    Sam3DSLoadMark("menu");
  }
  ```

## 2. Sub-timers

Infrastructure: `Memory.cpp:~398-425` — tick accumulators + call
counts and a scoped `Sam3DSSubTimer` RAII helper that adds its
delta on EVERY exit path, so timed functions' control flow (and
every FREEGUARD check) is byte-for-byte unchanged in behaviour.

- (a) FreeMemory guard block — Memory.cpp:1019, timer scoped over
  the whole guard block in FreeMemory.
- (b) Sam3DSRegNoteAlloc — Memory.cpp:902 (after the window-active
  early return, so it times the insert path only).
- (c) Sam3DSTexUntag — Memory.cpp:607, constructed BEFORE the WIN 1
  early-out so the call count is all untag calls; after WIN 1 the
  accumulated ms should sit at ~0 whenever the table is empty,
  which is the win's own proof.
- Printed on the existing REGWINDOW close line (Memory.cpp:948):
  the original `SAM3DS B18 REGWINDOW close: ...` fields are
  unchanged, with ` B19SUB guard_ms= guard_ct= allocreg_ms=
  allocreg_ct= texuntag_ms= texuntag_ct=` appended. Accumulators
  reset at window open (Memory.cpp, in Sam3DSRegWindow(TRUE)) so
  the values are per-load. NOTE: guard_ms nests (b)/(c) time when
  they run inside a free — the three numbers are not additive.
- Uploads — Gfx_wrapper_CTR.cpp:1454-1482 (accumulators + scoped
  timer at UploadTexture_CTR entry; this lane touched ONLY the
  accumulator/counters in that function — no ring or texture logic)
  and :1540 (uploads++ after both validation returns), :1594
  (levels++ and padded texels += pixLW*pixLH per level walked).
  `Sam3DSPrintUploadStats` (Gfx_wrapper_CTR.cpp:1467) prints
  `SAM3DS B19 UPLOADTIMER tag=<t> uploads= levels= paddedtexels=
  total_ms=`; called from WorldIO at brushes-done and state-done.
  Counters are cumulative for the process (not window-scoped):
  the brushes-done → state-done difference is the state-phase cost.
  "Padded texels" = staging dims (post citro3d 8px-min / POT pad).
- Streams — Stream.cpp:53-80 (accumulators + Sam3DSPrintStreamStats)
  and :943 (zip branch of CTFileStream::Open_t: the
  UNZIPReadBlock_t slurp is timed — inflate runs inside that call,
  in Unzip.cpp — and its byte count accumulated) and :980
  (opens++ at the success tail of Open_t, all modes; a failed open
  throws before reaching it). Prints
  `SAM3DS B19 STREAMTIMER tag=state-done opens= slurpbytes=
  inflate_ms=` at state-done via the WorldIO mark. Physical-file
  opens are counted in `opens` but contribute no slurp bytes /
  inflate time (nothing is slurped at Open_t on that path).
  Counters cumulative for the process.

## 3. WIN 1 — Sam3DSTexUntag early-out (Memory.cpp:614)

`if( sam3ds_ctTexLive==0) return;` before the 4,096-entry scan.
Semantics-identical: an empty table can contain no match. (The
scan previously ran on every FreeMemory and every wrapper raw
free — ≥128,955 frees per load in the audit's ledger.)

## 4. WIN 2 — Sam3DSRegRemove slot reuse (Memory.cpp:885)

New `Sam3DSRegRemoveSlot(INDEX)` tombstones a known slot;
`Sam3DSRegRemove(ULONG)` is now lookup+RemoveSlot (unchanged for
its remaining callers). FreeMemory's registry cross-check now
reuses the slot its own Sam3DSRegLookup already found, on both
the mismatch path (Memory.cpp:1055) and the hit path (:1060) —
the second full probe per hit free is gone. Same treatment on
ResizeMemory's realloc-bypass path (:1159), which had the same
lookup-then-remove shape. No guard check was weakened, reordered
or removed: header/registry/neighbour validation, skip behaviour,
counters and log lines are all exactly as before.

## 5. B19 strings / banner

All NEW prints say B19 (LOADTIMER, UPLOADTIMER, STREAMTIMER, the
B19SUB suffix, and the modified STAGE line). Existing B18 lines
(REGWINDOW open/close prefix, LOAD begin/brushes/entity lines,
FREEGUARD lines) keep their B18 tags so existing log tooling keeps
matching. The global build banner was NOT touched (convergence
owns numbering — _strLogFile in SeriousSam.cpp and the
BootMark3DS.cpp ctor banner still say build18).

## Risks

- Timer overhead: FreeMemory now pays 2 svcGetSystemTick calls per
  free (guard sub-timer) plus, on the hit path, the removal is
  cheaper than before (WIN 2 nets against it). svcGetSystemTick is
  a bare SVC, but at ~129k frees/load the guard_ms figure itself
  will show whether this instrumentation is material; it can be
  compiled down to window-only timing in B20 if it is.
- Sam3DSStage's line format changed (tag + ms suffix) — any
  external log parser keyed on `SAM3DS B18 STAGE` needs updating
  at convergence.
- The `boot` baseline depends on Sam3DSLoadMark being the first
  timer call; if convergence adds an earlier mark (e.g. in the
  BootMark ctor), t values shift to that earlier baseline — dt
  values are unaffected.
- Upload/stream counters are process-cumulative while the memory
  sub-timers are window-scoped; the notes above state which is
  which so the B19 log is not misread.
- Full link unverified by this lane due to the BAR lane's
  in-progress LoadingHook.cpp failure (see header). All five
  domain TUs compile individually.
