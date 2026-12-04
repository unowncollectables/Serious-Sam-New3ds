# Sam Build 13 — Luma crash analysis (dump 28), Dec 4, 2026

Analyst pass on `crash_dump_00000028.dmp` (3,260 B, from Nate's
hardware; additional-data title word 0x053A0E00 = Build 13,
verified). Companion files: `build13.log` (1,521 lines, from
`build13-63e0d541.log`), `boot-52f08f36.log` (boot markers only,
no anomalies). Symbolicated against the preserved Build 13 ELF
(`phase2/runs/ssam-tfe-BUILD13.elf`); the trace was independently
re-derived by Lane A-verify (`build14/lane-a-verify.md`) with
**zero refutations**, and two of its refinements are incorporated
(the raw size field is exactly 0x14, §3; the realloc evasion, §7).

**Headline: the guard worked, then a different-shaped lie walked
past it.** FREEGUARD fired 25 times (its log cap) and the load
survived entity #141 — the entity that killed Build 12 — reaching
the entity-1024 marker before dying at entity **#1145** (proven,
§5) on a free whose header passes every patch-19 check. The
corruption is unchanged in kind; only its detection point moved,
exactly as the Build 13 WLD lane predicted
(`build13/wld-entity-window.md` §8).

## 1. How far the run got (log)

- `LOAD begin` → texpad lines, **zero `C3D_TexInit … failed`**
  (texpad still proven) → `LOAD brushes done` →
  `LOAD state begin entities=1585`.
- State markers print at 0, 32, …, 512, 640, 768, 896, **1024** —
  and the log ends there (next marker would be 1152). Death
  bracket: entities **1025–1151**.
- **25 FREEGUARD lines**, exactly the patch-19 log cap. First at
  log line 1481, immediately after the entity-128 marker; they
  continue past the 1024 marker (5 more lines after it). Every
  catch was skipped and the load continued — the guard did
  precisely what patch 19 promised, 25 times.
- No `LOAD state done`, no `LOAD FAILED`, no world frame.

## 2. The 25 catches — what they actually look like

The coordinator brief described the catches as "identical in
shape: sizefield=0x00000000, caller=0x1278b8". The log itself
disagrees, and the difference matters:

- **Caller:** 24 of 25 via `0x1278b8` — symbolicated (Lane
  A-verify, disassembly-confirmed): the return address after the
  `bl FreeMemory` at 0x1278B4 inside
  `operator>>(CTStream&, CTString&)`, i.e. the old-buffer free at
  CTString.cpp:320, immediately before the AllocMemory for the
  new string. **One** catch via `0x127324`: the return address
  after the first `bl FreeMemory` in
  `CTString::operator+(CTString const&) const`, freeing the
  intermediate temporary after `operator+=`. Same failure family
  (a CTString buffer free), different call site.
- **Size fields:** 11 are 0x00000000, but the rest are bulk
  non-allocator data of several distinct flavours:
  `0xa9616161` (×2; LE bytes `61 61 61 a9` — ASCII 'a' runs),
  `0x4cffffff`, `0x53ffffff`, `0x00ffffff` (×2; 0xffffff tails —
  colour/alpha-shaped), `0x599f3c78`, `0x5b9e3975`, `0x71a85384`,
  `0x461c2432` (arbitrary bit patterns), `0x00000001`,
  `0x00000005` (small integers).
- **Freed pointers:** many are 0x100-aligned, several in
  consecutive 0x100 strides: 0x8859600/0x8859700,
  0x8809500/0x8809600, 0x8d2b400/0x8d2b500/0x8d2b700/0x8d2b800,
  0x918f500/0x918f900, 0x9190700. Real dlmalloc user pointers
  are 8-aligned but essentially never arrive in 0x100 strides;
  these look like addresses *computed* over a structured region
  (base + n×0x100) or interior pointers into a large data block
  whose contents are exactly the flavours above (text bytes,
  colour words, bit patterns). This is Lane B's territory
  (`build14/lane-b-pattern-hunt.md`); the dump-side fact is
  only that the freed pointer values themselves are not shaped
  like allocator-owned string buffers.

## 3. Dump 28 — the fault, instruction by instruction

A genuine CPU exception dump (same 3,260 B layout as dumps
26/27). `_free_r` in the Build 13 ELF begins at 0x004A1AD4.

| Reg | Value | Note |
|-----|-------|------|
| r0 | 0x00555160 | `&__malloc_av_->bins[…]` sentinel (r2 + 8), computed in the unlink |
| r1 | 0x11000000 | previous chunk's **fd** — sprayed data |
| r2 | 0x00555158 | `__malloc_av_` — identical to dumps 26/27 |
| r3 | 0x18 | next chunk's masked size (24 — plausible-looking) |
| r4 | 0x08C89C0C | computed next chunk = p + 0x14 |
| r5 | 0x12000000 | previous chunk's **bk** — sprayed data |
| r6 | 0x00554CD8 | re-entrancy struct — identical to dumps 26/27 |
| r7 | 0x004BAA40 | .rodata table data — identical to dumps 26/27 |
| r8 | 0x004BAA5A | r7 + 0x1A — identical |
| r9 | 0x005A49E4 | .bss (build-shifted, as before) |
| ip | 0x27 | accumulated size: 0x14 + prev_size 0x13 |
| sp | 0x08007438 | **identical to dumps 26/27** |
| lr | 0x08C89BE5 | computed previous chunk = p − 0x13 (odd address) |
| pc | 0x004A1B5C | **`_free_r + 0x88`** |
| DFSR | 0x805 | translation fault, **write** (WnR set) |
| FAR | 0x1100000C | = fd + 12 — unmapped |

The freed block: mem = 0x08C89C00 (stack sp+4, the slot
`_free_r` itself stores mem to), chunk p = mem − 8 =
0x08C89BF8. Trace:

```
4a1af8: ldr r0, [r1, #-4]     ; size field = 0x00000014 (see below)
4a1b00: sub lr, r1, #8        ; lr = p = 0x08C89BF8
4a1b04: bic ip, r0, #1        ; ip = masked size = 0x14
4a1b08: add r4, lr, ip        ; r4 = next chunk = 0x08C89C0C ✓
4a1b10: ldr r3, [r4, #4]      ; next chunk's size field
4a1b18: bic r3, r3, #3        ; r3 = 0x18 ✓
       ... forward check: chunk-after-next's PREV_INUSE is set,
           no forward consolidation ...
4a1b30: (PREV_INUSE of the freed chunk tested -- NOT set, so
         backward consolidation proceeds; Lane A-verify: this
         branch is why the raw size field is provably 0x14 and
         not 0x15 -- with bit 0 set the path is skipped)
4a1b38: ldr r1, [r1, #-8]     ; prev_size = [p] = 0x13
4a1b40: sub lr, lr, r1        ; lr = prev chunk = 0x08C89BE5 ✓
4a1b44: add ip, ip, r1        ; ip = 0x14 + 0x13 = 0x27 ✓
4a1b48: ldr r1, [lr, #8]      ; fd = 0x11000000 ✓
4a1b58: ldr r5, [lr, #12]     ; bk = 0x12000000 ✓
4a1b5c: str r5, [r1, #12]     ; FAULT -- write to 0x1100000C
```

Every register matches this trace arithmetically. **Verdict:
option (b) from the brief — the same free-chain death as dumps
26/27, at a later entity — but reached through backward
consolidation rather than the forward walk, and through a
header that is *locally* plausible instead of wildly large.**
The header words around the freed block — prev_size 0x13,
size 0x14, next chunk's size 0x18, fd 0x11000000, bk
0x12000000 — are a run of small sequential integers and two
round 0x01000000-stride values: structured non-allocator data,
the same signature as the catches in §2 at a different offset.

## 4. Why FREEGUARD passed the killing free

Three candidate explanations were tested against the source
and the log:

**(a) The 25-line cap disarmed the guard — REFUTED.**
`Memory.cpp` (Build 13 source, guard at lines 229–238): the
counter `ctB13FreeGuardLogged` gates **only the CPrintF**. The
skip (`return`) sits outside the cap test and is unconditional.
Protection never disarms. (The cap's only effect: catches
26…N are skipped silently — which is why the log shows
exactly 25 lines and the run's true catch count is unknown.
Build 14 raises the cap and counts every skip.)

**(b) The free bypassed FreeMemory — REFUTED for this path.**
Lane A-verify's audit: every CTString-buffer free reachable
from the state read (destructor, both `operator=`, `operator>>`,
ReadUntilEOF/LoadKeepCRLF) goes through the guarded
`FreeMemory`. The killing free's own caller (0x1278b8) is the
same call site as 24 of the caught frees — it demonstrably
passed *through* the guard.

**(c) The header satisfied every check — CONFIRMED, and the
mechanism is a masking mismatch.** The patch-19 guard computed
`ulSize = ulSizeField & ~7` and tested *that*: field 0x14 →
ulSize 16, which is ≥ 16, ≤ 256 MB, 8-aligned (16 & 7 == 0),
and satisfies chunk + 16 ≤ break trivially. But `_free_r`
masks only bit 0: it sees size **0x14 = 20**, which is *not* a
multiple of 8 and can never be a dlmalloc chunk size. The
guard also tested flag bit 1 (IS_MMAPPED) but not bit 2
(NON_MAIN_ARENA) — and 0x14 has bit 2 set. In this sbrk-only,
single-arena dlmalloc, bits 1 and 2 of a legitimate size field
are always zero; 0x14's bit 2 alone convicts it. Finally, the
guard never looked at prev_size (0x13 — also not a multiple
of 8, also impossible as a chunk size), which is the word
`_free_r` actually died on. The guard validated a *laundered*
version of the header; _free_r consumed the raw one.

## 5. The crashing entity is #1145 — proven

Same method that identified #103 and #141, now with both
slots agreeing:

- Stack slots sp+184 = sp+252 = **0x479 = 1145** — the
  current-entity-index candidate (141 in dump 27, inside its
  log bracket). 1145 lies inside this run's log bracket
  (1024, 1152). ✓
- Stack slot sp+164 = **0x636 = 1590**. In dumps 26/27 this
  slot held 1515 / 2216, proven by the WLD lane to be the
  entity's `en_ulID`. Entity **#1145 has ulID 1590** in the
  creation pass. ✓
- sp+296 = 0x631 = 1585, the total entity count, as before. ✓

Entity #1145 (`classes\Trigger.ecl`, start 0x282ABD, rt 5,
37 properties, trailer 16): its prop[21] is
`CTrigger.m_strMessage` (STRINGTRANS, ulid 0x00CD0D), DTRS at
0x282C5D, **declared length 0** — byte-for-byte the same read
shape as #103 and #141 (full profile: Lane B). Three deaths,
three Triggers, three empty `m_strMessage` DTRS frees, three
different detection points (103 → 141 → 1145) on an identical
file: the detection point tracks heap state, not file content.
The stack's chunk IDs are again DTRS/PRPS/WSTA/WRLD at the
identical offsets (sp+24/84, sp+168, sp+384, sp+424), and the
call chain is frame-for-frame dumps 26/27's:
`operator>>` ← `CEntity::ReadProperties_t` ← `CEntity::Read_t`
← `CLiveEntity::Read_t` ← `CRationalEntity::Read_t` ←
`CWorld::ReadState_new_t` ← `ReadState_t` ← `Read_t` ←
`Load_t` ← `CNetworkLibrary::StartPeerToPeer_t` ←
`CGame::NewGame` (last link by source; no return address for
it survives in the dumped stack — Lane A-verify).

## 6. The sprayer — what the pattern now supports

Proven:
- The corruption predates the state loop's detection points
  and moves between identical runs; the .wld file is innocent
  (offline parse, zero desyncs, all 1585 entities).
- The overwritten regions contain structured data in several
  flavours (zero words, ASCII runs, 0xffffff-tailed words,
  arbitrary bit patterns, small sequential integers,
  0x01000000-stride values) — not one repeated magic value.
- The freed pointers handed to the guard include values that
  were never shaped like heap string buffers (0x100 strides).

Lane B's full pattern hunt (`build14/lane-b-pattern-hunt.md`)
sharpens this considerably. Its headline: **the freed
pointers are not chunk starts at all** — they are 0x100-aligned
addresses in at least six clusters across a ~24 MB heap span,
sitting at a fixed offset inside 256-byte records (stride
neighbours share the identical mem−4 word), and the catches
bracket exactly the entity ranges dominated by rt-3
(model-bearing) classes whose reads include MI03 sub-block
string reads into freshly built `CModelInstance` objects.
Its ranked candidates:

1. **The reader addresses the wrong object/field for a subset
   of string reads** — the destination "CTString" is a word
   inside a 256-strided record array, so its "old buffer" is
   a record address. Explains the alignment, the strides, the
   shared header words, the multiple data flavours and the
   episodic brackets; the prime suspects are the port-touched
   model-instance/MI03 sub-object reads.
2. A recurring writer spraying pointer-table data (requires
   the sprayed data to itself be a table of record pointers —
   a narrower, stranger claim).
3. Bitwise/by-value copying of CTString-bearing objects
   (model instances in growable containers) — fits the lone
   `operator+` catch, not the stride geometry.
4. Header-only heap-metadata spray — **demoted**: Build 13's
   catches show the pointers themselves are record addresses.
5. Bad file data — ruled out (offline parse, §5).

Still unknown: the writing/addressing instruction itself. No
dump names it, and Build 13's instrumentation could not see
it. That is what Build 14's registry is for: it converts "a
header is garbage" into "this specific block, allocated here,
had its header changed between allocation and free" — and
its REGROW path covers the realloc side as well. Lane B's
suggested discriminator (identify the allocation owning one
stride cluster, e.g. 0x8D2B400–0x8D2B800, at a state marker)
is the follow-up if Build 14's registry lines don't settle
candidate 1 vs 2 on their own.

## 7. What Build 14 changes (patch 20)

1. **FREEGUARD v3** (`Sam3DSHeaderInsane`, Memory.cpp): the
   size is validated *as _free_r computes it* (mask bit 0
   only; the result must be 8-aligned, in [16, 256 MB], and
   break-bounded); flag bits 1 **and** 2 must both be clear;
   when PREV_INUSE is clear, prev_size must itself be a legal
   chunk size bounded by the heap below the chunk. Dump 28's
   header fails three of these independently (0x14 & 7 ≠ 0;
   bit 2 set; prev_size 0x13 & 7 ≠ 0). Log line now prints
   prevsize too; cap raised 25 → 64; **every** skip is counted
   and the total prints in the `state done` line.
2. **Allocation registry** (the sprayer tripwire): while
   `CWorld::Load_t` runs, AllocMemory tags every block (size
   field as malloc wrote it, requested size, allocating
   caller) in a static side table. FreeMemory cross-checks:
   a registered block whose current size field differs from
   the registered one (modulo PREV_INUSE) is **proof of an
   after-allocation overwrite** — skipped, and logged as
   REGSIZE naming both fields and both callers. Registry
   misses fall back to the v3 header checks (pre-window
   blocks are legitimate) and are counted. Window stats
   (live/peak/hit/miss/mismatch) print at close.
3. **REGROW**: `ResizeMemory`/`GrowMemory` no longer hands
   realloc() an insane or registry-mismatched block (Lane
   A-verify found this unguarded path reachable on CTString
   buffers at CTString.cpp:91 and :560 and on the stream
   buffer at Stream.cpp:1202). A fresh buffer is allocated,
   the registered payload copied, the poisoned block leaked,
   and the save is logged. Minor, out-of-path: `delete[]` on
   new[] stream buffers (Stream.cpp:1033, 1277, 296) uses the
   matching allocator and is not a guard evasion for this
   failure class.

What Build 14 does **not** do: find the writing instruction.
If the sprayer overwrites a live block's *payload* or a chunk
that is never freed during the window, the registry cannot
see it; and a sprayed chunk first touched by malloc (not
free) can still kill the allocator mid-load. The honest
expectation is the one the WLD lane set: with every insane
free skipped and every changed header named, the load should
reach `state done / game on` — and if it dies again, the
REGSIZE/REGROW lines will have named the sprayer's victims
with allocation sites, which no previous build could do.
