# Build 50 — HARDWARE VERDICT (Dec 9, 2026)

Inputs: `build50.log` (5,801 lines), `build50-witness.log`, `boot.log`, Luma `crash_dump_00000045.dmp`. Nate: "luma crashed as 2nd was loading".

## The crash: out of heap during the level-2 texture preload
- `LOAD begin world=Levels/02_SandCanyon.wld`, then the PARLOAD texture window. On item ~10, the log shows:
  `ALLOCFAIL site=AllocMemory size=349520 ... heapspan=66957312 arena=66957312 inuse=44692064 freearena=22265248`,
  followed by `FatalError: Not enough memory (349520 bytes needed)!`. The Luma dump is that FatalError.
- The 64 MiB heap was fully grown, with 22 MB free, but no single free block was 349 KB.
- **Cause: B50's pool fragmented the heap.** It took 1 MB chunks with `memalign` whenever a size class ran dry. By the level-2 load it held 15 chunks, taken at different times (12 at level-1 `state-done`, 15 after ~19 minutes of play), scattered through the heap. Each one pins the space around it, so the big texture buffers (350 KB–1.6 MB) had no room.
- **Second cause:** the readahead bracket sizes itself from the 178 MB grant (`(grant - highwater)/4`, clamped to 32 MB). The malloc heap has been 64 MiB since B44, so the bracket always allows 32 MB of buffers. That is about the heap's whole free space at a level change.
- The pool itself behaved: `bad=0 double=0 cut=0 fallback=0` all session, 5.0 M allocations.

## Level 1 load: the pool did not speed it up
| stage | B49 | B50 |
|---|---|---|
| brushes | 29.5 s | 27.9 s |
| pass2-read | 56.9 s | 55.1 s |
| state-done total | 125 s | 119 s |

The guard cost went from 7.2 s to 0.3 s, but allocation was not what these stages wait on. Brush 1 of 335 took 7.7 s by itself (`BRUSHLOAD slow brush=1/335 ms=7684 bytes=675644`): one 675 KB brush, probably the world-base brush.

## FPS: the sky background costs 11.3 ms every frame
`B50 RSPLIT2`: `bg=11.3–11.4` ms/frame in every window, whatever the view.
- `sector_geo` is 1.1–6.8 ms and `sector_ents` 0.7–6.0 ms; both include the background's own sectors.
- So nearly all of the 11.3 ms is the walk in `AddZoningSectorsAroundEntity` for the background viewer: it scans every polygon of every sector the viewer stands in to find the portals.
- That is most of RSPLIT's init bucket (12.3–14.7 ms), and a quarter to a third of the whole render (25–44 ms).

## Not answered by this run
Whether the level-2 brush stage still degrades. The load died before reaching it.
