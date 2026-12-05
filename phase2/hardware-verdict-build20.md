# Build 20 (combined title) — hardware verdict

Sources: `build20.log` (2,007 lines — the TFE root's death log; the
only session in it) + `boot-44bf47ba.log` (the unified boot log; its
final section is this boot) + Nate's report (Dec 4, 2026). No crash
dump — the session ended parked via HOME, not in a fault. Azahar
gated this binary three ways (TFE pick / TSE pick / TSE-only
auto-detect); everything below is the hardware record.

## Session shape — selector PASS, TFE only, scripted NETRICSA trap, PARKED end

- **Selector: EYES PASS.** Nate: "the menu worked for the sam
  loader." Log side agrees: boot log carries
  `SELECT detect tfe=1 tse=1 last=none` →
  `choice=tfe ui=1 root=sdmc:/sam3ds/`. He picked **TFE** (the
  default highlight on a first combined run — `last=none`). The
  card asked for TSE first; that leg never ran (see TSE below).
- Engine: 7 archives mounted (incl. the newly-present
  `1_00_ExtraTools.gro`), menu reached at LOADTIMER t=54,356 ms.
- New Game → Hatshepsut: LOAD state read **1,585/1,585 entities**,
  `LOAD state done / game on (freeguard skipped=0)`, quicksave
  written (`QuickSave/QuickSave000003.sav`), first RenderScene
  fired (WORLDCLIP armed; sampled draws carry src00==srcCC),
  heartbeats to frame 7,200. The session played; it did not die.
- End: final line is
  `SAM3DS B20 EXIT: kind=parked site=WM_QUIT aptMainLoop=0` — Nate
  pressed HOME to escape NETRICSA (see Controls) and APT parked
  the process. As in B19, **no SKIPPED lines follow the capture**:
  the parked path's downstream lines fall inside APT's kill
  window, so the capture line remains the terminal evidence for
  parked exits and the parked teardown stays unproven by
  construction. Class-44 status is unchanged from the B19 verdict:
  capture proven on a real HOME exit (now twice), no hang, no dump.

## TSE — no hardware contact yet

TSE was never booted this session. The combined build's TSE half
(and the DoOpen "MP" remap on hardware) remains Azahar-gate-only
evidence. No retest ask: the next Sam card leads with TSE, per
Nate's no-retest rule.

## Lazy scan — never exercised on hardware

**Zero SCAN lines, zero slow-file lines** in the session. Nate's
path (main menu → New Game → campaign) never hits a level-list
reader before the first level loads, so `EnsureLevelsList()` never
ran on the TFE root — and the TSE root, the one still holding the
Warped trio the scan fix was built for, never launched. The
bounded/lazy scan is still gate-only evidence; its first hardware
exercise rides the next card's TSE leg, where level select will
trigger it.

## Load timing — LOADTIMER / IOTIMER vs Build 19 (same level, Hatshepsut)

| stage | B19 | B20 | note |
|---|---|---|---|
| archives | 1,671 ms | 16,981 ms | bracket difference, not a mount regression: B20's clock spans the selector dwell ahead of the archives stage, and the mount list grew by one archive (ExtraTools). 7 archives, no errors. |
| gfx-init | 38,501 ms | 37,092 ms | B20 IOTIMER: 5,508,710 B at 0.14 MB/s effective |
| menu reached (t) | 40,446 ms | 54,356 ms | the delta is the archives bracket above |
| preload-textures | 73,433 ms | **103,463 ms** | 17,751,836 B at 0.16 MB/s. +30.0 s on the same level and texture set — recorded, not convicted. Candidates riding this stage in B20: the per-texture TEXCHK checksum pass and IOTIMER bookkeeping. The stage is still not upload-bound: UPLOADTIMER totals 3,618 ms of the 103 s. |
| preload-brushes | 26,708 ms | 27,293 ms | |
| state-preload | 65,798 ms | 65,034 ms | |
| entities-created | 6,568 ms | 6,584 ms | |
| LOAD state (in state-done dt) | — | 200,974 ms | 1,585 entities |
| **boot → game-on (t)** | — | **475,312 ms** | menu → game-on alone: 420,956 ms |

- **STREAMTIMER (new in B20, hardware-proven):** opens=1,442,
  slurpbytes=107,745,205, **inflate_ms=337,789 — 71% of the entire
  boot-to-world wall time is zlib inflate on core 0.** This is the
  core-parallel load lane's Exhibit A, now measured on hardware
  rather than inferred.
- **Selector→menu gap (Nate's loading-indicator ask, quantified):**
  pick → menu = **54.4 s** (archives 17.0 + gfx-init 37.1). The
  stage lines exist in the log; no indicator covers this leg — the
  bottom bar's stages begin with the engine load proper. His
  request is recorded with the number attached (see his other
  asks, below).

## Heap / cmdbuf / ring / FREEGUARD

- **Heap high-water (B20 telemetry, proven):**
  `heap tag=load-end hw=23996888` and `tag=game-on hw=23996888
  now=23979808` — a ~24.0 MB mallinfo high-water against the
  178 MB grant. The utilization audit's "headroom real but
  unmeasured" gap is closed.
- **cmdbuf peak 11,708/262,144** — the identical peak to B19;
  splits=0 throughout.
- **Ring:** 1 rewind; the bounded sync fired once and completed —
  `syncs=1 synclastms=11 synctimeouts=0`. B19's lock fix exercised
  on hardware and clean.
- **FREEGUARD clean:** insane=0 / regsize=0 / neighbour=0 /
  total-skipped=0, regmiss=117 (established-benign), freeguard
  skipped=0. LAYOUT exact: `sizeof(EventEType)=4`,
  `offsetof(CTrigger, m_strMessage)=320`, `sizeof(CTrigger)=384`
  — the short-enum fix holds on hardware for the fourth straight
  build.

## MIP / textures — clamp silent again; the flat-colour question stays eyes-open

- **MIPCLAMP lines: zero** — the clamp never fired across this
  load's uploads (486 uploads by state-done), same as B19.
- TEXCHK: at-upload vs at-capture FNV-1a checksums agree on the
  sampled set (e.g. `Background6.tex chk=55e2a98c` on both sides;
  menu logos and fonts likewise). Log-side, the upload path is
  consistent — the same position as B19.
- **Nate gave no texture/eyes comment this run.** The B18
  flat-colour question therefore stays **EYES-OPEN**: nothing in
  this log closes it, the mip clamp remains an unexercised suspect
  fix, and per the no-retest rule the eyes check folds into the
  next in-world run's passing items.

## Controls — NETRICSA round 2: entry was scripted; the exit was never reached

Nate: "i got stuck in the netrisca again." B20's input logging
(B19 fix item 1) turns this session into data. **The complete
INPUT census of the session is 18 lines: A ×5 down, D-Up ×3,
D-Down ×1, and their releases. No X, no B, no START was ever
delivered to the frontend — at any point in the session.**

### The trace (build20.log line numbers)

1. **Menu phase (291–1373):** A opens the menus (`STATE
   menus-start`), D-Down / D-Up ×3 navigate, A ×3 selects through
   to New Game. `STATE menus-stop root=1` at 1925 when the
   session starts. The menu system worked end to end; he never
   needed B here, so the submenu exit chain was not stress-tested
   this run.
2. **The held A (1373 → 1930):** the final menu selection's
   release arrives at line 1930, in mode=1 — the press spans the
   whole synchronous level load (the pump doesn't run during the
   load; the release queued and delivered at game-on). Not a
   defect; recorded so nobody reads the gap as a stuck button.
3. **The skip works (1963–1967):** A down in mode=1 →
   `SKIP camera watch ended by pad` ×3 → A up. **Fix 3's first
   hardware proof.** The three firings are one held press across
   three ticks: the trigger bit was `bMoveUp` (Jump = A), which is
   why the lines print `buttons=0x0` — the printout reads
   `pa_ulButtons`, and Jump composes into `bMoveUp`, not
   `ulButtons`; and the OnBreak branch doesn't null
   `m_penCamera`, so the check re-fires until the camera's stop
   lands. A cosmetic log wart on a working fix.
4. **Line 1987: `STATE computer-on`** — inside the same heartbeat
   window as the skip (frames 1500–1800), shortly after it. No
   INPUT line intervenes after 1967.
5. **Lines 1988–2006:** heartbeats 1800 → 7200, draws growing
   steadily (~76/frame — world + computer rendering). **No INPUT
   lines. No computer-off.** The session ends parked, with the
   computer still on.

### Entry — CONVICTED: the level scripted it (correction to the B19 verdict)

The shipped .ctl offers exactly two pad bindings anywhere near
the computer: X = "Use/Invoke NETRICSA" (`bUseOrComputer`, whose
edge composes PLACT_USE|PLACT_COMPUTER) and SELECT = "Use"
(PLACT_USE only — `UsePressed` is invoked with the PLACT_COMPUTER
bit clear, so SELECT cannot invoke). The dedicated "Invoke
NETRICSA" control (`bComputer`) is unbound. **X was never
pressed** — zero joy=10 lines in a census that demonstrably
captured every other press Nate made, in menu and in game. No pad
path opened this computer. (This holds under either .ctl: the
B19-era file binds X identically and leaves "Use" unbound.)

What did: **Hatshepsut's intro machinery.** Player.es carries two
scripted setters of `cmp_ppenPlayer`, both single-player-gated
and both setting `cmp_bInitialStart=TRUE` — Computer.cpp's
"initial start" path: the start marker's `m_bStartInComputer` at
spawn, and the **PAA_STARTCOMPUTER auto-action marker** in the
intro sequence. The timing favours the marker: the computer
opened shortly after the camera watch ended, not at the first
tick — the intro sequence runs release-player → start-computer,
i.e. **retail design ends the Hatshepsut intro by opening
NETRICSA with its first message.** Nate skipped the camera; the
sequence delivered him into the computer anyway. From the seat —
"skip the intro, land in a menu with no way out" — this is the
B19 experience, reproduced with instruments.

**Correction on record:** the B19 verdict's controls item 2
convicted X as the entry ("a state entered by one face button
(X)"). That was inference from source + .ctl, made when no input
logging existed. B20's logging — the instrument B19's own fix
list demanded — refutes the entry half: at Hatshepsut start,
NETRICSA is entered by the level's scripting, not by X. X
remains an invoke path in general; it was not this entry, and
B19's entry attribution is withdrawn. The exit half of the B19
analysis (ESCAPE inert on the menu path while CS_ON) stands as
source analysis. B20's fix 4 was built to replace it — and never
got the chance:

### Exit — fix 4 never exercised; no press ever reached it

- `netricsa-exit` lines: **0**. INPUT lines with comp≠CS_OFF:
  **0**. INPUT lines of any kind during the ~5,400-frame
  computer-on window: **0**.
- Fix 4 is correctly placed: PeekMessage → JoyMenuEvent runs for
  every message, its gate includes `bComputerOn`, and
  ComputerKeyDown's Escape → ExitRequested chain is
  source-verified. Had a B or START press become a
  WM_JOYBUTTONDOWN in that window, the INPUT line — printed
  unconditionally, before the gate — would be in the file. It is
  not.
- **What the log proves:** no pad press reached the frontend
  message layer while the computer was up. **What it cannot
  prove:** whether Nate's physical presses never became SDL
  joystick events, or whether his attempts were touch/stick only.
  Touch (WM_LBUTTONDOWN) and circle-pad axes are handled silently
  in JoyMenuEvent's computer branch — neither logs; and a tap
  that had hit the computer's on-screen exit box would have
  produced a `computer-off` line, which does not exist. So if he
  tapped, he either missed the exit box or the tap never
  registered as a message either.
- One source-level suspect for presses dying below the message
  layer — **named, not convicted**: `SE_SDL_InputEventPoll`
  takes the input critical section with TryToLock and returns
  "no event" when it is held, so any interval with that lock
  held starves PeekMessage silently. Whether that, or SDL event
  generation while CInput is disabled for the computer state,
  ate the presses is undecidable from this log — because the
  logger lives at the layer the presses never reached. That is
  the B19 blindness, one layer down, and it dictates the fix
  shape:

### Round-3 fix shape (for the next Sam build)

1. **Take the exit off the message layer.** While
   `gm_csComputerState` is CS_ON/CS_TURNINGON, poll the raw
   button state (the CInput button buffer the engine already
   maintains) once per frame in the computer's own render/tick
   path — the path that demonstrably ran all ~5,400 frames —
   and call `ExitRequested()` directly on a B or START edge.
   Log it distinctly (`netricsa-exit-polled`). Fix 4 stays
   (harmless, and it may fire when messages do flow), but the
   guaranteed exit must not depend on the layer that has now
   gone silent in the trap.
2. **Close the logging gap at the same layer.** While CS_ON,
   log polled button edges and touch/axis arrivals, one flushed
   line per edge. If there is a next stuck session, the log will
   show exactly where the press died.
3. **Disarm the scripted trap.** The intro's scripted open is
   retail design and stays — but a pad skip of the intro camera
   watch must also drain the pending scripted invoke queued
   behind it (clear the pending `cmp_bInitialStart` invoke when
   the watch is pad-skipped), so "skip the intro" means the
   whole intro, computer included. Keeping the invoke and
   relying on item 1's exit alone would preserve the B19/B20
   seat experience for every player who skips.
4. **Next card item:** exit from the *scripted* open
   specifically — B exits (polled line in the log), START exits,
   X re-press still exits (the retail path).

## Nate's other Build 20 asks (from his report; recorded for the B21 crew)

- Selector worked; he wants **a loading indicator on the
  selector→game transition** — quantified above: 54.4 s from pick
  to menu, currently uncovered (the 421 s menu→world leg has the
  bottom bar; the 54 s leg does not).
- The **bottom load bar could be more informative**, and he
  would like the log presentation that currently happens on the
  top screen moved to the **bottom screen**.
- As a testing aid while games can still get stuck: a
  **bottom-screen touch keyboard/mouse mode** to control the
  game when the pad path fails. (Pairs with round-3 item 2:
  touch input into the computer is currently invisible in the
  log.)
