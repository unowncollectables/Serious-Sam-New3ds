# Patch 30 — Build 23: class 76 flavour-scoped resolution, class 75
# exit-press swallow, quiet menus, decidable skip-drain, readahead preload

Tree: `phase2/build23/` (copied from build22). Frozen identity
v1.23.0 (verified from the shipped CIA by TMD parse-back: title
`0x00040000053A1300`, version field 1392 → 1.23.0, icon bytes
identical to `programme-support/icons/smdh/sam.icn`).
Package: `builds/sam3ds-BUILD23-178.cia` (4,006,848 B) +
`builds/sam3ds-BUILD23-178.3dsx`; card `builds/test-card-build23.md`.
Engine log renamed `build22.log` → `build23.log` (SeriousSam.cpp
`_strLogFile`, BootMark3DS.cpp death-log paths).

Fix order follows `phase2/hardware-verdict-build22.md`.

## 1. Class 76 — flavour-scope EVERY name-based library resolution

**GetInstance census** (whole combined tree, excluding the platform
loader implementations themselves). Every in-build resolution
funnels through `CFakeDynamicLoader::DoOpen`
(`Engine/Base/PSVita/FakeDynamicLoader.cpp`) — the single choke
point:

| caller | name asked | flavour-critical? |
|---|---|---|
| `SeriousSam/SeriousSam.cpp:677` InitializeGame | `"Game"+_strModExt` | yes — silently TFE before this build |
| `Engine/Entities/EntityClass.cpp:239` (STATIC_GAMELIBS) | `.ecl` Package + mod ext → `"Entities"` | **yes — the convicted path** (throw at :275) |
| `Engine/Entities/EntityClass.cpp:251` | non-static path | not compiled under STATIC_GAMELIBS |
| `Engine/Graphics/Shader.cpp:832` | shader library | no MP twin exists |
| `Engine/Base/IFeel.cpp:129` | IFEEL_DLL_NAME | not in the fake registry; graceful failure either way |
| `Engine/Sound/SoundDecoder.cpp:232` | VORBISLIB | guarded out by STATIC_LIBVORBIS |
| `Engine/Sound/SoundDecoder.cpp:251` | `"amp11lib"` | not registered (settled: don't link); graceful |
| `DedicatedServer/DedicatedServer.cpp:65` | — | separate executable, not in the combined title |

**Fix (FakeDynamicLoader.cpp `DoOpen`):** flavour-FIRST. When
`_sam3ds_iSecondEncounter` is set, the "MP"-suffixed registration
is tried first and the canonical name is the fallback; when the
flag is clear the lookup is the original single-game one,
unchanged. The resolvable name set is identical to B20–B22's —
only precedence changes. Names with no MP twin (Internal, shader
libraries, mod-extension names) resolve exactly as before, at the
cost of one extra failed lookup. Each distinct requested name is
logged once per process:

```
SAM3DS B23 LIBRES name=<requested> resolved=<registration|NONE> flavour=<tse|tfe>
```

Gate proof (below): TSE menu run logs `Entities→EntitiesMP`,
`Game→GameMP`, `amp11lib→NONE`, all `flavour=tse`; TFE runs log the
canonical resolutions under `flavour=tfe`.

## 2. Class 75 — the green screen: swallow the exit press's SDL copy

Mechanism (verdict §4): the polled exit reads raw HID and does not
consume the press from the engine input path, where B is Escape;
the same press arrives late through SDL, and evaluated after the
fade reaches CS_OFF it fires the frontend menu toggle, latching
`bMenuActive`; the throwing DoMenu (patch 10/F3 catch) degrades to
the frontend's full-screen `C_dGREEN` fill.

- **Arm** (`GameMP/Computer.cpp`, polled-exit block): when the
  polled exit fires `ExitRequested()`, the CGame marker is armed
  with the HID bits fired on and the real-time tick; line
  `SAM3DS B23 netricsa-exit-swallow armed buttons=0x%x`.
- **Marker storage:** new CGame members
  (`GameMP/Game.h`: `gm_tmNetricsaSwallowArm`,
  `gm_ulNetricsaSwallowButtons`; constructor-initialised disarmed
  in `GameMP/Game.cpp`). CGame's layout is shared by both flavours
  and the frontend reads it through the same `_pGame` object — a
  plain global would be duplicated by the SAMMP_ prefixing (the MP
  copy would arm its own while the frontend read TFE's).
- **Swallow** (`SeriousSam/SeriousSam.cpp` JoyMenuEvent, after the
  B21 INPUT line): a WM_JOYBUTTONDOWN for B (joy 1) or START
  (JOYBTN_START) whose HID bit is in the armed mask and whose age
  is ≤ 2.0 s is consumed (`WM_NULL`), the marker disarmed, and
  `SAM3DS B23 INPUT netricsa-exit-swallow joy=%d dt=%.3f` logged.
  Stale markers are dropped on sight so they can never match a
  later press. The key-UP passes through (the menu toggle is
  keydown-only). When B21's fix-4 path consumes a press itself, it
  also disarms the marker (that press is accounted for).
- **Disarm on open:** `ComputerOn` clears any stale marker and
  logs `SAM3DS B23 computer-on initial=%d`.
- **Predicate watcher** (`SeriousSam.cpp` DoGame): on every
  computer-state change, one line with the full render-branch
  predicate —
  `SAM3DS B23 FRONTEND computer %d->%d mode=%d menuactive=%d menurendering=%d gameon=%d`
  — so any recurrence is decidable from the log alone.

## 3. Quiet screens, second copy

`SeriousSam/Menu.cpp` DoMenu's tail call
`_pGame->ConsolePrintLastLines(&dpMenu)` (the heartbeat line across
the B22 TSE menu photo) is compiled out under `#ifndef
PLATFORM_3DS`, mirroring the B21 treatment. Re-audit of all live
call sites: `GameMP/Game.cpp:2414` (game view) was already
compiled out by B21; `GameMP/Console.cpp:200` sits inside
ConsoleRender — the user-summoned console, a deliberate UI, kept.
No other live sites in either game's sources.

## 4. Skip-drain decidability — and the drain TFE never had

The B22 investigation assumed the logging was the gap. It was
half the story: **the disarm machinery existed only in
EntitiesMP's Player.es.** TFE's player had the camera skip (B21)
but no pending-invoke drain and no disarm variable at all — so
B22's TFE skips left the scripted invoke fully live and the
computer opened, exactly as logged. B23:

- **Ports the machinery to `Entities/Player.es`** verbatim in
  behaviour: `sam3ds_tmDisarmComputer` DECL, the pending-invoke
  drain in the camera skip, the disarm arm at the skip, the
  spawn-time clear, and the PAA_STARTCOMPUTER consumption with the
  same 15 s freshness window.
- **Logs every site in BOTH Player.es files:** `SAM3DS B23 INVOKE
  source=key|game-end|spawn-marker|marker-startcomputer|
  marker-showstats` at all five `cmp_ppenPlayer` setters;
  `SAM3DS B23 DISARM armed by camera skip t=…`,
  `DISARM consumed|stale-dropped at PAA_STARTCOMPUTER age=…`,
  `DISARM absent at PAA_STARTCOMPUTER`, and
  `DISARM cleared at spawn age=…` (only when one was pending).
  Every computer-on is now attributable and every disarm's fate is
  in the log.

## 5. Progress lane — load time

### 5a. Readahead pipeline (preload-textures)

Convicted shape (verdict §2): the preload is inflate-bound, and
inflate is serialised by `zip_csLock` — `UNZIPReadBlock_t` holds
that one critical section across the whole block read, so the
workers and the consumer's own slurps queue behind each other's
inflates (cumulative inflate 570.8 s in B22's TFE hardware run).

- **Cache** (`Engine/Base/Unzip.cpp`, PLATFORM_3DS): published,
  immutable, refcounted buffers keyed by the open handle's entry
  identity (archive path + in-archive name). `UNZIPReadBlock_t`
  consults it after the stock length clamp: a hit serves the read
  by memcpy — no zip lock, no inflate; a miss falls through to the
  stock paths byte-for-byte. The table lock is held only for
  lookup/retain, never across the copy; a drop frees the memory
  only when the last reader lets go. Bracket set at window begin
  (max buffers / max bytes); window end drops everything left.
- **Producer** (`Engine/Base/ParallelPreload.cpp`): any preload
  thread (worker between loads, consumer while waiting, main
  thread priming before the workers are released) advances a
  shared cursor ahead of the claim cursor (lookahead 12). A fill
  resolves the filename exactly as `CTFileStream::Open_t` does
  (`ExpandFilePath` → zip kinds only), opens the entry on its own
  handle, reads it whole (the one place that file's inflate still
  happens), and publishes. Fills only target UNCLAIMED items
  (iState 0), pass over unfillable entries inside the call, and
  never change consume or upload order. The consumer drops an
  item's buffer as it consumes the item.
- **Bracket:** ≤24 buffers and ≤ clamp(free-heap/3, 2 MB, 32 MB)
  bytes, logged at window open
  (`SAM3DS B23 PARLOAD readahead bracket …`). The floor keeps
  Azahar's small heap model from being tipped over by the bracket
  itself; on hardware's 178 MB grant the ceiling rules.
- **Telemetry:** window-end stats line (fills/fillbytes/dups/
  refused/hits/hitbytes/misses/peakbuffers/peakbytes) + producer
  fill ms + bracket skips; one-shot first-publish/first-hit key
  lines per window.

**Gate iterations (all on the shipping lineage):**
1. First form (fills raced claims from the same frontier, no
   unclaimed check): fills=8, **hits=0** — every buffer belonged
   to an item whose load had already slurped stock. Key mismatch
   was the alternative suspect; the first-publish/first-hit key
   lines in run 2 show identical keys, acquitting the keying.
2. Scheduling fix (unclaimed-only fills + priming before worker
   release + 24-buffer bracket): TSE window 1 — fills=13,
   **hits=13, hitbytes=3,196,128 (every published byte consumed)**,
   window wall 4,904 → 3,573 ms vs run 1 (emulator noise applies).
   TSE window 2 filled 0: its dictionary head is the previous
   window's settled prefix and one-index-per-call advancement
   never reached the fillable tail.
3. Pass-over fix (skips loop inside the call): TFE Hatshepsut run
   — window A fills=43/hits=31 (6.04 MB served), window B (the
   settled-prefix case) **fills=103/hits=77** (3.62 MB served);
   both windows' peakbytes ≈ 2.0 MB — the byte bracket was the
   binding constraint under the emulator's heap model, as
   designed. Hardware's 32 MB ceiling is the real test (card
   Test 2).

### 5b. LOAD-state sub-stage timers (measure only)

`Engine/World/WorldIO.cpp`: the entities-created → state-done
segment (201.2 s on B22 hardware) now prints
`SAM3DS B23 LOADSTATE sub=pass2-read|post-read|prepare-world|
precache dt=…`. Gate closure (TFE, emulator ms): 63,282 + 86 +
174 + 17,103 = 80,645 vs the segment's 80,711 — the four subs
account for the segment. TSE: 26,861 + 58 + 118 + 22,035 = 49,072
vs 49,137. **pass2-read and precache are the two giants**; post-
read and prepare-world are noise. No optimisation of this stage
in this build, per the brief — the next attack has its targets
named now.

## Gate (Azahar, shipping binary; isolated user dirs)

- **tse (×2 attempts; first lost the D-down tap to the known xctl
  flake and booted TFE — its LIBRES lines are the TFE evidence):**
  `SELECT choice=tse`; TSE menu reached (archives 60.5 s emu);
  LIBRES `Entities→EntitiesMP`, `Game→GameMP`, `amp11lib→NONE`,
  all `flavour=tse`. Zero SCAN lines (menu-only run, as before).
- **tseload (TSE load, the class-76 gate): "In the last episode"
  reached GAME ON in the emulator** — `LOAD state done / game on`,
  926 entities created and read, **zero** `not found in entity
  class package` in the whole log (B22 hardware died on exactly
  that throw). Stage times (emu): preload-textures dt=10,637 ms;
  state-done segment dt=49,137 ms with the LOADSTATE breakdown
  above.
- **tseload-as-TFE (one run flipped at the selector):** Hatshepsut
  reached game on; 1,585 entities; FREEGUARD insane=0; LIBRES
  canonical under flavour=tfe; STREAMTIMER inflate_ms=50,928 now
  measures cache memcpy for hit items (producer fill time is in
  the RA lines). Gate-script note: the TSE D-down tap was widened
  60 ms → 200 ms (still one edge, under the autorepeat delay)
  after two picks were lost between HID polls at ~5–10% emulation
  speed; picks remain a coin flip on a contended host (3 of 5 TSE
  picks landed across all B23 gate runs).
- The gate's post-load NETRICSA probes did not reach the intro
  trigger (a single A press doesn't walk into it — same as B22's
  gate); the skip/exit/swallow paths are hardware-card items.
- FREEGUARD never prints its clean summary on Azahar (known
  emulator-heap artefact, unchanged); the LOAD-state-done counts
  line shows insane=0.

## Not in this build

- No optimisation of the LOAD-state stage (instrumented only).
- Class 47 (socInit) — still folds into the pre-multiplayer spike.
- The lazy scan remains unexercised (needs a level-list visit —
  on the B23 hardware card).
