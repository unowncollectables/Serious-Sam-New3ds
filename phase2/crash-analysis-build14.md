# Sam Build 14 — Luma crash analysis (dump 29), Dec 4, 2026

Analyst pass on `crash_dump_00000029.dmp` (3,620 B, from Nate's
hardware, Sam Build 14 run). Companion file:
`build14-7502642e.log` (1,503 lines, from
`build14-7502642e.log`). Symbolicated against the preserved
Build 14 ELF (`phase2/runs/ssam-tfe-BUILD14.elf`); entity
identification from the offline parser trace
(`phase2/build13/wldparse/full-trace.txt`).

**Headline: FREEGUARD v3 and the registry both did their jobs —
and the load still died, one hop further out.** The guard
caught 8 insane frees (all from the `operator>>` site) and the
load passed entity #384. It then died at entity **#401**
(proven, §5) — not on a Trigger DTRS read, but on a
**ModelHolder2 STRING read** — on a free whose *own* chunk
header is completely legal (size field 0x29) and passes every
v3 check and, so far as the log can tell, the registry. The
insanity has moved into the **next chunk**: `_free_r`'s
forward consolidation unlinked a "free chunk" whose fd is a
C++ vtable pointer and whose bk is the integer 5, and faulted
writing through bk. No previous build's guard — and no guard
that only inspects the freed chunk — can see this one.

## 1. How far the run got (log)

- `LOAD begin` → `REGWINDOW open` → texpad lines, **zero
  `C3D_TexInit … failed`** → `LOAD brushes done` →
  `LOAD state begin entities=1585`.
- Build 14 stamps state markers every **32** entities:
  0, 32, …, 352, **384** — and the log ends there. Strict
  death bracket from the log: entities **385–415** (next
  marker would be 416). This is inside the coarser
  385–511 bracket the /128-marker framing of earlier builds
  would give; the /32 markers tighten it by 96 entities.
- **8 FREEGUARD catches**, all `caller=0x128110` (§2), all
  skipped, load continued. **8 REGMISS lines**, all
  "pre-window block" — exactly the REGMISS print cap, so
  later misses (if any) are silent. **Zero REGSIZE lines,
  zero REGROW lines in the whole log**: the registry never
  once saw a registered block whose size field changed
  between allocation and free.
- No `LOAD state done`, no `LOAD FAILED`, no world frame.

## 2. The 8 catches — and the caller, verified

All eight catches are at the same call site, verified against
the Build 14 ELF by disassembly:

```
1280e4 <operator>>(CTStream&, CTString&)>:
128108: ldr  r0, [r5]          ; old buffer
12810c: bl   FreeMemory        ; CTString.cpp:320 free
128110: ldr  r0, [sp, #4]      ; RETURN ADDRESS = 0x128110
```

Caller **0x128110 in Build 14 = the `operator>>` FreeMemory
call site**, the exact analogue of Build 13's 0x1278b8
(shifted by patch-20 code growth). ✓

| mem | sizefield | prevsize | reading |
|-----|-----------|----------|---------|
| 0x8957800 | 0xff5a629a | 0xff747ebb | bulk data, 0xFF-led |
| 0x8ee9c00 | 0x00000005 | 0x3d4ccccd | prevsize = float **0.05** exactly |
| 0x8889300 | 0x00000001 | 0x00000029 | small ints (prevsize 0x29 — cf. §3) |
| 0x8851600 | 0x27000000 | 0x26000000 | byte-lane values 0x27 / 0x26 |
| 0x8744b00 | 0x00000004 | 0x00000000 | small int / zero |
| 0x8745600 | 0xff0000ff | 0x0000ff00 | colour/alpha-shaped words |
| 0x8734400 | 0x0000000f | 0x00000001 | small ints |
| 0x8807200 | 0xff806a62 | 0xff856d64 | bulk data, 0xFF-led |

Every caught mem is **0x100-aligned** (8/8) — the
256-stride record-address signature from Build 13 is intact.
The header flavours are the same zoo as before (bulk/0xFF
data, colour words, a float, small integers, byte-lane
counters 0x26/0x27). Two catches (0x8957800 after the
entity-96 marker, 0x8ee9c00 after entity 128) precede the
entity-160 marker; the rest fall in (192, 288]. None fall
after entity 288 — the sprayer's *detectable* episode was
over before the death bracket, exactly the decoupling of
write and detection seen in Builds 11–13.

## 3. Dump 29 — verification

A genuine CPU exception dump, format v1.3, but **not** the
3,260 B layout of dumps 26/27/28: total **3,620 B** =
40 header + 92 registers + 96 code + **3,376 stack** + 16
additional data. The stack section grew by exactly 360 B.

- Additional data: ASCII `Serious ` + title-ID low word
  bytes `00 0F 3A 05` = **0x053A0F00**, high word
  0x00040000 → title **0x00040000053A0F00 = Build 14** ✓
- Code dump (file offset 132, 96 B) is a byte-exact copy of
  ELF .text **0x004A2414–0x004A2473** (verified word for
  word); the faulting instruction is its final word, as in
  dump 27. No build/artifact mismatch.
- Exception: **DFSR 0x00000805** — translation fault,
  **write** (WnR bit 0x800 set, FS 0x5). **FAR 0x0000000D**
  — decoded in §4 as bk + 8, i.e. the faulting store's own
  target. CPSR 0x880F0010, user mode.

## 4. The fault, instruction by instruction

`_free_r` in the Build 14 ELF begins at 0x004A2354 (Lane B
§e), so pc 0x004A2470 is **`_free_r + 0x11C`** — a new fault
offset: dumps 26/27/28 died at +0x258 / +0x3C / +0x88.

| Reg | Value | Note |
|-----|-------|------|
| r0 | 0x00000005 | next chunk's **bk** — sprayed/object data |
| r1 | 0x00000129 | combined size \| 1 (ip \| 1, computed at 0x4A245C) |
| r2 | 0x00555158 | `__malloc_av_` — identical to dumps 26/27/28 |
| r3 | 0x0054BA40 | next chunk's **fd** — a vtable pointer (§6) |
| r4 | 0x08EE5798 | computed next chunk = p + 0x28 |
| r5 | 0x00000000 | chunk-after-next's PREV_INUSE — clear |
| r6 | 0x00554CD8 | re-entrancy struct — identical to dumps 26/27/28 |
| r7 | 0x091D5380 | heap top neighbourhood (break in log ≈ 0x91D1000–0x91EA000) |
| r8 | 0x00554CD8 | = r6 (caller-frame residue) |
| r9–r11 | 0x1B6 / 0x10000 / 1 | caller-frame residue (FreeMemory's B14 frame is larger; not `_free_r` state) |
| ip | 0x00000128 | accumulated size: 0x28 + 0x100 |
| sp | 0x080072D0 | dumps 26/27/28: 0x08007438 — see §5 |
| lr | 0x08EE5770 | chunk p = mem − 8 (scratch, as before) |
| pc | 0x004A2470 | **`_free_r + 0x11C`** |

The freed block: mem = stack sp+4 = **0x08EE5778** (the slot
`_free_r` itself stores mem to, as in every prior dump);
chunk p = mem − 8 = **0x08EE5770** = lr ✓. Trace, from the
ELF disassembly:

```
4a2378: ldr r0, [r1, #-4]     ; size field of freed chunk
4a2380: sub lr, r1, #8        ; lr = p = 0x08EE5770 ✓
4a2384: bic ip, r0, #1        ; ip = masked size = 0x28
                              ;   (proven by r4 = p + 0x28 below)
4a2388: add r4, lr, ip        ; r4 = next chunk = 0x08EE5798 ✓
4a2390: ldr r3, [r4, #4]      ; next chunk's size field
4a2398: bic r3, r3, #3        ; masked next size = 0x100
                              ;   (proven by ip final, below)
4a2394: and r5, r0, #1        ; r5 = freed chunk's PREV_INUSE
4a23a0: cmp r5, #0            ; ... whose flags survive to —
4a23b4: bne 4a2448            ; — this branch: TAKEN, so
                              ;   PREV_INUSE was SET, raw size
                              ;   field = 0x28|1 = 0x29, and
                              ;   backward consolidation is
                              ;   correctly skipped
4a23a8: add r5, r4, r3        ; chunk-after-next = 0x08EE5898
4a23ac: ldr r5, [r5, #4]      ; its size field
4a23b0: and r5, r5, #1        ; its PREV_INUSE = 0 (r5 final)
                              ;   → dlmalloc believes the next
                              ;   chunk is FREE
4a2448: cmp r5, #0            ; confirmed clear → forward
                              ;   consolidation proceeds
4a2450: add ip, ip, r3        ; ip = 0x28 + 0x100 = 0x128 ✓
4a2454: add r0, r2, #8        ; r0 = bin sentinel 0x00555160
4a2458: ldr r3, [r4, #8]      ; fd = [next+8]  = 0x0054BA40 ✓
4a245c: orr r1, ip, #1        ; r1 = 0x129 ✓
4a2460: cmp r3, r0            ; fd != sentinel → unlink path
4a2468: ldr r0, [r4, #12]     ; bk = [next+12] = 5 ✓
4a246c: str r0, [r3, #12]     ; [fd+12] = bk — completed
                              ;   (wrote 5 over .data at
                              ;   0x0054BA4C — see §6)
4a2470: str r3, [r0, #8]      ; FAULT — write fd to
                              ;   bk + 8 = 0x0000000D = FAR ✓
```

Every register matches this trace arithmetically (r4 − p =
0x28; ip − 0x28 = 0x100; r1 = ip|1; FAR = r0 + 8). **Verdict:
`free()` was handed a chunk whose own header is genuine-
looking in every particular, and died unlinking the chunk
after it.** The header `_free_r` consumed past mem−4 —
next chunk's size 0x100, fd 0x0054BA40, bk 5 — is not
allocator data.

## 5. The live call chain, SP arithmetic, and entity #401

**SP arithmetic.** sp = 0x080072D0 vs 0x08007438 in dumps
26/27/28: Δ = **−0x168 = −360**, exactly the stack dump's
growth (3,016 → 3,376 B). Every stack slot shared with the
prior dumps sits at its old offset **+ 360**, uniformly —
Build 14's guard/registry frames are deeper, the frame
*layout* is otherwise unchanged. All identifications below
use the +360 mapping and check out at every slot.

| Stack (B14) | Prior | Address | Function |
|-------|-------|---------|----------|
| sp+404 | sp+44 | 0x0013A9C0 | `CEntity::ReadProperties_t(CTStream&)` |
| sp+516 | sp+156 | 0x00352D74 | `CEntity::Read_t(CTStream*)` |
| sp+564 | sp+204 | 0x00353090 | `CLiveEntity::Read_t(CTStream*)` |
| sp+580 | sp+220 | 0x003530C8 | `CRationalEntity::Read_t(CTStream*)` |
| sp+636 | sp+276 | 0x0022EC38 | `CWorld::ReadState_new_t(CTStream*)` |
| sp+732 | sp+372 | 0x00230920 | `CWorld::ReadState_t(CTStream*)` |
| sp+772 | sp+412 | 0x00230A34 | `CWorld::Read_t(CTStream*)` |
| sp+804 | sp+444 | 0x00230BBC | `CWorld::Load_t(CTFileName const&)` |
| sp+924 | sp+564 | 0x001C31E0 | `CNetworkLibrary::StartPeerToPeer_t(…)` |
| sp+996 | — | 0x0033860C | `CGame::NewGame(…)` |

Above `ReadProperties_t`, the chain is by construction the
same as every prior dump: `_free_r` ← `free` ← `FreeMemory`
← `operator>>(CTStream&, CTString&)` ← `ReadProperties_t`.
Two honest caveats: (i) the `operator>>` return address
0x128110 itself does **not** survive anywhere in dump 29's
stack (full scan) — the top ~360 B hold FreeMemory's larger
B14 frame and stale, file-path-shaped words (returns into
`ExpandFilePath_read`, `CTFileStream::Open_t`, `FileExists`
— dead stack from earlier opens at the same depth, not live
frames); the free's caller is nonetheless proven for this
path by the log, where all 8 catches print 0x128110, and by
the `ReadProperties_t` return sitting in its caller frame.
(ii) The final `NewGame` link now *does* have a return
address in the dump (sp+996), one better than dump 28.

**Chunk IDs.** An ASCII scan of the 3,376-byte stack finds
exactly four printable runs ≥ 4 chars: **`PRPS`** at sp+444
and sp+528, **`WSTA`** at sp+744, **`WRLD`** at sp+784 —
each at its prior-dump offset + 360 (PRPS was sp+168;
WSTA sp+384; WRLD sp+424). **There is no `DTRS` anywhere
in the stack.** The slot that held DTRS in the
`ReadProperties_t` frame in dumps 26/27/28 (sp+84 → sp+444
here) holds **PRPS**: the in-flight read was a plain
**STRING property read under PRPS**, not a STRINGTRANS/DTRS
read. First time in four dumps.

**The crashing entity is #401 — proven, three slots agree:**

- sp+544 = sp+612 = **0x191 = 401** — the current-entity-
  index candidate slots (prior sp+184/sp+252, +360), inside
  both the strict log bracket (385–415) and the coarse one
  (385–511). ✓
- sp+524 = **0x2CB = 715** — the `en_ulID` slot (prior
  sp+164). Entity **#401 has uid 715** in the creation
  pass. ✓
- sp+656 = 0x631 = 1585, the total entity count (prior
  sp+296). ✓

**Entity #401** (`classes\ModelHolder2.ecl`, uid 715, start
0x1FABCD, **rt 3**, 46 properties, trailer 16): a torch
model holder (`Models\LightSources\Torch03\Torch.mdl`).
Its only CTString frees inside `ReadProperties_t` are its
two STRING properties:

```
prop[9]  @0x1FACF9 CModelHolder2.m_strName        STRING len=6  'Tourch'
prop[10] @0x1FAD07 CModelHolder2.m_strDescription STRING len=37 'Torch,Torch -> Torch destruction wood'
```

(FILENAME props read by dictionary index and do not free a
CTString; there is no STRINGTRANS in this entity, and no
Trigger — hence no DTRS — anywhere in entities 385–415.)
The dump does not discriminate prop[9] from prop[10]; both
are the same `operator>>` free. One size observation cuts
against both being pristine: a freshly constructed member
holds the ctor `""` buffer, a 16-byte chunk (masked size
0x10), but the killed chunk's masked size is **0x28** (a
32-byte user area). Either the destination member had
already been assigned a ≤31-char value earlier in this
entity's read (the rt-3 base-class model-object/MI03
sub-block is read immediately before PRPS in the same
`Read_t`, and is full of CTString traffic), or the freed
pointer was never that member's ctor buffer at all. The
dump cannot decide between those; both are live.

Death-bracket census (entities 385–415, from the trace):
14 WorldBase, 9 ModelHolder2, 7 Light, 1 GradientMarker —
an rt-3-bearing, model-holder-dense window with **zero
Triggers and zero DTRS reads**, unlike all three prior
death brackets.

## 6. Guard verdict: the killer free PASSED — and the next chunk is a C++ object

Run FREEGUARD v3's checks against the killed chunk's own
header, as `_free_r` consumed it:

- mem 0x08EE5778: in window, 8-aligned ✓
- size field **0x29**: flag bits 1+2 = 0x29 & 6 = 0 ✓;
  masked (bit 0 only) = 0x28, 8-aligned ✓, in [16, 256 MB]
  ✓; chunk + size = 0x08EE5798, below the break by ~3.0 MB
  (top ≈ 0x091D5380) ✓
- PREV_INUSE is **set**, so v3's prev_size check is not
  applicable and `_free_r` never reads prev_size either.

**Every check passes.** Registry: no REGSIZE line exists
anywhere in the log, so if this block was allocated inside
the window, its size field at free time matched its
registered field (modulo PREV_INUSE) — i.e. it was, by
every instrument Build 14 carries, a legitimate free. (If
it was a registry miss, the print cap of 8 was exhausted at
the brushes phase, so the log cannot tell; flagged as
unknowable, not assumed.)

The insanity is entirely in the **next chunk**, which no
guard in Builds 12–14 inspects — and, per the Build 12
analysis §7, *cannot* inspect first, because validating it
means dereferencing it. Its words, as `_free_r` read them:

- size field → masked size **0x100 = 256** — the stride
  value itself, appearing for the first time as a "size"
  rather than as the spacing of the freed pointers.
- fd = **0x0054BA40** — not a heap pointer and not a bin
  pointer (bins live at `__malloc_av_` = 0x00555158). In
  the Build 14 ELF, 0x0054BA38 is `_ZTV17CModelDestruction`
  (the `CModelDestruction` vtable, .data); **fd =
  vtable + 8 is exactly the vptr value an ARM-EABI C++
  object carries** as its first word.
- bk = **5** — a small integer. An object field, not a link.

Read together, the "next chunk" is the head of a live C++
object allocation (vptr, then small-int fields), not a
free-list chunk at all: either a genuine in-use allocation
whose *following* chunk's PREV_INUSE bit was clear (so
dlmalloc mistook it for free), or an address 0x28 past the
freed pointer that simply lands inside object data. The
first unlink store even completed — `_free_r` wrote bk=5
into .data at 0x0054BA4C (fd+12) before dying on the second
store — a (harmless, static-data) corruption the dump
proves happened. Note also the neighbourhood link to §2:
the catch at entity ~128–160 freed mem 0x8EE9C00, in the
same 0x08EE5xxx–0x08EE9xxx heap region as the killer
(0x08EE5778), ~0x4400 away.

**Comparison across dumps 26/27/28/29:**

| | 26 (B11) | 27 (B12) | 28 (B13) | **29 (B14)** |
|---|---|---|---|---|
| death entity | #103 | #141 | #1145 | **#401** |
| read | Trigger DTRS | Trigger DTRS | Trigger DTRS | **ModelHolder2 STRING** |
| freed hdr | size 0x3C0000 | size = heap ptr | size 0x14, prev 0x13 | **size 0x29 — fully legal** |
| guard result | (no guard) | passed (window) | passed (masking) | **passed v3 + registry** |
| fault | 2nd hop load | 1st hop load | backward unlink store | **forward unlink store** |
| PC | _free_r+0x258 | +0x3C | +0x88 | **+0x11C** |
| DFSR/FAR | read / 0x8EAE41E8 | read / 0x11DD589C | write / 0x1100000C | **write / 0x0000000D** |

Same disease (bulk non-allocator data where dlmalloc
metadata must be, detected on an `operator>>` free in
`ReadState_new_t`), new flavour in every other respect:
new entity class, new property type, new consolidation
direction, and the first killer whose own header is
indistinguishable from a real chunk. The monotone-run
signature of dump 28 (0x11–0x14) does not recur; in its
place the 256 stride shows up *inside* the header
(next-chunk "size" 0x100), and the fd/bk pair is a vptr and
a small int — object data, not an index run.

## 7. What this rules in / rules out

**Rules out:**

- **The freed chunk's own header as the (only) place a
  guard needs to look.** Dump 29's killer passes v3's
  complete check list *and* the registry. Any Build 15
  guard that validates only mem−4/mem−8 will pass the next
  one of these too, if it has this shape.
- **REGSIZE-style registry mismatch as the sprayer's
  tell.** A full run to entity 401 produced zero REGSIZE
  and zero REGROW lines. The sprayer does not (detectably)
  rewrite the size field of registered, in-window blocks
  between allocation and free. Its victims are pre-window
  blocks, never-freed-during-window blocks, payloads — or,
  as here, the chunk *after* the freed one.
- **The Trigger/DTRS read as the death site.** Three
  dumps made it look structural; it was incidental. The
  common factor across all four deaths is only:
  `operator>>` freeing a CTString's old buffer during
  `ReadState_new_t`, in a heap already containing
  non-allocator data in allocator-shaped positions.
- **Bad file data** (again): the offline parser walks all
  1,585 entities with zero desync; entity #401 and both its
  STRING values are ordinary.

**Rules in:**

- **The corruption targets heap *metadata positions*
  adjacent to legitimate allocations**, not only the
  string buffers themselves: here a legal 0x28 chunk is
  followed by object data (vptr + ints) wearing a
  plausible 0x100 size field, with the following chunk's
  PREV_INUSE clear. Whoever/what
...[truncated 1206 chars]