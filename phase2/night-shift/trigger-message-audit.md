# Lane J — Trigger/Message conviction audit (Build 15 evidence, Dec 4, 2026)

READ-ONLY audit. No engine source edited, no Azahar run. New evidence
produced for this audit: two layout probes compiled in /tmp with the
Build 15 toolchain and the exact Entities flags from
`phase1/build2/engine-build/CMakeFiles/Entities.dir/flags.make`
(devkitARM arm-none-eabi-g++, `-march=armv6k -mfloat-abi=hard`),
once as-built and once with `-fno-short-enums`; plus
`arm-none-eabi-addr2line` on `phase2/runs/ssam-tfe-BUILD15.elf`.

## Verdict

**Route-2 is CONVICTED — but in a sharper form than "the property
table's offset is wrong." The table offset and the class layout
agree with each other; both are computed from a class layout that
the property *reader* does not honour.** The CTR build is compiled
with short enums (the ARM EABI GCC default; the N3DS CMake branch
never disables it), so every C++ `enum` entity field is **1 byte**.
`CEntity::ReadProperties_t` reads every `EPT_ENUM`/`EPT_FLAGS`
property as a 4-byte `INDEX` store through
`PROPERTY(ep_slOffset, INDEX)`. For `CTrigger`, the last of ten
consecutive 1-byte `EventEType` fields, `m_eetEvent10`, sits at
offset **289**; its 4-byte store writes bytes 289–292, and byte
**292 is the low byte of `m_strMessage.str_String`**. The store's
high bytes are zero (enum values are small), so the string pointer
is rounded **down to a 256 boundary** microseconds before the
Message read frees it. That is the whole bug: no sprayer, no
texture writer, no dangling destination, no bad file data. The
"sprayer" is the engine's own enum reader, and it fires inside
`ReadProperties_t`, on the victim entity itself, one property
before the victim read.

The fix is one line: give the N3DS CMake branch the
`-fno-short-enums` flag the same file already gives the Vita
branch. Full spec in §6.

---

## 1. The layout, measured on the CTR ABI (audit question 1)

Probe results, as-built flags (identical flags to Build 15):

| quantity | value |
|---|---|
| `sizeof(CEntity)` / `CLiveEntity` / `CRationalEntity` | 204 / 208 / 236 |
| `sizeof(CTString)` | 4 (single `char *str_String`, `Engine/Base/CTString.h:27`) |
| `sizeof(enum EventEType)` / `sizeof(enum MessageSound)` / `sizeof(enum LightType)` | **1 / 1 / 1** |
| `sizeof(BOOL)` (`typedef int32_t BOOL`, `Engine/Base/Types.h:335`) | 4 |
| `CTrigger`: `m_strName` | 236 |
| `CTrigger`: `m_penTarget1` … `m_penTarget10` | 240 … 276 (10 × 4 B `CEntityPointer`, size 4) |
| `CTrigger`: `m_eetEvent1` … `m_eetEvent10` | 280 … **289** (10 × 1 B) |
| `CTrigger`: **`m_strMessage`** | **292** (2 padding bytes at 290–291) |
| `CTrigger`: `m_fMessageTime` / `m_mssMessageSound` / `m_penCaused` / `m_ctMaxTrigs` | 296 / 300 / 348 / 352 |
| `sizeof(CTrigger)` | 356 |
| `CLight`: `m_colColor` / `m_ltType` / `m_strDescription` / `m_strName` | 204 / **224** / 228 / 232 |
| `CDoorController`: `m_dtType` / `m_strLockedMessage` | **264** / 268 |

Every link in the addressing chain is internally consistent:

- The table entry is
  `CEntityProperty(EPT_STRINGTRANS, NULL, (0xcd<<8)+13, _offsetof(CTrigger, m_strMessage), "Message", …)`
  (`Entities/Trigger_tables.h:29`), and `_offsetof` is the
  GCC≥3 form `(((size_t)&(((cl*)0x0004)->mbr)) - 0x0004)`
  (`Engine/Base/Types.h:363`) — a true compiler offsetof, evaluated
  in `Trigger.cpp`'s TU with the same headers and flags as the
  class definition (`Entities/Trigger.h:34`,
  `typedef CTString CTStringTrans`, `Engine/Entities/EntityProperties.h:63`).
  Table offset = real offset = **292**. There is no divergent TU,
  no `#ifdef`'d member, and no base-layout skew: `CTrigger :
  CRationalEntity` (`Trigger.h:8`), and the bases are the plain
  `CEntity`→`CLiveEntity`→`CRationalEntity` chain in
  `Engine/Entities/Entity.h` (no platform-conditional members
  anywhere in the three headers).
- The reader computes the destination exactly as the brief framed
  route-2: `#define PROPERTY(offset, type) ENTITYPROPERTY(this, offset, type)`
  (`Engine/Entities/EntityProperties.cpp:38`), `ENTITYPROPERTY`
  being `*((type*)(((UBYTE*)entityptr)+offset))`
  (`Engine/Entities/EntityProperties.h:132`). Build 15's read-ctx
  instrumentation prints `&PROPERTY(ep_slOffset, CTString)` as
  `dst` (`EntityProperties.cpp`, STRINGTRANS case, patch-21 block)
  — so `dst − 292` is the entity base, verifiably (§4).

**The defect is not in the offset. It is in the width of a
neighbouring field's read.** `ReadProperties_t`'s found-branch
groups the types (`EntityProperties.cpp:279–287`):

```cpp
case EPT_INDEX: case EPT_ENUM: case EPT_FLAGS: case EPT_ANIMATION:
case EPT_ILLUMINATIONTYPE: case EPT_COLOR: case EPT_ANGLE:
  istrm>>PROPERTY(pepProperty->ep_slOffset, INDEX);   // 4-byte store
```

`INDEX` is `int32_t` (`Types.h:336`). That grouping is safe for
every member type in it **except a genuine C++ `enum`**: `INDEX`,
`ANIMATION` and `ILLUMINATIONTYPE` are `INDEX` typedefs (4 B),
`COLOR` is 4 B, `BOOL` (read separately via `(INDEX&)` cast) is
4 B — but under short enums an `enum` field is 1 B, so the store
overruns it by 3 bytes into whatever follows. On every platform
this engine originally targeted (MSVC, and the fgs tree's own
Vita port) enums are 4 B and the overrun is zero. The CTR port is
the first build in the tree's history where it is not.

### Why Trigger/Message, specifically

A field is a victim iff all three hold: (a) an enum property's
4-byte store reaches into it — i.e. it starts ≤3 bytes after an
enum field's byte, counting padding; (b) the enum is read
*before* it in file order; (c) it is a pointer-bearing field whose
stale value is later trusted (a string's `str_String` is freed).

`CTrigger` is the perfect storm: ten 1-byte enums in a row
(280–289) push the run's end to a **non-4-aligned** offset, so the
last store (at 289) reaches one byte past the 2 padding bytes
into `m_strMessage` at 292 — and in the file, `m_eetEvent10` is
prop[20], read immediately before `m_strMessage` prop[21]
(`phase2/build13/wld-entity-window.md` §3; full trace props
11–21). The store writes the enum value (small) as a little-endian
`INDEX`: byte 289 = value, bytes 290, 291, **292 = 0**. The
Message read (`operator>>(CTStream&, CTString&)`,
`Engine/Base/CTString.cpp:311–327`) then executes
`FreeMemory(strString.str_String)` on
`original_pointer & ~0xFF`.

### The negative controls — why the neighbours survive

The same arithmetic acquits every nearby case, which is what
makes this conviction-grade rather than suggestive:

- **`CDoorController.m_strLockedMessage`** (the other DTRS string
  in the file; entities #12/#18 survived Builds 11/12 and never
  catch in Build 15): its preceding enum `m_dtType` is at offset
  **264 — 4-aligned**, with 3 padding bytes (265–267) before
  `m_strLockedMessage` at 268. The 4-byte store at 264 covers
  exactly the enum + its own padding. No victim.
- **`CTrigger`'s other enums**: `m_mssMessageSound` at 300 and
  `m_eetRange` at 340 are both 4-aligned with padding after;
  their stores are self-contained. Message is the *only* victim
  field in `CTrigger`.
- **`CLight.m_ltType`** at 224 is 4-aligned, padding to 228;
  `m_strDescription`/`m_strName` are untouched by it (§3).
- **`CTrigger.m_strName`** (offset 236, read as prop[0]) precedes
  all enum reads and is never stomped — consistent with every
  Trigger's Name read succeeding in every build while its
  Message read is the killer.

### Why #78 (and ~half the Triggers) don't appear in the log

The stomp is deterministic — every Trigger's Message pointer
loses its low byte. What varies is the *consequence*:

- If the constructor's `""` buffer happened to be 256-aligned,
  the zeroing is a no-op and the free is legitimate.
- Otherwise the free targets `buf & ~0xFF`, up to 255 bytes
  before the real 1-byte buffer, inside the preceding chunk's
  payload. FREEGUARD logs only when that payload, read as a
  dlmalloc header (+ v4 neighbour check), looks insane
  (`Engine/Base/Memory.cpp:634`: insane-line log cap is 64;
  57 were printed, so the cap is *not* what hides the rest).
  When the fake header accidentally passes — the shape dump 29
  proved exists — the free proceeds silently and corrupts the
  heap silently. #78 is one of those (or the aligned case): it
  survived Builds 11, 12 and 15 not because it is different, but
  because it won the fake-header lottery three times. This also
  retires the old "why does the death point migrate" puzzle
  (#103 → #141 → #1145 → ~385–511): the corruption is written at
  *every* Trigger; the crash lands at whichever subsequent free
  first walks into the chunk the silent bad free mangled.

## 2. Entity construction (audit question 2) — exonerated

- Creation is ordinary C++: `CTrigger_New(void) { return new
  CTrigger; }` (`Entities/Trigger_tables.h`, bottom), reached via
  `CEntityClass::New()` from `CWorld::CreateEntity`
  (`Engine/World/World.cpp:216` area) in the pass-1 loop of
  `CWorld::ReadState_new_t` (`Engine/World/WorldIO.cpp:647`).
  No placement new, no `memcpy` into entity memory, no raw-buffer
  aliasing anywhere in the path.
- The full ctor chain runs: `CTString::CTString(void)` sets
  `str_String = StringDuplicate("")` (`Engine/Base/CTString.inl`,
  default ctor) for every string member, `CRationalEntity` /
  `CLiveEntity` / `CEntity` ctors are trivial initialisers
  (`Engine/Entities/Entity.cpp:129`, `:3641`, `:3698`).
  `SetDefaultProperties` is *not* called on this path — it
  doesn't need to be; the ctor's `""` is the valid buffer the
  Message read expects to free.
- Read order inside `CEntity::Read_t` (`Entity.cpp:3267`):
  ENT4 header → (RT_EDITORMODEL) `new CModelObject` +
  `ReadModelObject_t` → PART → **`ReadProperties_t`**
  (`Entity.cpp:3366`). So at Message-read time the field *was*
  fully constructed and valid — it was invalidated **during**
  `ReadProperties_t` itself, by prop[20]'s read, one iteration
  before prop[21]'s. Prior lanes assumed the garbage pre-dated
  the read (brush phase / pass 1); it does not — it is created
  inside the victim's own property loop. That is why no
  amount of heap canarying around earlier phases ever caught a
  writer: the writer is the reader.

## 3. The Light/Name sighting — stale context, not a second victim

The brief's "shared pattern across two classes" does not survive
symbolication:

- `arm-none-eabi-addr2line` on the Build 15 ELF:
  caller **0x128980 = `operator>>(CTStream&, CTString&)`** (the
  Trigger catches ✓), but caller **0x111eb0 =
  `operator>>(CTStream&, CTFileName&)`** — a *different*
  function, in a read path the read-ctx globals are never set
  for.
- The ctx globals are only written by `ReadProperties_t`'s
  STRING/STRINGTRANS cases and by `Sam3DSSetReadEntity` per
  pass-2 iteration (`Engine/Base/Memory.cpp`, patch-21 block;
  `WorldIO.cpp:677`). For the entity actually being read when
  the 0x111eb0 free fired — pass-2 entity **60**, a ModelHolder2
  (rt 3; full trace ENTITY 60) whose `Read_t` reads its model
  object (with `CTFileName` reads) *before* `ReadProperties_t`
  runs — class/prop/dst still held the **previous** entity's
  values (trace ENTITY 59, the Light, whose last string read was
  `m_strName`), while `ent=` had already advanced to 60. Hence
  the Franken-line `ent=60 class=Light prop=Name dst=0x97d12e8`:
  ordinal current, class/prop/dst one entity stale.
- Independently, §1's arithmetic shows CLight *cannot* be a
  victim of this mechanism (its only enum is 4-aligned with
  absorbing padding). And its `mem=0x9790680` is the **only**
  catch whose pointer is not 256-aligned (%256 = 128) — the
  fingerprint of a different event.

So: the Light line is instrumentation noise (a stale-ctx
misattribution of a `CTFileName`-path free during entity 60's
model-object read). Whether *that* free shares the short-enum
mechanism inside some model/texture sub-object layout is **not
established** by this log and is explicitly left open — Build 16
must clear the ctx at each entity start and set it in the
`CTFileName` read path so the next sighting, if any, names its
real owner (§6, item 3). It is not needed for the Trigger
conviction, and the load completed in Build 15 despite it.

## 4. The two address bands (audit question 3)

**`dst` band = the entity objects themselves.** `dst =
entity_base + 292` (§1). Bases are the pass-1 `new` allocations
(`WorldIO.cpp:647` loop), so `dst` rises with creation order
across 0x97d12e8 (entity 59/60's Light, `base+232`) to
0x98894a4 (entity 1530). The cleanest tell: consecutive-index
Triggers (961, 995, 997, 998, 1341, 1342, 1352–1354, 1473…)
show `dst` deltas of exactly **0x180 = 384** — the dlmalloc
chunk stride for a 356-byte `CTrigger` (356 + header, rounded).
The few non-monotonic steps (994 < 977, 1032, 1303) are
pass-1 interleaving (class-stock obtains, placement/CTFileName
temporaries, freed slots reused) and do not disturb the
identification: no other allocation in the load has
class-correlated, index-ordered, 0x180-for-Trigger stride.

**`mem` band = the constructor `""` buffers, rounded down.**
`mem` is the value freed: `str_String & ~0xFF`. In all **56/56**
logged Trigger catches `mem % 256 == 0` — the single most
damning statistic in the log; no sprayer, texture buffer or
record array produces exact 256-alignment in 56/56 samples
*as a side effect of a 1-byte field overwrite*. The real
buffers are 1-byte `AllocMemory` chunks created during pass-1
construction, scattered across the whole heap
(0x80a3700–0x9883800 in the log), interleaved with every other
pass-1 allocation. `mem` points ≤255 bytes *before* each real
buffer, into the preceding chunk's payload — which is why the
"header" words at `mem−8/mem−4` are bulk structured data
(floats 0.05 / 1.0, `0x00ffffff`, RGBA-like words, the
0x8d4f000/0x200/0x400/0x600 runs: consecutive `""` buffers in a
regularly-allocated region, each rounded down to its own 256
boundary), why `TEXHIT=none` on every catch (the preceding chunk
is usually not a tagged texture buffer — Lane B's texture
identification was reading the *victim chunk's contents*, not
the culprit's), and why the near-`dst` cases occur (ent 945:
`mem = base − 0x100`; ent 963: `base − 0xe0`; ent 996:
`base − 0x100`): those `""` buffers happened to be allocated in
the 256-byte window just before the entity object itself, in
pass-1 construction churn. The 256-byte "record arrays" of the
Build 12–14 pattern hunts were an artefact: **any** pointer
loses its low byte → every freed pointer is 256-aligned and
the "records" are whatever lives below each buffer.

## 5. What this kills and what it keeps

- **Killed**: route 1 (a writer spraying texture/record
  pointers into string fields — no such writer exists; the
  values were never written *as pointers* at all, they are a
  valid pointer with one byte zeroed); the texture-tile
  identification of the 256 B records (the stride was the
  rounding, not a tile); dangling destinations and container
  relocation (already dead in the sprayer audit, stays dead);
  file/data innocence (already proven, stays proven — the .wld
  stores enums as 4-byte INDEXes, exactly what the reader
  expects; the file and the reader agree, the *class layout*
  is the odd one out).
- **Kept, reframed**: "route-2 residue: `PROPERTY(this +
  ep_slOffset)` addressing itself" — the address was right;
  the *type width* the reader imposed on a neighbouring field
  was wrong. Conviction signature the brief asked for (same
  defect in two classes) is replaced by a stronger one: the
  defect predicts exactly which fields in *every* class are
  victims (Trigger/Message yes; DoorController/LockedMessage
  no; Light/Name no; Trigger's own Name and other enums no) —
  and all four predictions match 5 builds of evidence,
  including the two hardware kills (#103/#141 are simply the
  first Triggers whose fake headers were fatal unguarded).
- **Also in scope of the same defect** (fixed by the same
  flag, worth one line each in the Build 16 notes):
  `WriteProperties_t`'s enum case (`EntityProperties.cpp:469`)
  *reads* 4 bytes from a 1-byte field — save streams get 3
  garbage high bytes per enum; `EPT_FLAGS` shares the read
  path; and any other `INDEX`-cast read of a true enum field
  anywhere in entity/engine classes is the same bug. Classes
  to spot-check after the fix (enum-run immediately before a
  string): `CSwitch` (`Switch.h:26–29`: three 1-byte enums
  then `m_strMessage` — a likely second victim family in
  levels that use switches), `CEnemyBase`, `CMovingBrush` —
  none of them needs a code change if the flag lands, because
  the flag changes their layouts and their readers together.

## 6. Build 16 fix spec (do not implement here — for the build lane)

1. **The fix (one line).** In
   `repo/fgs-psvita/Sources/CMakeLists.txt`, the `elseif(N3DS)`
   branch (line 251) gains the compile option the `elseif(VITA)`
   branch already has at line 249:
   `add_compile_options(-fno-short-enums)`.
   Rationale on the record: the engine's serialization
   invariant is "an enum property is a 4-byte INDEX"
   (`.wld` format, `ReadProperties_t`, `WriteProperties_t`);
   the Vita port restored that invariant with this flag and
   the 3DS port missed it. **Full rebuild required** (the flag
   changes class layouts — `sizeof(EventEType)` 1→4,
   `offsetof(CTrigger, m_strMessage)` 292→**320**,
   `m_eetEvent10` 289→316; `CLight` and `CDoorController`
   layouts are unchanged because their enums were already
   effectively 4-aligned — verified by probe). All TUs take
   the flag from the same CMake scope, so tables and classes
   stay consistent with each other, exactly as they are today.
2. **Pre-flight checks for the build lane** (cheap, do first):
   grep the tree for `sizeof(` applied to an enum type or
   binary serialization of an enum outside the property
   system (network sync `ChecksumForSync` uses explicit
   `CRC_AddLONG` on values, fine); confirm no precompiled
   static lib in the link contains engine entity classes
   (Tremor/SDL/libctru do not). If `-fno-short-enums`
   unexpectedly breaks the build, the fallback is a
   reader-only patch: in `ReadProperties_t`'s INDEX group,
   split out `EPT_ENUM`/`EPT_FLAGS` to read into a temp
   `INDEX` and `memcpy` only the low byte — noted here as
   strictly inferior (leaves `WriteProperties_t` and every
   other enum-width assumption broken).
3. **Instrumentation to keep / fix in Build 16**: keep
   FREEGUARD + read-ctx (they are the proof instrument).
   Fix the ctx staleness found in §3: clear
   class/prop/dst in `Sam3DSSetReadEntity` (or at
   `ReadState_new_t` loop top) and set ctx in the
   `CTFileName` `operator>>` path, so any residual catch
   names its true owner. Add one boot-time layout line,
   printed once: `sizeof(EventEType)`, `offsetof(CTrigger,
   m_strMessage)`, `sizeof(CTrigger)`.
4. **Proof lines (what success looks like in the Build 16
   log)**:
   - Boot/layout line shows `sizeof(EventEType)=4` and
     `offsetof(CTrigger, m_strMessage)=320`.
   - Hatshepsut load: **zero** lines matching
     `FREEGUARD insane chunk … class=Trigger prop=Message`
     (Build 15: 56) and zero insane-chunk catches with the
     `operator>>(CTString)` caller anywhere in the state
     phase — in particular entities 78, 103 and 141 all read
     clean, unguarded.
   - `LOAD state done / game on` still reached, with the
     `freeguard skipped=` total collapsing from 20,693 to
     the NEIGHBOUR false-positive floor only (the known
     bin-head/tail sentinel class, all `ent=-1` / pre-window)
     — i.e. no *insane-chunk* skips at all during
     `LOAD state`.
   - Hardware (the real verdict, per standing orders): the
     same CIA-side build loads Hatshepsut on Nate's unit
     past every historical kill point with no crash dump —
     the first hardware run in 6 builds where the state read
     is not the suspect if anything else fails.

*End of Lane J audit.*
