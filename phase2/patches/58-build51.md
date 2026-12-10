# Patch 58 — Build 51 (v1.51.0): heap fix for the level-2 load, sky-background CPU

Status: **source only. Memory.cpp, ParallelPreload.cpp and Render.cpp (with RenderAdding.cpp) compile for ARM11 (not linked).** Verdict for B50: `phase2/hardware-verdict-build50.md`.

1. **Pool in one piece** (`Memory.cpp`).
   - The pool now reserves a single 24 MB region at its first allocation (static init, empty heap), so it sits at the bottom of the heap.
   - No more `memalign` chunks during play. Once the region is full, small blocks go to malloc.
   - Everything else in the pool (classes, free lists, guards, receipts) is unchanged. `chunks=` in the POOL line now reads 24, and `chunkfail=1` means the reservation failed and the pool is off.
2. **Readahead sized from the real heap** (`ParallelPreload.cpp`, new overlay from the B36 tree; no later patch touched it).
   - The cap is now a third of the actual free heap (mallinfo free plus heap not yet grown into, of 64 MiB), between 2 and 12 MB.
   - It used to be `(178 MB grant - highwater)/4`, which always clamped to 32 MB.
   - B49's level-2 window peaked at 11.5 MB.
3. **Per-sector portal lists** (`RenderAdding.cpp`, new overlay; it is `#include`d into Render.cpp).
   - `AddZoningSectorsAroundEntity` walks a cached list of each sector's portal polygons instead of every polygon in the sector.
   - The cache is rebuilt at every world-load mark (`_sam3ds_ulLoadGen`, bumped in `Sam3DSLoadMark`). Each entry is also checked against the sector's polygon array and count.
   - Aim: `RSPLIT2 bg=` drops from 11.3 ms toward ~1 ms, and RSPLIT `init` with it.
4. **`B51 MEM tag= linfree= heapfree= heapinuse=`** at every LOADTIMER mark. This gives data on the linear-memory headroom before anyone moves the 64/114 heap/linear split.
5. `Sam3DSBuild.h`: 51. Packaging renamed.

## Falsifiers
- An ALLOCFAIL again: memory, not fragmentation. Read `B51 MEM` before changing the split.
- `bg=` unchanged: the cost is not the polygon scan. TestSphere and the sectors' BSP trees are next.
- Missing sky, or missing areas through portals: the portal cache is wrong. Revert item 3.
