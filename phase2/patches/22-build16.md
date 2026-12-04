# Patch 22 — Build 16: short-enum ROOT-CAUSE fix + stream fix + FREEGUARD v5 + terrain B4

Build 16 (UniqueId 0x53A11, CTR-P-SAM17, title
0x00040000053A1100). The convergence build. Inputs:
`night-shift/trigger-message-audit.md` (Lane J — the sprayer
CONVICTED), `night-shift/booktex-stream-audit.md` (Lane I —
the post-load FatalError convicted), `night-shift/
terrain-texmtx-audit.md` (Lane F — B4 fix spec), and Build
15's Azahar run (first completed load ever, 20,693 guard
skips, then the stream fatal). All Build 12–15 machinery is
kept (texpad, FREEGUARD v3 header checks, registry, TEXHIT,
read ctx, markers /32). All markers rebranded B15 → B16;
banner "SAM3DS BUILD 16 (short-enum fix + stream fix +
guard v5)"; engine log `build16.log`.

## 1. ROOT-CAUSE FIX — `-fno-short-enums` (CMakeLists.txt)

Lane J's conviction, in one paragraph: the CTR build was
compiled with short enums (ARM EABI GCC default; the N3DS
CMake branch never disabled it), so every C++ enum entity
field was **1 byte** — but `CEntity::ReadProperties_t` reads
every `EPT_ENUM`/`EPT_FLAGS` property as a 4-byte `INDEX`
store. In `CTrigger`, ten 1-byte `EventEType` fields occupy
offsets 280–289; the last one's 4-byte store (prop[20],
`m_eetEvent10` @289) wrote bytes 289–292, and byte 292 is
the low byte of `m_strMessage`'s buffer pointer. The store
zeroed it, so the Message read (prop[21]) freed
`ptr & ~0xFF` — explaining every signature across five
builds: 56/56 logged catches 256-aligned, bulk-data
"headers", TEXHIT=none, migrating death points (#103 /
#141 / #1145 / #401 were just where the guard or allocator
met the lie). There was never a sprayer; the writer was
the engine's own enum reader, inside the victim's own
property loop.

Fix (Sources/CMakeLists.txt, `elseif(N3DS)` branch, after
the definitions block): `add_compile_options(-fno-short-enums)`
— the identical flag the `elseif(VITA)` branch already
carries. **Full rebuild** (ABI change: class layouts move).

Pre-flight (Lane J §6.2): grep found no `sizeof()` applied
to an enum type and no binary serialization of an enum
outside the property system; no precompiled static lib in
the link contains engine entity classes (Tremor/SDL/libctru
do not). Layout probe compiled with the exact Entities
flags, before vs after the flag:

| quantity | short enums (B15) | `-fno-short-enums` (B16) |
|---|---|---|
| `sizeof(EventEType)` | 1 | **4** |
| `offsetof(CTrigger, m_strMessage)` | 292 | **320** |
| `sizeof(CTrigger)` | 356 | 384 |
| `offsetof(CLight, m_strName)` | 232 | 232 (unchanged) |
| `offsetof(CDoorController, m_strLockedMessage)` | 268 | 268 (unchanged) |

The same flag also fixes, for free: `WriteProperties_t`'s
enum case (was reading 4 bytes from a 1-byte field — save
streams got 3 garbage high bytes per enum), `EPT_FLAGS`,
and likely-second-victim families whose layouts shift
together with their readers (`CSwitch`'s three enums before
`m_strMessage`, `CEnemyBase`, `CMovingBrush`).

## 2. Post-load FATAL fix — Network timer CTSTREAM bracket (Network.cpp)

Lane I: `_bThreadCanHandleStreams` is `THREADLOCAL`, but on
PLATFORM_3DS `THREADLOCAL` is a plain process-wide global
(ThreadLocalStorage.h — no TLS in devkitARM/newlib).
`CNetworkTimerHandler::HandleTimer` runs on SDL's timer
thread at 20 Hz and its `CTSTREAM_BEGIN/END` pair set the
flag FALSE process-wide, permanently; the next
`CTMemoryStream` ctor then called `FatalError` directly.
Build 15's Azahar run died exactly this way seconds after
"game on" (the Book.tex misses were the tolerated symptom,
not the killer).

Fix (Engine/Network/Network.cpp, `HandleTimer`): the
bracket's guard widens from `#if (!defined SINGLE_THREADED)`
to `#if (!defined SINGLE_THREADED) && (!defined PLATFORM_3DS)`,
with a comment citing the plain-global THREADLOCAL
compromise. Stream handling stays as `CommonMainline`
established it — exactly how SINGLE_THREADED builds already
run this function. Other platforms unchanged.

## 3. Read-context hygiene (Memory.cpp, EntityProperties.cpp, FileName.cpp)

Lane J §3: Build 15's `ent=60 class=Light prop=Name` line
was stale ctx — the free's real caller was
`operator>>(CTStream&, CTFileName&)` during entity 60's
model-object read, a path that never set the ctx.

- `Sam3DSSetReadEntity` now also clears class/prop/dst —
  it is called at every pass-2 entity start, so ctx can
  only ever name the entity actually being read.
- `ReadProperties_t` resets the ctx at entry to this
  entity's class (prop/dst cleared); its FILENAME case now
  also records class/prop/dst like the STRING cases.
- `operator>>(CTStream&, CTFileName&)` (Engine/Base/
  FileName.cpp) calls the new `Sam3DSNoteFileNameRead(dst)`,
  which sets prop=`CTFileName` and the destination, leaving
  the class as the current entity set it.

## 4. Boot layout line (Entities/Trigger.es)

`CTrigger::Sam3DSLayoutProbe()`, defined in Trigger.es's
`functions:` section and called at the top of `Main()`,
prints once per process — at the first Trigger's entity
init, immediately after the state read:

```
SAM3DS B16 LAYOUT sizeof(EventEType)=4 offsetof(CTrigger,m_strMessage)=320 sizeof(CTrigger)=384
```

Implementation note: Trigger.cpp/.h/_tables.h are
ECC-generated from Trigger.es at build time (edits to the
generated files are overwritten — the first attempt at
this line, hooked into `CTrigger_New` in the generated
tables, was silently eaten by ECC regeneration and caught
by the ELF string check; the .es is the only durable
site). The line prints the ELF's own compiled values, so
a regression of the flag shows up as `=1` / `=292` in the
log itself. Values above are the probe-verified post-fix
numbers.

## 5. FREEGUARD v5 economics (Memory.cpp, Memory.h, WorldIO.cpp, SeriousSam.cpp)

All v3/v4 protections retained unchanged; two additions:

(a) **Per-class UNcapped counters.** Build 15 finished its
load with `freeguard skipped=20693` but only ~128 printed
catch lines (logging is capped per class), so the split
between real corruption and v4 false positives was
unknowable. New process-lifetime counters — insane,
REGSIZE, REGMISS (event class; the free itself still
proceeds), NEIGHBOUR (free skips + realloc bypasses) —
increment at every catch site regardless of the log caps,
and are printed by `Sam3DSPrintGuardCounts()`:

```
SAM3DS B16 FREEGUARD v5 counts (LOAD state done): insane=… regsize=… regmiss=… neighbour=… total-skipped=…
SAM3DS B16 FREEGUARD v5 counts (exit): …
```

Print sites: `CWorld::Load_t` right after the state-done
line, and `SubMain` just before `End()` on a clean quit.

(b) **NEIGHBOUR sentinel exemption.** A legitimate free
chunk at a dlmalloc bin head/tail has one fd/bk pointing
at a bin head inside `__malloc_av_` (.bss) — outside the
heap window, so v4 skipped (leaked) those frees; Build
15's boot/menu NEIGHBOUR lines were all this class. v5
exempts fd/bk pointing into `[&__malloc_av_, +0x800)` —
the allocator-state struct (103 bin heads + bookkeeping,
<1 KB on this 32-bit dlmalloc; the symbol is identified
exactly the way Build 15 identifies the heap base, via
the dlmalloc data symbol sitting next to
`__malloc_sbrk_base` in the ELF). Dump 29's fake
(fd = .data vtable >10 KB away, bk = 5) still fails.

## 6. Terrain B4 fix (TerrainRender.cpp)

Lane F: `gfxSetTextureMatrix2` (Terrain/TerrainRender.cpp)
was the engine's only live raw-`pgl*` site outside the GL
backend — under GAT_CTR the pointers are NULL, so the
first LOD-0 terrain tile of any terrain-bearing world
crashed on first frame. (No TFE retail level is affected —
all four local .wld files are TRAR-free; first affected
would be the first TSE/mod world with a CTerrain.) The
body is now a thin adapter over the wrapper pointer the
backend already implements (`gfxSetTextureMatrix` →
`ctr_SetTextureMatrix`): NULL → `gfxSetTextureMatrix(NULL)`
(identity reset), otherwise `CreateOpenGLMatrix` +
`gfxSetTextureMatrix(mgl16)`. Exact per the audit: the old
`pglLoadMatrixf` operand was provably always identity, so
`load(I); mult(M)` ≡ passing M. Callers (:1040 per-layer,
:1103 reset) untouched. The patch comment also flags the
dead-code twin (`RenderPatches_View`) for any future
re-enable.

## 7. What success looks like

- `SAM3DS B16 LAYOUT … EventEType)=4 … m_strMessage)=320` in the log.
- Hatshepsut load: **zero** `FREEGUARD insane chunk` lines
  with `class=Trigger prop=Message` (Build 15: 56), zero
  insane-chunk catches anywhere in the state phase.
- `LOAD state done / game on` with the v5 counts line:
  `insane=0`, and the total collapsed from Build 15's
  20,693 to the sentinel-exempted NEIGHBOUR floor.
- **No post-load stream fatal**: frames render past game-on
  (Build 15's Azahar death), no `stream handling is not
  enabled for this thread` line, no `FatalError:`.
- Clean quit prints the v5 counts `(exit)` line.
