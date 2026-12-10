# Serious Sam New 3DS: Dot QA 1.51.3

This is one Build 51 test installer with the prior combined fixes and newer
texture-memory and rendering changes. Use the same game data and settings.
Back up your save before installing: this updates the same title ID.
There is no retail game data in the CIA.

## What's different

- Tile new RGBA textures directly into their owned linear destination.
  Existing/prepared texture updates retain the prior path. The fused
  path removes two CPU scratch allocations and an extra full image copy.
- Bind existing textures by a checked slot hint instead of normally
  scanning the registry. Old names, recycled slots and collisions still
  use the exact comparison/fallback.
- Expand packed vertices with word loads only where source alignment is
  proven. The unaligned fallback, vertex rejection and rendered bytes
  stay the same.
- Preserve the next map's resident brush textures when freeing unused
  old textures under memory pressure. Keep a smaller speculative
  read-ahead allowance for new sessions. An unusually large texture
  frame can borrow spare linear memory after a heap allocation failure,
  with a fixed reserve for GPU assets.
- Only read the selected encounter's map art while drawing a loading
  screen; use TFE's own path dots, and skip absent decorations safely.

## Device check

1. Compare the same Hatshepsut view and route with the prior CIA; capture
   at least three 300-frame windows on each build. Use `B37 PHASE2 hist=`
   for p50/p95/p99 and check `B50 RSPLIT2` for scene components.
2. Advance from Hatshepsut into Sand Canyon and move after it loads.
   If it stalls, keep `build51-dotqa3*.log` and the latest `boot.log`.
   `LEVELTEX brush trim` and `TEXSPILL` describe the pressure paths.
3. Note texture changes or first-use pauses. No clocks, enemy settings, or
   graphics quality options were changed. Emulator timing isn't hardware FPS.

## Measured in Azahar

- Identical Hatshepsut brush preload: 404 uploads / 1,260 mip levels /
  11,026,560 padded pixels, 3.423 seconds down to 2.377 seconds in the
  engine's upload timer. The fused tiler matched 12,800 fixture levels.
- 179 adjacent A/B pairs with matched draw, vertex and texture-call
  counts in the opening scene: draw-subroutine median 1.592 → 0.834 ms
  and p95 1.692 → 0.917 ms, measured in guest ticks. This is not total
  frame time or a combat benchmark.
- In 4,096 paired menu draws, aligned vertex staging alone took 29.36%
  fewer guest ticks with no staged-byte difference. A host fixture
  separately exercised the unaligned fallback.
