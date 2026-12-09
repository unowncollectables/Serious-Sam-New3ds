# Patch 57 — Build 50 (v1.50.0): level 2 load, stylus lag, load receipts

Status: **source only. Memory.cpp, BrushArchive.cpp, Render.cpp (with RendASER.cpp), Game.cpp and SeriousSam.cpp compile for ARM11 (not linked).** The pool logic also passed a 4-million-operation random alloc/free stress test on the host, with contents checked on every free. Verdict for B49: `phase2/hardware-verdict-build49.md`.

## Changes

1. **Small-block pool** (`Engine/Base/Memory.cpp`, new overlay from the B36 tree; no later patch touched it).
   - Every `AllocMemory` and `operator new`/`new[]` of 16 KB or less now comes from a pool:
     - 36 size classes;
     - 64 KB slabs, cut from 1 MB chunks that are taken from the heap with `memalign` as needed (capped at 40 MB of the 64 MB heap);
     - one free list per class.
   - Alloc and free are O(1).
   - Ownership is by address: a table marks every 64 KB slab of the heap window that the pool owns. `FreeMemory`, `operator delete` and `ResizeMemory` send pool blocks to the pool and everything else to `free()`/`realloc()`.
   - Pool blocks skip the B16–B21 registry and guards, which read dlmalloc chunk headers that pool blocks do not have.
   - Safety:
     - A double free is detected by a magic word and skipped (`double=`).
     - A free of a pointer that is not a block start is leaked, never linked (`bad=`).
     - A corrupted free-list link drops the rest of that list instead of handing out garbage (`cut=`).
   - Blocks over 16 KB, and anything once the pool is at its cap or the heap refuses a chunk, fall back to malloc (`fallback=`, `chunkfail=`).
   - Receipt: `B50 POOL tag=<stage> chunks= slabs= live= allocs= frees= fallback= chunkfail= bad= double= cut=` at every LOADTIMER mark.
   - Aim: the level-2 brush stage stops degrading. Level 1's brush stage (29.5 s) and pass2-read (56.9 s) should also drop, along with the 7.2 s of guard work.
2. **Brush-load receipts** (`Engine/Brushes/BrushArchive.cpp`, new overlay).
   - `B50 BRUSHLOAD slow brush=i/n ms= bytes=` for any brush that takes 500 ms or more, followed by a POOL line.
   - `B50 BRUSHLOAD done brushes= ms= slow= max_ms= max_brush=` at the end of the stage.
3. **Stylus lag** (`GameMP/Game.cpp`). The drag is consumed on every `CreateAction` call, the per-frame prescan included, so each frame's drag is applied once, in that frame.
4. **Sharp turning on** (`SeriousSam.cpp`, `Sam3DSForceSharpTurning` after the layout). `PSF_SHARPTURNING` is set on all 8 profiles every boot, and `inp_bAllowPrescan=1`. Receipt: `B50 SHARPTURN on (N profiles switched)`.
5. **RSPLIT2** (`Render.cpp`, `RendASER.cpp`). `B50 RSPLIT2 sectors=/f sector_geo= sector_ents= bg=` is printed after each RSPLIT line.
   - Splits AddActiveSector (vertex/plane transform, screen polygons, clipping, edges) from the entities standing in the sector, and times the sky-background add.
   - Brush entities' own sectors nest inside `sector_ents`.
6. `Sam3DSBuild.h`: 50. Packaging renamed.

## Falsifiers
- **Level 2 still stalls with low `fallback`:** the allocator was not the cause. The BRUSHLOAD slow lines then name the brush and its size.
- **High `bad`/`double`/`cut` counts, or a crash in free/malloc:** some code mixes the pool with `free()`. Revert item 1.
- **Stylus overshoots or jitters:** revert item 3.

**Not touched:** texture 721 BADPOS draw (dropped safely).
