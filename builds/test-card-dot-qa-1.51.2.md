# Serious Sam New 3DS: Dot QA 1.51.2

This installer combines both Build 51 fix branches. It does not replace the
upstream development branch. It contains the port, not the original game data.

- Make an out-of-memory failure exit with a diagnostic instead of returning
  a null pointer to engine code. Keep cold-load read-ahead, but bypass it
  during a live level transition when the previous level still holds assets.
- Deduplicate exact preloaded sector links without changing their order:
  7,600 duplicate links in Hatshepsut and 2,161 in Sand Canyon.
- Reuse the CPU model-view-projection calculation when the matrices match.
  The program still checks live GPU state before deciding to skip a write.
- Decode each packed vertex position once and use an equivalent binary32
  range guard. A host fixture matched all 66,629,254 old/new decisions.

No changes to system clocks, resolution, graphics settings, or enemy detail.

## New 3DS check

1. Back up your save before installing. The CIA keeps the Build 51 title ID
   and uses title version 1.51.2, so it updates the existing title. Keep your
   existing game data and configuration.
2. Compare the same Hatshepsut save, view, route, and settings, collecting at
   least three 300-frame windows. Compare `B50 RSPLIT2 bg=` and
   `B37 PHASE2 hist=` (p50/p95/p99 in ms). Look for visible differences in
   sky and geometry. Azahar checks do not measure physical hardware FPS.
3. Finish Hatshepsut and advance from the stats screen to Sand Canyon. Check
   for controllable gameplay, not just a progress bar. Keep the game log,
   witness log, and optional OOM receipt (`build51-dotqa2*.log`), plus the
   latest part of `boot.log` if it fails.

## Verification scope

The final ARM11 program was extracted from the CIA after checking its
content hash, title ID, and version, and reached the main menu in Azahar.
The MVP fixture compared 38,400 draws bit-for-bit including invalidation
and overlay writes. The renderer changes reduce work, but a frame-time gain
has not been measured on a console. The old Build 51 logs identify the
background pass reaching 11.3 ms/frame in several 300-frame windows.

Neither experimental cache trim ships. The broad trim recovered about
49.6 MiB of linear memory but forced shared textures to reload. The later
trim could not run before a texture allocation failed in brush preload.
Both instrumented runs reached Hatshepsut; neither established a successful
handoff to Sand Canyon. In those failures, the allocator wrote an OOM receipt
instead of letting the engine continue with a null pointer.
