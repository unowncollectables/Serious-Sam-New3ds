# Patch 52 — SERIOUS SAM BUILD 44 (v1.44.0): HEAP REBALANCE + FREEZE CENSUS + FONT GUARD + VERTEX WINDOW

Status: **BUILT + PACKAGED from Claude's PR #1 tree AS-IS
(Nate's hand-back rule, Dec 8: build Claude's changes as they
are; no diff audit, no edits to his code; the Azahar gate runs
alongside as additive reporting and does not hold delivery).**
Source: PR #1 on Serious-Sam-New3ds, head f869b1bb,
phase2/build44/ subtree. NUMBERING MAP: Claude's PR calls
B44 "patch 51"; locally patch 51 is B43 (51-build43.md), so
this record is **52**. CIA: builds/sam3ds-BUILD44-178.cia
(4,093,376 B, SHA1 e46e677ed502d43c37ec822af30f9b257b2a5528);
TMD parse-back verified (reader validated against B43's CIA
first): title 0x00040000053A1300, title version raw 1728 =
**1.44.0** (1024 + 16×44, from SAM3DS_BUILD_NUMBER). ELF
verified before packaging: banner "Serious Sam 3DS Build
44", fresh link. No SD changes.

## 1. What B44 is (Claude's materials)

Input: **Claude's B43 hardware verdict**
(phase2/hardware-verdict-build43.md in the PR; local copy at
phase2/build44/hardware-verdict-build43-claude.md): the
first-frame park is DEAD (zero FIRSTBEGIN/HEAL, G1 did not
fire), Hatshepsut ran 3,321 engine frames at ~30 fps with a
TEXTURED world on Nate's video; the linear heap still
exhausted during the load (linfree 98 KB, 113 C3D_TexInit
failures) while the app heap's high-water was only ~31 MB of
its 96 MB; the session ended in an in-game freeze ~10 s
after the intro skip (gxpend=3/32, lsub=disp, a frame-end
batch — command list + 2 display transfers — never
completed, the last frame staging ringoff 897,200 vs the
normal 25–150 K); bottom-screen text renders as garbled
blocks in-game (same signature the B43 Azahar gate showed).

B44's items (per Claude's verdict doc §"What B44 changes",
his PR test card builds/test-card-build44.md, and the code
comments in his tree):

1. **Heap rebalance** — `__ctru_heap_size = 64 MiB` strong
   override (SeriousSam.cpp): the app heap keeps 2× its
   measured peak and the linear heap grows ~72 MB → ~104 MB.
2. **W44CENSUS / W44SLOT** — a read-only GX queue census at
   the first ≥2 s engine stall, naming the stuck entries and
   cursor state, so a recurrence of the freeze splits "GPU
   hung on the command list" from "lost completions".
3. **FONTGUARD / FONTHEAL** — the bottom-screen font atlas
   is checked before text draws, repaired if overwritten,
   and the overwrite logged with the differing bytes (the
   garbled-blocks defect).
4. **VTXWIN** — the staging ring is pre-allocated at driver
   init, before any texture loads, so vertex/index buffers
   stay inside the PICA's 28-bit window (physical <
   0x28000000) that the bigger linear heap could otherwise
   push them out of; the landing is printed as a receipt.
5. **Empty draws skipped** — a zero-count draw is never
   submitted (a quad path with fewer than 4 vertices would
   give ctIdx 0).

## 2. Build provenance

- Tree: phase2/build44/ — the B43 tree as scaffolding with
  Claude's PR files dropped in AS THEY ARE (Gfx_CTR.cpp,
  Gfx_wrapper_CTR.cpp, Witness_CTR.h, SeriousSam.cpp,
  TouchKB3DS.cpp, Sam3DSBuild.h → SAM3DS_BUILD_NUMBER 44;
  his packaging script + RSF installed unchanged). Fetched
  PR copies kept at phase2/build44/pr/. Per Nate's rule
  (which replaced the original brief mid-lane), the tree
  was built as-is: no line of his code was edited and no
  check held or altered the delivery.
- Build: make exit 0 (log phase2/build44/build-b44.log);
  "[100%] Built target ssam", class-77 destructor check OK.
  One construction incident, in the scaffolding not in
  Claude's code: the tree copy lost the flex/bison outputs'
  timestamps, the first make tried to regenerate them, and
  `flex` is not on this shell's PATH (Error 127). The six
  generated files were restored from the B43 tree (they are
  generated from unchanged .l/.y inputs) with timestamps
  repaired; the rebuild then completed. No source content
  was altered by the repair.
- Packaging: packaging/build-cia-build44.sh (prints "build
  number 44 -> -ver 1728 (1.44.0)"); pkg log
  packaging/pkg-b44.log.

## 3. Gate (additive reporting; does not hold delivery)

Full report: phase2/build44/gate-report.md; evidence
phase2/build44/gate-ship/evidence-20261208-234802/. The
gate process was killed by an external SIGTERM ~502 s in,
during load polling — a harness casualty, not a build or
emulator crash — so the report is PARTIAL: boot → selector
→ menu → load in progress; the in-game stage was not
reached and no verdict is claimed for it. What the portion
that ran produced:

- **The heap override took**: `SAM3DS B43 MEM heap=65536KB
  linear=106572KB` — 64 MiB app heap, ~104 MB linear,
  exactly Claude's prediction.
- **VTXWIN clean**: ring 0x20314800–0x20B14800, inside the
  window, `ring_ok=1 linear_ok=1`.
- FIRSTBEGIN 0, HEAL 0, TexInit failures 0 and MEMFAIL 0
  so far (load's texture-heavy tail unreached), FONTHEAL
  0, W44CENSUS 0.
- Frames: selector PASS, menu PASS (bottom text crisp in
  menu), load healthy at 26% / entity 768 of 1585 when
  killed, "B44" tag visible on the loading screen.

## 4. The hardware read (from Claude's test card)

- `B43 MEM heap=65536KB linear=~104000KB` — the heap split
  took.
- `B43 MEMFAIL` — none, or far fewer than B43's 113.
- `B44 VTXWIN ... ring_ok=1` — the vertex ring is where the
  GPU can read it.
- `B44 FONTHEAL` — the font was overwritten and repaired;
  Nate's eyes: does the bottom text look normal in-game?
- The freeze question: skip the intro and play ~2 minutes —
  does it run past B43's freeze point? If it freezes again,
  `W44CENSUS`/`W44SLOT` name the stuck GPU work.
- Zero `FIRSTBEGIN` / `B42 HEAL` lines expected (the park
  stay-dead check).

## 5. Files

- Tree: phase2/build44/ (Sources, engine-build, packaging/
  build-cia-build44.sh + sam3ds-build44-178.rsf, pr/ with
  the fetched PR files, hardware-verdict-build43-claude.md,
  gate-report.md, gate-ship/).
- Record: this file, phase2/patches/52-build44.md.
- Builds: builds/sam3ds-BUILD44-178.cia + .3dsx.
- Push staging: ~/workspace/repo-push/sam-build44.paths
  (NOT pushed).
