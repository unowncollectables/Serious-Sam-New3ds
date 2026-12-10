# Serious Sam New 3DS: Dot QA 1.51.1

Build 51 plus the allocator guard and rendering changes, with additional
vertex-staging work and bounded old-level texture cleanup. This is a
combined test build, not a change to the upstream development branch.

## What to check on a New 3DS

1. Back up your save before installing. The CIA keeps the existing title ID
   and uses title version 1.51.1, so it updates an installed Build 51.
   Use your existing data folders; do not replace them.
2. For a performance comparison, use the same Hatshepsut save, view, route,
   and settings on each build. Play through at least three 300-frame windows.
   Compare the `B50 RSPLIT2 bg=` numbers and the `B37 PHASE2 hist=`
   p50/p95/p99 values in the engine log. Note any sky, portal, or geometry
   differences. Frame rates from an emulator are not hardware results.
3. Finish Hatshepsut and move from the stats screen into Sand Canyon.
   Check for the first controllable gameplay, not just a progress-bar advance.
   Look for `LEVELTEX trim linearkb=before->after`, `MEMFAIL`, and
   `LOAD state done / game on`. A busy GPU or queued texture upload makes
   cleanup skip rather than free memory still in use.
4. If reporting a failure, keep `build51-dotqa1.log`,
   `build51-dotqa1-witness.log`, and `build51-dotqa1-oom.log` if present,
   plus the latest part of `boot.log`.

Tuning does not change the console clock, resolution, enemy detail, or
graphics settings. The separate test harness that starts a map automatically
and turns off cold-load read-ahead is not included in the installer.
