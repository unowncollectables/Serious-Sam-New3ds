# Patch 19 — Build 13: FREEGUARD break-bounds + state markers/32

Build 13 (UniqueId 0x53A0E, CTR-P-SAM14, title 0x00040000053A0E00).
Inputs: `crash-analysis-build12.md` (dump 27: the state-read death
recurred in `_free_r` — PC `_free_r + 0x3C`, `ldr r3,[r4,#4]`,
FAR 0x11DD589C — via the same FreeMemory ← operator>>(CTString) ←
ReadProperties_t chain as Build 11, but FREEGUARD never fired),
`hardware-verdict-build11.md`. All markers rebranded B12 → B13;
banner "SAM3DS BUILD 13 (freeguard break-bounds + state markers/32)"
(BootMark3DS.cpp) and "Serious Sam 3DS Build 13" (Console.cpp);
engine log `build13.log`.

## 1. Why Build 12's guard passed on garbage (dump 27)

The freed chunk's size field was 0x08EEABA0 — pointer-like garbage,
not a plausible chunk size, but patch 18's two checks were both
absolute, and the garbage satisfied both:

- masked size 0x08EEABA0 (~142.9 MiB) lies inside [16, 256 MB];
- computed next chunk 0x11DD5898 lies inside the app window
  [0x08000000, 0x20000000).

`_free_r` then trusted the header, walked to 0x11DD5898 and faulted
reading its size field at 0x11DD589C. An absolute window cannot
convict an in-window lie. The missing invariant is relative: a
legitimate chunk lives between the heap base and the **current
program break**, and its size cannot reach past that break.

## 2. FREEGUARD, strengthened (Base/Memory.cpp)

All patch-18 checks are kept (pointer in app window and 8-aligned
before any dereference; IS_MMAPPED clear; masked size in
[16, 256 MB]; next chunk inside the window). Added, in
`FreeMemory`:

- **Heap-break-relative bounds.** The current break is fetched with
  `sbrk(0)` (newlib; declared in `<sys/unistd.h>` as
  `void *sbrk(ptrdiff_t)`, redeclared at the site so the guard does
  not depend on what StdH.h pulls in — verified a real text symbol
  in the Build 13 ELF, from libctru's syscalls). The heap base is
  dlmalloc's own `__malloc_sbrk_base` (a data symbol exported by
  this toolchain's dlmalloc, verified present in the Build 12 and
  Build 13 ELFs), cached on first use, falling back to the app
  window floor 0x08000000 if it is ever NULL. A legitimate chunk
  must satisfy all three:
  - chunk ≥ heap base,
  - chunk < sbrk(0),
  - masked size ≤ sbrk(0) − chunk (equivalently chunk + size ≤
    break).
  If `sbrk(0)` ever returns a value outside the app window, the
  break checks are skipped rather than risk false positives.
- **8-aligned masked size** — defence-in-depth only. dlmalloc chunk
  sizes are 8-aligned, but note honestly: 0x08EEABA0 IS 8-aligned,
  so this check alone would NOT have caught dump 27; it guards the
  class, not this instance.
- No two-header validation: dereferencing the next chunk's header
  is literally the faulting instruction in dump 27, so the guard
  never dereferences an address it has not already bounded by
  arithmetic alone.

On any failed check the free is skipped and the line (cap raised
10 → 25 so the danger window's first failure always prints) is:

`SAM3DS B13 FREEGUARD insane chunk mem=%p sizefield=0x%08x caller=%p break=%p -- free skipped`

— now naming the current break alongside mem, size field and
caller, so a recurrence shows the guard's own arithmetic in the log.

### Would it have caught dump 27? Yes — by ~49×

Ground truth from the dump itself (crash-analysis-build12.md):
dlmalloc's top chunk sat at 0x091CF430 and the freed chunk
p = 0x08EEACF8, so the entire remaining heap from p to the top was
3,032,888 B. The garbage size field claimed 0x08EEABA0 ≈ 142.9 MiB
— about 49× the remaining heap. The size-vs-remaining-heap test
(0x08EEABA0 ≤ sbrk(0) − 0x08EEACF8, where sbrk(0) ≈ top ≈
0x091CF430 at that moment, giving a budget of ~3.0 MB) fails by two
orders of magnitude, before any dereference of the next chunk.
Build 12's window test needed next-chunk ≥ 0x20000000 to fire; the
break test needs only the heap's own bookkeeping.

## 3. Finer state markers (World/WorldIO.cpp)

Dump 27 died between the entity-128 and entity-256 stamps (log
window: entities 129–255 of 1585) — a 128-entity blind window.
`ReadState_new_t` now stamps every 32 entities for entities
0–511 and every 128 thereafter: 16 + ~9 = ~25 lines for a
1585-entity world, so log volume stays sane while the early danger
window narrows 4×. Begin/done brackets unchanged apart from the
rebrand.

## 4. Honest scope note

This hardens the guard and narrows the window; it does not find
the corrupting write. The sprayer is convicted only if the sibling
lanes (offline .wld parse, dump symbolication) land it — if they
do, their fix folds in on top of this patch. What Build 13
guarantees on its own: if the corruption recurs in the same form,
the load names it (mem / size field / caller / break), skips the
poisoned free, and survives — and the state markers bracket the
responsible entity range to within 32 entities.

texpad needed no action: Lane DUMP verified it working on
hardware (zero `C3D_TexInit` failures in build12.log vs 315 in
Build 11).

## 5. What success looks like

`LOAD begin` → texpad lines (no `C3D_TexInit … failed`) →
`LOAD brushes done` → `LOAD state begin entities=1585` →
entity stamps at 0, 32, 64, … 480, 512, 640, … → `LOAD state
done / game on` → the Hatshepsut spawn view. A B13 FREEGUARD line
naming mem/size/caller/break followed by `state done` is the
second-best outcome: the corruption recurs, is named with the
guard's arithmetic, and the load survives it.
