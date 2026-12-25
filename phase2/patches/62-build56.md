# Patch 62 · Build 56 (v1.56.0): put the 1.52.0 load path back in the binary

Claude, Dec 18. Source only, not compiled.

## What the 1.55.0 hardware run showed

Nate's 1.55.0 run (Ghost's Drive folder "Serious Sam": `build55-dotqa0.log`,
`build55-dotqa0-oom.log`, `boot-44d5e331.log`) loaded and played Hatshepsut
(335 brushes in 26.6 s), then stopped loading `Levels/02_SandCanyon.wld`:

    SAM3DS ALLOCFAIL stop site=operator new[] size=786528 caller=0x129288
    arena=66453504 inuse=44275792 freearena=22177712 keepcost=8016

786528 bytes is one Sand Canyon texture (`Floor01.tex` has that length).
Heap in use at the load start was 36.2 MB against 25.5 MB at level 1.

## Why: the binary was not 1.52.0 underneath

The repo's B55 engine files match 1.52.0 byte for byte, so the source was
not the difference. The log shows the compiled binary was:

| 1.52.0 code (Dot, in `phase2/build51`) | 1.52.0 log | 1.54.0 / 1.55.0 logs |
|---|---|---|
| `Unzip.cpp` archive index, prints `SAM3DS ZIPINDEX entries=` at every boot | yes | no |
| `Stream.cpp` atomic save, prints `SAM3DS SAVE fsync` on the first save | yes | no (1.55.0 quick-saved 3 times) |
| `ParallelPreload.cpp`: `readahead=off reason=level-transition` on a level change | n/a | no; ran a read-ahead bracket instead |

The bracket was `bytes<=10469944`. 1.52.0's code caps it at 4 MB, and the
level-change branch skips it. Only the original Build 51 file (ec4f69a:
a third of free heap, up to 12 MB, no level-change check) gives 10 MB.
So Ghost's engine tree still held the pre-Dot Build 51 copies of the
`phase2/build51` files, with the build52 to build55 overlays copied on top
(the 1.55.0 log has Dot's OOM line format, which came in via build55's
`Memory.cpp`). That leaves out all of Dot's level-change memory work:
read-ahead off on a level change, the level 1 texture trim in `WorldIO.cpp`,
the serial low-headroom load, and Dot's fixes in `World.cpp`,
`Network.cpp`, `SessionState.cpp`, `Model.cpp` and the rest.

1.54.0's log also lacks `ZIPINDEX`, so 1.54.0 was built the same way.

The 1.52.0 to 1.55.0 `BUILDING.md` overlay loop is also broken (the
`grep -E '/build[0-9]+/Sources$' | sort -V)` line lost its end and swallowed
the next commands into a quoted string), which may be why a hand-run or
older tree was used.

## The change

- `phase2/build56/Sources` = every file of every `build*/Sources` overlay,
  newest copy (exactly what applying all overlays in `sort -V` order
  gives), with `SAM3DS_BUILD_NUMBER 56`. Copied over any engine tree it
  restores 1.52.0 + 1.55.0. No code changes beyond the build number.
- `phase2/build56/packaging/build-dot-qa-cia.sh` refuses an ELF missing
  any of the 1.52.0 stamps (ZIPINDEX, level-transition read-ahead off,
  serial-low-headroom, LEVELTEX trim, TEXSPILL, SAVE fsync).
- `phase2/build56/BUILDING.md`: fresh-clone steps with one copy of
  build56, a fixed overlay loop, and an ELF `strings` check.

## How to check it

[Test card 1.56.0](../../builds/test-card-build56.md): `ZIPINDEX` at boot,
`readahead=off reason=level-transition` during the Sand Canyon load,
then play Sand Canyon.

## Not known yet

Whether 1.52.0's level-change handling is enough on its own on hardware:
no log of a 1.52.0 Hatshepsut-to-Sand Canyon change on the console exists
in the repo. If 1.56.0 still stops there, its log will now show which of
the 1.52.0 paths ran.
