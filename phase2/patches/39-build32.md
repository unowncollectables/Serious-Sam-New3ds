# Patch 39 — Build 32: caller-segment witness stamps + step-trace channel fix + protocol-v2 screenshot sender

**Base:** Build 31 whole (The Witness client, PREP widening, WDSTALL
carried). **No flood fix is claimed or attempted** — Nate's Dec 5
freeze holds for fixes; instruments are the sanctioned path, and
this build is three instruments and nothing else:

1. four witness waypoints inside the caller segment (the B31
   verdict §7's named next discriminator),
2. the B24 PAA step trace re-channelled onto the Witness emit and
   armed at every chain dispatch,
3. the protocol-v2 screenshot sender (witness-protocol.md §6 —
   scope added by Nate while live-testing B31 against the new
   app).

Version 1.32.0 from the single source (`SAM3DS_BUILD_NUMBER 32`):
build32.log, build32-witness.log, SAM/32 witness tag, CIA -ver
1536 (TMD parse-back verified: title 0x00040000053A1300,
version_raw 1536). POST_BUILD class-77 destructor check: OK
(printed at both links).

---

## 1. The caller segment — occupant census (from source)

The segment is SubMain's main loop in `SeriousSam.cpp`, from
`DoGame()`'s return (whose last backend stamp is SWAP_RET) around
to the next `DoGame()` entry (FRAME_BEGIN). Occupants, in order:

| # | Occupant | Segment | Character |
|---|----------|---------|-----------|
| 1 | DoGame's post-swap tail: `CTR_TracePop(SWAP)` + epilogue/return | SWAP_RET → LOOP_HEAD | trivial; no consequential calls |
| 2 | `LimitFrameRate()` — the frame pacer: computes wanted delta from `sam_iMaxFPSActive` (default 500 → 2 ms), sleeps the remainder via `CTimer::Sleep` = `SDL_Delay`, measured against `ReadTSC`/`GetHighPrecisionTimer` deltas | LOOP_HEAD → PACING | **the segment's only computed wait — PRIME SUSPECT, §4** |
| 3 | Loop condition `_bRunning && _fnmModToLoad==""` | inside PACING's step | two variable reads |
| 4 | The message pump: `PeekMessage` drain loop over `SDL_PollEvent` (non-blocking, TryToLock-guarded), per-message handling (JoyMenuEvent, menu forcing/StartMenus, console/computer key handlers, MenuOnKeyDown, pause toggle); `DispatchMessage` is a no-op on SDL | PACING → PUMP_DONE | largest occupant; every constituent non-blocking in source; its exit depends on the SDL event queue actually draining |
| 5 | Post-pump housekeeping: `_bWindowChanging=FALSE`; cursor position + `ComputerMouseMove` (computer-state only); addon-exec state machine (`_pShell->Execute` only when an addon is pending); `UpdateInputEnabledState`; `UpdatePauseState`; the 3DS per-frame StartMenus gate (inert in-game); `TouchKB_Frame` (HID poll + bottom-screen draw via async submits, no waits in source); `gm_bMenuOn` store | PUMP_DONE → INPUT_DONE | no waits in source |
| 6 | The `DoGame()` call + DoGame's prologue (frame counter, first-60-frames F1 prints) | INPUT_DONE → FRAME_BEGIN | the far wall already existed |

## 2. Stamps placed

Waypoints 13–16 in `Witness_CTR.h`, stamped from `SeriousSam.cpp`
(local defines beside the existing 1–5, house pattern):

- **13 LOOP_HEAD** — immediately after `DoGame()` returns in SubMain.
- **14 PACING** — immediately after `LimitFrameRate()` returns.
- **15 PUMP_DONE** — immediately after the PeekMessage drain loop.
- **16 INPUT_DONE** — after the post-pump housekeeping, immediately
  before the `DoGame()` call.

One deliberate extension inside `Sam3DSWitnessStamp`: ids 13–16
count as ENGINE layer (they update `iEngWaypoint`/`tmEngMs`), like
1–5. Without that, `engwp` would sit on a stale SWAP_RET for the
whole caller park and no receiver could name the occupant — the
exact failure B31's EP4 died of. Stamps remain atomic stores only
on the hot path (B31's contract); the cell/ring/sampler design is
byte-identical to B31 (same thread, 250 ms cadence, both
channels). Line kinds stay W31* — they are protocol tokens the
receivers key on literally (verified in witness-receiver2.py and
the app's wcore.py); identity rides the SAM/32 tag + W31HEAD
build= field. **No receiver changes.**

## 3. The step trace — why B31 printed zero, and the two-half fix

B31 §7.5's mystery, solved from source: the B24 window
(`sam3ds_tmPAATraceUntil`, both Player.es flavours) is armed ONLY
by a drain (Player.es, inside `if (cmp_bInitialStart &&
cmp_ppenPlayer==penThis)`) or by a STARTCOMPUTER disarm
consumption. In B31 neither fired — the skip had no pending
invoke and STARTCOMPUTER was never dispatched — so the window was
never open. AND its only channel was buffered CPrintF, the
late-flush channel §7.5 itself documents. Either half alone
explains the zero.

Fix = both halves:

- **Channel:** new engine API `Sam3DSWitnessPrintf(fmt, ...)` in
  Gfx_CTR.cpp — formats, prefixes the SAM/<n> tag, emits through
  the SAME path as the sampler. One lock added:
  `Sam3DSWitnessEmit` is now serialised by a LightLock (the
  sampler was its only caller in B31; B32's external callers made
  the file/socket writes race-able). Gap math stays exact:
  external lines increment the sent counter and count as received
  non-W31 lines in the app's accounting, exactly like W31RING
  lines. Falls back to CPrintF when neither channel is live yet.
- **Arming:** every dispatch under the existing B26 160-cap
  (`wo_iSam3dsPAAChain`), in BOTH flavours, now also emits
  `W31STEP action=%d t=%.2f chain=%d` via Sam3DSWitnessPrintf,
  immediately after the existing CPrintF. The legacy window check,
  its CPrintF line, and both original arm sites are untouched.

ecc regenerated both Player.cpp files in the build (W31STEP
present in each; verified in the generated sources and the ELF).

## 4. Prime suspect — named, NOT fixed (per discipline)

**LimitFrameRate's computed sleep.** Mechanism: wanted delta
2 ms (500 fps cap default); it sleeps (wanted − measured) where
measured comes from `CTimer::GetHighPrecisionTimer` (ReadTSC).
A regressed or garbled measured delta makes the sleep arbitrarily
long — a −48 s delta yields a ~48 s sleep, and the stall
magnitudes B31 observed (20.0 s, 48.8 s, terminal) are reachable
by this arithmetic alone. It is the caller segment's only
occupant whose duration is computed from a value that can lie.

**Falsifier:** a B32 park whose last stamp is LOOP_HEAD convicts
it; a park at PACING or later clears it. The stamps decide on
hardware; this build changes nothing in the pacer.

## 5. Protocol-v2 screenshot sender (§6 implementation)

Scope added mid-build by Nate (live-testing B31 against the new
app). Receiver side was already built and proven — zero receiver
changes.

- **Threading:** the sampler only *requests*; a dedicated shot
  thread (sampler's core + priority, 64 KB stack) does the work,
  so a capture that wedges — a GPU-side park would wedge the
  transfer's queue drain — costs the pictures and never the line
  stream.
- **Capture:** `C3D_SyncDisplayTransfer` in its out-of-frame
  synchronous form, from `CTR_pTarget->frameBuf.colorBuf`
  (top screen, left eye) into a persistent linearAlloc staging
  buffer (400×240 RGB565, allocated once, never freed). Flags =
  the presentation flag word with OUT_FORMAT swapped to RGB565.
  `GSPGPU_InvalidateDataCache` before any CPU read. The mechanism
  and its two known traps (mid-frame queued copy; read without
  invalidate) are Jak's colour-research.md §(d); both are avoided
  by construction: a request that finds `CTR_bInFrame` set is
  **dropped, not deferred**.
- **Remap:** staging carries the gfx framebuffer's portrait
  layout; landscape pixel (x,y) = index `x*240 + (239−y)`
  (colour-research.md §(d) step 4's calibration). Half-res is a
  2×2 box average in RGB565 channel space. Full-res is a straight
  remap of the same staging buffer — both sizes ride the ONE
  transfer, so the spec's half-res-only fallback (for a transfer
  path that fights the framebuffer arrangement) never came into
  play: there is no second path to fight.
- **Wire:** W2SHOT header through the normal emit (filed in both
  channels, per §6.4); W2CHUNK datagrams (≤1372 B payload,
  head line + `\n` + binary) go ONLY to the socket and
  deliberately do NOT touch the line counters — the receivers'
  loss accounting counts lines on both sides and stays exact.
  Chunk health is reported on its own line, `W31SHOTSTAT`,
  emitted when a frame had chunk failures and every 12th frame
  otherwise.
- **Cadence:** half-res on the sampler's 5 s heartbeat while
  frames flow; one full-res per park episode (dwell ≥2 s, the
  ring-dump threshold), requested only AFTER the ring dump is
  out — lines first, garnish second. Re-armed when the engine
  moves, same as the ring dump.
- **Gate:** `SAM3DS_WITNESS_SHOT`, default follows
  SAM3DS_WITNESS_NET; strips with the rest of the witness.

## 6. Gate evidence (Azahar; file channel is the proof — Azahar
refuses network sends, W31NETERR errno=1, as in every prior gate)

**TFE (load mode)** — evidence
`phase2/build32/gate-load/evidence-20261207-010837/`:

- `LOAD state done / game on` + `STAGE S5 first-tick` reached.
- witness-tfe.log: W31HEAD SAM/32 core=2; new waypoints flowing
  (mentions: PACING 530, FRAME_BEGIN 36, PUMP_DONE 28, LOOP_HEAD
  9, INPUT_DONE 6, SWAP_RET 8); `engwp=` distribution includes
  PACING (521) and PUMP_DONE (22) — the engine-layer extension
  works, the receivers can name caller occupants. (PACING's
  in-gate dominance is Azahar slow-motion colour, not a hardware
  claim.)
- W31STEP: 27 lines from t=298.80, chain counting up — the step
  trace is armed and on-channel.
- W2SHOT: periodic headers firing (frames 1, 2, 3…), each
  followed by W31SHOTSTAT with chunkfail=35/frame — the capture,
  remap and chunking machinery runs end-to-end in-gate; every
  chunk sendto fails with the emulator's known EPERM, the same
  refusal the v1 lines get. On hardware, B31 proved this stream;
  the pane check is on the test card.
- PREP census reproduced: `PREP start core=2 queued=165
  enqueued=358` (B31 gate: 357/165). DEEPCHK clean.

**TSE (tsenew mode)** — evidence
`phase2/build32/gate-tsenew/evidence-20261207-011653/`:

- `LOAD state done / game on` + `STAGE S5 first-tick` reached;
  no class-77 destructor crash on the TSE new-game path (the
  link-time check passed for the combined binary, §header).
- witness-tse.log: W31HEAD SAM/32 core=2; new waypoints flowing
  (PACING 328, PUMP_DONE 29, LOOP_HEAD 4, INPUT_DONE 3); W31STEP
  present (2 lines — TSE's gate flow dispatches fewer chain
  steps than TFE's); W2SHOT periodic headers at a clean 5.0 s
  cadence; PREP census `core=2 queued=198 enqueued=344`.

## 7. Freeze compliance

No traversal, frame-path or pacing behaviour changed anywhere:
the stamps are stores; the sampler is unchanged; the external
emit fires only at marker dispatches; the pacer, the pump and
the housekeeping are byte-identical to B31. The screenshot
sender reads a VRAM buffer the presentation path already copies
from every frame, on its own thread, on its own schedule.

## 8. Deliverables

- `builds/sam3ds-BUILD32-178.cia` (+ .3dsx), TMD-verified 1.32.0.
- `builds/test-card-build32.md` — receiver first, TFE intro
  PLAYED, free play after; watch the app's screenshot pane
  (SAM/32) for the first frame; returnable = the receiver
  capture + build32.log.
- Push paths staged at `~/workspace/repo-push/sam-build32.paths`
  — NOT pushed (second wave is Nate's call).
