# TEST CARD — Serious Sam 3DS, Build 0 (Phase 0 memory-mode probe)

Your turn, Nate. Two tiny CIAs, ~2 minutes total. This is the task6
memory-mode protocol: the 178 MB build (BUILD0-178) and the 124 MB control
(MEMPROBE-A-124), same code, only the memory mode differs.

Setup: install both CIAs with FBI (see `sd-layout-and-install.md`), and put
`SE1_10b.gro` in `sdmc:/sam3ds/data/`.

## Run this for EACH build (178 first, then 124)

1. **Launch it from the HOME menu.** Note: does the console bounce/reboot
   on the way in? (One line: "bounced" or "straight in".)
2. The top screen shows the probe readout and ends at **READY**.
   Did READY appear? (yes/no)
3. **Press HOME.** Does the HOME menu come up normally?
4. Wait ~10 seconds on the HOME menu, then **reopen the game** (resume).
   Does it come back to the probe screen?
5. **Press START.** The screen should print the exit lines and the app
   should close cleanly back to HOME. Did it? (yes/no)
6. If anything hangs or crashes at any step: hold power, note which step.

## Then send back

- The file `sdmc:/sam3ds/build0.log` (both runs append to it — that's fine,
  each run starts with its `SAM3DS BUILD 0 tag=...` header line).
- One line per build for: launch bounce? / HOME ok? / resume ok? /
  clean exit?

## What the log must show (Ghost checks these)

Per run: `APPMEMALLOC limit` (≈186,646,528 B expected for 178;
≈130,023,424 B for 124), heap override line (16 MiB / 8 MiB),
`LINEAR-FREE after init`, `MALLOC-PROBE`, `NDSP init`, the `DATA-GRO`
listing with SE1_10b.gro found, `ELAPSED main->READY`, and a final
`EXIT clean` line.

## What this decides

- Both builds behave → the port targets **178 MB** (the full TFE budget).
- 178 misbehaves but 124 is clean → port targets **124 MB** (reduced
  texture tier), still a complete game.
- The log's APPMEMALLOC line is the tiebreaker if behaviour is ambiguous:
  if the 178 CIA's limit doesn't read ≈178 MB, the RSF didn't take and
  the behaviour verdict doesn't count.
