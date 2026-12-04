# Game-on allocation audit — Build 16's post-load "Not enough memory!"

**Lane: Build 17 source audit, night shift, Dec 4, 2026. Source audit
first (it shaped the Build 17 instrumentation in patch 23).**

Evidence: Build 16 Azahar log
`night-shift/azahar-run/evidence-20261204-092220/build16.log` —
`REGWINDOW close` at line 1874 (**live=21733 allocations held by the
world at state done**), `LOAD state done / game on` at 1875, LAYOUT
at 1877, four tolerated Book.tex errno misses, then at 1881–1882:

```
FatalError:
Not enough memory!
```

No WORLDCLIP line anywhere after game-on: **no RenderScene was ever
entered**. No size, no caller in the log.

## 0. The fatal's exact shape already names the allocation *family*

The log's message is `Not enough memory!` with **no byte count**.
That string exists at exactly one site in the tree:

- `Engine/Base/Memory.cpp:70` — the non-MSVC `NewHandler(void)`:
  `FatalError(TRANS("Not enough memory!"))`. This is the C++
  **new-handler**, installed by `CMemHandlerInit`
  (`Memory.cpp:82–90`, `_set_new_handler(NewHandler)`). It fires
  when **libstdc++ `operator new` / `operator new[]`** fails
  (its `malloc` returned NULL and the new-handler is invoked).

Every engine `AllocMemory` failure prints the sized variant
instead: `Memory.cpp:109` (`AllocMemory`), `:129` (debug variant),
`:856` (`ResizeMemory`) — all
`FatalError("Not enough memory (%d bytes needed)!", size)`.
`Memory.cpp:63` is the MSVC-only `NewHandler(size_t)`, not compiled
here.

**Conclusion: the failing allocation does NOT go through
`AllocMemory`. It is a C++ `new` / `new[]` expression** — an entity
object, a `CDynamicArray`/`CDynamicStackArray` growth, a stock
object (`CTextureData`/`CModelData`/`CSoundData` are created with
`new` by the stock templates), a `CNetworkMessage` buffer, an
`std::` allocation inside a library TU, etc. That is why Build 16's
log carries no size: the non-MSVC new-handler signature receives
none. Build 17 therefore interposes `operator new`/`new[]` in
`Memory.cpp` (patch 23 §2) so the failing size + caller return
address are printed *before* the same FatalError, and adds the
sized report to the `AllocMemory`/`ResizeMemory` failure paths too.

## 1. The game-on path, stage by stage

`CWorld::Load_t` returns inside
`CNetworkLibrary::StartSession_t` (`Engine/Network/Network.cpp`).
Everything below happens *after* the state-done line, in order:

| stage | site | what runs |
|---|---|---|
| S0 | `Network.cpp:1042–1044` | `ga_World.Load_t` returns → `FilterEntitiesBySpawnFlags` (destroys entities failing the Tourist spawn mask; mostly frees) |
| S1 | `Network.cpp:1056–1063` | `ga_srvServer.Start_t()` — `Engine/Network/Server.cpp:265`: clears the sync-check array, `Server_Init_t`; trivially small (acquitted on sight) |
| S2 | `Network.cpp:1071` | `AddTimerHandler()` |
| S3 | `Network.cpp:1075` | `ga_sesSessionState.Start_t(-1)` (`Engine/Network/SessionState.cpp:193`) → server branch → `Start_AtServer_t`: the local session-state connects; **the server creates the player entity** and the player initialises |
| S4 | `Network.cpp:1100–1104` | `if (shd_bCacheAll) CacheAllShadowmaps()` — gated OFF (see §3); `FreeUnusedStock()` (frees); `FinishCRCGather()` |
| S5 | first `CGame::GameMainLoop`/`GameHandleTimer` tick (`GameMP/Game.cpp:789–793`) | first game tick for **all** entities: MusicHolder starts the level music, enemies/effects run their first-tick code, prediction creates predictors |
| S6 | first `CGame::GameRedrawView` (`GameMP/Game.cpp:2183` area) | `SE_PretouchIfNeeded()` (gated OFF, §3), then the renderer builds the first frame → first `RenderScene` (DrawPort_RenderScene.cpp:1839) — **never reached in Build 16** (no WORLDCLIP) |
| S7 | `SeriousSam/SeriousSam.cpp` DoGame, after GameRedrawView | `CGame::ComputerRender` (NETRICSA) — render only; the NETRICSA *data* load happened at player init in S3 |

The four post-load Book.tex misses fit S1–S4 exactly: each
`CallProgressHook_t` in StartSession_t ("starting server" 0/1,
"starting session" 0/1) renders the loading hook, which calls
`RenderMap` → `ObtainMapData` once (§4). So the death is bracketed
**inside StartSession_t or the first tick/view** — Build 17's stage
markers (patch 23 §3) split S0/S1/S3/S4/S5/S6 precisely.

## 2. Ranked suspects (allocations ≥ 256 KB or unbounded)

### #1 — Player-init precache burst (S3) — HIGHEST suspicion
Player creation runs `CPlayer::InitializePlayer`
(`Entities/Player.es:4296`): animator init, view init, and
`CPlayerWeapons::InitializeWeapons`
(`Entities/Player.es:4498–4501`), fed by
`CPlayerWeapons_Precache` (`Entities/PlayerWeapons.es:210` ff.),
which precaches **every available weapon's model, textures and
sounds** (knife through cannon: `PrecacheModel` /
`PrecacheTexture` / `PrecacheSound` per weapon), plus the player
model/skin and the NETRICSA message set
(`CCompMessage::Load_t`, `GameMP/CompMessage.cpp:42`, reached from
the player's computer-message init; message/model data for the
computer). Stock obtains create `CModelData` / `CTextureData` /
`CSoundData` with **`new`** — the convicted allocation family —
and texture/model data loads decode whole files. This is a
multi-MB burst of hundreds of allocations landing on a heap that
the just-finished load left holding **21,733 live allocations**
(world + all its textures resident). It is also the first big
thing that happens after state-done, matching "seconds after
game on".

### #2 — First-tick level-music load (S5)
`CMusicHolder` starts the level music on its first tick:
`PlaySound(soMusic, fnNewMusic, …)` (`Entities/MusicHolder.es:206`).
A `CSoundObject` playing a non-streamed sound forces the whole
`CSoundData` into memory (SE1 sound data is read whole; the
library's decode/mixer buffers at
`Engine/Sound/SoundLibrary.cpp:289–290` are boot-time, but the
*sound data itself* loads per sound). Level music is the largest
single sound file in a level's set — a single multi-MB allocation
is exactly the shape that fails on a fragmented, nearly-full heap
while smaller ones still succeed. Via `new` in the stock template
— same family.

### #3 — Predictor creation on the first predicted tick (S5)
`CSessionState` prediction calls `DeletePredictors()` +
`CreatePredictors()` (`Engine/Network/SessionState.cpp:1296–1300`);
`CWorld::CreatePredictors` (`Engine/World/World.cpp:1045`)
**duplicates every will-be-predicted entity**
(`CopyEntitiesToPredictors`) — `new` entity objects plus their
model/state copies. Bounded by the predicted-entity set (player +
movers), so smaller than #1, but it is unbounded-by-design (grows
with entity count) and sits in the same seconds-after-game-on
window.

### #4 — First-frame renderer allocations (S6) — bounded by "never reached"
First `RenderScene` would allocate the renderer's polygon/vertex
working arrays and per-light shadowmaps, and re-touch every
texture (`SetAsCurrent` → CTR upload staging buffers). Ranked
below S3/S5 only because the log proves death happened **before**
the first RenderScene entry marker (WORLDCLIP armed,
`Gfx_wrapper_CTR.cpp:725`). If Build 17's markers show S5
completing and death inside GameRedrawView before WORLDCLIP, this
promotes to #1 for Build 18.

### #5 — Book.tex retry allocations (§4) — real but small
See §4: per-retry allocation is a stock-object obtain + filename/
stream temporaries (KB-scale, not ≥ 256 KB), the failure is not
cached, and only ~4 retries occur post-load before the death.
Cannot itself be the failing ≥ 256 KB allocation; at most a
contributor to fragmentation during the load (404 retries).

### Acquitted on evidence
- **Shadowmap cache-all (S4):** `shd_bCacheAll` defaults `FALSE`
  (`Engine/Graphics/GfxLibrary.cpp:153`, "careful — memory
  eater!") and no override exists in the Azahar SD's
  `Scripts/PersistentSymbols.ini`. The S4 marker + a boot print
  would catch a config change, but as-run it never executed.
- **Pretouch (S6):** `SE_PretouchIfNeeded`
  (`Engine/Engine.cpp:898–904`) returns immediately unless
  `gam_bPretouch` — declared `INDEX gam_bPretouch = FALSE`
  (`Engine/Network/Network.cpp:202`), no config override found.
  It also never ran: death precedes the first GameRedrawView.
- **Sound mixer/decode buffers:** allocated at sound-library init
  (`SoundLibrary.cpp:259`, `:289–290`), i.e. at boot, long before
  the load — the menu already ran with them resident.
- **Server start (S1):** `CServer::Start_t` allocates nothing
  larger than the sync-check array header (Server.cpp:265–285).

## 3. Heap context the audit cannot settle (the run must)

REGWINDOW counted **allocations, not bytes**: 21,733 live at state
done, peak 21,744, out of 116,993 AllocMemory calls in the window.
Total live *bytes* at game-on is unknown, and so is the heap
ceiling in Azahar: the `.3dsx` the harness runs does not carry the
CIA's 178 MB RSF memory profile, so an Azahar-only OOM is a real
possibility that no hardware build has ever been in a position to
confirm or refute (no hardware build survived to game-on before
Build 16, and Build 16's hardware verdict is still Nate's). Build
17's failure report therefore prints `sbrk(0)`, the heap base
(`__malloc_sbrk_base`), the span, and `mallinfo` arena/in-use/free
figures at the moment of failure — those numbers decide whether
this is "heap genuinely full of world" (hardware-relevant) or
"Azahar heap smaller than hardware" (harness artefact).

## 4. Book.tex retry — does it allocate per retry, and does the throw leak?

`ObtainMapData()` (`GameMP/Map.cpp:427`, first request at `:431`)
is called by `RenderMap`, which the loading hook invokes on
**every** progress-hook render (`GameMP/LoadingHook.cpp:154–155`)
and the NETRICSA map page renders (`GameMP/Computer.cpp:770`).
Failure is never cached: `RenderMap` treats `FALSE` as "no map
this frame", calls `ReleaseMapData()`, and the next hook render
starts `ObtainMapData` from the top (booktex-stream-audit §1).

Per retry, before the throw:
- `atoIconsSE[0].SetData_t(...)` → texture stock `Obtain_t`:
  if the `CTextureData` for that name is not yet in the stock, it
  is created with **`new`** and added to the stock *before* the
  file read is attempted; the read then throws at
  `CTFileStream::Open_t` (ENOENT). On later retries the stock
  lookup finds the same (still data-less) object, so the object
  itself is **not** re-allocated per retry — the leak is bounded
  at one stock object per distinct missing filename (here: one,
  Book.tex, since it is the first request and aborts the block).
- The per-retry temporaries that *are* allocated and released each
  time: the `CTFileName`/`CTString` path strings, the
  `CTFileStream` object and its buffers (`AllocMemory`-family,
  KB-scale), freed on the catch path (`Map.cpp:510–514` prints and
  returns FALSE; `ReleaseMapData` nulls the texture objects).
- The throw path itself: `SetData_t`'s partial state is the stock
  object held by the stock (referenced, not leaked — it is freed
  at stock shutdown). No per-retry unbounded growth was found.
  **Verdict: not the OOM cause; at most minor churn.** The honest
  fix for the retry storm (skip the SE set under FIRST_ENCOUNTER)
  remains the cosmetic item Lane I already filed — NOT bundled
  into Build 17, per "fix only if convicted".

## 5. What Build 17 does with this

1. Interpose `operator new`/`new[]`/`delete` in Memory.cpp:
   on failure print site, **requested size, caller return
   address**, `sbrk(0)` watermark, heap span, `mallinfo`, and
   the REGWINDOW live count — *before* the FatalError. Same
   report added to the `AllocMemory` (Memory.cpp:109) and
   `ResizeMemory` (:856) failure paths and to `NewHandler`.
2. A last-big-allocations ring (≥ 256 KB, size + caller, from
   both `AllocMemory` and `operator new`) printed in the failure
   report — names the burst that filled the heap even if the
   failing request itself is small.
3. Stage markers (B17) at S0/S1/S3/S4 boundaries in
   StartSession_t, at Start_AtServer_t return (player in), at
   first GameMainLoop tick, first GameRedrawView entry, after
   pretouch, and first ComputerRender — bracketing the death to
   one stage in the Azahar log.
4. No speculative buffer changes. A fix lands in Build 17 only
   if the instrumented run names a leak / duplicate / oversized
   allocation; otherwise the run's numbers are Build 18's spec.

*End of audit.*
