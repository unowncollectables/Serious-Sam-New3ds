# SERIOUS SAM — Build 35 PARLOAD same-shape scratch audit

**Scope:** research only, no code changed. Source tree audited:
`phase2/build34/Sources/` (the B34 tree that crashed; all `file:line`
below are B34 line numbers). Demanded by
`hardware-verdict-build34.md` §4 item 1: *"the same-shape audit of
every file-static scratch reachable from `ParWorkerProc`."*

**Method:** `ParWorkerProc` traced by hand through every callee;
every file-static, function-local static, non-const global, template
static and shared counter on those paths was grep-censused in its
translation unit and classified. A site is **RACY** only if it is
(1) mutable, (2) shared by more than one thread, and (3) actually
reachable with two PARLOAD threads (2 workers on cores 1/2, plus
the main thread, which also loads via the steal/help path) inside
it at once. Sites a fix crew must not have to re-derive are
**ACQUITTED** with the one-line reason inline.

**Counts: 42 site-groups censused — 14 RACY, 23 ACQUITTED,
5 UNDECIDED.** Of the 14 racy, 1 is the convicted crash (R1+R2 are
one workspace), 1 is a real correctness race (R4), 2 are conditional
on a config/build flag (R3, R7), 2 can corrupt shared buffers (R5,
R6), and the rest are telemetry/state counters whose races lose or
garble diagnostic data rather than game data.

---

## (a) Call graph from ParWorkerProc

```
Engine/Base/ParallelPreload.cpp:621  ParWorkerProc(void*)
├─ waits on _bParGo (driver gate), then loops:
├─ :589 ParRATryAdvance() → :512 ParRAFillOne(iItem)
│    ├─ ExpandFilePath (Stream.cpp) → ExpandFilePath_read (Stream.cpp:1728)
│    │    → UNZIPGetFileIndex / UNZIPIsFileAtIndexMod (Unzip.cpp, _azeFiles read)
│    ├─ UNZIPOpen_t (Unzip.cpp:926) [Sam3DSZipGuard] → inflateInit2 [zip_csLock]
│    ├─ Sam3DSRAHandleCached / Sam3DSRAHasRoom / Sam3DSRAPublish (Unzip.cpp, _lockRA)
│    ├─ UNZIPReadBlock_t (Unzip.cpp:1081) → Sam3DSRATryRead / inflate [zip_csLock]
│    └─ UNZIPClose (Unzip.cpp:1199) [Sam3DSZipGuard]
├─ :338 ParClaimNext()  (atomic _iParNext, _lockParClaim)
└─ :298 ParLoadItem(pItem)
     ├─ CPrintF (Console.cpp:270) → CTString::VPrintF (CTString.cpp:479) ⚠ R5
     ├─ ParCtxPush/Pop (ParallelPreload.cpp, _lockParCtx)
     └─ CSerial::Load_t (Serial.cpp:60) → CTFileStream::Open_t (Stream.cpp:995)
          │    → ExpandFilePath, UNZIPOpen_t/ReadBlock_t/Close (as above)
          └─ virtual Read_t — dictionary kinds are ONLY .tex / .mdl
             (ParallelPreload.cpp phase 1: kind set at :838/.tex and
              :858/.mdl; every other extension stays iKind=0/state 4
              and is never loaded by a worker; serial mirror at
              Stream.cpp:892-894)
             │
             ├─ KIND 1 — CTextureData::Read_t (Texture.cpp:760)
             │    ├─ Clear() (sets Texture.cpp:57 _bExport=FALSE, A11)
             │    ├─ CTStream reads (per-stream object, own zip buffer)
             │    ├─ CAnimData::Read_t (Base/Anim.cpp — per-object, no statics)
             │    ├─ BAST chunk → _pTextureStock->Obtain_t (Stock.cpp,
             │    │    _lockStockAll) → nested CTextureData::Load_t (recursion)
             │    ├─ FXDT/FXBF/FXB2 → CTextureEffectGlobal ctor
             │    │    (TextureEffects.cpp:3390, per-object) + AllocEffectBuffers
             │    ├─ helpers: Convert / RemoveOversizedMipmaps /
             │    │    DetermineInternalFormat / IsTransparent / IsGray /
             │    │    IsEqualized (Texture.cpp, pure per-object)
             │    ├─ AdjustBitmapColor (Graphics.cpp:2541, pure)
             │    ├─ MakeMipmaps (Graphics.cpp:501) → FilterBitmap
             │    │    (Graphics.cpp:1332) ⚠ R7 — only if tex_iFiltering≠0
             │    ├─ Sam3DSTexTag (Memory.cpp, try-locked registry, A9)
             │    ├─ upload tail: DEFERRED while window open
             │    │    (Texture.cpp:1145-1151 Sam3DSParDeferUploads →
             │    │     Sam3DSParRecordDeferred, per-item list) — workers
             │    │     never call SetAsCurrent/UploadTexture_CTR (A13)
             │    └─ Sam3DSPrepMaybeEnqueue (Texture.cpp:736) — no-op
             │         stub, TEXPREP lane closed in B34 (A14)
             │
             └─ KIND 2 — CModelData::Read_t (Model.cpp:1286)
                  ├─ _bHasAlpha = FALSE (Model.cpp:1290) ⚠ R4
                  ├─ ModelMipInfo::Read_t (Model.cpp:904), ModelPolygon::
                  │    Read_t (:514), ModelPolygonVertex::Read_t (:489)
                  ├─ MappingSurface::Read_t (Model.cpp:689) → _bHasAlpha=TRUE
                  │    (:712) ⚠ R4; per-surface CStaticArrays are per-object
                  ├─ patches (STMK/PTC2) → CModelPatch::Read_t (Model.cpp:265)
                  │    → CTextureObject::SetData_t (Texture.cpp:1903)
                  │    → _pTextureStock->Obtain_t → nested texture load
                  ├─ filename reads → operator>>(CTFileName)
                  │    (FileName.cpp:262) → convertFromWin32 ⚠ R6
                  │    + Sam3DSNoteFileNameRead (Memory.cpp) ⚠ R11
                  ├─ collision boxes / attached positions / CAnimData::Read_t
                  │    (per-object)
                  └─ PrepareModelForRendering(*this) (Model.cpp:1757)
                       → RenderModel_View.cpp:555
                       ├─ _pfModelProfile / _pfWorldEditingProfile
                       │    Start/StopTimer (:559-567) ⚠ R3
                       └─ PrepareModelMipForRendering (:423)
                            ├─ qsort(..., qsort_CompareSurfaceDiffuseTypes
                            │    :358) — pure comparator (A2)
                            └─ PrepareSurfaceElements (:258) ⚠ R1/R2
                                 _atri/_atriDone (:195-196), strip counters
                                 (:184-192) — THE B34 CRASH

Cross-cutting, reached from almost every node above:
  AllocMemory / FreeMemory / GrowMemory (Memory.cpp) ⚠ R8/R9/R14, A9
  CTFileStream::Open_t/Read_t/Close (Stream.cpp) ⚠ R10, A10
  CPrintF / ThrowF_t / CTStream::Throw_t (A6/A7, but formatting is R5)
  Stock Obtain_t/Release (Stock.cpp, _lockStockAll, A4)

NOT reachable from ParWorkerProc (verified, see A16–A18): sound
loading, brush loading, ska/mesh/skeleton/animset loading. The
dictionary contains only .tex/.mdl; sounds are obtained from
Entity/EntityProperties/SoundObject during state/entity reading,
brushes are read in WorldIO after DictionaryPreload_t returns, and
ska stocks are obtained from ModelInstance/ReplaceFile at entity
creation. The PARLOAD driver joins all workers
(ParallelPreload.cpp:1062 threadJoin) before DictionaryPreload_t
returns, so all of those run serially on the main thread with no
worker alive.
```

---

## (b) Site table

### RACY — must fix (or be covered by the crash fix's lock)

| # | Site (file:line) | What / who touches it | Why it races | Fix shape |
|---|---|---|---|---|
| R1 | `Engine/Models/RenderModel_View.cpp:195-196` — `static CStaticArray<Triangle> _atri, _atriDone` | Scratch triangle arrays. Written/read by `PrepareSurfaceElements` (:258: `Clear(); New(n);` at :278-281, dump loop reads `_atriDone[itri]` at :348-352, final `Clear()` :362-363) and helpers `GetNeighbourTriangleVertices` (:197), `GetNextStripTriangle` (:226), `GetFirstTriangle` (:246) | **THE B34 CRASH.** Two workers in `PrepareModelForRendering` (via `CModelData::Read_t`) interleave `Clear()/New()` and the dump loop; one dereferences the other's just-cleared array (`sa_Array==NULL`, FAR 0, verdict §1.2) | Mutex around the whole `PrepareModelForRendering`, or per-worker scratch. Either covers R1–R3 together |
| R2 | `Engine/Models/RenderModel_View.cpp:184-192` — `_ctSurfaces, _ctTriangles, _ctStrips, _ctMaxStripLen, _ctMinStripLen, _fTriPerStrip, _fTriPerSurface, _fStripPerSurface, _ctStripStartFailed` | Strip-builder counters/statistics, mutated throughout `PrepareSurfaceElements` (:259, :271, :291, :335-341, :355-357) and `GetNeighbourTriangleVertices` (:223 `_ctStripStartFailed++`) | Same workspace as R1: concurrent prepares corrupt each other's counts and the derived per-surface statistics even where no pointer is dereferenced | Same fix as R1 (they are one workspace; do not split) |
| R3 | `Engine/Models/RenderModel_View.cpp:559,560,566,567` — `_pfModelProfile` (`Engine/Models/ModelProfile.cpp:22`) and `_pfWorldEditingProfile` (`Engine/World/WorldEditingProfile.cpp:22`) Start/StopTimer inside `PrepareModelForRendering`; internals `CProfileForm::StartTimer_internal/StopTimer_internal` (`Engine/Base/Profiling.cpp:228,246`) mutate `pf_aptTimers[i].pt_tvStarted/pt_tvElapsed`, `pf_ctRunningTimers`, `pf_tvOverAllStarted/Elapsed` and globals `_tvStartEpsilon/_tvStopEpsilon/_tvCurrentProfilingEpsilon` (`Profiling.cpp:69-76`) | The shared-state shape the verdict (§4.1) explicitly names: *"The lock must cover the whole prepare, including the profile-timer calls inside it"* | **Currently compiled out:** `Engine/Base/ProfilingEnabled.h` sets `TIMER_PROFILING 0` (literal, no `#ifndef` guard), so Start/StopTimer are empty inlines in B34. The race is latent, not live — but any profiling re-enable makes two workers overwrite each other's `pt_tvStarted` and drive `pf_ctRunningTimers` negative | No separate fix needed **iff** the R1 lock covers the whole prepare including these calls (verdict's requirement). Acquit in writing only under that condition |
| R4 | `Engine/Models/Model.cpp:57` — global `BOOL _bHasAlpha` (not file-static, TU-global) | Written `=FALSE` at `CModelData::Read_t` start (:1290), written `=TRUE` by `MappingSurface::Read_t` (:712) for translucent/add/multiply surfaces, read once at `Read_t` end (:1753 `md_bHasAlpha = _bHasAlpha`) | Two workers loading two models interleave reset/set/copy: a model with alpha surfaces can be stamped `md_bHasAlpha=FALSE` (other worker's reset/copy wins) or an opaque model stamped TRUE. Wrong render flag per model — correctness race, no crash | Per-worker split is trivial: make it a local in `CModelData::Read_t` passed to / returned from `MappingSurface::Read_t`, or a member scratch on the `CModelData` being read. (A prepare-mutex does **not** fix this — the race is in Read_t, outside Prepare) |
| R5 | `Engine/Base/CTString.cpp:482-483` — function-local statics `static INDEX _ctBufferSize; static char *_pchBuffer` in `CTString::VPrintF` (:479) | The one formatting buffer for every `CTString::PrintF/VPrintF` — and therefore for `CPrintF` itself (`Engine/Base/Console.cpp:270-283` formats into a local CTString via VPrintF **before** taking the console lock in `PutString`) | Workers call CPrintF constantly (ParLoadItem begin/end, TEXCHK seams Texture.cpp:906, RA lines, …) and main prints too. Concurrent VPrintF: one thread's `_vsnprintf` writes the shared buffer while another copies it out (`(*this)=_pchBuffer`), and the grow path (`GrowMemory`, :501) can reallocate the buffer under the other thread. Garbled log lines at best; use-after-realloc at worst | Per-thread buffer (the pattern already used for the 3DS throw buffers, A7), or format under the console lock. Per-thread fits — VPrintF is also called outside CPrintF |
| R6 | `Engine/Base/FileName.cpp:37-39` — function-local statics in `CTFileName::convertFromWin32`: `static const char *dirsep; static size_t seplen; static char buf[MAX_PATH]` (source comment literally says *"This is NOT thread safe, fyi"*) | Converts every filename read from a per-file stream: `operator>>(CTStream&, CTFileName&)` (`FileName.cpp:293`) calls it; model patch names (`CModelPatch::Read_t`, Model.cpp:265) and any other filename field in a .mdl/.tex stream go through it (per-file streams run with dictionary mode off) | Two workers converting two filenames at once overwrite `buf` while the other is still constructing its CTString from it → wrong/garbled filename → wrong stock lookup or spurious load failure. `dirsep/seplen` lazy init is a second, same-value race in the same lines | Stack buffer (MAX_PATH on a 1 MB worker stack is fine) or per-thread buffer; initialise dirsep/seplen at engine init |
| R7 | `Engine/Graphics/Graphics.cpp:1212` `extern "C" ULONG aulRows[2048]`, `:1196-1210` globals `mmMc/mmMe/mmMm/mmEch/mmEm/mmCm/mmInvDiv` (+`mmAdd`), `:1215` `static INDEX iLastFilter` + `GenerateConvolutionMatrix` (:1216) | Filter scratch for `FilterBitmap` (:1332), reached from texture load only via `MakeMipmaps` (Graphics.cpp:501 → :527/:531) when filtering is on. The ARM build takes the portable C++ branch (:2273 `#else`), which uses `aulRows` as its temp row buffer and reads the `mm*` matrix | **Conditional:** `CTextureData::Read_t` computes `iTexFilter` from `tex_iFiltering` (Texture.cpp:1063-1065), whose default is 0 (`Engine/Graphics/GfxLibrary.cpp:139`) → FilterBitmap is not called and this is dead in the default config. But `tex_iFiltering` is a *persistent user* shell variable (`GfxLibrary.cpp:1249`), so a saved config with filtering ≠0 makes two workers filter two textures through one `aulRows` simultaneously → corrupted mipmaps. `iLastFilter` check-then-regenerate is a second race in the same call (mitigated only because all workers in a window use the same iFilter value) | Mutex around FilterBitmap, or per-worker `aulRows`/matrix. If the crew instead proves the shipped config can never set tex_iFiltering≠0, acquit in writing with that proof — see U4 |
| R8 | `Engine/Base/Memory.cpp:348-353` — `sam3ds_bigSize/bigCaller[8], sam3ds_bigHead, sam3ds_ctBigAllocs, sam3ds_ulBigLargest, sam3ds_ulBigLargestCaller`, written by `Sam3DSNoteBigAlloc` (:557) with **no lock** | Big-allocation forensics ring, fed from `AllocMemory` (:135) and the interposed `operator new/new[]` (:640s) — i.e. from every allocation on every thread | Workers allocate constantly: concurrent ring writes interleave head/slot updates (lost or mismatched size/caller pairs, wrong "largest"). Telemetry only — but it is the ring `Sam3DSAllocFailReport` reads on OOM, i.e. it garbles exactly when needed most | Atomic/try-lock like the registry (A9), or accept and acquit in writing as best-effort telemetry |
| R9 | `Engine/Base/Memory.cpp:442` — `sam3ds_ullIOBytesTotal`, `+=` in `Sam3DSIONoteRead` (:445-449), no lock | IOTIMER payload counter. Called from `CTFileStream::Read_t` (Stream.cpp:1223, loose files) and from `UNZIPReadBlock_t`'s inflate loops (Unzip.cpp, the two `Sam3DSIONoteRead(slRead)` sites inside the zip-lock sections) | Loose-file reads by two workers race the `+=` (the zip-path calls are incidentally serialised by zip_csLock; the Stream.cpp call is not). Lost counts only | Atomic add (`__sync_fetch_and_add`) or acquit as telemetry |
| R10 | `Engine/Base/Stream.cpp:64-66` — `sam3ds_ctStreamOpens, sam3ds_ullStreamSlurpBytes, sam3ds_ullStreamInflateTicks`, mutated unlocked in `CTFileStream::Open_t` (:1029-1031 `+=`, :1066 `++`); plus `Stream.cpp:91` `_ulVirtuallyAllocatedSpace`, decremented unlocked in `CTFileStream::Close` (:1172 — its increment exists nowhere in the tree; the value is read only by a commented-out print) | STREAMTIMER telemetry for every stream open, on every loading thread | Two workers opening files concurrently lose increments (non-atomic RMW on all three counters). Telemetry only | Atomic adds, or acquit as telemetry in writing |
| R11 | `Engine/Base/Memory.cpp:798-801` — `sam3ds_iReadCtxEnt, sam3ds_strReadCtxClass, sam3ds_strReadCtxProp, sam3ds_pvReadCtxDst` | FreeMemory-guard read-context globals. Written unlocked by `Sam3DSNoteFileNameRead` (:829) — called from `operator>>(CTFileName)` (FileName.cpp:270) on **every** filename read, i.e. by every worker — and by `Sam3DSSetReadEntity/SetReadCtx` (entity reading) | Under PARLOAD the context is whichever worker read a filename last: a guard catch during the load can be attributed to the wrong file/model — the exact misattribution patch 22 (Build 16) built this mechanism to eliminate, re-entering through the parallel door. Diagnostic integrity only; no game-data effect | Per-thread context, or suppress NoteFileNameRead while a preload window is open |
| R12 | `Engine/Base/ParallelPreload.cpp:509-510` — `static volatile SLONG _slRAFillMs` (`+=` at :557) and `static INDEX _ctRABracketSkips` (`++` at :536) in `ParRAFillOne` | Readahead telemetry inside PARLOAD itself. `ParRAFillOne` is executed by workers **and** the main thread (priming + consumer help) concurrently | Non-atomic RMW from up to 3 threads → lost fill-ms / lost skip counts in the window-end line (:1071). Telemetry only | Atomic adds, or move the adds under `_lockParClaim` |
| R13 | `Engine/Base/ParallelPreload.cpp:166` — `SParItem::iRAState` / `iRAToken` fields | Per-item readahead state, but touched by **three** roles with no lock: the filler writes `iRAState=2/1`, `iRAToken` (:516, :562); a *different* thread passing over the item in `ParRATryAdvance` writes `iRAState=2` (:603-604); the consumer writes `iRAToken=-1, iRAState=4` after consume (:1005-1006). Only `iState` has a publish barrier (`__sync_synchronize` in ParLoadItem) | A filler can publish after the consumer's drop check has passed (token still −1 at check time), leaving a published RA buffer that is only reclaimed at `Sam3DSRAWindowEnd` (bounded leak, freed there); `iRAState` transitions can be lost/duplicated (double-fill is caught by the RA table's dup check under _lockRA, A8). No crash shape found; the state machine is racy-but-bounded | Low severity. Either guard the token/state handoff with `_lockParClaim`, or acquit in writing citing the window-end cleanup bound |
| R14 | `Engine/Base/Memory.cpp:265-282` — FREEGUARD counters `ctB16FreeGuardSkipped, ctB16FreeGuardLogged, ctB16NeighbourLogged, ctB16SkipInsane, ctB16SkipRegsize, ctB16SkipNeighbour, ctB16CtRegmiss` (registry-miss/mismatch counters at :1208ff are under the registry try-lock; the header-insane path at :1183-1184 and the neighbour/log-cap counters are **not**), and `:538-543` sub-timer accumulators `sam3ds_ullGuardTicks/ctGuardCalls, sam3ds_ullAllocRegTicks/ctAllocRegCalls, sam3ds_ullTexUntagTicks/ctTexUntagCalls` written by the `Sam3DSSubTimer` destructor (:545-555) on every guarded Alloc/Free/Untag | Guard/telemetry accounting inside `FreeMemory`/`GrowMemory`, called from all loading threads | Concurrent `++`/`+=` lose counts; the log-cap counters (`<64`, `<32`, `<8` checks) can overshoot their caps by a few lines under contention. No decision in the guard itself reads these counters — verdicts (skip/proceed) come from the locked registry + header checks (A9) | Atomic adds, or acquit as telemetry in writing |

### ACQUITTED — with the one-line reason

| # | Site (file:line) | Reason |
|---|---|---|
| A1 | `RenderModel_View.cpp:52-113` render statics (`_eAPI, _bForceTranslucency, _ulMipLayerFlags, _avtxMipBase/_atex*/_anor*/_acol*` and Fogy/Haze/Srf/Shad arrays, raw pointers `pcol*/pvtx*/pnor*/ptex*/pshd*/ptx1*/pooq*/puwSrfToMip, _ulColorMask, _ctAllMipVx/_ctAllSrfVx, _bFlatFill, _slLR.._slAB, _vViewer/_vViewerObj/_vLightObj`; const `mmRounder/mmF000/f2/f05`) and `:571-582` `_icol/_acol[]`, `:650-652` `_vFViewerObj/_vHDirObj/_fFogAdd*/_fHazeAdd` | Not referenced by the prepare range (:184-575, verified by grep): only render functions and `ResetVertexArrays`/`Models_ClearVertexArrays` touch them; the latter is called from GfxLibrary cleanup (main thread). Render-thread-only in practice |
| A2 | `RenderModel_View.cpp:358` `qsort_CompareSurfaceDiffuseTypes` + the `qsort` call at :470 | Comparator is pure (reads only its two `MappingSurface` arguments, no static/global state); newlib `qsort` is reentrant; two workers sort *different* models' per-object arrays — the same model's array has exactly one loader (A4/A21) |
| A3 | `ParallelPreload.cpp` core state: `_aParItems/_ctParItems` (:173-174), `_iParNext` (:175), `_bParActive/_bParDefer/_bParGo` (:176-178), `_aParCreating[16]` (:183), `_aParCtx[8]` (:215), locks `_lockParClaim/_lockParCtx/_lockStockAll` (:180-181, :192), probe statics `_bParProbed/_bParCoreGranted/_bParProbeRan/_aParProbeStack` (:656-659) | Designed for this concurrency: claim index is `__sync_fetch_and_add`; item table is written by the main-thread driver before `_bParGo` release and read-only after; creating-table and ctx-table are only touched under their LightLocks; per-item outcome is published with `__sync_synchronize` before `iState` flips; probe runs once, on the main thread, before workers exist |
| A4 | `Engine/Templates/Stock.cpp` — `CStock_TYPE::Obtain_t/Release/FreeUnused` and the texture/model stock name tables + containers | On PLATFORM_3DS every entry point takes the one recursive `_lockStockAll` (via Sam3DSStockLock/Unlock); the lock is never held across `Load_t` or `Sam3DSParEnsureLoaded`, so nested obtains (texture BAST, model patches) cannot deadlock or race the tables. `CSerial::ser_ctUsed` MarkUsed/MarkUnused on these paths happens under that lock |
| A5 | `Engine/Templates/NameTable.cpp:137` — `static BOOL _bExpanding` (shared by *all* name-table instantiations) | Every `Add` reachable during the window is a stock-table Add under `_lockStockAll` (A4), which serialises `Expand()`; per-file streams run with dictionary mode off, so their private name tables are never Added to during a load. **Latent:** any future un-locked name-table Add during a window re-opens this — the flag is global, not per-table |
| A6 | `Engine/Base/Console.cpp` — `CConsole` state (`con_strBuffer, con_strCurrent, con_fLog, con_atmLines`, …) and capture globals `con_bCapture/con_strCapture` (:33-34) | `PutString` (:199) takes `CTSingleLock(&con_csConsole)` (Console_internal.h:29) around all of it; `CPrintF`'s *formatting* is the racy part, and that is R5, not this row |
| A7 | Throw buffers: `Engine/Base/Stream.cpp:375` `CTStream::Throw_t` static and `Engine/Base/ErrorReporting.cpp:187` `ThrowF_t` static; `ErrorReporting.cpp:39` `_bInFatalError` | On PLATFORM_3DS both throw functions use a per-throw `new char[]` (the shared static exists only in the `#else` branch — the B21 fix for exactly this shape). `_bInFatalError` only arbitrates which dying thread reports first; the process is terminating either way |
| A8 | `Engine/Base/Unzip.cpp` — `_azeFiles` (:210), `_azhHandles` (:212) + lock statics (:225-226), `zip_csLock` (`Engine/Engine.cpp:64`), RA cache `_aRASlots[64]` and all RA counters (:292-309) + `_lockRA` (:293) | `_azeFiles` is read-only after InitStreams mounts the archives. Handle slot allocation and close run under `Sam3DSZipGuard` (RAII, throw-safe); each handle's `zh_zstream/zh_fFile/zh_pubBufIn` is owner-thread-only, and every actual `inflate/inflateInit/inflateEnd` call is serialised by the global `zip_csLock` (ReadBlock :1121 CTSingleLock; Open and `CZipHandle::Clear` :184 likewise). Every RA table/counter access is under `Sam3DSRAGuard(_lockRA)`; published buffers are immutable and refcount-pinned across the unlocked memcpy in `Sam3DSRATryRead` (:509). One residual: see U1 |
| A9 | `Engine/Base/Memory.cpp` — allocation registry `sam3ds_regPtr/Field/Req/Caller[65536]` + registry counters (:250-264) and TEXHIT table `sam3ds_texBase/Size/Label/Stale[4096]` + counters (:690-696) | All accesses go through `Sam3DSRegGuard` — a *try*-lock on `sam3ds_lockReg` (:302-313); contention degrades that one operation to header-only checks and bumps `sam3ds_ctRegLockSkip`, by design (B21). `sam3ds_bRegActive` is toggled only by the main thread at load-window boundaries |
| A10 | `Engine/Base/Stream.cpp:93` `_plhOpenedStreams` (+ `:89` `_bThreadCanHandleStreams`) | On 3DS `THREADLOCAL` is a plain global (`Engine/Base/ThreadLocalStorage.h:19`) — the port already knew: every list mutation (Open_t :1063, Create_t, memory-stream sites, Close) is wrapped in `_lockSam3DSOpenedStreams` (:105-115). `_bThreadCanHandleStreams` is set once at engine init and only read during the window |
| A11 | `Engine/Graphics/Texture.cpp:57` — `static BOOL _bExport` | Every write reachable during a load writes the same value FALSE (`CTextureData::Clear` :250, called at Read_t entry); the only TRUE writer is `Export_t` (:1307), an editor/export path never entered during a preload window. Same-value writes cannot diverge a reader |
| A12 | Config/shell globals read in the load paths: `GfxLibrary.cpp` `tex_iFiltering/tex_iDithering/tex_bColorizeMipmaps/tex_bProgressiveFilter/…` (:127-142), `mdl_bFineQuality/mdl_bCreateStrips/…` (:201-213), `gap_bAllowSingleMipmap/…` (:183-198), `_slTexSaturation/_slTexHueShift` (:298-299); `Texture.cpp:60` `TS` (TextureSettings); `_pGfx` fields (`gl_eCurrentAPI, gl_ctRealTextureUnits, gl_pixMaxTextureDimension`); constant tables `avGouraudNormals` (`Engine/Models/Normals.cpp:21`), `aubGouraudConv` (`GfxLibrary.cpp:105`, built once at :962 during gfx init), `PaletteColorValues` (`Model.cpp:60`), `_acolMips/ulDither*/aiFilters` (`Graphics.cpp:544,613-631,1187`) | Written only at gfx init / by console commands, never by any load-path code; during the window they are read-only snapshots (the tables are compile-time or init-time constants). The one self-write, `tex_iEffectSize = Clamp(tex_iEffectSize,…)` in `SetAsCurrent`, is main-thread upload path only and idempotent |
| A13 | `Engine/Graphics/Gfx_wrapper_CTR.cpp` upload/backend state: texture registry `CTR_aTex[1024]/CTR_ulNextTexName/CTR_apBoundTex` (:841-843), all draw state (:56-83, `CTR_afProj/View/TexMtx, CTR_pvtxArray, …`), staging ring `CTR_pubStage/CTR_slStage*` + fence counters (:533-590), ORIENT state (:1395-1397), `CTR_iTexArmApplied` (:854), `CTR_ctDeepChk` (:855), upload counters `CTR_ullUploadTicks/CTR_ctUploadCalls/CTR_ctUploadLevels/CTR_ullUploadPaddedTexels` (:1680-1683), `_tpCurrentCTR/CTR_bNPOTWarned` (:1225-1226), and the function-local static log counters inside `UploadTexture_CTR`/`ctr_GenerateTexture`/`CTR_SetTexture`/`CTR_EmitState` (`ctB6UploadDropped` :2161, `ctB16TexPadLogged` :2198, `ctF1Uploads` :2254, `ctTexChkLogged` :2393, `bF2UploadSynced` :2571, `ctB7GenLogged` :1630, `ctB7BindBad` :2643, `ctEmitBindLogged` :967, `bF2DrawSynced` etc.); plus `GFX_iActiveTexUnit` (`Gfx_wrapper.cpp:55`) | During a preload window **no worker ever uploads**: `Read_t`'s tail defers (`Texture.cpp:1145-1151`), and the deferred uploads are performed by the consumer — the main thread — via `CTextureData::Sam3DSUploadIfWanted` (:1176) → `SetAsCurrent` → `gfxGenerateTexture/gfxSetTexture/gfxUploadTexture`. So the entire CTR backend is single-threaded (main) for the whole window, by the PARLOAD design. **Tripwire:** `Sam3DSParRecordDeferred`'s fallback (`ParallelPreload.cpp:284-293`) uploads *immediately* if the calling thread has no current item — if that fallback ever fired on a worker, this whole row flips to RACY. See U5 |
| A14 | Texture-prep lane: `Gfx_wrapper_CTR.cpp:1780-1797` `CTR_aPrep[512], CTR_lockPrep, CTR_ulPrepSeq, CTR_thrPrep, CTR_ctPrep*` etc. | Compiled out in B34: `SAM3DS_TEXPREP` defaults to 0 (`TexPrep_CTR.h:47-49`); `Sam3DSPrepMaybeEnqueue` returns before evaluating (Texture.cpp:736ff), Enqueue/Cancel/Start/Stop are no-op stubs (Gfx_wrapper_CTR.cpp:2113ff), `CTR_bPrepEverStarted` is never set so `UploadTexture_CTR`'s claim block never runs, and the driver still calls `Sam3DSTexPrepStop()` first thing (ParallelPreload.cpp:735) as belt-and-braces. If the lane is ever re-opened (`-DSAM3DS_TEXPREP=1`), this row must be re-audited — the machinery below the gate is designed around `CTR_lockPrep`, but it was not audited here |
| A15 | `Engine/Graphics/TextureEffects.cpp:89-99` — `bTableSet, _ptdEffect, _ptdBase, _ulBufferMask, _iWantedMipLevel, _pubDrawBuffer, _pswDrawBuffer, _pixTexWidth/Height, _pixBufferWidth/Height, ulRNDSeed` (+ the `mm*` asm constants) | Effect *rendering* scratch, used only by `CTextureEffectGlobal::Animate/Render`. `Read_t`'s FXDT/FXBF/FXB2 chunks only construct the per-object `CTextureEffectGlobal` (TextureEffects.cpp:3390) and allocate per-object effect buffers (`AllocEffectBuffers`, Texture.cpp:415) — they never call Animate/Render. The effect branch of `SetAsCurrent` is main-thread upload path (A13 reasoning) |
| A16 | Sound loading: `CSoundData::Read_t` (`Engine/Sound/SoundData.cpp:131`), decoder loader pointers `SoundDecoder.cpp:39,107` (`_hAmp11lib, _hOV`, set once at decoder init), `SoundDecoder.cpp:589` function-static `iCurrrentSection`, `Wave.cpp` (no statics found) | **Not reachable.** No dictionary item is a sound (kinds are .tex/.mdl only), and neither texture nor model Read_t obtains a sound. `_pSoundStock->Obtain_t` is called only from `Engine/Entities/Entity.cpp:2677`, `Engine/Entities/EntityProperties.cpp:625`, `Engine/Sound/SoundObject.cpp:617` — entity/state work that runs on the main thread after the preload driver has joined its workers (ParallelPreload.cpp:1062) |
| A17 | Brush loading: `Engine/Brushes/BrushIO.cpp:31` `static INDEX _ctPolygonsLoaded` (written :109,133,471), `BrushTriangularize.cpp:33-37,642-643` debug-output statics | **Not reachable from workers.** Brushes are read by `CWorld::ReadBrushes_t` (`Engine/World/WorldIO.cpp:296` `wo_baBrushes.Read_t`) *after* `DictionaryPreload_t()` (:289) has returned — workers joined. During the window the brush dictionary preload loads only its textures/models, through the paths already covered |
| A18 | Ska loading: `Engine/Ska/Mesh.cpp:48` `static CStaticArray<SortArray> _aSortArray` (+ pure comparator `qsort_CompareArray` :121, used by `CMesh::Read_t`'s optimisation pass), `Engine/Ska/Skeleton.cpp:29` `static CStaticArray<SkeletonBone> _aSortArray`, `Engine/Ska/AnimSet.cpp:33-38` `aiRemFrameTable, aangAngles, bAllRotations` | **Not reachable from workers** — same-shape hazards, wrong door. Nothing in `CModelData::Read_t` or `CTextureData::Read_t` obtains a mesh/skeleton/animset/shader; those stocks are obtained only from `ModelInstance.cpp:335-362` and `ReplaceFile.cpp:572ff` (entity/model-instance creation, serial main thread). Flagged here so the crew does not mistake them for PARLOAD sites — and so they are first in line if ska files ever enter a preload dictionary |
| A19 | `Engine/Base/ProgressHook.cpp:29-33` — `_pLoadingHook_t, _phiLoadingInfo, tvLastUpdate, bTimeInitialized` | `CallProgressHook_t`/`SetProgressDescription` are called only by the main thread (driver consume loop ParallelPreload.cpp:954, serial body Stream.cpp:889, WorldIO stage code); workers never call them |
| A20 | `Engine/Graphics/Gfx_CTR.cpp:57` — `CTR_gLoadCounts` | Single writer during the window (the main-thread driver, ParallelPreload.cpp:942-953,1055; WorldIO outside windows); the witness sampler thread reads it lock-free (Gfx_CTR.cpp:1299-1305) by design — torn scalar reads can only produce a one-sample wrong bottom-bar/sampler number |
| A21 | Per-object / per-call state (general acquittal): all `CModelData`/`CTextureData` members incl. their `CStaticArray`/`CDynamicArray` fields; `md_bPreparedForRendering` (RenderModel_View.cpp:558 check); the *local* `CStaticArray<INDEX> aiMdlToMip` (RenderModel_View.cpp:446); each `Load_t`'s stack `CTFileStream` and its zip buffer; each zip handle's buffers (A8); `CAnimData` state | Each dictionary object is claimed by exactly one thread (ParClaimNext / steal path both go through the state-0→1 claim under `_lockParClaim`), so per-object scratch has exactly one writer at a time; locals/stack objects are per-call by construction. `md_bPreparedForRendering` is only set by the owning object's own Read_t-end prepare |
| A22 | `Engine/Base/Memory.cpp:841-848` — function-local `static ULONG ulSam3DSHeapBase` in `Sam3DSHeapBase()` (lazy init) | Both racing first-callers compute the identical value from `__malloc_sbrk_base`; a torn first read can only yield 0 (→ the caller's fallback) or the correct base, and the value never changes afterwards. Same-value lazy init |
| A23 | Path/config globals read by `ExpandFilePath_read` (Stream.cpp:1728): `_fnmApplicationPath, _fnmMod, _fnmCDPath, _fnmApp` (Stream.cpp:137-187), `fil_bPreferZips` (:88), `_afnmBase*`/`_afnmNoCRC` lists (:149-160) | Written only in `InitStreams`/mod setup, before any load; read-only for the whole window |

---

## (c) Undecided — could not fully decide, and why

| # | Site | What is missing |
|---|---|---|
| U1 | `Engine/Base/Unzip.cpp:212` `_azhHandles` vs `CStaticArray::Expand` (`Engine/Templates/StaticArray.cpp:50-72`) | `UNZIPOpen_t`'s Push is under `Sam3DSZipGuard`, but `UNZIPReadBlock_t`/`UNZIPGetSize`/`Sam3DSRAKeyOf` hold `CZipHandle&` references into the array **outside** that guard. If a Push ever triggered `Expand`, the array is copied and the old storage `delete[]`d under a concurrent reader (and the copied `z_stream` is a shallow duplicate). It appears unreachable in a window — `CStaticStackArray`'s allocation step is 256, so the first Push pre-allocates 256 handle slots, and concurrent handles are bounded by the thread count (2 workers + main, incl. RA fills on those same threads) — but I found no in-tree proof that no other subsystem opens a zip handle during a window. Crew: either pre-size/assert, or extend the guard, or acquit with the handle-count bound stated |
| U2 | libc `errno` / `strerror` (newlib/libctru, not in this tree) | Workers reach `strerror(errno)` on throw paths (Stream.cpp Open_t failure, Unzip.cpp:163 via PrintF, UNZIPOpen_t). Whether this toolchain's newlib keeps per-thread `errno` (`_errno`/`__errno` via reent) and whether `strerror` returns a shared static buffer cannot be decided from the engine tree. Impact ceiling is garbled error text when two loads fail simultaneously — no state corruption — but the crew should confirm rather than assume |
| U3 | R3's live/latent status in the **B35** build | In the B34 tree `TIMER_PROFILING` is a literal `0` with no `#ifndef` guard (ProfilingEnabled.h), so the profile timers are no-ops as built. I audited the B34 tree only; if B35 flips profiling on for diagnosis, R3 becomes a live race the same build. The verdict's instruction (lock covers the timers) makes this moot if followed — listed here only so nobody acquits R3 unconditionally |
| U4 | R7's trigger in the field | `tex_iFiltering` defaults to 0, but it is a *persistent user* shell variable (GfxLibrary.cpp:1249): a value saved in Nate's on-SD config would survive into every load. Nate's actual config file is not in the tree, so I cannot prove the shipped configuration keeps it 0. Crew: check the config that ships with the build, or fix R7 outright |
| U5 | A13's tripwire — `Sam3DSParRecordDeferred` fallback (ParallelPreload.cpp:284-293) | The acquittal of the whole CTR upload backend rests on "a worker always has a current item on its ParCtx stack, so the immediate-upload fallback never fires on a worker". That holds for every path I traced (ParLoadItem pushes before Load_t; nested obtains inherit the item). I could not formally prove no other window-open caller (e.g. a main-thread obtain between items is safe anyway — main is the uploader) can reach the fallback from a non-main, item-less context. If the crew wants A13 bulletproof, the fallback should assert/log thread identity, or route through the consumer |

---

## Fix-shape summary for the build crew

- **One mutex around `PrepareModelForRendering`** (the verdict's
  option A) closes R1, R2 and R3 in a single move — provided it
  covers the whole function, profile calls included. Per-worker
  scratch closes R1/R2 only; R3 would still need the timers made
  per-thread or left compiled out forever.
- **R4 is outside that mutex's reach** (it lives in
  `CModelData::Read_t` / `MappingSurface::Read_t`) and needs its
  own one-line-class fix: `_bHasAlpha` becomes a Read_t local.
- **R5 and R6 are the same prescription twice**: shared static
  formatting/conversion buffers → per-thread (or stack) buffers.
  Both are pre-existing stock-code shapes that PARLOAD was the
  first thing to parallelise into.
- **R7** is one mutex (or per-worker rows) *if* filtering can be
  non-zero in the shipped config — see U4.
- **R8–R14** are telemetry/state accounting: atomic adds or a
  written acquittal each. None of them can crash or corrupt game
  data on the evidence found; R11 and R13 deserve the written
  acquittal least (diagnostic misattribution / a bounded RA leak).
- Everything in the ACQUITTED table should be acquitted **in
  writing** in the B35 patch notes, per site, so this audit does
  not have to be re-run from scratch — A5, A13 and A14 carry
  conditions (un-locked name-table Adds, the RecordDeferred
  fallback, TEXPREP re-open) that silently void their acquittals
  if the code changes shape.
