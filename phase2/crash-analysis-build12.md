# Sam Build 12 — Luma crash analysis (dump 27), Dec 4, 2026

Analyst pass on `crash_dump_00000027.dmp` (3,260 B, from Nate's
hardware, Build 12 — confirmed from the dump's additional-data
section: process "Serious ", title word 0x053A0D00 = Build 12's
title ID 0x00040000053A0D00). Companion file: `build12.log`
(1,476 lines). Symbolicated against the preserved Build 12 ELF
(`phase2/runs/ssam-tfe-BUILD12.elf`). This is the recurrence
patch 18 (Build 12) was built to catch: the same `_free_r` heap
walk as dump 26, one load earlier, with a chunk header that
**passes every FREEGUARD check**. Two corrections to the
coordinator's pre-analysis are recorded where they occur: the
PC offset inside `_free_r` is **+0x3C**, not +0x13C (§3), and
r7/r8 are not type-name strings in either ELF (§2).

## 1. How far the run got (log)

Further than Build 11 in the one place Build 12 instrumented,
and the texpad fix is proven on hardware:

- `SAM3DS B12 LOAD begin world=Levels/01_Hatshepsut.wld`
  (line 1227)
- texpad lines from line 1229 on (`texpad 1x1 -> 8x8` etc.) and
  **zero `C3D_TexInit … failed` lines in the whole log** —
  Build 11 had 315. The sub-8 texture bug is closed.
- `SAM3DS B12 LOAD brushes done` (line 1465) — world geometry
  parsed end to end, as in Build 11.
- `SAM3DS B12 LOAD state begin entities=1585` (line 1474),
  `… state entity 0/1585` (1475), `… state entity 128/1585`
  (1476) — and the log ends there. **No entity-256 stamp, no
  `LOAD state done`, no `LOAD FAILED`, and no FREEGUARD line.**
  The process died inside `CWorld::ReadState_new_t`'s entity
  loop, on an entity in the range **[128, 255]**, in the same
  entity-state phase as dump 26. No world frame was rendered
  from the loaded state.

## 2. Dump parse (Luma3DS exception dump, format v1.3)

Header: magic/version as before, processor 11, total 3,260 B,
register dump 92 B at file offset 40, code dump 96 B at 132,
stack dump 3,016 B at 228, additional data 16 B at 3,244
(40+92+96+3016+16 = 3,260 ✓). A genuine CPU exception dump,
not a svcBreak: the stack is 3 KB of live frames.

| Reg | Value | Note |
|-----|-------|------|
| r0 | 0x08EEABA0 | the freed chunk's size field, raw (loaded from mem−4) |
| r1 | 0x08EEAD00 | the pointer being freed (mem) |
| r2 | 0x00555158 | `__malloc_av_` (.data) — identical to dump 26 |
| r3 | 0x091CF430 | dlmalloc top-chunk pointer, loaded from [r2, #8]; **not** yet overwritten — the faulting load never completed |
| r4 | 0x11DD5898 | computed next-chunk address (chunk + masked size) — unmapped |
| r5 | 0x08EEAE84 | caller leftover (same value as the stack word at sp+12); **not** derived by `_free_r` at this point — unlike dump 26, where r5 held the computed chunk-after-next |
| r6 | 0x00554CD8 | re-entrancy struct pointer, saved from entry r0 — identical to dump 26 |
| r7 | 0x004BAA40 | .rodata — identical to dump 26 (see note below) |
| r8 | 0x004BAA5A | .rodata, r7 + 0x1A — identical to dump 26 |
| r9 | 0x005A49DC | .bss (dump 26: 0x005A49D4; +8 build-to-build shift) |
| r10 | 0x00000016 | identical to dump 26 |
| r11 | 0x00000000 | identical to dump 26 |
| ip | 0x08EEABA0 | masked size (`bic ip, r0, #1`; r0 is even, so ip = r0) |
| sp | 0x08007438 | **identical to dump 26** |
| lr | 0x08EEACF8 | = mem − 8: `_free_r` uses lr as the chunk pointer p (scratch, not a return address) |
| pc | 0x004A1A30 | **`_free_r + 0x3C`** — see §3 |
| cpsr | 0x88000010 | user mode; N flag set, consistent with the preceding `cmp r3, r4` (0x091CF430 < 0x11DD5898) |
| DFSR | 0x00000005 | translation fault, read (WnR = 0) |
| FAR | 0x11DD589C | = r4 + 4 — unmapped |

Note on the register-dump tail: the word after cpsr reads
0x00000005 in this dump (0x00000008 in dump 26) and decodes
cleanly as the DFSR above; the following word, 0x0000100E, is
byte-identical in both dumps and is therefore not
fault-specific data (the Build 11 analysis listed it as the
DFSR; the fault decoding does not depend on it — FAR and the
faulting instruction agree with the 0x00000005 reading).

Note on r7/r8: the coordinator's pre-analysis called these
".rodata type-name strings". They are not. In **both** the
Build 11 and Build 12 ELFs the bytes at 0x004BAA40 are binary
table data immediately following the string
`"13CBrushArchive"` (which ends at 0x004BAA3F); neither address
holds ASCII text. The values are fixed frame locals carried
unchanged across both crashes — consistent with descriptor/
table pointers held by the `ReadProperties_t` frame — but the
dump does not prove what structure they index.

### Code dump check

The 96-byte code dump at file offset 132 is a byte-exact copy
of ELF .text **0x004A19D4–0x004A1A33** (verified word for word
against `ssam-tfe-BUILD12.elf`, including the literal-pool
words 0x00555158 / 0x005B5ED0 / 0x0055514C at its start and
the `_free_r` prologue at code+40). The faulting instruction
at pc is the dump's **final word** (code+92): `E5943004` =
`ldr r3, [r4, #4]`. The code that crashed is the code in the
preserved ELF; there is no build/artifact mismatch.

## 3. The fault, instruction by instruction

`_free_r` (newlib dlmalloc) in the Build 12 ELF begins at
0x004A19F4, so pc 0x004A1A30 is **_free_r + 0x3C** (the
coordinator's +0x13C does not survive the symbol table:
0x004A1A30 − 0x004A19F4 = 0x3C). From entry to the fault:

```
4a19f4: cmp   r1, #0             ; mem != NULL, no early return
4a19f8: bxeq  lr
4a19fc: push  {r4, r5, r6, lr}
4a1a00: sub   sp, sp, #8
4a1a04: mov   r6, r0             ; r6 = reent = 0x00554CD8 ✓
4a1a08: str   r1, [sp, #4]
4a1a0c: bl    __malloc_lock
4a1a10: ldr   r1, [sp, #4]       ; r1 = mem = 0x08EEAD00 ✓
4a1a14: ldr   r2, [pc, #732]     ; r2 = 0x00555158 (__malloc_av_) ✓
4a1a18: ldr   r0, [r1, #-4]      ; r0 = size field at mem-4 = 0x08EEABA0 ✓
4a1a1c: ldr   r3, [r2, #8]       ; r3 = top chunk = 0x091CF430 ✓
4a1a20: sub   lr, r1, #8         ; lr = chunk p = 0x08EEACF8 ✓
4a1a24: bic   ip, r0, #1         ; ip = masked size = 0x08EEABA0 ✓
4a1a28: add   r4, lr, ip         ; r4 = next chunk = 0x11DD5898 ✓
4a1a2c: cmp   r3, r4             ; top != next (cpsr N flag ✓)
4a1a30: ldr   r3, [r4, #4]       ; FAULT — FAR 0x11DD589C, unmapped
```

Every register in the dump matches this trace exactly (r0,
r2, r3, r6, ip, lr, r4 all check out arithmetically; r5 is
untouched caller state because the instructions that write
r5 sit after the fault). **Verdict: free() was handed a
pointer whose chunk header is not allocator data — the same
operative fact as dump 26.** The "size" 0x08EEABA0
(149,859,232 B ≈ 142.9 MiB) is not a size any CTString buffer
ever had, and it is pointer-shaped: it sits just 0x160 below
mem itself (0x08EEAD00 − 0x08EEABA0 = 0x160) and inside the
same 0x08EEA… heap-pointer cluster as every other live heap
pointer in the dump. Read as data, the word at mem−4 is a
heap pointer, not a chunk size — the header slot contains
bulk non-allocator data, exactly the dump 26 signature.

Difference from dump 26's fault: dump 26 died **one load
later** in the same walk. Its next chunk (0x08D52FF8) was
still mapped heap, so the `ldr r3, [r4, #4]` at the
corresponding instruction completed (loading the garbage
"size" 0x85D911EC) and the crash came on the chunk-after-next
load (`_free_r + 0x258` in the Build 11 ELF, FAR
0x8EAE41E8). In dump 27 the computed next chunk is itself
past the end of mapped heap, so the very first next-chunk
dereference faults. Same disease, earlier symptom.

## 4. The live call chain (stack dump)

Read off the stack dump (stack base sp = 0x08007438, file
offset 228; return addresses, deepest last), symbolicated
with `addr2line -f -C` against the Build 12 ELF:

| Stack | Address | Function |
|-------|---------|----------|
| sp+20 | 0x00127820 | `operator>>(CTStream&, CTString&)` |
| sp+44 | 0x0013A2D0 | `CEntity::ReadProperties_t(CTStream&)` |
| sp+156 | 0x0035244C | `CEntity::Read_t(CTStream*)` |
| sp+204 | 0x00352768 | `CLiveEntity::Read_t(CTStream*)` |
| sp+220 | 0x003527A0 | `CRationalEntity::Read_t(CTStream*)` |
| sp+276 | 0x0022E340 | `CWorld::ReadState_new_t(CTStream*)` |
| sp+372 | 0x00230020 | `CWorld::ReadState_t(CTStream*)` |
| sp+412 | 0x00230134 | `CWorld::Read_t(CTStream*)` |
| sp+444 | 0x002302B4 | `CWorld::Load_t(CTFileName const&)` |
| sp+564 | 0x001C28F0 | `CNetworkLibrary::StartPeerToPeer_t(…)` |
| sp+636 | 0x00337CE4 | `CGame::NewGame(…)` |
| — | (menu frames below, sp+692 ff.) | `CGame::ComputerKeyDown` ← `StartSinglePlayerGame()` |

Above `_free_r` sits `FreeMemory` (the return into it is
consumed as `_free_r`'s scratch lr, as in dump 26; the
`operator>>` return at sp+20 is the first true return address
on the stack). **The chain is confirmed identical to dump
26's — same functions, same stack offsets, same sp.** Every
return address differs from dump 26's only by the
build-to-build code shift (e.g. `operator>>` 0x00127790 →
0x00127820, `ReadProperties_t` 0x0013A240 → 0x0013A2D0,
`ReadState_new_t` 0x0022E214 → 0x0022E340). No frame is added,
removed, or reordered. One stack slot that addr2line resolves
differently is **not** a chain difference: sp+420
(0x001C0102, a halfword-aligned leftover inside the
`Read_t`/`Load_t` frames) resolves to a different
`CNetworkLibrary` helper in each ELF purely because the same
raw value lands in different code after the shift; it is data,
not a return address, in both dumps.

## 5. What the stack holds: chunk IDs, counts, candidates

A full ASCII scan of the 3,016-byte stack dump finds exactly
five printable runs of ≥ 4 characters — the stream chunk IDs
in flight, at **identical offsets to dump 26**:

| Stack | ID | Reading |
|-------|-----|---------|
| sp+24 | `DTRS` | data-stream chunk, in the `operator>>` frame |
| sp+84 | `DTRS` | same ID, second copy in the `ReadProperties_t` frame |
| sp+168 | `PRPS` | properties chunk, in the `Read_t` frame |
| sp+384 | `WSTA` | world-state chunk, in the `ReadState_t` frame |
| sp+424 | `WRLD` | world chunk, in the `Read_t`/`Load_t` frames |

So the free that died was, as in dump 26, a **translatable-
string property read** (`PRPS` → property → `DTRS` string)
inside `ReadProperties_t`. No other ASCII — no property name,
no entity name, no file path — survives anywhere on the
stack. The dump does **not** name the property.

Heap/stream pointers on the stack, for the record: the freed
mem itself at sp+4 (0x08EEAD00); a pointer 0x60 past it at
sp+16, sp+128, sp+176 and sp+216 (0x08EEAD60 — inside the
same heap cluster, plausibly the CTString/stream buffer
neighbourhood, not proven to be the same allocation); the
stream object pointer 0x08007604 repeated throughout the
frames (identical in dump 26); the entity/state object
0x08090EE8 at sp+48, sp+80 and sp+280 (identical in dump 26).

Two scalar slots tie the crash to the loop's bookkeeping:

- **sp+296 = 1585** — the total entity count, matching the
  log's `entities=1585` exactly (and identical in dump 26,
  same world). This anchors the `ReadState_new_t` frame.
- **sp+184 = sp+252 = 141** (dump 26: 103 at both slots). The
  same value in two frames, changing between crashes, and —
  in this dump — **inside the log's proven death bracket
  [128, 255]**. It is consistent with the current entity
  index (which would make the crashing entity **#141**), and
  no other interpretation in the dump contradicts it; but
  the dump alone does not prove the slot's identity — it
  could equally be a per-entity property counter that happens
  to fall in the bracket. Report it as the leading candidate,
  not a verdict. (A third differing scalar, sp+164 = 2216 vs
  dump 26's 1515, is unidentified — plausibly a stream offset
  within the state data; nothing in the dump proves it.)

## 6. Why FREEGUARD passed this free

Patch 18's `FreeMemory` guard (patch 18 §2) runs three checks
before the free. Against dump 27's header, every one passes —
arithmetically, not approximately:

1. **Pointer window + alignment.** mem = 0x08EEAD00 ∈
   [0x08000000, 0x20000000) and 0x08EEAD00 & 7 = 0. Pass.
2. **Size field sane.** The field at mem−4 is 0x08EEABA0.
   IS_MMAPPED (bit 1) = 0 — pass. Masked size = 0x08EEABA0
   (the value is even, so masking off the flag bits changes
   nothing) = 149,859,232 B ≈ 142.9 MiB, inside
   [16, 256 MB] — pass. The range's ceiling was set to catch
   dump 26's class of wildness (its chunk-after-next landed
   at 0x8EAE41E4, outside the window); a 143 MiB "size" is
   absurd for a CTString but is not outside a 256 MB window
   on a 256 MB machine, and the check as written cannot tell
   a pointer-shaped size from a large legitimate one.
3. **Next chunk inside the window.** p = mem − 8 =
   0x08EEACF8; next = p + size = 0x08EEACF8 + 0x08EEABA0 =
   **0x11DD5898**, which lies in [0x08000000, 0x20000000) —
   pass. In dump 26 the corresponding sum escaped the
   window at the *second* hop; here the *first* hop already
   lands 0x8C06468 (146,826,344 B ≈ 140 MiB) past the heap
   top while remaining inside the coarse application window,
   because the window test knows nothing about where the
   heap actually ends.

So FREEGUARD did not malfunction and was not bypassed: the
call reached it (no FREEGUARD line in the log is the guard
*voting sane*, not the guard being skipped — `FreeMemory` is
in the chain by construction, and the crash is inside the
`free()` it then legitimately called). The guard's model of
"inside the heap" was the whole 320 MB application window;
dump 27's garbage lives in the gap between the real heap end
(~0x091CF430) and that window's ceiling. The corruption also
moved: dump 26's bad size was 0x003C0000 (~3.75 MiB, next
chunk mapped, second hop wild); dump 27's is a
pointer-shaped value ~143 MiB long. Any guard tuned to dump
26's numbers alone would have missed this one too.

## 7. What would have caught it

**Verdict: a heap-break-relative bound catches this free
decisively; the other candidate validations do not, or
cannot run safely.**

- **Chunk + size ≤ heap break (sbrk(0)) — catches it, with
  ~49× margin.** The dump itself supplies the scale: r3 =
  0x091CF430 is dlmalloc's top-chunk pointer, read from
  `__malloc_av_` at the fault. The next chunk of any real
  chunk must satisfy next ≤ top (it either *is* a chunk
  below the top or *is* the top). Here next − top =
  0x8C06468 (~140 MiB), and the claimed size exceeds the
  entire remaining heap from p to the top chunk
  (0x091CF430 − 0x08EEACF8 = 3,032,888 B ≈ 2.9 MiB) by a
  factor of ~49. A test of the form `chunk < sbrk(0)`,
  `chunk ≥ __malloc_sbrk_base`, and `size ≤ sbrk(0) − chunk`
  rejects this header before any dereference, using only
  values the allocator already maintains. This is the one
  check whose reference point (the break) is independent of
  the corrupted data.
- **Size vs. remaining heap (size ≤ break − chunk)** is the
  same test stated from the size side — equally decisive,
  and the form that generalises if the break is ever
  non-contiguous.
- **Two-header validation — cannot catch this instance, and
  is unsafe to attempt first.** Validating the *next* chunk's
  header means dereferencing next+4 / next+8 — which is
  literally the faulting instruction (`ldr r3, [r4, #4]`,
  FAR 0x11DD589C). When the next chunk is unmapped, the
  validation *is* the crash. It only becomes safe **after**
  a break-relative bound has proven next lies inside mapped
  heap — as defence-in-depth behind that bound, never as a
  substitute for it. (Even then it validates consistency,
  not provenance: a sprayed heap can contain two mutually
  consistent fake headers.)
- **Alignment / flag hygiene — does not catch it.**
  0x08EEABA0 is 8-aligned, PREV_INUSE clear, IS_MMAPPED
  clear. Every cheap bit-level test passes on this garbage,
  because the garbage is a well-formed-looking heap pointer.
- **Caller-/type-specific size caps** (e.g. "no CTString
  buffer exceeds N KiB") would catch this instance at this
  call site, but they are per-caller policy, not an allocator
  invariant — they leave every other `FreeMemory` caller
  exposed to the same spray and false-positive on any
  legitimately large string. Useful as an additional tripwire
  at the `operator>>` site; not the fix.

## 8. What is NOT proven

- **The identity of the corrupting write.** Unchanged from
  dump 26: the corruption was in place before this free ran,
  and neither dump names the writer. The pointer-shaped size
  field (a heap-cluster value 0x160 below mem) is consistent
  with a bulk copy of pointer-bearing data over the header,
  but "consistent with" is all the dump supports.
- **That entity #141 is the crashing entity.** §5's candidate
  slot fits the log bracket [128, 255]; it is not proven to
  be the loop index, and no property or entity name survives
  on the stack.
- **That the sprayer is in the state phase at all.** Both
  crashes *detect* in the state phase because that is where
  the frees concentrate; the brush phase remains, as in the
  Build 11 analysis, the other heavy allocator user in the
  window, and stock engine code that loads this world on
  desktop.
- **Anything about the second hop.** Dump 27 faulted on the
  first next-chunk load, so the dump contains no information
  about what a chunk-after-next computation would have
  produced; r5's value is caller residue, not a computed
  address (§2).

## 9. Bottom line for Build 13

The crash is dump 26 recurring with a header that defeats
window-based validation: same chain, same chunk IDs, same
phase, entity in [128, 255] (candidate #141). FREEGUARD
passed it because all three of its checks are relative to
the application window, and the garbage is window-legal but
heap-impossible. The validation that closes the hole is
break-relative — chunk and chunk+size bounded by the
allocator's own sbrk break / sbrk base — under which this
free is rejected by ~140 MiB of margin before any header
beyond mem−4 is dereferenced. texpad, Build 12's other fix,
is proven good on hardware (zero TexInit failures) and is
not implicated in this crash.
