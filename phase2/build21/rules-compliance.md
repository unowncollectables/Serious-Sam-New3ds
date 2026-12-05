# Build 21 — current-rules compliance check

Nate's Dec 4, 2026 rulings applied to THIS build before packaging.
Base: the Build 20 combined tree. Patch doc: phase2/patches/28-build21.md.

## 1. FULL HARDWARE — COMPLIANT, and this build closes the audit's #1 gap

- RSF carried from the frozen profile (178 MB SystemModeExt,
  CpuSpeed 804MHz, EnableL2Cache: true, CanAccessCore2: true)
  with ONE change: **AffinityMask 1 → 7**. B20's RSF confined the
  process to core 0 despite CanAccessCore2 — the same trap Jak's
  B24/B25 diagnosed. B21's preload probe logs the GRANTED mask
  (svcGetProcessAffinityMask), ideal processor and main-thread
  priority once per process, creates workers only for granted
  cores, and logs any NULL threadCreate. No silent fallbacks.
- Cores 1+2 now run the load pipeline's CPU work (per-object
  Load_t: parsing, decompression, texture conversion). GPU
  uploads stay on the main thread (citro3d single-context) in
  dictionary order.
- GPU command buffer, ring staging, texture paths: the B17–B19
  raised forms, unchanged.

## 2. PROPER RESOLUTION — COMPLIANT (mono), stereo flagged (carried from B20)

- Render targets are the native panels (top 400×240, bottom
  320×240), engine canvas 400×240 = 1:1, aspect from the game's
  own FOV math. No internal downscale.
- **FLAGGED DEVIATION (unchanged from B20):** the top target
  presents GFX_LEFT only — mono. Stereo remains a named gap,
  not silently designed away.

## 3. QUIET SCREENS — COMPLIANT (standing rule, all ports)

- No scrolling log/verbose text on any screen. The full log
  lives in the SD files (sam3ds/build21.log, sam3ds-tse/build21.log,
  boot.log) only.
- ConsolePrintLastLines — the one path that re-drew the console
  tail onto the top screen every game frame — is compiled out on
  3DS. Quantified from B19's hardware log: 1,901 lines /
  95,473 chars printed boot→game-on feed the console buffer;
  the final LOAD-state window alone is 152 lines / 9,281 chars,
  whose trailing-5-second slice re-rendered glyph-by-glyph
  (one Fill + per-glyph PutText per line) on every early
  in-world frame until it aged out — on the order of 10^5
  redundant glyph draws in the first seconds of play, over the
  game view, for text that is never read live. The console
  buffer and the SD log are untouched; only the draw is gone.
  The user-summoned console (ConsoleRender) never runs during
  the blocking load and stays, as a deliberate UI.
- Bottom screen during loads: ONE stage line + bar + counts
  (see §4). No text feed exists there.

## 4. LOADING PRESENTATION (Nate's B20-run fold-ins)

1. **Selector transition indicator — DONE.** After a pick, the
   selector presents a transition card (top: the chosen game's
   lockup; bottom: entry art, "STARTING" in the game's accent,
   the load-bar geometry at 0%). It persists through teardown
   and engine init; the engine advances it 1/3 "PREPARING GAME"
   (after gfx+sound init) and 2/3 "LOADING MENU" (after
   SE_InitEngine). Covers the B20-measured 54.4 s selector→menu
   dead gap. Gate evidence: the transition frames present in
   the Azahar runs (bottom-screen load presentation captured
   live: stage line + counts + percentage rendering).
2. **Richer bottom load bar — DONE.** Stage in the engine's own
   plain words ("LOADING WORLD TEXTURES"), kind-labelled counts
   from the same counters the LOADTIMER lines use (FILES n/n
   published by the parallel consumer with the same accounting
   as its progress fraction; ENTITIES n/n from WorldIO), and a
   percentage formatted identically to the top screen's own bar
   so the screens cannot disagree. Gate screenshot shows
   "LOADING WORLD TEXTURES · FILES 0/256 · 0%" rendering live
   (256 = the Hatshepsut brush dictionary size).
3. **Top screen = game only during loads — DONE** via the
   ConsolePrintLastLines removal above; the game's own loading
   presentation (restored in B20) is untouched.

## 5. IDENTITY — VERIFIED FROM THE SHIPPED CIA

- Title 0x00040000053A1300, product CTR-P-SAM19 (frozen).
- CIA version field 1360 → **1.21.0** (installs over B20).
- Collection icon: programme-support/icons/smdh/sam.icn found
  byte-verbatim inside the shipped CIA.
- Log identity: engine log stem, engine banner and boot banner
  all say Build 21 (three stale "20" strings caught in gate
  testing and fixed before packaging — the TSE log is
  sam3ds-tse/build21.log, TFE's sam3ds/build21.log).

## 6. NETRICSA ROUND 3 — SHIPPED (fix 4 untouched)

- Polled B/START exit in CGame::ComputerRender off raw libctru
  HID (GameMP/NetricsaHID3DS.cpp), logging
  `netricsa-exit-polled`; polled edge + touch/axis logging
  (`NETRICSA-POLL ...`) while the computer is up.
- Intro skip drains the scripted invoke: pending-clear at the
  skip site + `sam3ds_tmDisarmComputer` consumed by the
  PAA_STARTCOMPUTER setter; spawns clear it.
- Investigation outcome (from the B20 verdict + Nate's
  "I pressed all the buttons"): every engine pad path funnels
  through SDL_PollEvent — CInput's polled buffer included (the
  n3ds joystick driver refreshes from HID only when the pump
  runs) — so one stalled pump starves all layers at once. The
  named TryToLock suspect weakened on source inspection (the
  lock has no other locker in the tree); not convicted. The
  polled exit bypasses the whole layer regardless, and the
  round-3 logging decides the mechanism if it ever recurs.

## 7. AZAHAR GATE

- TFE pick: PASS (choice=tfe ui=1, engine booted, build21.log).
- Auto-detect (TSE only): PASS (choice=tse ui=0, TSE engine
  booted and wrote sam3ds-tse/build21.log).
- TSE UI pick: NOT re-proven this session — a gate-harness
  artefact, root-caused: xctl holds keys for the requested
  duration and X autorepeat re-fires the D-down edge
  throughout the hold, toggling the highlight repeatedly
  (root-caused from xctl.c; the script now uses the 60 ms
  `tap`). The selector code is byte-identical to B20's, which
  passed all three paths; the hardware card tests TSE first
  on real hardware, where this artefact does not exist.
- Full Hatshepsut load: the pipeline ENGAGED and processed
  correctly as far as the environment allowed observation —
  PARLOAD begin (items=256 work=77), item 0 load→end state=2,
  its deferred upload checksum-verified, the bar presenting
  truthful counts live. The run could not be carried to
  game-on in Azahar this session: four emulator instances on
  the shared host ran at 1–32% speed and two runs were lost
  to OOM/service-restart kills. FREEGUARD-at-game-on in
  emulation is NOT claimed; the per-item PARLOAD tracing
  added during the gate ships in the build, so the hardware
  log locates any stall to the exact item. Azahar note: its
  SVC stubs return no affinity grant (granted=[0,0,0,0]),
  so the probe logged NOT GRANTED for both cores and the
  pipeline ran its serial fallback — the designed behaviour,
  loudly logged. The affinity grant exists only in the CIA
  exheader on real hardware; Nate's returned log is the
  affinity evidence.
- Baseline for the hardware stopwatch (B20, same level):
  preload-textures 103.5 s, state-preload 65.0 s, boot→game-on
  475.3 s; STREAMTIMER inflate 337.8 s (71%) is the parallel
  lane's biggest target; the B20 preload regression vs B19
  (103.5 vs 73.4 s) is recorded, not convicted (TEXCHK/IOTIMER
  bookkeeping rides that stage).
