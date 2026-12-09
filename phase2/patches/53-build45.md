# Patch 53 — SERIOUS SAM BUILD 45 (v1.45.0): W44CENSUS REFIRE FIX + B45 DRAW VALIDATION (Claude's commit, as-is) — **REBUILT Dec 9: first build used a stale fetch; corrected**

Status: **BUILT + PACKAGED + GATED from Claude's PR #1 commit
AS-IS, THEN REBUILT from a byte-verified tree** (Nate's
hand-back rule, Dec 8: build Claude's changes as they are; no
diff audit, no edits to his code; the Azahar gate runs
alongside as additive reporting and does not hold delivery).
Nate picked "Ghost builds it" in Claude's session after
Claude's PC attempt failed. Source: PR #1 on
Serious-Sam-New3ds, head 420d755c, phase2/build45/ subtree.
**Shipped CIA: builds/sam3ds-BUILD45-178.cia (4,093,888 B,
SHA1 d18a6070b0abf7fe9a29bc95436ef357282b6adc)**; TMD
parse-back verified (parser control-validated against B44's
CIA → raw 1728 = 1.44.0 and B43's → 1712 = 1.43.0): title
0x00040000053A1300, version raw 1744 = **1.45.0**. ELF banner
"Serious Sam 3DS Build 45". No SD changes. The first B45 CIA
(SHA1 6bce66f5…, built from the stale fetch) is preserved at
phase2/build45/superseded/ and is **not** the build to test;
the original version of this record is preserved alongside it
(53-build45-ORIGINAL-STALE-FETCH.md).

## 1. What B45 is — and the correction of this record's first account

**The first version of this record flagged a "discrepancy":
that Claude's test-card instrumentation (B45 BADIDX / BADPOS /
HEAVY) was absent from his committed sources. That was wrong,
and the error was ours.** Claude's commit 420d755c was
complete all along. When Nate relayed Claude's correction, the
parent re-verified directly against the PR and Claude was
right on every point; this rebuild then re-verified the whole
subtree file-by-file (§2). The true account:

- The PR's `Gfx_wrapper_CTR.cpp` is **4,388 lines** (md5
  8872fd3fd171ddf2596f8400167e55c6) and contains the draw
  validation at lines ~1332–1475, in and above
  `ctr_DrawElements`: `SAM3DS B45 BADIDX` (a draw whose index
  range escapes its vertex buffer is dropped and logged),
  `SAM3DS B45 BADPOS` (a draw with an impossible position
  range is dropped and logged), `SAM3DS B45 HEAVY` (frames
  handing over 1 MB of vertices are counted and sampled).
- Our local build45 copy was **4,277 lines** (md5
  e807bce9…), an earlier revision with none of those strings —
  the original lane's fetch of that one file was stale, it
  built the stale file, and its (accurate-for-that-file)
  absence report was wrongly generalised to the PR. The CIA
  shipped from that build contains no draw validation
  (strings on its .3dsx: 0 B45 markers).

B45's actual deltas over B44, as committed:

1. **Gfx_wrapper_CTR.cpp — the B45 draw validation** (above),
   aimed at the "exploding" geometry Nate hit in B44.
2. **Gfx_CTR.cpp — the W44CENSUS refire fix**: B44's freeze
   census spent itself on a load dwell with an empty queue and
   could never fire again; B45 fires only while queue work is
   actually pending (numEntries != lastEntry), up to 3 times.
3. **Sam3DSBuild.h** — SAM3DS_BUILD_NUMBER 45.

The remaining five PR files (Witness_CTR.h, SeriousSam.cpp,
TouchKB3DS.cpp, the packaging pair) are byte-identical to
B44's copies. Input (per Claude): Nate's B44 hardware session
— B44 "blew up" at the intro (textures/geometry exploding)
with the freeze class still in play.

## 2. Rebuild provenance (Dec 9)

- **Full-tree verification** of the local phase2/build45 tree
  against PR head 420d755c via the GitHub connector's
  get_file_contents (text read from the result's
  resource.text), md5-compared file by file:

  | PR file | remote md5 | local before | verdict |
  |---|---|---|---|
  | Sources/Engine/Base/Sam3DSBuild.h | e06a4da5… | e06a4da5… | match |
  | Sources/Engine/Graphics/Gfx_CTR.cpp | 55d30f35… | 55d30f35… | match |
  | Sources/Engine/Graphics/Gfx_wrapper_CTR.cpp | 8872fd3f… | e807bce9… | **STALE — replaced** |
  | Sources/Engine/Graphics/Witness_CTR.h | 251ecf27… | 251ecf27… | match |
  | Sources/SeriousSam/SeriousSam.cpp | 942ae032… | 942ae032… | match |
  | Sources/SeriousSam/TouchKB3DS.cpp | 25a4b757… | 25a4b757… | match |
  | packaging/build-cia-build45.sh | 6ead6906… | 6ead6906… | match |
  | packaging/sam3ds-build45-178.rsf | 090f9ae5… | 090f9ae5… | match |

  Exactly one stale file. The remote md5 for
  Gfx_wrapper_CTR.cpp reproduces the parent's independent
  verification (8872fd3f…). The corrected file was also added
  to phase2/build45/pr/ (the fetched-PR-copies folder the
  first fetch had left it out of).
- **Rebuild**: incremental make in the existing engine-build
  (same configure as the first build), exit 0, "[100%] Built
  target ssam" (log phase2/build45/build-b45-rebuild.log).
  Packaging re-run via packaging/build-cia-build45.sh (log
  packaging/pkg-b45-rebuild.log): build number 45 read from
  Sam3DSBuild.h → -ver 1744.
- **Proof before delivery — strings on the shipped binaries:**
  the rebuilt ELF (engine-build/ssam-tfe) and the shipped
  .3dsx each contain **"B45 BADIDX" ×1, "B45 BADPOS" ×1,
  "B45 HEAVY" ×1** — the three format strings verbatim
  (`SAM3DS B45 BADIDX #%d vtx=%d idx=%d min=%d max=%d tex=%u
  dims=%dx%d frame=%d`, etc.). Control: the superseded
  stale-fetch .3dsx contains **0**. The draw validation is in
  the shipped build.

## 3. Gate (additive reporting; does not hold delivery)

Full report: phase2/build45/gate-report.md; evidence
phase2/build45/gate-ship/evidence-20261209-025303/. CIA boot:
selector PASS; menu PASS with the soak pair present and
stable; load PASS (B45 tag on the bottom screen, text crisp);
in-game frames show the Hatshepsut approach rendered with
healed HUD (world's verdict stays hardware's, as ever). Log
reads: MEM receipt linear=106572KB (B44 rebalance carried),
FIRSTBEGIN 0, HEAL 0, FONTHEAL 0, MEMFAIL 0, TexInit failures
0, engframes 7,997, live=FLOW. **W44CENSUS fired exactly 3×**
(the new cap), each time on genuinely pending work (num=2,
last=0; type-2 entries), and the game recovered every time —
the refire fix exercised in Azahar and behaving per design.
**B45 BADIDX / BADPOS / HEAVY fired 0× in the gate**: present
in the binary, never triggered on Azahar's path; their
proving ground is the hardware intro.

## 4. The hardware read (Claude's test card, as written)

- Boot → TFE → NEW GAME → Hatshepsut. **Let the intro play
  without skipping**, past where B44 blew up; then play ~2
  minutes. Exit via HOME.
- Nate's eyes: textures/geometry "exploding"? the freeze?
  bottom-screen text readable or blocks?
- Log lines to bring back: `SAM3DS B45 BADIDX` / `BADPOS`
  (broken draws dropped — they name the texture), `SAM3DS B45
  HEAVY` (frames over 1 MB of vertices), plus `W44CENSUS` /
  `W44SLOT` if it freezes (up to 3 fires, only on a real
  stall), and the carried MEM/MEMFAIL/VTXWIN/FONTHEAL
  receipts.
- Bring back build45.log, build45-witness.log, boot.log, and
  a video if possible (Claude's ask).

## 5. Files

- Tree: phase2/build45/ (Sources — verified per §2,
  engine-build, packaging/build-cia-build45.sh +
  sam3ds-build45-178.rsf, pr/ — now including
  Gfx_wrapper_CTR.cpp, gate-report.md, gate-ship/,
  superseded/ — the stale-fetch CIA/3dsx, the original gate
  report and the original of this record).
- Logs: build-b45-rebuild.log, packaging/pkg-b45-rebuild.log,
  gate-ship-run-rebuild.log (first-build logs kept as-is).
- Record: this file, phase2/patches/53-build45.md.
- Builds: builds/sam3ds-BUILD45-178.cia (SHA1 d18a6070…) +
  .3dsx — **these replace the stale-fetch pair of the same
  names**.
- Push staging: ~/workspace/repo-push/sam-build45.paths
  (regenerated from the corrected tree — all 8 PR files;
  NOT pushed — a separate lane handles repo pushes).
- **Stale on purpose-flag**: builds/test-card-build45.md (the
  parent's corrected card) still says the draw validation is
  absent — it was written against the stale build and must be
  re-corrected before Nate runs B45.
