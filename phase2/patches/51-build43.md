# Patch 51 — SERIOUS SAM BUILD 43 (v1.43.0): REMOVE THE RAW_COPY KNOWN-ANSWER TRANSFER (THE PPF WEDGE)

Status: **BUILT + PACKAGED + AZAHAR-GATED (CIA boot: boot
span, menu and load PASS; in-game FAIL on the carried
flat-world signature, re-based as genuine texture-memory
exhaustion — see gate report). Ready for Nate's hardware
test; the park falsifiers G1/G2/G3 and the TouchKB falsifier
T1 can only fire there.** Spec:
phase2/build43/ppf-wedge-design.md (Claude, PR #1 on
Serious-Sam-New3ds, head 9694ebb3) + Claude's PR record
phase2/patches/50-build43.md **on the PR branch**. NUMBERING
MAP: Claude's PR records his B42 as patch 49 and his B43 as
patch 50; locally, patch 50 is B42 (50-build42.md), so this
record is **51**. Gate report: phase2/build43/gate-report.md;
evidence phase2/build43/gate-ship/evidence-20261208-211708/.
CIA: builds/sam3ds-BUILD43-178.cia (4,091,328 B, SHA1
64772ab6e366a8b26dcb4c462f5a5de04562f0fc); TMD parse-back
verified (parser validated against B42's CIA first): title
0x00040000053A1300, title version raw 1712 = **1.43.0**
(1024 + 16×43, from SAM3DS_BUILD_NUMBER, the single source).
No SD changes.

## 1. Conclusions spent (knowledge-spend rule)

- **Claude's ppf-wedge-design.md in full — it is this build's
  spec.** B42's HEAL receipt convicted the stuck entry
  (type 3, flags 0x8 = RAW_COPY(1), 400×240 linear→linear) as
  the colour probe's known-answer transfer K1, issued from
  the shot thread, never completing; the GSP module executes
  its command buffer in order, so B42's heal DMAs sat behind
  it and never ran (F1 explained, not just fired). The design
  removes the submitter (route (b), now with the culprit
  named) and demotes every other cross-thread GX submitter.
- **B42 hardware verdict** (phase2/hardware-verdict-build42.md):
  the HEAL lines + W31SLOT dump this conviction is built from.
- **Patch 43's standing ruling** — "the RAW_COPY arm is
  REMOVED, not retried" — finally honoured; Bpp's
  reintroduction of the same call shape is the process
  failure this build closes.
- **emulator-divergence.md + the CIA-boot gate rule**
  (AGENTS.md, Nate Dec 8, landed during this build): the gate
  boots the CIA as an installed title; .3dsx frames are not
  evidence for anything memory-sensitive. This gate is the
  rule's first application, and its MEM receipt is the proof
  the mode applied.
- **gate-honesty-audit.md Part 2**: per-stage verdicts; the
  in-game FAIL is reported as what it is and is not laundered
  by the delivery decision.

**HELD / not spent, named:**
- **The world texture-memory problem**: NOT fixed here, by
  design — but this gate re-based it. It is no longer the
  fetch-span question or a gate artefact: it is linear-heap
  exhaustion under the full grant (2,161 TexInit failures,
  linfree ≈ 0). The next rung is a texture-budget rung
  (format/mip policy — e.g. ETC1 or reduced mip chains for
  world textures, the texture-field-guide's standing levers),
  a separate brief. Nothing in B43 pre-spends it.
- **Main-thread capture redesign** (restoring Witness
  stills/video): deferred per design §6b. B43's named cost:
  no witness pictures after frame one; the text stream is
  unaffected.
- **The B41 gate + B42 heal**: kept in, untouched, as
  fallbacks (both silent this gate, as designed).
- Carried from patch 50's register: prevention's remaining
  suspects, F2/F3 engine features, E1, the mix-rate and
  decompressed-cache decisions (Nate's), _ptdFlat, the DRAIN
  diagnostic, the _tpCurrentCTR dangling pointer.

## 2. Integration — provenance verified before building

Claude's PR carries full-file copies in a phase2/build43/
subtree. They were NOT copied blindly. The five source files
were fetched (phase2/build43/pr/) and diffed against the
live B42 tree:

- `Gfx_CTR.cpp` (103 diff lines): exactly the design's items —
  (1) the `Sam3DSColourKnownAnswer()` call removed from
  `Sam3DSWitnessColourRun`, replaced by the conviction
  comment; the function remains, its forward declaration
  marked `__attribute__((unused))`, no other caller exists;
  (2) `Sam3DSShotGxAllowed()` (always refuses, logs
  `W31SHOTGX off` once) gating both capture funnels
  (`Sam3DSShotXfer565`, `Sam3DSWitnessCaptureTopRGBA8`) +
  their call-site adjustments; (3) the park-probe call site
  disabled (`if( FALSE && ...)`); (5) witness staging buffers
  allocated inside `Sam3DSWitnessInit` (main thread);
  (4a) the `SAM3DS B43 MEM` receipt at the end of CTR driver
  init. Insertion points eyeballed in the integrated file.
- `Gfx_wrapper_CTR.cpp` (16 diff lines): (4b) the
  `SAM3DS B43 MEMFAIL` receipt on the first 4 TexInit
  failures. Nothing else.
- `TouchKB3DS.cpp` (22 diff lines): (6) the per-frame
  `hidScanInput()` and `hidKeysDown()` removed;
  `hidKeysHeld()` read instead, SELECT edge-detected against
  a static previous-held mask. The second scan is GONE.
- `Sam3DSBuild.h` (1 line): SAM3DS_BUILD_NUMBER 42 → 43.
- `Witness_CTR.h` and `SeriousSam.cpp`: **byte-identical**
  to the live B42 tree (the PR carries them as full-file
  copies; they contain no B43 delta).
- After integration, a recursive diff of the B42 and B43
  Sources trees shows **exactly those four files** differ.
- The packaging script diff vs B42's is renames only (one
  cosmetic variable name, B40DIR for the build43 dir —
  functionally identical); the RSF is byte-identical to
  B42's. The gate script diff was read and confirmed before
  use (installs the CIA, boots the installed .app, forces
  is_new_3ds=true; .3dsx path prints the not-evidence
  warning) and installed as tools/azahar-visual-gate.sh.

## 3. Build provenance

- Tree: phase2/build43/ (copied from build42; engine-build
  text files repointed build42→build43 by sed — 572 files,
  verified 0 remaining references; the design doc sits at
  phase2/build43/ppf-wedge-design.md, the path the code
  comments cite).
- Build: make exit 0 (log phase2/build43/build-b43.log);
  "[100%] Built target ssam", class-77 destructor check OK.
- ELF verified BEFORE packaging (the B41 §5 lesson): banner
  "Serious Sam 3DS Build 43"; `SAM3DS B43 MEM`,
  `SAM3DS B43 MEMFAIL`, `W31SHOTGX off` strings present;
  B41 FIRSTBEGIN and B42 HEAL fallback strings retained.
- Packaging: packaging/build-cia-build43.sh (prints "build
  number 43 -> -ver 1712 (1.43.0)"); pkg log
  packaging/pkg-b43.log.

## 4. Gate — first CIA boot; boot span PASS, world re-based

Full report: phase2/build43/gate-report.md. Headlines:
the MEM receipt reads linear=73808KB — the CIA's 178 MB
mode live in the gate for the first time. Selector PASS,
menu PASS and soak-stable, load PASS (~435 s polling, same
as B42). FIRSTBEGIN 0, HEAL 0, colourK absent, W31SHOTGX
off ×1. In-game FAIL on the carried flat signature — with
2,161 TexInit failures and linfree ≈ 0 under the full
grant, the flat world is genuine exhaustion, not a gate
artefact (B41/B42 .3dsx gates: 159/156 failures). The
texture-budget rung is the next brief; it is not this
build's failure.

## 5. The hardware read (for the test card)

- **G3 (the win):** the menu on Nate's screen and
  engframes>0 — first frame presented on hardware since B38.
- **G1 (design wrong):** any `B41 FIRSTBEGIN ... not settled`
  or `B42 HEAL` line in build43.log — something else still
  leaves the queue short before frame one.
- **G2:** a HEAL stuck entry that is NOT type 3 / flags 0x8
  names a different culprit — read its type and args.
- **T1:** in the menu, SELECT should toggle the touch
  keyboard overlay, and every d-pad/A press should register
  (the B40 edge theft is the thing being retested). If
  SELECT stops toggling, the held mask is stale at that
  point in the loop.
- **MEM / MEMFAIL:** build43.log's `SAM3DS B43 MEM` line
  should read linear ≈ 73808KB (same grant); MEMFAIL lines
  present = exhaustion confirmed on hardware too.
- Expected by design: `W31SHOTGX off` in the witness log;
  no witness stills/video after frame one (the named cost).

## 6. Files

- Tree: phase2/build43/ (Sources, engine-build, packaging/
  build-cia-build43.sh + sam3ds-build43-178.rsf,
  ppf-wedge-design.md, pr/ with the fetched PR files +
  verified diffs, gate-report.md, gate-ship/).
- Record: this file, phase2/patches/51-build43.md.
- Builds: builds/sam3ds-BUILD43-178.cia + .3dsx.
- Gate tool: tools/azahar-visual-gate.sh updated to
  Claude's CIA-boot version.
- Push staging: ~/workspace/repo-push/sam-build43.paths
  (NOT pushed).
