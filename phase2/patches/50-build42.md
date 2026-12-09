# Patch 50 — SERIOUS SAM BUILD 42 (v1.42.0): PAY THE LOST GX COMPLETION COUNT

Status: **BUILT + PACKAGED + AZAHAR-GATED (boot span PASS;
in-game FAIL on the pre-declared carried signature); DELIVERED
as the heal's hardware test on Nate's explicit order** (the
B40/B41 diagnostic precedent). Spec:
phase2/build42/gx-recovery-design.md (Claude, PR #1 on
Serious-Sam-New3ds, branch claude/project-thread-6ju7or @
c33c4616) + phase2/build42/pr/49-build42.md. Gate report:
phase2/build42/gate-report.md; evidence
phase2/build42/gate-ship/evidence-20261208-190204/.
CIA: builds/sam3ds-BUILD42-178.cia (4,098,496 B, SHA1
09b62173e8bfcdbfa20083793dabb925c8328765); TMD parse-back
verified (method validated against B41's CIA first): title
0x00040000053A1300, title version raw 1696 = **1.42.0**
(1024 + 16×42, from SAM3DS_BUILD_NUMBER, the single source).
No SD changes.

## 1. Conclusions spent (knowledge-spend rule)

- **Claude's gx-recovery-design.md in full — it is this build's
  spec.** Route (a) recovery: pay the missing completion count
  with one 32-byte type-0 DMA submitted via gspSubmitGxCommand
  AROUND the queue (gxCmdQueueAdd/Run cannot dispatch while
  isRunning; gxCmdQueueInterrupt is the only writer of
  lastEntry). Safety argument and falsifiers F1–F4 govern the
  hardware read.
- **B41 hardware evidence + patch 48**: pend=1/32 permanent
  across 2,176 refusals, init completes, engframes=0 — refusing
  to wait is not recovery; the accounting itself is the disease.
- **B41 source audit §4's anti-surgery rejections, honoured**:
  no gxCmdQueueClear (svcBreak on a running queue), no Stop
  (its teardown needs the very event that was lost). The heal
  feeds the accounting its one missing input instead.
- **m2-mechanism-research.md**: count-not-completion accounting
  in libctru's GX queue — the mechanism the design argues from.
- **emulator-divergence.md**: Azahar delivers every GSP event,
  so the gate can never exercise the heal; gate claims are
  limited to the boot span (§4).
- **gate-honesty-audit.md Part 2**: per-stage frame verdicts;
  the in-game FAIL is reported as what it is — the carried
  signature — and is not laundered by the delivery decision.

**HELD / not spent, named:**
- **Prevention route (b)** (resequence/retire init's second
  submitter): deliberately NOT spent, per design §1 — B41's
  evidence acquits the colour probe (both transfers retired,
  pend 0→0) and the TSFIX reload on linear textures is a
  memcpy, not a queue submit; spending (b) would remove an
  unproven suspect and muddy B42's attribution.
- **The B35 park-probe kick defect** (Add+Run on a running
  queue could never have paid): documented by the design,
  left off and unfixed in this build, per the design's change
  list.
- **The world fetch-span question**: untouched; it is what the
  gate's in-game stage still shows (§4).
- Carried unchanged from patch 48's register: F2/F3 (engine
  features), the GSP park-probe arm, E1, the colour census,
  the mix-rate and decompressed-cache decisions (Nate's),
  _ptdFlat, the DRAIN diagnostic, the _tpCurrentCTR dangling
  pointer.

## 2. Integration — provenance verified before building

Claude's PR carries full-file copies in a phase2/build42/
subtree. They were NOT copied blindly. Before integration:

- `Sam3DSBuild.h` (PR) vs live B41 tree: **exactly one line**
  differs — SAM3DS_BUILD_NUMBER 41 → 42.
- `Gfx_CTR.cpp` (PR) vs live B41 tree: the diff is exactly
  (a) the `CTR_GxPayLostCount()` function + its statics and
  design comment (83 lines added after B41 line 384), (b) one
  comment extension at the first-begin gate, (c) the gate
  condition itself: `!CTR_QueueSettledBounded(250)` →
  `!CTR_QueueSettledBounded(250) &&
  !(CTR_GxPayLostCount() && CTR_QueueSettledBounded(250))` —
  the design §5 form verbatim. Nothing else. The full diff is
  retained at phase2/build42/pr/gfx-ctr.diff.
- The heal as coded matches the design's safety shape:
  attempts capped at 3, ≥1 s apart; fires only at pend==1 with
  cur==num (fully dispatched); (cur,num,last) triple identical
  across 3 reads 250 ms apart (≥750 ms stability); DMA source
  and destination are private linear scratch; result polled
  ≤250 ms; prints `SAM3DS B42 HEAL attempt` (with the stuck
  entry's type + args — the free diagnostic) and `SAM3DS B42
  HEAL result ... (healed|no-event|other)` — the F1/F3
  falsifier formats.
- After copying the two files into the B42 tree, the in-tree
  diff vs B41 was re-run and is byte-identical to the verified
  PR delta; a full recursive diff of the two Sources trees
  shows no other differing file.

## 3. Build provenance

- Tree: phase2/build42/ (copied from build41; engine-build
  dep files and CMakeCache repointed build41→build42 by sed,
  verified — no text file in engine-build still references
  build41). The design doc sits at
  phase2/build42/gx-recovery-design.md, the path the heal's
  comment and patch 49 cite.
- Build: make exit 0 (log phase2/build42/build-b42.log);
  Gfx_CTR.cpp.obj rebuilt from the integrated source. ELF
  verified BEFORE packaging (the B41 §5 lesson): banner
  "Serious Sam 3DS Build 42", both B42 HEAL format strings
  present in the ELF and in the shipped .3dsx.
- Packaging: packaging/build-cia-build42.sh (renamed from
  B41's; reads the number from the header — it printed
  "build number 42 -> -ver 1696 (1.42.0)"); rsf unchanged
  apart from the name (byte-identical to B40/B41's).
  pkg log: packaging/pkg-b42.log.

## 4. Gate — boot span PASS, heal silent, in-game carried FAIL

Full report: phase2/build42/gate-report.md. Summary: selector
PASS (shot-1-selector.png), menu PASS and stable across the
60 s soak (shot-2-menu-a.png, shot-3-menu-b.png — all eight
items read off the frame), load PASS ("LOAD state done / game
on" after ~435 s of polling; CLASS77 ×0; shot-load-4…28),
in-game FAIL on the carried B39/B40 fetch-span signature
(shot-5-inworld-90/150.png, shot-6-after-skip.png — healed HUD
and textured pistol over flat slabs; pre-declared, not a B42
regression). **B42 HEAL lines in the gate log: 0; FIRSTBEGIN
refusals: 0** — the heal integrated and silent, exactly the
design's gate-honesty prediction. The heal's first true
exercise is the hardware run.

## 5. The hardware read (for the test card)

Read build42.log for `SAM3DS B42 HEAL attempt/result` first:
- **healed (pend 1→0)** + frames present → the design is
  proven; then F4 watches for recurrence later in the session.
- **F1** `result ... (no-event)` → a counted DMA event did not
  reach the interrupt; the loss is not in the counter — design
  wrong, stop.
- **F3** `result ... (other)` or a wrapped pend (65535) → the
  original event was late and double-counted; the design
  needs the GSP-register idle check before paying.
- **F2** healed but engframes stays 0 → the first begin was
  not the only blocker.
- The attempt line's `stuck type=` names which command class
  lost its completion (0 DMA, 1 cmdlist, 2 fill, 3 display
  transfer, 4 texcopy) — evidence either way.

## 6. Files

- Tree: phase2/build42/ (Sources, engine-build, packaging/
  build-cia-build42.sh + sam3ds-build42-178.rsf,
  gx-recovery-design.md, pr/ with the fetched PR files +
  verified diff, gate-report.md, gate-ship/).
- Record: this file, phase2/patches/50-build42.md.
- Builds: builds/sam3ds-BUILD42-178.cia + .3dsx.
- Push staging: ~/workspace/repo-push/sam-build42.paths
  (NOT pushed).
