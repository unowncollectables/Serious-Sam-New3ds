# Patch 48 — SERIOUS SAM BUILD 41 (v1.41.0): CONVICTING THE SELECTOR PARK

Status: **BUILT + PACKAGED; Azahar visual gate PENDING (window
held — see §4); CIA INTERNAL-ONLY.** Audit:
phase2/build41/source-audit.md. Inputs:
phase2/hardware-verdict-build40.md +
phase2/hardware-verdict-build39-split.md (the split verdict,
landed mid-lane).
CIA: builds/sam3ds-BUILD41-178.cia (4,097,472 B); TMD parse-back
verified against B40's known offsets — title 0x00040000053A1300,
title version raw 1680 = **1.41.0** (1024 + 16×41, from
SAM3DS_BUILD_NUMBER, the single source). No SD changes.

## 1. Conclusions spent (knowledge-spend rule)

- **hardware-verdict-build40.md in full**: the park's seat is the
  un-stamped span after the TSFIX receipt and before the first
  presented frame; the sampler's frozen dwell (444.8 s, wp=UPLOAD,
  gxpend 1/32, vblanks advancing) is the timeline of record.
- **hardware-verdict-build39-split.md in full**: B39 parked
  *identically* (727-line log, same last line, stamp 435 frozen,
  gxpend 1/32, ~435 s). B39 lacks B40's two changes, so the
  KEYS-pill arbitration and the SHDCHK gating fix are **acquitted
  as a set** and the seat is convicted to carried code. (The
  audit's §2 acquits the arbitration independently, by
  non-execution: zero TOUCHKB lines in B40's log, and
  TouchKB_Frame's first call prints unconditionally.)
- **m2-mechanism-research.md (B35)**: the GX-queue
  completion-count loss — re-verified here against the pinned
  citro3d/libctru sources (renderqueue.c C3D_FrameBegin →
  C3Di_WaitAndClearQueue(-1); gxqueue.c gxCmdQueueWait /
  gxCmdQueueInterrupt: lastEntry advances exactly 1 per
  non-filtered completion event; one lost event = one short
  forever).
- **emulator-divergence.md**: event-delivery/race spans are
  never gate claims — why Azahar passed both B39 and B40
  end-to-end while hardware parked both before frame one.
- **Patch 47's coverage-hole record**: the arbitration shipped
  with zero gate exercise and zero log trace; B41 closes the
  trace hole for the whole span, not just that block (§3).
- **gate-honesty-audit.md Part 2**: verdicts are frame verdicts;
  §4 below claims nothing the frames haven't shown yet.

**HELD / not spent, named:** F2/F3, the GSP park-probe arm, E1,
the colour census, the mix-rate and decompressed-cache decisions
(Nate's), _ptdFlat, the DRAIN diagnostic, the _tpCurrentCTR
dangling pointer — all carried unchanged from patch 47's
register; none of them lives in the post-TSFIX init span this
lane was charged with. The B40 world/fetch-span question is
untouched by this lane and remains exactly as patch 47 left it.

## 2. The conviction (audit §3, summary)

The span's wait census contains exactly **one unbounded wait**:
the session's first `C3D_FrameBegin(C3D_FRAME_SYNCDRAW)`, called
by `SetCurrentViewport_CTR` immediately after InitDriver_CTR
returns. Its `C3Di_WaitAndClearQueue(-1)` is `gxCmdQueueWait(-1)`:
`while (isRunning) gspWaitForAnyEvent();` — isRunning clears only
when the completion counter catches up, and one completion event
lost under the init burst (frontend census + the 77-texture TSFIX
reload, new in B38 + the colour probe's two display transfers —
the class B35's research named M2 poison) leaves it one short
forever. Every element of both hardware parks matches: gxpend
pinned 1/32, vblanks advancing (the wait loop consumes them;
they're filtered out of the accounting), wp stuck at UPLOAD
(BEGINFRAME stamps only after a successful begin), no
beginframe-false recovery print (that print needs a FALSE
return; this call never returns). The port's defect is
configurational: the most burst-exposed begin of the session is
the one begin set up as an unbounded SYNCDRAW wait — the F4 arm
starts at 0 and the bounded path in the same function is not
used until ~begin 900.

## 3. What landed in B41

1. **The first-begin gate (the fix)** — Gfx_CTR.cpp
   `CTR_OpenFrame`: while no funnel begin has succeeded
   (`CTR_ctF4FunnelBegins==0`), a clearing begin first polls
   `CTR_GxQueuePending` bounded (≤250 ms, two consecutive zero
   reads — the tree's C1a settle semantics, ungated). Settled →
   normal path (the SYNCDRAW wait is then over a provably empty
   queue). Not settled → a named print (pend/max) and a NONBLOCK
   open; on refusal the frame stays closed (the B19 contract)
   and the unbounded wait is never entered; every later begin
   re-takes the gate while the funnel count is 0. No queue
   surgery (Stop/Clear rejected in the audit: Clear svcBreaks
   on a running queue; Stop's teardown needs the very event
   that was lost). Arm scheduling after the first successful
   begin is untouched.
2. **Span instrumentation (waypoints 34–39)** — BEGINFRAME_IN
   (entry of every CTR_OpenFrameFlags; a park inside a begin
   now reads wp=BEGINFRAME_IN, not a stale UPLOAD),
   INIT_VIEWPORT (after InitDriver, before the first begin),
   INIT_POSTMODE (after StartNewMode), INIT_M3DONE (after the
   M3 pre-uploads), ARB_IN/ARB_OUT (the TouchKB arbitration
   block's own bracket, every frame — it rides along acquitted
   but never again traceless). Plus INITSPAN CPrintF brackets:
   viewport begin call/return (with inframe=), post-mode, M3
   entry / menu-done / lcd-done, and SubMain loop entry. A
   repeat park anywhere in the span names its exact line from
   the Witness stream + log alone.
3. **Build number 41** (Sam3DSBuild.h single source; banner,
   log name and CIA version derive from it).

The arbitration path is otherwise byte-identical to B40
(brief discipline: it rides along unindicted; only its stamps
were added).

## 4. Gate — PENDING, staged

Not run as of this record: the Azahar display is occupied by
JK M5B17's visual gate, and Jak B72's gate stands ahead of Sam
in Nate's priority order (Jak > Sam > JK). Running Sam's gate
into that contention is exactly the environment failure that
voided B39's first gate attempt. Staged command, to run the
moment the window is free and B72's gate has had its turn:

```
~/workspace/sam-3ds-port/tools/azahar-visual-gate.sh \
  --rom ~/workspace/sam-3ds-port/builds/sam3ds-BUILD41-178.3dsx \
  --build 41 --out ~/workspace/sam-3ds-port/phase2/build41/gate-ship
```

Expectation, stated in advance: the boot span (selector → menu →
load) is what this build changes, and the gate can prove that
span frame-by-frame. The in-game world signature is B40's open
fetch-span question, untouched here; if the gate again fails
at in-game on that signature, B41 stays internal-only per the
standing rule, with the boot-span frames reported as the lane's
evidence.

## 5. Build provenance (recorded honestly)

- Tree: phase2/build41/ (copied from build40; the copied
  engine-build's dependency files pointed back at the B40 tree
  — repointed by sed before building; six flex/bison-generated
  sources missing from the copy were restored from B40's tree,
  byte-identical generated output, inputs unchanged).
- **A first packaging produced a CIA containing B40's ELF under
  a 1.41.0 stamp** (the stale copied ssam-tfe was packaged
  before the rebuild landed). It was caught by the strings/TMD
  verification, **deleted, and never delivered or gated**. The
  shipped CIA above was packaged from the verified fresh ELF
  (banner "Serious Sam 3DS Build 41", FIRSTBEGIN + INITSPAN
  strings present, 8 B41 strings in both ELF and .3dsx).
- /opt/devkitpro vanished mid-lane (VM replacement); restored
  via ~/workspace/toolchain/restore-toolchain.sh (the symlink
  recreation; its apt step raced another lane's apt lock — the
  compiler verifies and built this build; the mesa/ICD side of
  that restore belongs to the gate environment, to be confirmed
  when the gate runs).
- One compile fix during the build: TouchKB3DS.cpp's stamp
  extern initially declared `(int)`; INDEX is int32_t = long on
  this target, and the link caught it — declaration now uses
  INDEX, matching LoadingHook.cpp's pattern.

## 6. Files

- Tree: phase2/build41/ (Sources, engine-build, packaging/
  build-cia-build41.sh + sam3ds-build41-178.rsf).
- Audit: phase2/build41/source-audit.md.
- Builds: builds/sam3ds-BUILD41-178.cia + .3dsx (INTERNAL-ONLY).
- Push staging: ~/workspace/repo-push/sam-build41.paths
  (NOT pushed).
