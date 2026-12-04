# Sam night shift 1 — Dec 4, 2026 (Nate's order ~02:39 EST, 5 h)

Coordinator log. Each iteration: build, hypothesis, evidence, verdict.
Rules: no contact with Nate mid-shift; quick Azahar tests authorized
(~1 min, targeted); hardware is the final verdict; builds numbered,
CIA + test card in builds/, code/docs pushed per build (snapshot
method, ~/workspace/repo-push/sam records; code/docs only).

## Starting evidence (Build 14 hardware run)
- Log: ~/workspace/user/files/build14-7502642e.log (1503 lines).
- Dump: ~/workspace/user/files/crash_dump_00000029.dmp.
- Load died after the entity-384 marker → death bracket entities
  385–511 (markers every 32 to 512).
- FREEGUARD v3 caught 8 insane frees, ALL caller 0x128110
  (operator>>'s FreeMemory in CTString read path, per Builds 12–14
  analyses). Caught headers are bulk data, not allocator metadata:
  0xff5a629a/0xff747ebb (RGBA-like, alpha 0xff), 0xff806a62/
  0xff856d64, 0xff0000ff/0x0000ff00 (mask-like), prevsize
  0x3d4ccccd (float 0.05), 0x27000000/0x26000000, small ints.
- Registry (Build 14): every bad free was a REGMISS "pre-window
  block" — the bad pointers were NEVER AllocMemory chunks in the
  load window. Consistent with Builds 12/13 pattern verdict
  (build14/lane-b-pattern-hunt.md): freed pointers are 0x100-aligned
  addresses inside 256-byte-strided record arrays (25/26 across all
  evidence), i.e. the word at entity_base+ep_slOffset contains a
  record address, not a string buffer. Detection points migrate
  (#103 → #141 → #1145 → ~385–511) on an identical file.
- Working hypotheses (ranked, from lane-b + coordinator):
  H1 route-2 addressing: a subset of string reads is addressed to
     the wrong object/field (prime suspect: MI03 model-instance
     sub-block reads in rt-3 classes; catch density tracks them).
  H2 dangling destination: the state reader walks an entity/sub-
     object that was freed earlier in the load and whose memory was
     reused by a 256-strided buffer (texture/vertex staging).
  H3 recurring sprayer writing record pointers into string fields.
  H4 by-value CTString copies (SetName) — fits only the lone
     operator+ catch.

## Shift queue
1. Convict the sprayer (symbolicate dump 29; identify one 256-stride
   cluster's owning allocation; audit MI03 + entity lifecycle).
2. Completed load in Azahar ("LOAD state done / game on" + spawn
   view), iterating numbered builds.
3. First-frame rendering correctness (WORLDCLIP, terrain texmtx
   path B4, skybox).
4. Playability groundwork (input, pacing, audio; TSE packaging
   analysis only).
5. Housekeeping per build (this log, pushes, test cards).

## Lane A result — dump 29 symbolicated (crash-analysis-build14.md)
- Death entity **#401, a ModelHolder2 (rt 3)** — NOT a Trigger, NO
  DTRS in the stack. In-flight read = plain STRING prop (prop[9]
  m_strName len 6 or prop[10] m_strDescription len 37). The
  three-dump Trigger/DTRS pattern is BROKEN; the rt-3 / model-
  instance correlation is strengthened.
- Killer free PASSED FREEGUARD v3: the freed chunk's own header is
  fully legal (size 0x29, PREV_INUSE set). The fake is the NEXT
  chunk (p+0x28): "size" 0x100, fd = `_ZTV17CModelDestruction`+8
  (a live C++ object vptr), bk = 5. _free_r unlinked it and wrote
  fd to bk+8 = 0xD → FAR 0xD, DFSR 0x805 (write). PC _free_r+0x11C.
- Reading: the freed pointer was again not a real chunk — it sits
  in structured memory whose following words are a live
  CModelDestruction object (exactly what a ModelHolder2's model
  instance contains). Header legality this time is coincidence of
  record layout.
- STRATEGIC: validating the freed block (Builds 12–14's whole
  approach) is structurally blind to this shape. Conviction must
  come from identifying the buffer (Lane B) — or neighbour/fd-bk
  validation as a stopgap only.

## Lane B result — source audit (build15/sprayer-source-audit.md)
- The 256-B records are TEXTURE PIXEL DATA: CTR upload path works
  in 8x8 RGBA8 tiles = 256 B (Gfx_wrapper_CTR.cpp:1480-1481);
  staging buffers pubLin (:1420) / pubStage (:1454) are dlmalloc;
  CTextureData::td_pulFrames rows are 256 B at 64-wide mips.
  Uploads fire DURING the state read (upload-at-load:
  Texture.cpp:1035 SetAsCurrent -> gfxUploadTexture), driven by
  dictionary preload + every MI03/model texture load in pass 2.
  Explains every mem-4 flavour + stride clusters + rt-3 brackets.
- DEAD: route 3 (by-value/relocation — CTString has deep-copy
  ctor; MI03 destinations are stack locals / in-place array
  elements / pointer-held children), dangling destination (pass 2
  walks wo_cenAllEntities, heap-stable; only destruction is
  post-pass). SURVIVING: route 1 (a writer puts texture-buffer
  pointers into string fields) and the route-2 residue
  (PROPERTY(this+ep_slOffset) addressing itself).
- Discriminating experiment (adopted for Build 15): range-tag
  texture pixel buffers in the guard; catches print TEXHIT
  kind/texture/offset/off%256 + destination field address +
  owning entity/class (via a read-context global set by
  ReadProperties_t).

## Build 15 design (dispatched as Lane D)
Patch 21 on Build 14. Title UniqueId 0x53A10, CTR-P-SAM16,
title 0x00040000053A1000. Banner/markers B15, log build15.log.
1. TEXHIT range-tagging (frames/lin/stage buffers, texture name)
   in the registry window; FREEGUARD catch lines gain
   TEXHIT + destination address + read context.
2. Read-context global: ReadProperties_t records entity index,
   class, property name, destination field address before each
   STRING/STRINGTRANS read; guard prints it on catches.
3. FREEGUARD v4 neighbour sanity: when forward consolidation
   would engage (after-next PREV_INUSE clear), require the next
   chunk's fd/bk to be 8-aligned and inside [heap base, break);
   dump 29's fake (fd=.data vtable, bk=5) fails both -> skip +
   log NEIGHBOUR. Rationale: a skipped bad free is healed by the
   read itself (operator>> writes the new buffer pointer into
  the field), so full neighbour validation may let the load
   COMPLETE while gathering conviction evidence.
4. Keep: v3 checks, registry, markers /32, texpad.

## Lane C result — Azahar baseline PROVEN (agent died filing it)
- tools/azahar-sam.sh works: plain Azahar 2127.0.1 under Xvfb,
  xctl XTEST input (A=a, Down=g, Start=m...), Ctrl+P screenshots,
  portable user/ with sdmc/sam3ds/data layout reproduced.
- Build 14 .3dsx boots to the MAIN MENU in-emulator (screenshot +
  1041-line build14.log from the emulated SD). Speed ~16% — a
  full load attempt needs ~5-6 min wall, not 70 s.
- Baseline doc: phase2/night-shift/azahar-baseline.md.

## Shift window (confirmed 02:53 EST): ends 07:00 EST
Pacing: Build 15 -> Azahar load test on delivery -> iterate
(Build 16+) on convictions -> first-frame rendering -> playability
groundwork + TSE packaging analysis -> morning report by 07:00.

## Crew maximised (Nate, 02:53): lanes E/F/G split off in parallel
- Lane E: TSE packaging analysis (queue 4, analysis only).
- Lane F: TerrainRender B4 texmtx audit (queue 3 prep, read-only).
- Lane G: in-game input mapping audit (queue 4 prep, read-only).
- Lane D still on Build 15 (critical path).

## Lane E result — TSE packaging analysis (night-shift/tse-packaging-analysis.md)
- TFE vs TSE is COMPILE-TIME in this tree (CMake TFE option ->
  FIRST_ENCOUNTER, different Entities/Game libs; SeriousSam.cpp
  compiles the game name/levels in). No runtime selector; the
  mod overlay cannot swap entity libs.
- RECOMMENDATION (b1): separate TSE CIA (-DTFE=OFF build) + own
  data root sdmc:/sam3ds-tse/ via a ~6-line #if split in
  UnixFileSystem.cpp copying the Vita branch's precedent in the
  same file. Full save/config isolation. Sharing one root is a
  false economy: InitStreams mounts every *.gro and the two sets
  share 1,381 identical internal paths.
- TSE data: 5 .gro, 342.6 MiB total, fully self-contained (SP
  levels inside SE1_00_Levels.gro under Levels/LevelsMP/) — the
  Build 11 loose-Levels failure cannot recur. Analysis only, per
  the queue; no TSE build shipped.

## Lane F result — TerrainRender B4 audit (night-shift/terrain-texmtx-audit.md)
- Exactly ONE live function: gfxSetTextureMatrix2
  (Terrain/TerrainRender.cpp:110-127), 5 raw pgl* calls, 2
  callers (:1040 per-layer stretch, :1103 identity reset). The
  pgl* pointers are only populated by the OGL context path ->
  under GAT_CTR the first LOD-0 terrain tile calls NULL -> hard
  crash on the first frame of any terrain-bearing level.
- NO TFE level is affected: all 4 local .wld files verified to
  contain no TRAR/TERR chunk (terrain is an optional archive;
  TFE-era worlds lack it). First affected = first TSE/mod world
  with a CTerrain.
- FIX IS ~10 LINES, engine-side only: backend already maps
  gfxSetTextureMatrix -> ctr_SetTextureMatrix
  (Gfx_wrapper.cpp:869; stores per-unit, emitted as texmtx
  uniform). Replace gfxSetTextureMatrix2's body with
  gfxSetTextureMatrix(NULL) for reset / (mgl16) otherwise;
  provably exact (old operand always identity). The :1103 reset
  is load-bearing (shared CTR_afTexMtx[0] state). QUEUED: ride
  along in the first build after the load completes.

## Lane G result — input audit (night-shift/input-mapping-audit.md)
- Pipeline hardware->SDL is complete (all buttons, Circle Pad
  axes 0/1, C-Stick axes 2/3 via SDL2-3ds joystick driver). The
  engine's joystick sampler is complete. THE BREAK IS A GATE:
  GameHandleTimer polls the joystick only if the active controls
  preset UsesJoystick() (Game.cpp:800-811) — and the shipped
  preset binds NOTHING to the joystick. No keyboard/mouse device
  exists on 3DS at all, so every WASD/Space/mouse binding is
  inert. Menu input is a separate translator — proves nothing
  in-game.
- COVERAGE: 0 of 9 core actions wired (move, strafe, look x2,
  jump, use, weapons, crouch all NO; fire PARTIAL via touch =
  synthesized mouse button 1).
- FIX IS DATA-ONLY: one loose Controls/Controls0.ctl on the SD
  (shadows the .gro; engine resolves "Joy 1 Button/Axis" names
  today): Circle Pad move/strafe, C-Stick (Axis Z/R) turn/look,
  R=fire, A=jump, X=use, L=crouch, Y=weapon next, D-Down=weapon
  prev, B=reload. ~15 lines, no rebuild. Axis sign/deadzone =
  one hardware tuning pass later.
- Lane H dispatched: author the .ctl + stage it into the Azahar
  SD layout so Build 15's load test is also a controls test.

## Lane D result — BUILD 15 SHIPPED (patch 21)
- Implemented: TEXHIT range-tagging (Memory.cpp:241-302; tags at
  Texture.cpp:788/915/1294 frames, Gfx_wrapper_CTR.cpp:1430 lin /
  :1474 stage), read-context globals (EntityProperties.cpp:301/
  :313, WorldIO.cpp:576/677), FREEGUARD v4 neighbour sanity
  (Memory.cpp:441-472; dump 29's fake fails both fd/bk checks).
  Known v4 cost, on the record: legit bin-head/tail free chunks
  point one fd/bk at the __malloc_av_ sentinel (.bss) and also
  trip NEIGHBOUR -> bounded leak, sized by the NEIGHBOUR count.
  Interpret Build 15 logs with that in mind.
- Build clean (MAKEEXIT=0), ELF verified (42 B15 strings, 0 B14),
  CIA title 0x00040000053A1000 verified x5, CTR-P-SAM16.
  Cumulative fgs-working-tree.patch regenerated (33 files) — no
  execution-risk gate fired on edits/git this session.
- PUSH GATED: everything staged (repo-push/sam-build15b.paths,
  9 paths; remote head matches last sync record) but the
  github push-files approval card TIMED OUT unanswered. Push NOT
  performed; sync record NOT advanced. Remains for Nate: approve
  + re-run the one push-files call. Logged, not retried.

## Coordinator 2 (resumed ~03:40 EST) — Build 15 Azahar rerun verdict
- The rerun (launched by coordinator 1, keys a:20,a:20,t:3,t:3,
  a:330 = Single Player -> New Game -> Up,Up -> Tourist -> 330 s
  load window) COMPLETED its script flow 08:46 UTC. Evidence:
  night-shift/azahar-run/evidence-20261204-083922/ (build15.log
  2025 lines, shot-1 menu, shot-2 post-exit title list).
- **LOAD COMPLETED — FIRST TIME EVER: "LOAD state done / game on
  (freeguard skipped=20693)"** — all 1585 entities read in Azahar.
  FREEGUARD v4's skip-and-heal design worked exactly as Lane D
  predicted: every poisoned free was skipped and the read wrote
  the new buffer pointer over the garbage.
- **SPRAYER'S FIRST NAMED SIGHTINGS (read-context globals paid
  off):** the logged catches with real context are dominated by
  **class=Trigger prop=Message, caller 0x128980** (operator>>
  CTString path) — including ent=103 and ent=141, the exact
  hardware kill entities of Builds 11/12. One more: ent=60
  class=Light prop=Name, caller 0x111eb0. Pattern: at read time
  the destination CTString field already holds a non-allocator
  pointer (0x100-aligned, record-array-like); the buffer contents
  at those addresses are bulk data (floats 0.05/1.0, 0x00ffffff,
  RGBA-like). TEXHIT=none on every catch — the freed pointers are
  NOT inside the tagged texture pixel buffers this run, so the
  "texture buffer pointer" theory weakens; the values look like
  ADDRESSES OF structured records, i.e. the field being read into
  may not be the field the engine thinks it is (route-2 residue:
  ep_slOffset addressing / class-layout divergence), OR the
  entity memory at that field was never CTString-constructed.
- Guard economics problem: 20,693 total skips vs only 57 insane +
  63 NEIGHBOUR + 8 REGMISS lines logged (logging capped). The
  skip counter needs per-class uncapped counters in Build 16 —
  if most of the 20,693 are NEIGHBOUR false positives (bin
  head/tail sentinel class), the leak is guard-inflicted, not
  corruption-inflicted. NEIGHBOUR catches in the boot/menu phase
  (ent=-1) were all that known class, as warned.
- **Post-load death (NEW, Azahar-only so far):** after "game on",
  repeated misses for `TexturesMP/Computer/Map/Book.tex` (the
  NETRICSA book texture — verified ABSENT from all 5 TFE .gro
  and from the loose data set; the miss alone is presumably
  tolerated on PC) escalated to "Cannot open file ..., stream
  handling is not enabled for this thread" -> **FatalError** ->
  guest exited to the Azahar title list. No WORLDCLIP lines:
  no world frame rendered before the fatal. This is the next
  blocker after the load itself: a stream-thread violation on
  the post-load path. Lane I dispatched (audit -> fix spec).
- Lane J dispatched: Trigger/Message conviction audit (property
  table offsets for CTrigger.m_strMessage vs CTR class layout,
  entity construction path, Light/Name second caller).
- Harness: coordinator 1's orphan (PID 17915, sitting at the
  title list post-fatal) killed by exact PID. The drafted
  harness fixes (night-shift/harness-fixes-draft.patch: realpath
  ROM canonicalization + exact-argv[1] Azahar PID resolution for
  sweep/cleanup, JK-safe) APPLIED to tools/azahar-sam.sh;
  bash -n passes. Relative-path defect is permanently fixed.
- Controls: Lane H's Controls0.ctl was live in this run's SD
  (4878 B authored preset copied in by the harness) — but the
  guest died before any in-game input could be exercised. The
  first completed load was NOT yet a controls test; Build 16's
  retest must drive past game-on (move/look keys) to verdict it.

## Lane I result — Book.tex / stream FatalError CONVICTED
(night-shift/booktex-stream-audit.md)
- Requester: ObtainMapData() (GameMP/Map.cpp:431) via the loading
  progress hook + NETRICSA map page; tries the SE texture set
  first even in FIRST_ENCOUNTER; the throw aborts before the FE
  set loads and the failure is never cached -> 404 retries.
- FATAL mechanism: _bThreadCanHandleStreams is THREADLOCAL, but
  on PLATFORM_3DS THREADLOCAL is a plain PROCESS-WIDE GLOBAL (no
  TLS in devkitARM/newlib; ThreadLocalStorage.h:11-20).
  CNetworkTimerHandler::HandleTimer (Network.cpp:654-671) runs on
  SDL's timer thread at 20 Hz (USE_SINGLE_THREAD=OFF) and its
  CTSTREAM_BEGIN/END pair sets the flag FALSE process-wide,
  permanently. The next CTMemoryStream ctor then calls FatalError
  directly (Stream.cpp:1218). NOT Azahar-specific — same ELF on
  hardware; the clean Azahar state read was scheduling luck.
- FIX (ranked #1): neutralise the timer's CTSTREAM bracket under
  PLATFORM_3DS (Network.cpp:662-669). Rides in Build 16.

## Lane J result — THE SPRAYER CONVICTED (route-2, sharper form)
(night-shift/trigger-message-audit.md)
- **ROOT CAUSE: short enums.** The N3DS CMake branch never sets
  -fno-short-enums, so ARM EABI GCC makes every C++ enum field
  1 byte (probe: sizeof(EventEType)=1). But ReadProperties_t
  (EntityProperties.cpp:279-287) reads every EPT_ENUM/EPT_FLAGS
  property as a 4-byte INDEX store.
- In CTrigger, ten 1-byte enums occupy offsets 280-289; the last
  (m_eetEvent10 @289) is read immediately before m_strMessage
  (@292): its 4-byte store zeroes the LOW BYTE of the string's
  buffer pointer. The Message read then frees ptr & ~0xFF —
  explaining EVERY signature across 5 builds: mem % 256 == 0 on
  56/56 catches, bulk-data "headers", TEXHIT=none, migrating
  death points (#103/#141/#1145/#401 are just where the guard or
  allocator met the lie), survivors whose fake headers passed.
- Table offset itself is CORRECT (292, probe-verified with the
  exact Build 15 flags). Construction exonerated (new CTrigger,
  full ctor; the stomp happens inside the victim's own property
  loop at prop[20]->prop[21]). The Light/Name line was stale
  read-context (caller is the CTFileName reader), not a victim.
- **FIX: one line — add_compile_options(-fno-short-enums) in the
  elseif(N3DS) branch of Sources/CMakeLists.txt:251** (the Vita
  branch has the identical flag at :249). Full rebuild. Post-fix
  probe: sizeof(EventEType)=4, offsetof(m_strMessage)=320,
  CLight/CDoorController layouts unchanged.
- Proof target for Build 16's log: boot layout line
  (EventEType=4 / m_strMessage=320) + ZERO insane-chunk catches
  with class=Trigger prop=Message (Build 15: 56) + zero insane
  skips during LOAD state + state done / game on.

## Build 16 dispatched (converges Lanes I + J + F + guard v5)
1. -fno-short-enums (root-cause fix, full rebuild).
2. Network timer CTSTREAM bracket neutralised under
   PLATFORM_3DS (post-load FatalError fix).
3. Read-ctx hygiene (clear at entity start + CTFileName path).
4. Boot layout line (sizeof(EventEType), offsetof m_strMessage).
5. FREEGUARD v5: per-class UNcapped skip counters (printed at
   state done + exit), __malloc_av_ sentinel fd/bk exemption in
   NEIGHBOUR (kills the known false-positive class); all v3/v4
   protections retained until the enum fix is hardware-verdicted.
6. TerrainRender B4 fix (Lane F spec: gfxSetTextureMatrix2 ->
   gfxSetTextureMatrix) — queued rider, first build after a
   completed load.
7. Push STAGED only (Build 15's push is still Nate's gated
   one-tap item; Build 16 paths staged + logged, no retry).

## Build 16 result — SHIPPED (patch 22, convergence build)
- All 7 dispatched items landed; no gaps. Title UniqueId
  0x53A11, CTR-P-SAM17, title 0x00040000053A1100 (next slot
  after Build 15's 0x53A10/SAM16, per the packaging records).
- (1) ROOT-CAUSE FIX: `add_compile_options(-fno-short-enums)`
  in the N3DS branch of Sources/CMakeLists.txt (Vita branch
  mirror). FULL rebuild from `make clean` (MAKEEXIT=0, 353
  objects; flag verified present in Entities/Game/ssam
  flags.make). Layout probe with the exact Entities flags:
  sizeof(EventEType) 1→**4**, offsetof(CTrigger,
  m_strMessage) 292→**320**, sizeof(CTrigger) 356→384,
  CLight (232) / CDoorController (268) unchanged — Lane J's
  predicted values exactly. Pre-flight greps clean.
- (2) Lane I fix #1: Network.cpp HandleTimer CTSTREAM
  bracket neutralised under PLATFORM_3DS (guard widened
  alongside SINGLE_THREADED), comment citing the
  plain-global THREADLOCAL compromise; other platforms
  unchanged.
- (3) Read-ctx hygiene: Sam3DSSetReadEntity clears
  class/prop/dst at entity start; ReadProperties_t resets
  ctx at entry + FILENAME case records ctx; CTFileName
  operator>> self-identifies via Sam3DSNoteFileNameRead.
- (4) Layout line: `CTrigger::Sam3DSLayoutProbe` in
  **Trigger.es** (called at top of Main(), prints once at
  first Trigger init, right after the state read):
  `SAM3DS B16 LAYOUT sizeof(EventEType)=%d offsetof(CTrigger,m_strMessage)=%d sizeof(CTrigger)=%d`.
  LESSON: Trigger.cpp/.h/_tables.h are ECC-generated from
  the .es — the first attempt (hook in the generated
  CTrigger_New) was silently overwritten by ECC and caught
  only by the ELF string check. The .es is the durable site.
- (5) FREEGUARD v5: per-class UNcapped counters
  (insane/regsize/regmiss/neighbour, process-lifetime)
  printed by Sam3DSPrintGuardCounts at LOAD state done and
  at exit (SubMain, before End()); NEIGHBOUR exempts fd/bk
  inside [&__malloc_av_, +0x800) (the dlmalloc bin
  sentinel, identified via the dlmalloc data symbol beside
  __malloc_sbrk_base); all v3/v4 protections retained.
- (6) Terrain B4: gfxSetTextureMatrix2 body →
  gfxSetTextureMatrix(NULL)/(mgl16) per Lane F; engine-side
  only; dead-code twin (RenderPatches_View) flagged in the
  patch comment.
- (7) Verification: ELF 44× `SAM3DS B16` strings, **0×**
  `SAM3DS B15`/`build15` (remaining "B15" hits are SDL's
  ARGB1555 names), LAYOUT format string present, guard +
  layout symbols present, banner B16, log build16.log.
  CIA title 0x00040000053A1100 verified in-file ×5,
  CTR-P-SAM17 present, SAM16 absent. CIA + .3dsx in builds/.
- Build note: `make clean` deleted the generated
  Parser.cpp/Scanner.cpp and the box had no bison/flex —
  apt-installed mid-shift; future full rebuilds need them.
- Test card (builds/test-card-build16.md): install → New
  Game → Tourist → Hatshepsut; expect state done with ZERO
  Trigger/Message catches, insane=0 on the v5 counts line,
  NO post-load stream fatal, frames past game-on; includes
  the sd-controls Controls0.ctl copy step (first hardware
  load doubles as the first controls test). No Video
  options, no quicksave.
- PUSH STAGED ONLY: repo-push/sam-build16.paths (10 paths)
  copied into repo-push/sam/; NOT pushed, sync record NOT
  advanced — joins Build 15's gated push in Nate's morning
  queue. No push attempted.
- **Proof lines for the Azahar retest** (build16.log):
  `SAM3DS B16 LAYOUT sizeof(EventEType)=4 offsetof(CTrigger,m_strMessage)=320 sizeof(CTrigger)=384`
  (once, at first Trigger init just after the state read);
  zero `FREEGUARD insane chunk` lines with
  `class=Trigger prop=Message`; `LOAD state done / game on`
  + `FREEGUARD v5 counts (LOAD state done): insane=0 …`;
  no `stream handling is not enabled` / `FatalError:` after
  game-on; `FREEGUARD v5 counts (exit):` on clean quit.
  Retest note: key timing unchanged from the Build 15 run;
  the guest should now survive past game-on, so the run
  script needs an in-game segment (move/look keys for the
  controls verdict + a clean quit to capture the exit
  counts line) instead of ending at the old fatal.

## Build 16 Azahar retest — ROOT CAUSE VERDICT (evidence-20261204-092220)
- **THE ENUM FIX IS PROVEN IN AZAHAR:** LAYOUT line exact
  (EventEType=4, m_strMessage=320, CTrigger=384); the state read
  ran all 1585 entities with **ZERO FREEGUARD interventions —
  counts at state done: insane=0 regsize=0 neighbour=0
  total-skipped=0** (Build 15: 20,693 skips, 56 Trigger/Message
  catches). "LOAD state done / game on (freeguard skipped=0)".
  The 5-build sprayer saga is closed at the root: it was the
  property reader's 4-byte enum store stomping the low byte of
  the adjacent string pointer under short-enum ABI.
- **Stream fix proven too:** no "stream handling is not enabled"
  anywhere; Book.tex misses are the tolerated errno kind only.
- **NEW WALL (post-load, seconds after game-on): FatalError:
  Not enough memory!** — before any world frame (no WORLDCLIP,
  no post-load HB). The failing allocation is unidentified; the
  log carries no size/caller. Azahar-vs-hardware is OPEN: the
  emulated heap may differ from the hardware 178 MB profile, and
  no hardware build has ever survived to this point. Build 17
  dispatched: AllocMemory failure hook (size + caller + sbrk
  watermark) + game-on stage markers, to name the allocation;
  plus a source audit of the game-on path's big allocations.
- Controls verdict still pending: the guest died before the
  in-game key segment could mean anything (shot-2 = Azahar title
  list, keys landed in its filter box — cosmetic).

## Build 17 result — SHIPPED (patch 23): the OOM NAMED and FIXED
- Audit first (`night-shift/gameon-alloc-audit.md`): the
  fatal's UNSIZED string exists at exactly one site — the C++
  new-handler (Memory.cpp:70) — so the failing allocation went
  through `operator new`, never `AllocMemory` (whose failures
  print the sized variant). Ranked suspects: player-init
  precache burst, first-tick music load, predictor
  duplication, first-frame renderer (demoted — no WORLDCLIP).
  Book.tex retry acquitted as a cause (KB-scale temporaries;
  the one stock object is created once, held by the stock).
- Instrumentation: operator new/new[] interposed in
  Memory.cpp (libstdc++'s are weak archive symbols; the
  executable's definitions win — verified `T` in the ELF);
  on failure, ALLOCFAIL prints size + caller RA + sbrk
  watermark + mallinfo + REGWINDOW live count + a ≥256 KB
  big-alloc ring BEFORE the FatalError. Same report wired
  into AllocMemory/ResizeMemory/NewHandler. Stage markers
  S0/S1/S3/S4 (StartSession_t), S5 (first tick), S6 (first
  view) via Sam3DSStage. FREEGUARD v5 untouched; all Build
  16 fixes kept. Title UniqueId 0x53A12, CTR-P-SAM18, title
  0x00040000053A1200.
- **Instrumented run (evidence-20261204-095427; pre-fix log
  preserved at azahar-run/evidence-build17-prefix/):**
  state read clean again (guard counts all zero, LAYOUT
  exact), then:
  `ALLOCFAIL site=operator new[] size=134217728
  caller=0x122ccc stage=S3 session-started arena=25399296
  inuse=23873088 freearena=1526208 reglive=21733`.
  addr2line: caller = **CTMemoryStream::CTMemoryStream()**.
  134217728 = 128 MiB = `_ulMaxLenghtOfSavingFile`
  (Stream.cpp:49): EVERY CTMemoryStream pre-allocates a
  128 MiB buffer in its ctor (Stream.cpp:1230) — a PC
  virtual-memory assumption. The first one created after
  game-on is FinishCRCGather's CRC-list stream
  (Network.cpp:2524, end of StartSession_t — the S3→S4
  window), holding a few KB. Azahar's .3dsx heap is only
  25.4 MB total (arena == heapspan, cannot grow); on
  hardware's 178 MB profile the same alloc would have eaten
  72% of the heap for a scratch buffer. None of the audit's
  top-3 suspects fired — the instrumentation named a fourth
  thing, which is what it was for.
- **FIX LANDED IN BUILD 17 (convicted, not speculative):**
  CTMemoryStream initial capacity on PLATFORM_3DS is now
  256 KB (other platforms keep stock 128 MB), and Write_t
  GROWS the buffer by doubling when a write would pass the
  end — stock Write_t is a raw memcpy with no bounds check,
  safe only because of the pre-allocation; the class was
  always documented as "dynamically resizing", it just
  never resized. Legitimately large state streams still
  grow to fit; nothing is capped.
- **Verification run (evidence-20261204-100534):** the
  FIXED build ran the whole ladder — S0→S1→S3→S4→S5→S6,
  WORLDCLIP armed, **first RenderScene ever**, world
  frames streaming, ZERO ALLOCFAIL/FatalError, guest still
  alive at heartbeat frame 3000+ when the harness ended
  the run; shot-2 shows the in-world view + HUD. The view
  renders flat-purple in Azahar (texture correctness =
  queue item 3, next lane; WORLDCLIP shows textures bound,
  texon=1). Controls verdict STILL pending (the key script
  is menu navigation + A presses; no movement keys were
  driven — first hardware run remains the controls test).
- PUSH STAGED ONLY: repo-push/sam-build17.paths (10 paths)
  copied into repo-push/sam/; NOT pushed — joins Builds
  15/16 in Nate's gated morning queue. No push attempted.
- **For hardware to verdict:** Build 17 CIA on Nate's unit
  — install → New Game → Tourist → Hatshepsut → expect
  frames past game-on (the first hardware world view), the
  Controls0.ctl preset exercised for real, and the
  memory-stream growth path under play. build17.log back
  either way.

## First-frame texture verdict (night-shift/first-frame-texture-verdict.md)
- Build 17's Azahar world frames: geometry + per-face shading
  correct, but every surface samples ONE constant lavender
  colour (mean ~(181,156,205)) x per-face shade; HUD/NETRICSA
  text renders as black bars (same signature). Proven NOT
  per-texture-average collapse (level .tex averages are warm
  sandstone; (0,0) texels are browns/greys) and NOT fog/constant
  override (wrapper has no fog; shade variation is real).
- Ranked mechanisms: (1) load-burst upload content failure
  (world textures upload during the state read, unlike menu's
  boot uploads), (2) projective TexCoord4 handling on the
  RenderScene path (never logged), (3) a shade/reflection pass
  overwriting instead of modulating. Assessed ~75% port bug /
  25% Azahar artifact. NO mechanism is provable from tonight's
  log alone (texgen/F1-upload logging caps exhausted before
  RenderScene).
- Settling observation: Nate's Build 17 HARDWARE photo at
  Hatshepsut game-on. Sandstone = Azahar artifact; lavender +
  black bars = port bug. Build 18 spec written in the verdict
  doc (WORLDCLIP extended with uv0/texmtx-row-3/upload-time
  texel readback — discriminates all three mechanisms in one
  run).

## SHIFT CLOSE-OUT (coordinator 2, ~05:25 EST)
Queue disposition:
1. Sprayer: CONVICTED (short-enum ABI stomp, Lane J), FIXED
   (-fno-short-enums, Build 16), PROVEN in Azahar (zero guard
   interventions across all 1585 entities; Build 15 needed
   20,693 skips for the same read).
2. Completed load: DONE — and surpassed: Build 17 survives
   game-on and RENDERS WORLD FRAMES in Azahar (the post-load
   128 MiB CTMemoryStream pre-allocation that killed Build 16's
   run is fixed: 256 KB initial + doubling growth).
3. First-frame rendering: frames exist; texture correctness is
   the open item, characterised + Build 18 spec ready; the
   hardware photo on Build 17 settles Azahar-vs-port.
4. Playability: controls preset authored/parser-verified/staged
   (hardware verdict pending — needs Nate's hands); TSE
   packaging analysis complete (recommendation: separate TSE
   CIA + sdmc:/sam3ds-tse/ root); Terrain B4 fix shipped in
   Build 16 (no TFE level affected; first TSE/mod terrain world
   is the beneficiary).
5. Housekeeping: Builds 15/16/17 CIA + .3dsx + test cards in
   builds/; pushes STAGED ONLY (sam-build15b.paths = the gated
   one from coordinator 1 — Nate's morning one-tap;
   sam-build16.paths, sam-build17.paths staged tonight, not
   attempted). Harness fixes (realpath + exact-PID Azahar
   cleanup) applied permanently to tools/azahar-sam.sh.
Morning report delivered by coordinator 2 as its final message.

## Iterations
- Azahar load test attempt 1 (Build 15): FAILED TO BOOT — the
  coordinator passed a relative ROM path; the script launches
  Azahar with CWD=run dir, so the loader rejected the file
  ("format not supported" dialog). No engine evidence. Rerun
  with the absolute path launched immediately after; the failed
  run's orphaned Azahar GUI (the script kills the wrapper, the
  real binary survives) was killed first. NOTE for the harness:
  azahar-sam.sh's kill misses the real binary — orphan GUIs can
  accumulate; check `ps` before reruns.
- 02:4x — shift opened. Lanes dispatched: A = dump 29
  symbolication; B = 256-stride buffer identification + MI03 /
  entity-lifecycle source audit (read-only); C = Azahar baseline
  (Build 14 CIA, menu boot) + SD layout prep.
- NOTE: phase2/build15/boot-progress-scope.md §4 records an
  execution-risk hold on the engine tree from the Build 14
  session. Nate's night-shift order (this shift's charter, queue
  items explicitly include builds + pushes) is the authorization
  to proceed; if a tool-level gate fires on a specific command,
  log it here and route around rather than stalling.

---

# Day 2 — Build 18 (Dec 4, 2026, daytime session)

## Build 18 result — SHIPPED (patch 24): budget the resource that ran out

Input: Build 17's HARDWARE run (hardware-verdict-build17.md)
plus its crash dump (crash-analysis-build17.md). Build 17
was the port's best run ever — clean load (1585 entities,
zero guard skips), ~6,300-6,600 in-world frames — then died
at ~frame 7,500 to a deliberate svcBreak(USERBREAK_PANIC)
from libctru GPUCMD_AddInternal's guard (gpu.c:28): the
65,536-word citro3d command buffer was within 2 words of
full when C3Di_EffectBind wrote a routine 2-word
GPUREG_DEPTHMAP_SCALE. Chain proven from the dump:
GPUCMD_Add <- C3Di_EffectBind <- C3Di_UpdateContext <-
C3D_DrawElements <- ctr_DrawElements. Root cause: the
Build 5 GX budget counts GX QUEUE submissions, and
ctr_DrawElements never books one — a draw flood (~450-800
draws, >=42 MB staged, the five RING rewinds) filled the
one buffer nobody measured. Ring code EXONERATED (its
rewinds were the same flood from the staging side); not
touched.

- THE FIX (Gfx_CTR.cpp, CTR_GxBudgetCheck — already called
  at every draw entry): also test libctru's public
  gpuCmdBufOffset against a high-water mark (75% of the
  live buffer = the analysis's 0xC000 of the stock
  0x10000 words) and call C3D_FrameSplit(0), citro3d's
  intended mid-frame release valve — submits the
  accumulated list, drawing continues in the same frame.
  No repaint, no clear, no pairing risk; strictly safer
  than the queue force-cycle, which stays unchanged. Safe
  at every existing call site for that reason (draw entry
  runs before staging; FrameSplit is a no-op at offset 0);
  no site needed a guard.
- HEADROOM ONLY (labelled as such, not the fix): C3D_Init
  command buffer 0x40000 -> 0x100000 bytes (256K words,
  +768 KB linear heap). High-water is now 0x30000 words.
- BOOKING: CTR_GxBookDraw() called once per
  ctr_DrawElements (the booking draws never had).
  Heartbeat now reads: HB frame=.. gxsub=.. rebegins=..
  draws=<lifetime> cmdbuf=<ended frame's fill>/<size>
  splits=<lifetime FrameSplits>. The cmdbuf numbers are
  snapshotted at CTR_EndFrame entry (FrameEnd zeroes the
  globals before the heartbeat prints).
- FORENSICS: __wrap_svcBreak's BREAK line now carries
  cmdbuf=%p off=%u size=%u (crash analysis section 9.3 —
  Build 17's exact offset was clobbered pre-dump and had
  to be proven by elimination; the next one names itself).
- TEXTURE INSTRUMENTATION (first-frame-texture-verdict.md
  section 4, verbatim scope): UploadTexture_CTR captures
  level-0 texel (0,0) and the centre texel from the
  pre-swizzle linear staging buffer onto the texture
  object (patch 17's ORIENT readback generalised from
  tex 1 to every texture); the WORLDCLIP line (same
  8-draw budget) now appends uv0=(s,t,r,q of staged
  vertex 0) texmtx3=(row 3) src00=(r,g,b) srcCC=(r,g,b).
  Capture only; rendering behaviour unchanged.
- Kept from Build 17: enum fix, stream fixes, FREEGUARD
  v5, memorystream fix, LAYOUT line. Rebrand B17 -> B18
  complete (48 B18 strings in ELF, 0 B17); banner
  "SAM3DS BUILD 18"; log build18.log; the stale console
  first line ("Serious Sam 3DS Build 16" in Build 17's
  log) now says Build 18. Title: UniqueId 0x53A13,
  CTR-P-SAM19, title 0x00040000053A1300 (verified in-file,
  same profile as Build 17's CIA: title x5 word-swapped /
  x2 BE, SAM19 present, SAM18 absent). ELF preserved
  phase2/runs/ssam-tfe-BUILD18.elf. C3D_FrameSplit and
  CTR_GxBookDraw are T in the ELF; gpuCmdBufOffset
  referenced.

## Azahar smoke (evidence-20261204-145642) — honest weight

Full ladder in Azahar: clean load (freeguard skipped=0,
insane=0 regsize=0 regmiss=117 — the deterministic count,
LAYOUT exact), S0-S6, WORLDCLIP armed, guest ALIVE at
heartbeat frame 6000 when the harness ended the run; zero
BREAK / ALLOCFAIL / FatalError / cmdsplit. The new gauges
read sane and bounded: draws booked (141,289 lifetime by
frame 6000), per-frame cmdbuf fill 2,620-4,860 of 262,144
words, splits=0 (nothing came near the 196,608-word
high-water in the scripted view).

What this does NOT prove: the fix under flood. Build 17's
fatal burst took ~6,300 HARDWARE frames and a draw-dense
view change; Azahar's scripted run never reproduces that
burst, so "didn't break in Azahar" is WEAK evidence. The
strong evidence is that the gauge now exists, is booked,
and reads bounded — plus the split mechanism being armed.
The hardware run past frame 7,500 is the fix's real proof.

Texture instrumentation's first data (Azahar, first 8
world draws): uv0 sane (q=1000 milli on the five-layer
cluster; 993 on the two ortho draws), texmtx3 = identity
row (0,0,0,1000) on every draw, and NO src00/srcCC is
lavender — the five-layer cluster's textures read grey
(123,123,123), grey (156,156,156), near-black (13,8,18),
(17,9,12); the ortho pair dark blue-greys (18,23,41),
(11,13,28); the untextured pass's texture warm
(167,155,130). src00 == srcCC on all 8 (these layers are
near-flat at the sampled points). Per the spec's decision
table this WEAKENS mechanism 1-as-content-bug (uploaded
content is not lavender) and shows no projective signal
at vertex 0 — but it is one Azahar run, vertex 0 only:
NOT a verdict. The hardware photo + build18.log remain
the settling evidence, exactly as the spec prescribed.

- PUSH: staged (repo-push/sam-build18.paths, 12 paths —
  includes the three input-evidence docs) into
  repo-push/sam/; push attempted, see work-log for the
  outcome line.
- **For hardware to verdict:** Build 18 CIA on Nate's
  unit — install -> New Game -> Tourist -> Hatshepsut ->
  ONE PHOTO at game-on (the lavender money shot), then
  play PAST frame ~7,500 (several minutes, turn/move,
  new views) and give the Controls0.ctl preset its first
  hands verdict. build18.log + photo back either way.
  Standing warnings: don't open Video options; don't
  quicksave.
