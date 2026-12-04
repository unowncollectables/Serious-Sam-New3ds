# Book.tex / Stream-Handling Audit — Build 15 fatal after "game on"

**Lane I, night shift, Dec 4, 2026. READ-ONLY audit + fix spec. No engine
source edited, no emulator run.**

Evidence log:
`phase2/night-shift/azahar-run/evidence-20261204-083922/build15.log`
(2,025 lines). Engine tree: `repo/fgs-psvita/Sources/` (fgs working tree,
TFE build: `TFE:BOOL=ON`, `FIRST_ENCOUNTER=1` per
`phase1/build2/engine-build/CMakeCache.txt`; `GameMP/` — including
`Map.cpp`, `Computer.cpp`, `LoadingHook.cpp` — is compiled for both
variants, `Sources/CMakeLists.txt:731-743`; there is no `Game/Map.cpp`).

**Correction to the brief's framing:** the Book.tex misses do not start
after game-on. They start at **line 1293, immediately after
`LOAD begin` / `REGWINDOW open` (lines 1287–1288)**, i.e. during the
world load, and total **404** in the log. Only the *fatal variant* of
the message is post-load. That distinction is the whole diagnosis:
there are two different failures of the same `Open_t`, and only the
second one is fatal.

---

## 1. Who requests Book.tex, and why repeatedly

**Requester (exact call site):**
`Sources/GameMP/Map.cpp:431`, in `ObtainMapData()` (starts
`Map.cpp:427`):

```cpp
atoIconsSE[ 0].SetData_t(CTFILENAME("TexturesMP\\Computer\\Map\\Book.tex"));
```

This is the NETRICSA **map** data loader (the brief's suspect is right
in substance): `ObtainMapData()` loads the Second-Encounter icon set
first (`TexturesMP\Computer\Map\Book.tex`, `Level00–11.tex`,
`PathDot.tex`, `MapBcg*.tex`, `Map.cpp:431-449`), then the
First-Encounter set (`Textures\Computer\Map\…`, `Map.cpp:472-491`). It
is called from exactly one place, `RenderMap()` (`Map.cpp:560`), which
has exactly two callers:

- **Loading screen:** `GameMP/LoadingHook.cpp:154-155` —
  `LoadingHook_t()` calls `RenderMap(&dpHook, ulLevelMask, pphi)` on
  every progress-hook invocation during a world load.
- **NETRICSA computer, map page:** `GameMP/Computer.cpp:770`.

**Why it always fails here:** Book.tex is the *first* file the SE
block requests, and it does not exist in the TFE data set. Verified
firsthand against the Azahar SD image
(`night-shift/azahar-run/user/sdmc/sam3ds/data/`): the five TFE `.gro`
files contain the FE map set only (`Textures/Computer/Map/Level00–14.tex`,
`MapBcgLD/LU/RD/RU.tex`, `PathDot.tex`, all in `1_00c.gro`) — there is
no `TexturesMP/` entry in any of them and no `Book.tex` anywhere.
`CTextureObject::SetData_t` → texture stock → `CTextureData` load →
`CTFileStream::Open_t` throws `char *`; `ObtainMapData`'s catch
(`Map.cpp:510-514`) prints the error and returns `FALSE` — **before the
FE block ever runs**. So in this TFE build the NETRICSA map can never
render, on any platform, with this data set. (A unified-tree quirk:
the SE set is tried first even in a `FIRST_ENCOUNTER` build.)

**Why repeatedly (404×):** failure is not cached. `RenderMap()`
(`Map.cpp:558-564`) treats `FALSE` as "no map this frame": it calls
`ReleaseMapData()` and returns, and the *next* progress-hook call (or
computer render) calls `ObtainMapData()` again from the top, which
fails on the same first file. The loading hook fires throughout the
load, hence misses from line 1293 to the end of the state read,
interleaved with entity/texture load progress — one (or a few) per
hook call, ~404 in total.

**The tolerated (non-fatal) message shape** — all 403 pre-fatal lines:

```
Cannot open file `sdmc:/sam3ds/data/TexturesMP/Computer/Map/Book.tex' (No such file or directory) ()
```

That is `CTFileStream::Open_t`'s ordinary failure throw,
`Stream.cpp:921: `Throw_t("Cannot open file `%s' (%s)", <expanded
full path>, strerror(errno))`, with `CTStream::Throw_t`
(`Stream.cpp:287-…`) appending the empty stream description ` ()`.
The `char *` is caught by `ObtainMapData` (`Map.cpp:510-514`),
`CPrintF`'d, and the game carries on. This is stock behaviour (§3).

---

## 2. The stream system: where the fatal comes from, and which thread

**The check.** `CTFileStream::Open_t`
(`Sources/Engine/Base/Stream.cpp:868-877`):

```cpp
void CTFileStream::Open_t(const CTFileName &fnFileName, ...)
{
  if (!_bThreadCanHandleStreams) {
    ::ThrowF_t(TRANS("Cannot open file `%s', stream handling is not enabled for this thread"),
      (const char *) (CTString&)fnFileName);   // note: UNexpanded name
  }
  ...
```

That is the fatal line in the log verbatim — including the
unexpanded relative path `TexturesMP/Computer/Map/Book.tex`, which
proves the throw fired at the flag check, before `ExpandFilePath`.
The flag and its list are declared at `Stream.cpp:53` / `:57` as
`THREADLOCAL(BOOL, _bThreadCanHandleStreams, FALSE)` and
`THREADLOCAL(CListHead *, _plhOpenedStreams, NULL)`, and are toggled
only by `CTStream::EnableStreamHandling()` / `DisableStreamHandling()`
(`Stream.cpp:267-283`), via the `CTSTREAM_BEGIN` / `CTSTREAM_END`
macros (`Stream.h:33-34`).

**The port's compromise that makes this lethal.**
`Sources/Engine/Base/ThreadLocalStorage.h:11-20`: under
`PLATFORM_3DS`, `THREADLOCAL` is **a plain process-wide global** —
devkitARM/newlib has no TLS runtime (`__tls_get_addr` undefined, no
TLS block in the 3DS crt0), so the port deliberately fell back to
plain globals, with the header's own warning: *"KNOWN COMPROMISE: they
are process-wide, not per-thread; revisit … if/when engine worker
threads start depending on them."* The engine worker thread arrived.

**Who enables it:** the main thread, once, around the whole program:
`CommonMainline()` (`Sources/SeriousSam/SeriousSam.cpp:1675-1677`)
wraps `SubMain()` in `CTSTREAM_BEGIN { … } CTSTREAM_END`.

**Who disables it:** the only other `CTSTREAM_BEGIN/END` pair compiled
into the game is `CNetworkTimerHandler::HandleTimer()`
(`Sources/Engine/Network/Network.cpp:654-671`):

```cpp
void CNetworkTimerHandler::HandleTimer(void)
{
  if (_bTempNetwork) return;
#if (!defined SINGLE_THREADED)
  CTSTREAM_BEGIN {
#endif
    _pNetwork->TimerLoop();
#if (!defined SINGLE_THREADED)
  } CTSTREAM_END;
#endif
}
```

(The `Timer.cpp:142-193` pair is commented out in this tree; the other
`CTSTREAM_END` sites are in standalone tools — Modeler, RCon,
DedicatedServer, etc. — not in the game binary.)

The chain that runs it, on a **separate thread**:

1. Build config: `USE_SINGLE_THREAD:BOOL=OFF` in the Build 15 engine
   tree (`phase1/build2/engine-build/CMakeCache.txt`) → `SINGLE_THREADED`
   **not** defined (it is opt-in only, `Sources/CMakeLists.txt:358-361`)
   → the Network `CTSTREAM` pair **is** compiled in, and `CTimer`
   starts a real timer thread.
2. `CTimer` ctor: `SDL_AddTimer(TickQuantum*1000, CTimer_TimerFunc_SDL,
   NULL)` (`Engine/Base/Timer.cpp:445`; `TickQuantum = 1/20 s`,
   `Timer.cpp:106`). SDL's n3ds backend runs timer callbacks on their
   own thread — documented in the port's own
   `phase1/startup-glue.md:125` ("SDL n3ds timers are thread-based
   and work").
3. `CTimer_TimerFunc_SDL` (`Timer.cpp:206-214`, PLATFORM_UNIX arm) →
   `CTimer_TimerFunc_internal()` (`Timer.cpp:140-194`) → every
   registered handler's `HandleTimer()`, including the network one.
4. The network handler is registered by
   `CNetworkLibrary::AddTimerHandler()` (`Network.cpp:902-910`),
   called at session start — `Network.cpp:1057` in `StartSession_t`
   (also `:1159`, `:1269`, `:1327` for the load-session / join / demo
   entry points), i.e. **before** the world load begins.

So on the SDL timer thread, every 50 ms tick does, with a
process-wide flag:

- `EnableStreamHandling()`: sets the (already `TRUE`) global to
  `TRUE` and **overwrites `_plhOpenedStreams` with a fresh list**,
  orphaning the main thread's opened-streams list (the guarding
  `ASSERT(!_bThreadCanHandleStreams && _plhOpenedStreams == NULL)`,
  `Stream.cpp:269`, is a no-op in this Release build —
  `CMAKE_BUILD_TYPE:STRING=Release`; `Engine/Base/Assert.h:47`).
- `TimerLoop()`.
- `DisableStreamHandling()`: sets the global to **`FALSE`** and
  **deletes** `_plhOpenedStreams`, leaving it `NULL`.

From the first tick that runs `HandleTimer` with
`_bTempNetwork == FALSE`, stream handling is off for the **entire
process**, permanently (nothing re-enables it; the main thread's
`CTSTREAM_END` only runs at program exit). The process is then a dead
man walking: the next stream touch of any kind, on any thread, is
fatal — file opens throw the "not enabled" `char *`, and worse,
`CTMemoryStream`'s constructors call `FatalError` **directly**
(`Stream.cpp:1218` and `:1244`), uncatchably.

**The observed death, reconstructed from the log tail:**

1. `LOAD state done / game on` (printed at `WorldIO.cpp:110-111`,
   end of `CWorld::Load_t`).
2. Three more ordinary errno misses — the last progress-hook /
   first-frame `RenderMap` calls while the flag is still up.
3. A timer tick lands; the global flag drops.
4. Next `ObtainMapData()` retry: `Open_t` throws the "not enabled"
   `char *` at `Stream.cpp:875`. Still caught by `Map.cpp:510-514`
   and merely printed — this is the log's
   `Cannot open file \`TexturesMP/Computer/Map/Book.tex', stream handling is not enabled for this thread` line. **Book.tex did not kill the game.**
5. Moments later, something in the first game tick constructs a
   `CTMemoryStream` → ctor hits the same flag at `Stream.cpp:1218`
   → `::FatalError("Can create memory stream, stream handling is not enabled for this thread")`
   → `FatalError` prints `FatalError:\n` + the message
   (`Engine/Base/ErrorReporting.cpp:40-92`), closes the log,
   `SDL_Quit()`, `exit(EXIT_FAILURE)` — guest exit, exactly as
   logged. (The precise `CTMemoryStream` call site in the tick is not
   identifiable from the log and doesn't matter: with the flag down,
   *some* stream touch was guaranteed to be the killer within a
   frame or two.)

**Timing caveat (evidence, not vibes):** the handler is registered
*before* the load (`Network.cpp:1057`), yet in this Azahar run no
flip is visible during the load — all ~400 load-time misses are the
errno kind, and the flip lands just after game-on. Nothing in the
code prevents a mid-load flip; the clean load is a scheduling
outcome of this run (timer-thread starvation during the load loop in
Azahar is the plausible read, but it is not provable from source or
log). **Do not rely on it.**

**Azahar-specific or hardware too? Hardware too.** The `.3dsx` Azahar
ran and the CIA are packed from the *same* `ssam-tfe` ELF
(`phase2/build15/packaging/build-cia-build15.sh:38-45, 84-110` —
3dsxtool and makerom both consume the one ELF). The flag, the
THREADLOCAL fallback, the Network CTSTREAM pair and the SDL timer
thread are all in that binary and in the SDL n3ds backend, none of
it emulator behaviour. On hardware the same first post-session tick
flips the same global; if anything, hardware timing may deliver the
flip *earlier* (mid-load), which would present as a load-time
"not enabled" failure instead of a post-load one. Any Build 15 (or
earlier — this machinery predates Build 15) hardware run that starts
a session is exposed; earlier builds simply died of other bugs first.

---

## 3. Stock PC behaviour, and where the port diverges

On stock PC (Windows `__declspec(thread)` / Unix `__thread`,
`ThreadLocalStorage.h:22-28`), `_bThreadCanHandleStreams` is genuinely
per-thread:

- Main thread: flag set once by `CommonMainline`'s `CTSTREAM_BEGIN`,
  stays `TRUE` for the process lifetime.
- Timer thread: `HandleTimer`'s `CTSTREAM_BEGIN/END` touches only
  *its own* TLS flag and its own stream list. Harmless.
- `Open_t` for the missing Book.tex therefore always reaches the
  filesystem, fails with ENOENT, and throws the ordinary `char *`
  (`Stream.cpp:921`), which `ObtainMapData` catches
  (`Map.cpp:510-514`): one console warning, `RenderMap` skips the map
  for that call (`Map.cpp:558-564`), game continues. The NETRICSA map
  page / loading-screen map silently never draws in TFE. **That is
  the entire stock "tolerance": a catchable per-file error plus a
  graceful caller.** There is no special missing-texture fallback in
  the texture loader — the tolerance lives in `ObtainMapData`'s
  try/catch, and it works on PC only because the flag check in front
  of it never fires on the main thread.

**Divergence point:** not the texture path, not the data, not
Azahar. Exactly one place: `ThreadLocalStorage.h:11-20`
(`PLATFORM_3DS` → plain globals) interacting with
`Network.cpp:662-669` (a per-thread stream-handling bracket written
assuming TLS), in a build with `USE_SINGLE_THREAD=OFF`. Stock
semantics require either real TLS or a genuinely single-threaded
timer; the port currently has neither.

---

## 4. Fix spec (ranked; not implemented)

### Option 1 — RECOMMENDED: neutralise the Network timer's CTSTREAM bracket on PLATFORM_3DS

In `CNetworkTimerHandler::HandleTimer()` (`Network.cpp:654-671`),
skip `CTSTREAM_BEGIN`/`CTSTREAM_END` when `PLATFORM_3DS` is defined
(widen the existing `#if (!defined SINGLE_THREADED)` guard to
`#if (!defined SINGLE_THREADED) && (!defined PLATFORM_3DS)`), with a
comment citing this audit: on 3DS the flag/list are process-wide
globals already established by `CommonMainline`
(`SeriousSam.cpp:1675-1677`), so the timer thread must use them
as-is rather than bracket them.

- *Why it's principled:* it restores the invariant stock relies on —
  "stream handling, once enabled by the main thread, stays enabled" —
  at the single call site that breaks it. It matches how
  `SINGLE_THREADED` builds (an upstream-supported configuration)
  already run this exact function.
- *Risk:* low. `TimerLoop()` keeps running at 20 Hz on the SDL
  timer thread, unchanged. Residual, pre-existing and *not made
  worse in kind*: the timer thread and main thread now share
  `_plhOpenedStreams` without a lock — but that sharing already
  existed in effect (the global was always shared; the bracket only
  swapped/deleted it, which was strictly more destructive). Stream
  opens from `TimerLoop` are the network layer's stock design on
  every platform.
- *Hardware risk:* minimal; removes a guaranteed session-killer.
  First hardware test: start Hatshepsut, confirm frames render past
  game-on; confirm NETRICSA opens; confirm a save/load cycle (heavy
  stream user) survives several minutes of timer ticks.

### Option 1b — belt-and-braces variant: make Enable/Disable refcounted (or no-op-if-enabled) under PLATFORM_3DS

In `Stream.cpp:267-283`, under `PLATFORM_3DS`, turn
`EnableStreamHandling` into a no-op if already enabled (don't
replace the list) and `DisableStreamHandling` into a no-op unless
the count drops to zero. Protects against any *future* nested
bracket, not just Network's.

- *Risk:* slightly higher than Option 1 — touches the stream core
  every file operation flows through; a refcount bug wedges all I/O
  instead of one call site. Do Option 1 first; add 1b only if
  another nested bracket is found. (Audit found none in the game
  binary.)

### Option 2 — build with USE_SINGLE_THREAD=ON

Upstream-supported configuration (`CMakeLists.txt:358-361`): compiles
out both the SDL timer thread (handlers pumped from `DoGame`,
`SeriousSam.cpp:859-861` — see `phase1/startup-glue.md` §6) and the
Network CTSTREAM bracket, and makes the plain-global THREADLOCAL
fallback literally true.

- *Risk:* medium. Blast radius is port-wide: timer, sound-mixer
  handler and frame pacing all change path at once; needs a full
  hardware re-validation of audio and pacing before it can be
  trusted. A legitimate strategic choice, but not the minimal fix
  for tonight's bug.

### Option 3 — real per-thread stream handling on 3DS (defer)

Implement `THREADLOCAL` for `PLATFORM_3DS` via libctru thread
storage / a small key table, restoring true stock semantics for all
four THREADLOCAL variables (Stream ×2, Timer, MessageDispatcher —
`ThreadLocalStorage.h:11-20` comment).

- *Risk:* high for a night-shift change; this is precisely the
  runtime support whose absence caused the fallback. Correct
  long-term home for the problem; schedule it as its own lane, not
  as the unblock for the first rendered frame.

### Option 4 — REJECTED: make Book.tex's load failure "non-fatal"

It already is non-fatal (`Map.cpp:510-514` catch; §1, §3). The fatal
is the stream flag, not the texture: after the flip, *any* file open
throws and *any* `CTMemoryStream` construction calls `FatalError`
directly (`Stream.cpp:1218`). Patching the texture path would change
nothing except which line prints last.

### Option 5 — REJECTED as a fix (optional cosmetic, later): supply the asset

The file exists in Nate's own data — in his TSE set:
`~/workspace/user-data/sam-tse/SE1_00.gro` →
`TexturesMP/Computer/Map/Book.tex` (786,528 B, dated 2001-11-29),
alongside the other 17 `TexturesMP/Computer/Map/*` files
(`Level00–11.tex`, `PathDot.tex`, `MapBcgLD/LU/RD/RU.tex`).
Extracting those 18 files loose to
`sdmc:/sam3ds/data/TexturesMP/Computer/Map/` would silence the spam
and let `ObtainMapData()` succeed.

- *Why not a fix:* it does nothing about the flag — the process
  still dies at the first post-tick stream touch.
- *Why not even desirable by default:* it makes the TFE build render
  the *Second Encounter* map book/art; stock TFE behaviour with
  TFE data is that the map silently doesn't draw (§3). (Mounting the
  whole `SE1_00.gro` instead would be worse: the data root mounts
  every `.gro` it finds — `tse-packaging-analysis.md` §1.5 — and
  would shadow TFE data wholesale.)
- If the map is ever wanted in TFE, the honest route is a separate
  cosmetic change: in `ObtainMapData()`, under `FIRST_ENCOUNTER`,
  load the FE set first / skip the SE set — the FE textures are
  already in Nate's `1_00c.gro`. Independent of this fix; do not
  bundle it into the unblock build.

---

## Bottom line

Book.tex is a red herring with good PR: a permanently-missing TSE
asset in a TFE build, retried by the loading hook / NETRICSA map on
every render attempt, and tolerated exactly as stock tolerates it —
until the SDL timer thread's `CTSTREAM_END`
(`Network.cpp:669`) clears a stream-handling flag that the 3DS port
had to make a process-wide global (`ThreadLocalStorage.h:11-20`).
First casualty printed: Book.tex. Actual killer: the next
`CTMemoryStream` (`Stream.cpp:1218`). Fix: Option 1 — stop the
timer thread from bracketing stream handling on `PLATFORM_3DS`.
