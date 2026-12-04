# Sam Build 14 — Lane B: pattern hunt (entity #1145, CTString mechanism, sprayer pattern)

Sources: Build 13 log (`~/workspace/user/files/build13-63e0d541.log`),
`phase2/build13/wldparse/full-trace.txt` (re-censused for this lane),
`phase2/crash-analysis-build11.md` (dump 26), `crash-analysis-build12.md`
(dump 27), `phase2/build14/lane-a-verify.md` (dump 28, independently
verified), engine source in `repo/fgs-psvita/Sources/Engine/` (read-only).
Established facts from the coordinator are taken as given and built on.

Headline: **entity #1145 is a Trigger, and its prop[21] is the same empty
DTRS `m_strMessage` read that killed Builds 11 and 12.** That makes three
consecutive crash candidates — #103, #141, #1145 — with an identical
signature. And the 25 FREEGUARD catches in Build 13 are not random heap
noise: 25 of the 26 bad pointers known across all evidence (25 catches +
dump 28's killer) are **0x100-aligned**, several in exact 0x100 strides,
with one header word repeated verbatim at two stride-neighbours. The
freed pointers are addresses inside (or at the starts of records of) a
256-byte-strided data structure — not corrupted chunk headers of ordinary
string buffers.

---

## (a) Entity #1145 and the catch neighbourhoods

### Entity #1145 — full profile

`classes\Trigger.ecl`, uid **1590**, ENT4 start **0x282ABD**, render type
5 (RT_EDITORMODEL), **37 properties**, trailer 16 B (rational: health +
timer + state stack). PRPS begins after the base-class model object;
prop offsets below are packed-ID offsets in the .wld.

| # | offset | property | type | value / note |
|---|--------|----------|------|--------------|
| 0 | 0x282BA1 | CTrigger.m_strName | STRING | len 16, "Trigg Rocketmans" |
| 1–10 | 0x282BB9–0x282C01 | CTrigger.m_penTarget1…10 | ENTITYPTR | by-ID references |
| 11–20 | 0x282C09–0x282C51 | CTrigger.m_eetEvent1…10 | ENUM | |
| **21** | **0x282C59** | **CTrigger.m_strMessage** | **STRINGTRANS** | **DTRS @0x282C5D, len 0 @0x282C61, ""** |
| 22 | 0x282C65 | CTrigger.m_fMessageTime | FLOAT | |
| 23 | 0x282C6D | CTrigger.m_mssMessageSound | ENUM | |
| 24 | 0x282C75 | CTrigger.m_fScore | FLOAT | |
| 25 | 0x282C7D | CTrigger.m_fWaitTime | FLOAT | |
| 26 | 0x282C85 | CTrigger.m_bAutoStart | BOOL | |
| 27 | 0x282C8D | CTrigger.m_iCount | INDEX | |
| 28 | 0x282C95 | CTrigger.m_bUseCount | BOOL | |
| 29 | 0x282C9D | CTrigger.m_bReuseCount | BOOL | |
| 30 | 0x282CA5 | CTrigger.m_bTellCount | BOOL | |
| 31 | 0x282CAD | CTrigger.m_bActive | BOOL | |
| 32 | 0x282CB5 | CTrigger.m_fSendRange | RANGE | |
| 33 | 0x282CBD | CTrigger.m_eetRange | ENUM | |
| 34 | 0x282CC5 | CTrigger.m_iCountTmp | INDEX | |
| 35 | 0x282CCD | CTrigger.m_penCaused | ENTITYPTR | |
| 36 | 0x282CD5 | CTrigger.m_ctMaxTrigs | INDEX | |

Neighbours: #1141 Trigger uid 1585 ("Count Last Fight", start 0x281DEE —
its prop[21] is the same empty DTRS @0x281F8E), #1142/#1143 HealthItem
(rt 3), #1144 TouchField uid 1589 (start 0x282A02), #1146 EnemySpawner
uid 1591 (start 0x282CED). Nothing anomalous in any of them.

**Is #1145 special? Only in the pattern it completes.** Its layout is
byte-for-byte the standard Trigger layout shared by all 102 Triggers in
the level (same ulids, same order — cf. #141 in
`build13/wld-entity-window.md` §3). Its name (16 B) and string lengths
are unremarkable; max STRING len in its window is 61. What it shares
with both previous crash candidates, and with nothing else that has
died, is:

- class **Trigger**, property **[21] `CTrigger.m_strMessage`**,
  type **STRINGTRANS (DTRS)**, value **empty (len 0)**;
- dump 28's stack holds `DTRS` at sp+24 (Lane A §1 #13) — the killing
  free was on a translatable-string read, exactly as in dumps 26/27;
- #1145's DTRS is the **49th** of the file's 111 DTRS reads (its
  neighbour #1141's is the 48th). Builds 11/12 died on the 4th and 5th.
  Build 13 sailed through #103 and #141 (FREEGUARD skipped their bad
  frees instead) and died 44 DTRS reads later, at the next Trigger
  whose free presented a header the guard *passes* (field 0x14 →
  masked 0x10, Lane A §1 #10) but whose "previous chunk" is fake.

So the crash entity is not a property of the entity. The DTRS read is
simply the rarest, most exposed free in the stream (111 in 1585
entities), and `m_strMessage` on a Trigger is where the walk keeps
reaching the bad state. One caution: dump 28 proves the *index* slots
(0x479 at sp+184/sp+252) and the DTRS path; it does not by itself prove
the in-flight property was prop[21] rather than another string read of
#1145 — but #1145 has exactly two string reads before/at the DTRS
(prop[0] STRING, prop[21] DTRS), the stack says DTRS, and both prior
deaths were this exact property. Confidence: high.

### Property-read sequences — entities 140–141 and #1145

**Entity 140** (WorldBase, uid 141, start 0x1CFE2F, rt 4, 50 props,
trailer 0) — the entity read immediately before Build 12's death. Its
only allocating reads are its two STRINGs; the other 48 properties are
fixed-size (3 BOOL, 45 ENTITYPTR):

```
prop[0] @0x1CFE7F CWorldBase.m_strName        STRING len=17 'slanted pillar up'
prop[1] @0x1CFE98 CWorldBase.m_strDescription STRING len=10 'non zoning'
prop[2..49] BOOL ×3, ENTITYPTR ×45 (m_penGravity0-9, Fog0-4, Haze0-4,
            Mirror0-4, Gradient0-19) — no allocation, no free
```

**Entity 141** (Trigger, uid 2216, start 0x1D002A, rt 5, 37 props,
trailer 16) — Build 12's crash candidate; the read sequence up to the
death point:

```
prop[0]  @0x1D010E CTrigger.m_strName     STRING len=13 'Trigger voice'  (free #1: ctor "" buffer)
prop[1..10]  ENTITYPTR ×10 (m_penTarget1-10)
prop[11..20] ENUM ×10 (m_eetEvent1-10)
prop[21] @0x1D01C3 CTrigger.m_strMessage STRINGTRANS DTRS@0x1D01C7 len=0 @0x1D01CB
         → operator>>: FreeMemory(old m_strMessage buffer)  *** BUILD 12 DIED HERE ***
prop[22..36] FLOAT/ENUM/BOOL/INDEX/RANGE/ENTITYPTR scalars (never reached in B12)
```

**Entity 1145**: identical shape — prop[0] STRING len 16 frees the ctor
buffer, props[1–20] are scalars, prop[21] DTRS len 0 @0x282C59 frees
`m_strMessage`'s ctor buffer — **the dump-28 killing free**, except that
in Build 13 the guard *passed* this header (0x14) and `_free_r` died in
backward consolidation on the fake prev chunk (fd=0x11000000,
bk=0x12000000), not on the size walk as in dumps 26/27.

### Neighbourhood censuses (from full-trace.txt, this lane's count)

**Window A — entities 129–255** (Build 12 death bracket; 127 entities):

| class | n | | prop type | reads |
|---|---|---|---|---|
| WorldBase | 93 | | ENTITYPTR | 4325 |
| Light | 11 | | STRING | 243 (max len 54) |
| Trigger | 8 | | BOOL | 455 |
| ModelHolder2 | 5 | | FLOAT | 179 |
| VoiceHolder | 3 | | ENUM | 132 |
| EnemySpawner | 2 | | FILENAME | 57 (dictionary INDEX, no free) |
| StormController, TouchField, WorldSettingsController, SoundHolder, BackgroundViewer | 1 each | | STRINGTRANS | **8 — all `CTrigger.m_strMessage`, all len 0** (entities 141, 196, 208, 218, 229, 246, 250, 254) |

**Window B — entities 1000–1152** (contains the Build 13 crash; 153
entities):

| class | n | | prop type | reads |
|---|---|---|---|---|
| EnemyMarker | 52 | | FLOAT | 1605 |
| EnemySpawner | 33 | | STRING | 278 (max len 61) |
| Trigger | 17 | | ENTITYPTR | 603 |
| ArmorItem | 15 | | ENUM | 563 |
| TouchField | 11 | | BOOL | 479 |
| Headman | 6 | | INDEX | 386 |
| Boneman | 4 | | RANGE | 273 |
| Light, Eyeman, WeaponItem, HealthItem | 3 each | | FLOAT3D | 250 |
| SoundHolder, ModelHolder2, Copier | 1 each | | SOUNDOBJECT | 75 |
| | | | STRINGTRANS | **17 — all `CTrigger.m_strMessage`, all len 0** (1002, 1015, 1018, 1032, 1042, 1060, 1061, 1064, 1074, 1081, 1086, 1093, 1105, 1116, 1117, 1141, **1145**) |

Contrast that matters: Window A is WorldBase-dominated — few classes,
mostly scalar properties, only 243 string frees in 127 entities.
Window B is the enemy/item quarter: rt-3 classes (Headman 121 props,
Boneman 122, Eyeman 146, items 49–51) whose base-class **model-instance
(MI03) sub-block reads contain additional CTString reads** (instance
name, texture IDs, collision-box names — see `wld-entity-window.md` §7),
plus 75 SOUNDOBJECTs. The total string-free density per entity is far
higher in B — which is where the catches concentrate (next section).

### Where the 25 catches fall (Build 13 log, by marker bracket)

| bracket (entities) | catches | mem pointers (sizefield) |
|---|---|---|
| (128, 160] | 1 | 0x8EEB000 (0x00000000) |
| (224, 256] | 3 | 0x8859600, 0x8859700 (both 0xA9616161), 0x87D4700 (0) |
| (256, 288] | 2 | 0x80C5000 (1), 0x8265E00 (0) |
| (512, 768] | 2 | 0x8B33100 (0x461C2432), 0x80621C0 (1) ← the one `operator+` caller |
| (896, 1024] | 12 | 0x9179E00 (0), 0x8809500 (0x4CFFFFFF), 0x8809600 (0x53FFFFFF), 0x917BA00 (0), 0x8D21C00 (0x00FFFFFF), 0x9184600 (0), 0x8D2B400 (0x599F3C78), 0x8D2B500 (0), 0x8D2B700 (0x5B9E3975), 0x8D2B800 (0x71A85384), 0x9185500 (0), 0x9187600 (0x00FFFFFF) |
| (1024, 1145] | 5 | 0x9165800 (0), 0x918E900 (5), 0x918F500 (0), 0x918F900 (0), 0x9190700 (0) |

17 of 25 catches land after entity 896 — i.e. in/after the rt-3-heavy
Window B — and none land in brackets 288–512 or 768–896 despite
hundreds of string reads there. The catches are bursty and clustered,
not uniform: whatever produces bad `str_String` values is active in
episodes, not a constant per-read probability. (Caveat: markers stamp
every 128 entities, so brackets are coarse; and FREEGUARD caps logging
at 25 — the true count is ≥25, unknown above the cap.)

---

## (b) How a CTString comes to free a pointer that was never a heap chunk

### The object and the read path (file:line)

- `CTString` is **a single pointer and nothing else**: `char
  *str_String` is its only data member (Base/CTString.h:29). No length,
  no small-string buffer, no vtable. `sizeof(CTString) == 4`. Any 4-byte
  word, anywhere, *is* a complete CTString as far as the free path is
  concerned.
- Constructor: `str_String = StringDuplicate("")` (Base/CTString.inl:13–
  15) — a 1-byte `AllocMemory` (a 16-byte dlmalloc chunk). Destructor
  and both assignment operators free it through `FreeMemory`
  (CTString.inl:53 ff., :82, :99).
- The stream read, Base/CTString.cpp:311–330 (`operator>>`):

```cpp
311  CTStream &operator>>(CTStream &strmStream, CTString &strString)
316    INDEX iLength;  strmStream>>iLength;
320    FreeMemory(strString.str_String);                    // OLD buffer freed FIRST
321    strString.str_String = (char*)AllocMemory(iLength+1);
325    if (iLength>0) strmStream.Read_t(strString.str_String, iLength);
328    strString.str_String[iLength] = 0;
```

  The free precedes the allocation *and* the payload read, and there is
  **no validity check on the pointer** (the `ASSERT(IsValid())` at :313
  checks non-NULL only and is compiled out in release). The length from
  the stream can therefore never be the cause of a bad *free* — only of
  a bad alloc/read, which would desync the offline parser; the parser
  never desyncs. **The pointer handed to `free()` is 100% pre-existing
  state**: the word sitting in the destination object before the read
  began.
- Addressing of the destination, Entities/EntityProperties.cpp: the
  found-branch STRINGTRANS case (:300–304) and STRING case (:296–298)
  both do `istrm >> PROPERTY(pepProperty->ep_slOffset, CTString)`,
  where `PROPERTY` is `ENTITYPROPERTY(this, offset, type)` =
  `(*((type*)(((UBYTE*)entityptr)+offset)))` (EntityProperties.h:132).
  So the freed pointer is the word at **`entity_base +
  ep_slOffset`** — a class-table offset applied to a heap object
  created in the pass-1 loop. The not-found branch (:167–172) reads
  into a stack-local `CTString strDummy` — always a fresh ctor buffer,
  structurally incapable of producing these catches.
- The one non-`operator>>` catch (caller 0x127324, mem 0x80621C0) is,
  per Lane A's disassembly, the `FreeMemory` at 0x127320 inside
  `CTString::operator+` freeing the intermediate temporary's buffer
  after `operator+=` (`GrowMemory`→`ResizeMemory`→`realloc`,
  Base/Memory.cpp) and a `StringDuplicate`. It is the same disease one
  step removed: a CTString buffer pointer in the string machinery was
  already not an allocator-owned chunk when a free/realloc reached it.
  Note its pointer is the **only** one of the 26 not 0x100-aligned
  (0x…1C0, 64-aligned) — plausibly a different sub-mechanism (a by-value
  CTString copy: `CModelInstance::SetName(CTString strName)` takes its
  string **by value**, Ska/ModelInstance.h:59 — bitwise/container
  copies of a 4-byte-pointer class duplicate or stale the pointer
  without any ownership transfer).

### The three mechanical routes to a never-owned `str_String`

1. **The member word was overwritten in place.** The entity object (or
   model-instance sub-object) is intact and correctly addressed, but
   the 4 bytes at the string member were written by something else
   between construction and the property read. This is the dumps
   26/27 model ("heap spray"). It predicts the freed values look like
   *the sprayer's data* — and in dump 27 the value at mem−4 was itself
   pointer-shaped (0x08EEABA0, 0x160 below mem), i.e. the spray
   contained heap pointers.
2. **The destination address is wrong, so the "CTString" is some other
   word.** If `entity_base` or `ep_slOffset` is off (class-table/layout
   mismatch, or the read landing on a sub-object at a wrong offset),
   `operator>>` frees whatever word happens to sit at that address —
   a float, an index, a pointer into a data buffer — and then *writes
   the new buffer pointer over it*, corrupting that field in return.
   This predicts freed values that are *interior pointers into
   structured buffers at regular strides* — which is what Build 13
   actually shows (below).
3. **The object was bitwise-relocated after construction.** CTString
   has no copy protection: any `memcpy`/array-realloc move of a
   containing struct (model instances live in `CStaticArray`/
   `CDynamicContainer` members, Ska/ModelInstance.h:266 area) leaves
   the moved copy holding the same buffer pointer while the original
   may be freed/reused — the classic double-ownership/interior-pointer
   failure for this class. Predicts duplicates of *real* chunk
   pointers, not 256-strided data addresses; the evidence fits this
   route worst.

### Why the 0x100 pattern discriminates

A freshly constructed entity's string members hold pointers to 1-byte
`StringDuplicate("")` allocations — 16-byte dlmalloc chunks, user
pointers 8-aligned, packed at 16-byte strides in a fresh heap region.
For 25 of 26 bad frees to instead be **0x100-aligned**, with clusters
at exact consecutive strides (0x8859600/+0x100; 0x8809500/+0x100;
0x8D2B400/+0x100/+0x300/+0x400; 0x918F500/+0x400, 0x9190700) is not a
chance pattern (a random 8-aligned pointer is 0x100-aligned with
probability 1/32; 25 in a row ≈ 32⁻²⁵). And the *headers* clinch the
geometry: the word at mem−4 is **identical** (0xA9616161) at both
0x8859600 and 0x8859700, and near-identical (0x4CFFFFFF / 0x53FFFFFF)
at 0x8809500/0x8809600. Identical field values at a fixed offset in
two records 256 bytes apart is the signature of **an array of
256-byte records read at a fixed field offset** — mem sits at the same
position within each record, and mem−4 reads the previous record's
tail field. The freed pointers are therefore best explained as
`record_base + k·256 (+ fixed offset)` addresses inside one or a few
large structured buffers — route 2's prediction (or route 1 with a
sprayer whose data is itself a table of such record pointers).

On the specific "256 = sizeof something" question: **no in-tree
structure involved in the property read was verified at 256 bytes.**
`CEntityProperty` is a small table struct (type/ID/offset/name/editor
fields — tens of bytes), and `CModelInstance` is far larger than 256 B
(multiple `CStaticArray`/`CDynamicContainer` members, `QVect`,
two `ColisionBox`es, `CTFileName`, `CTString`). So the stride almost
certainly lives in the *pointed-to data* (256-byte records/rows —
e.g. a 64-pixel RGBA row is exactly 256 B), not in a property- or
entity-array element size. A property-array stride error is therefore
**not** supported as the source of the 256 pattern; if a stride error
exists, it is in whatever computes the pointers that end up in
`str_String`, or in the addressing of the destination object within a
256-strided container.

---

## (c) The sprayer's write pattern — proven / consistent / unknown

### Proven (directly in dumps/log, arithmetic checks out)

- **The freed pointers are not chunk starts.** Their mem−4 words are:
  0x00000000 (×11 of 25), 0x00000001 (×2), 0x00000005, ASCII
  `0xA9616161` (bytes `61 61 61 A9` = "aaa\xA9", ×2), 0xFFFFFF-tailed
  (0x4CFFFFFF, 0x53FFFFFF, 0x00FFFFFF ×2), and high-entropy words
  (0x461C2432, 0x599F3C78, 0x5B9E3975, 0x71A85384). None is a plausible
  dlmalloc size field for a string buffer. Dump 26: size 0x003C0000,
  next-chunk "size" 0x85D911EC. Dump 27: size = a heap pointer
  (0x08EEABA0). Dump 28: size 0x14 / prev_size 0x13 with fake prev
  chunk fd=0x11000000, bk=0x12000000.
- **The bad pointers are 0x100-aligned and stride-clustered** (25/26;
  clusters listed in §a/§b), spanning heap addresses
  0x080C5000–0x09190700 while the break sat at ~0x91D2000–0x9221000 —
  i.e. they point *into the live heap*, across a ~24 MB span, in at
  least six distinct clusters (0x806–0x826…, 0x87D–0x885…, 0x880…,
  0x8B3…, 0x8D2…, 0x8EE…, 0x916–0x919…). This is not one contiguous
  overwritten region.
- **At least four distinct data flavours sit at mem−4**: zeros; small
  integers (1, 5; dump 28's 0x13/0x14); repeated-byte/ASCII-ish
  (0xA9616161) and 0xFF-runs (…FFFFFF); and high-entropy words, one of
  which (0x461C2432) is a plausible finite float (≈9993.05) while the
  others are not plausible floats, colours, or text. Either several
  different buffers are involved, or one heterogeneous buffer is.
- **Dump 28's neighbourhood contains a monotone small-integer run**:
  0x11, 0x12, 0x13, 0x14 (17, 18, 19, 20) in consecutive positions
  around the fake chunk (fd/bk carry 0x11/0x12 in their top byte;
  prev_size/size are the plain words 0x13/0x14). That is an
  incrementing index/ID-style sequence, not allocator metadata, not
  pixels, not floats.
- **Detection is decoupled from the write.** Three builds died at the
  4th, 5th and ~49th DTRS read respectively, on byte-identical file
  input; Build 13 additionally shows ≥25 earlier bad frees that were
  survivable only because the guard skipped them. The corruption is
  present from at least entity ~129 onward and recurs in episodes
  through #1145.

### Consistent (fits all evidence, not proven)

- **Many small writes, not one bulk overwrite.** One bulk copy would
  produce one cluster, one data flavour, and one detection point.
  Instead: multiple clusters across 24 MB, ≥4 data flavours, bursty
  catch brackets (dense in 896–1145, empty in 288–512 and 768–896),
  and a death point that migrates between builds while the input is
  fixed. The pattern is that of a *recurring writer* active throughout
  the state phase (or an addressing error whose victims are whichever
  records the reader is currently walking), not a single earlier
  stomp — though a brush-phase writer that sprayed many separate
  buffers remains possible.
- **Texture/vertex/index-stream data is the best fit for the header
  flavours, severally**: zeros and 0xFF-runs and repeated bytes fit
  texel data at 256 B row stride (64×RGBA); the float-plausible word
  fits vertex/coordinate data; dump 28's 17-18-19-20 run fits an index
  buffer or ID table. No single one of these explains all four
  flavours — which itself suggests the freed pointers land in
  *several different* graphics/data buffers, i.e. the common factor is
  the pointer *pattern* (256-strided records), not one source buffer.
- **The rt-3 / model-instance correlation**: catch density jumps
  exactly in the entity range dominated by rt-3 classes whose reads
  include MI03 sub-block CTString reads into freshly built
  `CModelInstance` objects (which also take CTStrings by value,
  Ska/ModelInstance.h:59). Consistent with the destination objects in
  the late catches being model-instance sub-objects rather than entity
  members — but the log's 128-entity brackets cannot prove which read
  site each catch came from (all 25 catches report the same caller,
  `operator>>`'s free at 0x1278B8).

### Unknown (no evidence either way)

- **The writer.** No dump or log line names a writing instruction,
  function, or phase. Brush phase, dictionary preload, pass-1
  creation, and pass-2 reads of earlier entities all remain open;
  nothing yet ties the writes to the port's CTR texture path (which
  the Build 11 audit exonerated for its own buffers) or to stock
  engine code.
- **Whether the bad values were written into the string objects, or
  the string objects were never where the reader thinks they are**
  (route 1 vs route 2 in §b). The 256-stride geometry leans route 2 /
  pointer-table, but no observation yet distinguishes "field
  overwritten with a record pointer" from "read addressed the wrong
  record."
- **The true catch count and the first bad free.** FREEGUARD logging
  caps at 25 (the skip itself is unconditional — Lane A §1 #11), and
  the first *logged* catch is at entity ~129–160; earlier bad frees
  with guard-passing headers (the dump 27/28 class) would be
  invisible in this log.
- **What the 256-byte records actually are.** No allocation site in
  the load path has yet been matched to the stride; identifying one
  cluster's buffer (e.g. by heap snapshot at a marker) is the missing
  experiment.

---

## (d) Ranked candidate root causes

1. **Reader addresses the wrong object/field for a subset of string
   reads (route 2): the destination "CTString" is a word inside a
   256-strided record array, so its "old buffer" is a record address.**
   *For:* explains the 0x100 alignment of 25/26 pointers, the exact
   stride clusters, the identical header word at stride neighbours,
   the multiple data flavours (different arrays/classes), the episodic
   catch brackets (only some classes/sub-object reads affected), and
   why the file and the entity at the death point are always ordinary.
   *Against:* no specific mis-addressed read site has been identified
   yet; the main entity-member path (`this + ep_slOffset`,
   EntityProperties.h:132) is stock code that works on desktop, so the
   defect would most likely be in a port-touched sub-object path
   (model-instance/MI03 reads are the prime suspects by correlation).
2. **A recurring writer sprays pointer-bearing data over heap objects
   during the state phase (route 1), including tables of pointers to
   256-strided records.** *For:* dumps 26/27's original reading; dump
   27's pointer-shaped size field; the migrating detection point.
   *Against:* a data spray does not naturally produce *values that are
   themselves* 0x100-aligned record addresses in tight stride clusters
   across six heap regions — that requires the sprayed data to be a
   pointer table, which is a narrower and stranger claim than #1; and
   three builds of audits have found no writing path.
3. **Bitwise relocation / by-value copying of CTString-bearing objects
   (route 3) — model instances in growable containers, `SetName(
   CTString)` by value (Ska/ModelInstance.h:59).** *For:* CTString is
   a bare pointer with no copy semantics protection; the lone
   `operator+` catch (the only non-256-aligned pointer) fits a
   copy/temporary path; late-load catch density tracks rt-3 entities.
   *Against:* predicts duplicated *real* chunk pointers (double-free
   signature), not data-record addresses with data headers; cannot
   explain window-A catches (WorldBase/Light brackets, no model
   instances) on its own.
4. **dlmalloc heap metadata corruption by an unrelated overflow
   (the original "sprayed chunk headers" theory).** *For:* dumps
   26/27 in isolation. *Against:* Build 13's catches refute it as the
   general mechanism — the *pointers themselves* (not just headers)
   are record addresses with record data at mem−4; an overflow that
   only rewrote headers would leave `str_String` values pointing at
   real string chunks. Demoted to a special case of #2.
5. **Bad file data / oversized length at the death reads.** *Ruled
   out:* the offline parser walks all 1585 entities in lockstep and
   lands exactly on ENOR; every death read is a len-0 DTRS whose only
   heap operation is the free of the *previous* buffer
   (CTString.cpp:320 precedes alloc and payload read); the file never
   supplies the freed pointer.

**Suggested next experiment** (for the coordinator, not this lane):
heap-snapshot or canary the region of one stride cluster (e.g.
0x8D2B400–0x8D2B800) at the entity-896 marker and identify which
allocation owns it — naming that one buffer discriminates #1 from #2
immediately: if it is a record array the reader also walks, it's #1;
if it's an unrelated buffer whose *pointers* appear in string fields,
it's #2.

---

## (e) Coordinator reconciliation — Lane B's T1–T7 checklist vs the built binary (COMPLETE)

Lane B's §(b) listed seven binary checks (T1–T7) for the Build 14
ELF. The coordinator re-ran all seven against the built binary
(`ssam-tfe`, preserved as `phase2/runs/ssam-tfe-BUILD14.elf`) by
disassembly. **All pass; no fix was required.**

- **T1 ✓** `FreeMemory` (0x113884): checks in design order — NULL,
  cached sbrk(0), window/alignment gates, heap-base cache,
  `tst lr,#6` (flag bits 1+2), size masked with ~1, [16, 256 MB]
  band, break bounds, chunk-vs-base, then the PREV_INUSE-clear
  prev_size block (8-alignment, ≥16, ≤ heap-below-chunk), then the
  registry.
- **T2 ✓** the logged caller is the raw return address: `mov r6, lr`
  at entry (0x1138a4), passed as the CPrintF argument on both the
  FREEGUARD (0x113aa0) and REGMISS paths — the 0x1278b8-style
  semantics of Builds 12/13 are preserved.
- **T3 ✓** the mismatch path increments the mismatch and skipped
  counters, prints REGSIZE while the printed count ≤ 31 (cap 32),
  then tombstones the entry (0xFFFFFFFF store) and returns without
  freeing. FREEGUARD print cap verified at 64 (`cmp #63; bgt`
  skip-print), REGMISS at 8 (`cmp #7; bgt`).
- **T4 ✓** `AllocMemory` (0x1136e0) captures lr before `malloc`,
  checks the window and degraded flags, reads `[mem-4]`, masks
  bit 0, and calls `Sam3DSRegInsert(mem, field, requested, caller)`.
- **T5 ✓** `ResizeMemory` (0x113bf4) calls `realloc` exactly once
  (stock path only); the defensive path uses AllocMemory + memcpy +
  CPrintF (REGROW), with sbrk for header validation.
- **T6 ✓** `Sam3DSRegWindow` (0x1137ac) zeroes the full stats block
  and sets the window flag on open; the close path stages
  live/peak/hit/miss/mismatch/regrow/overflow for the close line.
  `Sam3DSFreeGuardSkipped` returns the same counter FreeMemory
  increments.
- **T7 ✓** `CWorld::Load_t` (0x230b24) calls `Sam3DSRegWindow`
  three times (open; close on success; close in the catch block)
  and `Sam3DSFreeGuardSkipped` once for the
  `LOAD state done / game on (freeguard skipped=%d)` line; the
  banner reads "SAM3DS BUILD 14 (freeguard v3 + alloc registry +
  state markers/32)".

For future dump symbolication: in the Build 14 ELF, `_free_r` is
at 0x004A2354 and `_malloc_r` at 0x004A1A14 (both shifted from
Build 13 by the patch-20 code growth).
