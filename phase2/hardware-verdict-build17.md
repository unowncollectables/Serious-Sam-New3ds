# Sam Build 17 hardware verdict — Nate's run, Dec 4, 2026

**First hardware world frames ever: the full ladder ran on the
real 3DS — load clean (1585 entities, zero guard skips), S0–S6,
first RenderScene, a quicksave, ~6,500 in-world frames — then the
run died in a libctru svcBreak after frame 7500, in the first
staging-ring rewind burst of the session.** The lavender
question is NOT settled by this log: Nate sent no game-on photo,
and per the night-shift spec the photo is the only settling
observation. Full evidence below, per question.

Facts first (all line refs are build17.log, 1,586 lines, unless
noted):

- Boot → menu → Hatshepsut load → game-on all completed on
  hardware. `LOAD state done / game on (freeguard skipped=0)`
  (line 1526); LAYOUT line exact (EventEType=4,
  m_strMessage=320, CTrigger=384, line 1528) — the Build 16
  short-enum root-cause fix holds on hardware, not just Azahar.
- FREEGUARD v5 counts at state done (line 1527): insane=0
  regsize=0 **regmiss=117** neighbour=0 total-skipped=0.
  REGWINDOW close (line 1525): live=21807 peak=21813
  hit=128868 miss=117 mismatch=0 regrow=0 overflow=0.
- First RenderScene on hardware (lines 1539–1550): WORLDCLIP
  armed, 8 draws logged — the same structure as Azahar (see Q1).
- Quicksave succeeded in-world (line 1554: `Saved game:
  SaveGame/Player0/Quick/QuickSave000000.sav`, directory chain
  created lines 1551–1553).
- The run does NOT end cleanly. Last heartbeat is frame=7500
  (line 1578); then two `gx-budget reset at draw` events
  (1579–1580), the session's first five RING rewinds ever
  (1581–1585), and line 1586: `SAM3DS BREAK type=0 (libctru
  svcBreak -- a panic guard fired)`. No exit guard-counts line,
  no shutdown lines. There is no wall-clock timestamp anywhere
  in the log, so duration is frames only, never seconds.
- Housekeeping note: build17.log line 1 still reads "Serious
  Sam 3DS Build 16" — a stale in-binary banner string. Every
  marker in the file is B17 and boot.log's Build 17 banner
  matches this session; the log is Build 17's.

## Q1 — LAVENDER: UNDECIDED (the log can neither convict nor acquit)

The spec (night-shift/first-frame-texture-verdict.md) is
explicit about what settles this, and neither criterion is met
by a log:

- §3: "The single cheapest settling observation… one phone
  photo of the real 3DS top screen at the same moment."
  Sandstone on hardware ⇒ Azahar artifact; lavender + black
  bars on hardware ⇒ port bug. **No photo was sent.** That
  observation does not exist yet.
- §4: "No single mechanism is provable from tonight's log
  alone — the log never records a world texture's size,
  content, UV, or q." The hardware log carries the *same*
  Build 17 instrumentation with the *same* caps, so it has the
  same blindness, proven below.

What the hardware log's texture evidence actually is:

- **WORLDCLIP (lines 1541–1550), all 8 draws.** Five draws
  with identical v0 `(43712,32000,11712)`, identical clip
  `(56888,-43712,-25,-11712)`, z/w=2 milli, cull=61, dtest=1,
  texon=1, alloc=1 — tex **201, 210, 208, 211, 209** (in that
  order). Then tex=341 (cull=63, v0=(6000,-6000,0), z/w=0) and
  tex=339 (cull=63, v0=(10000,-10000,0), z/w=-1). Then
  tex=402 with texon=0, dtest=0 (the untextured pass).
  This is the Azahar first-frame signature reproduced on
  hardware almost exactly: Azahar logged tex 87/96/94/97/95
  with the *identical* v0 and clip values and z/w=2, then
  227/225 with the identical v0/clip as hardware's 341/339,
  then tex=288 texon=0. Same scene, same multi-pass cluster
  (the spec §1.1 five-layer signature), same geometry — only
  the texture registry numbers differ (different session,
  different creation history). It proves textures were bound,
  allocated, and texture-mapping was on for every textured
  world draw. It says nothing about their contents.
- **Upload/init lines hit their caps exactly, before the
  world textures exist in the log.** texgen prints stop at
  name=40 (cap 40, `ctB7GenLogged<40` in
  Gfx_wrapper_CTR.cpp) and F1 upload prints number exactly
  200 (cap 200, `ctF1Uploads<200`). The WORLDCLIP textures
  are names 201–402 — beyond both caps. As in Azahar, **no
  world texture has a logged size, CRC, or upload line.**
- **No upload-path error of any kind:** zero occurrences of
  `upload dropped`, `level size mismatch`, `canary stomped`,
  `C3D_TexInit failed`, `ALLOCFAIL`, `FatalError`, or
  `Not enough memory` in the whole log. The upload path
  reported no error it knows how to detect (spec §1.1's
  caveat applies verbatim: there is no readback for
  non-ORIENT textures, so it cannot detect a content failure).
- **The only content readbacks in the log are the ORIENT
  hook's** (13 src/stg pairs), which fires only for registry
  name 1 — the probe texture and later reuses of that name
  during the load. src == stg in every pair (swizzle/V-flip
  behaving as designed). The colours are the probe quadrants
  (255,0,0)/(0,255,0)/(0,0,255)/(255,255,255), greys
  (104,104,104) and (103,103,103), and warm load-time texels:
  (181,147,55), (183,148,56), (185,150,56), (17,6,1),
  (30,26,26), (26,18,15), (20,12,10), (14,8,7) (lines
  1509–1524). **No readback is lavender** — in none of them
  does B exceed R (Azahar's lavender mean was (181,156,205),
  B > R > G). This is weak-positive evidence only: these are
  1×1/probe textures, not tex 201/210/208/211/209/341/339,
  and it cannot acquit the world textures.
- TEXMTXLOG: identity matrices, menu draws only (all prints
  are pre-load, tex=1/2) — texmtx for world draws is unlogged,
  exactly as the spec found in Azahar. WORLDCLIP logs no UV
  and no q for any world draw, so spec mechanism #2
  (projective TexCoord4 collapse) is neither proven nor
  excluded by this log either.

**Verdict Q1:** undecided, by the spec's own criteria. The
hardware log proves the world path *ran* identically to
Azahar (same passes, same geometry, textures bound and on)
and that no detectable upload error occurred; it does not
record what was in the world textures, so it cannot convict
the port or acquit it. The §3 photo is still the settling
observation, and the §4 Build 18 instrumentation line
(uv0 + texmtx row 3 + upload-time src00/srcCC per world draw)
is still the settling log.

## Q2 — SESSION TIMELINE: ~7,500 frames total, ~6,500 in-world, ended by a panic BREAK

Reconstructed from the log, in order:

1. **Boot/startup** (lines 1–95): .gro set mounted (1_00c.gro
   2,267 files, 1_00_music.gro 55 files), joystick detected
   (1 × 'Nintendo 3DS', 4 axes, 23 buttons), sound init (see
   Q4), level directory read (Hatshepsut first), GAT_CTR
   display mode 400×240 started. Note line 46: "SeriousSam
   didn't shut down properly last time!" — the *previous*
   session's exit was also unclean.
2. **Menu phase** (lines ~96–1215): ORIENT probe frames 1–120
   (tex=1, quads=3, identity TEXMTXLOG, CLIPLOG), menu texture
   uploads (texgen names 2–21+), two early `gx-budget reset
   at draw` events (lines 199, 222; gxsub was 23/20 against
   the budget of 20). Heartbeats: frame=300 gxsub=7
   rebegins=590; frame=600 gxsub=7 rebegins=1190 — ~2
   rebegins/frame, the menu pattern.
3. **Load** (lines ~1216–1528): REGWINDOW opens (line 1228);
   the load-time texture-upload burst runs (texpad sub-8px
   burst at texgen names 24–40, the 512×512 and 256×256
   uploads, 9 `gx-budget reset at upload` events + 1 at draw,
   lines 1289–1355); `LOAD brushes done`; then `LOAD state
   begin entities=1585` (line 1482) with entity markers every
   32 to 512, then every 128 (…1408, 1536 — the marker at
   1536 is the last; the read completes from there). HB
   frame=900 lands mid-load (line 1496) with rebegins only
   +24 since frame=600 — presented frames nearly stall while
   the state read runs, as in Azahar. REGWINDOW closes:
   hit=128868 miss=117 mismatch=0 (line 1525). State done /
   game on, skipped=0; LAYOUT line exact.
4. **Game-on ladder** (lines 1529–1550): S0
   load-returned/filter-done → S1 server-started → S3
   session-started → S4 startsession-done → player added →
   S5 first-tick → S6 first-view begin → S6 pretouch-done →
   WORLDCLIP armed → first RenderScene (the 8 draws of Q1).
   No S2 exists in the marker set; the ladder is S0/S1/S3/S4/
   S5/S6 by design. Zero ALLOCFAIL — the Build 17
   CTMemoryStream fix (256 KB initial + doubling growth)
   holds on hardware; the 128 MiB pre-allocation that killed
   Build 16's Azahar run never fires.
5. **Play** (lines 1551–1578): quicksave written (line 1554).
   Heartbeats every 300 frames from 1200 to 7500, gxsub=4
   throughout (one gxsub=8 at frame=6900). Rebegins advance
   **exactly +2,100 per 300 frames = 7 rebegins/frame** from
   frame=1500 through 6600 (1481 → 39281) — the in-world
   pattern, and *identical* to the clean Azahar Build 17 run
   (its in-world heartbeats also advance +2,100/300). The
   rate breaks late: +1,741 to frame=6900, then +1,500/300
   (5/frame) for 7200 and 7500.
6. **Death** (lines 1575–1586): a `gx-budget reset at draw`
   at frame ~6600–6900 (line 1575), two more just after
   HB frame=7500 (1579, 1580), then **RING rewind #1–#5**
   (staged ≈8.36–8.39 MB each — the 8 MiB staging ring
   filling completely each time; cumulative staged total
   585,215,920 → 625,579,728 across the five), then
   `BREAK type=0`. These are the first RING rewinds of the
   entire session (the print counter starts at #1 here), and
   the BREAK is the death-capture wrapper's line for a
   libctru svcBreak panic guard (BootMark3DS.cpp: the Build
   3/4 killer class, e.g. the GX command-queue guard). The
   log does not name which guard fired — the wrapper records
   only the type — so the exact panic is unproven; the
   context (draw-side GX budget resets + a full-ring staging
   burst immediately before) points at a heavy draw/staging
   burst after frame 7500, not at the load or the guard.

**How long/how many frames:** total presented frames ≥7,500
and <7,800 (no HB 7800). Game-on happened between HB 900 and
HB 1200, so in-world play was roughly **6,300–6,600 presented
frames** before the BREAK. No seconds can be stated: the log
contains no timestamps or frame-time data.

**regmiss=117 — benign, definitively, from the code**
(Memory.cpp, FREEGUARD v5): a REGMISS is a free, inside the
registry window, of a block the registry has no record of —
the code comment states the class outright: "registry misses
(event, not a skip)" and the print suffix is "(pre-window
block; header checks only)". The free is *not* skipped: it
passes the v3 header checks and proceeds to `free()`. All 8
printed REGMISS lines (print cap 8; lines 1229–1233, 1424,
1480–1481) are exactly that shape: ent=-1, prop=CTFileName or
unset — blocks allocated before REGWINDOW opened (line 1228)
and freed during the load. The window stats close the case:
hit=128,868 against miss=117, **mismatch=0** (no registered
block's size field was ever found altered — that is the
REGSIZE class, and it is zero), regrow=0, overflow=0. And the
external cross-check: the clean Azahar Build 17 verification
run printed the *identical* counts — insane=0 regsize=0
**regmiss=117** neighbour=0 total-skipped=0. 117 is a
deterministic property of this level's load (pre-window
allocations freed inside the window), not corruption. With
total-skipped=0, the guard intervened zero times in the
whole load.

**boot-fd777e9f.log:** it is the same file family, not a
separate session log — it is `sdmc:/sam3ds/boot.log`, which
BootMark3DS.h opens in append mode ("a") per marker, and the
ctor banner in BootMark3DS.cpp "separates runs" in the same
appended file. It contains 15 run sections — Builds 3, 3, 4,
5, 6, 7, 8, 9, 10, 10, 10, 12, 13, 14, and finally Build 17
(lines 240–255), which **is** this session's boot section.
It stops at "MARK M12-gfxinit" because M12 is the last boot
marker that exists: the source's SAM3DS_BOOTMARK calls run
C0-ctor → M1…M12-gfxinit (Engine.cpp:716) and there is no
M13. The boot-marker file's job ends at gfxinit by design;
everything after lives in build17.log. Its ending at M12 is
complete, not truncated.

## Q3 — CONTROLS: no log evidence either way — and the engine would not log it

- The whole log contains **no** `.ctl` reference, no Controls
  parse line, no joystick/button/axis mapping line. The only
  input lines are the two startup detections (lines 29–33 and
  47–51): joysticks found 1, 'Nintendo 3DS', 4 axes,
  23 buttons. Nothing after game-on records any input event,
  binding, or preset name.
- That absence is **not evidence of absence**, from the
  source: `CControls::Load_t` (GameMP/Controls.cpp:178) opens
  and parses the file with no CPrintF on any path, and its
  caller `LoadControls` (GameMP/Game.cpp:1654) swallows the
  failure case silently — on any error it falls back to
  `Controls\00-Default.ctl`, and failing that to
  `SwitchToDefaults()`, with `(void) strError` at both levels.
  A successful load of the night shift's
  `sam3ds/data/Controls/Controls0.ctl`, a missing file, and a
  parse failure are **all three log-identical: silent.** (The
  preset is also re-saved in place by SavePlayersAndControls,
  Game.cpp:1725 — a changed mtime/content on the SD copy would
  be evidence, but that is a filesystem check, not this log.)
- Indirect behavioural evidence is suggestive but not a
  verdict: the session navigated menus, started a game, and
  quicksaved in-world — menu input is a separate translator
  (night-shift input audit) and proves nothing in-game; the
  quicksave proves at least one in-game key path fired. The
  +2,100/300 rebegins pattern matches Azahar's scripted run,
  which also never exercised movement keys. Whether the
  Circle Pad / C-Stick / button bindings of Controls0.ctl
  were live — Nate's hands on the hardware are the only
  verdict this run can produce; the log cannot.

**Verdict Q3:** absence of evidence, structurally guaranteed
by the code. Do not read the silent log as "preset not
loaded" — and do not read it as "loaded" either.

## Q4 — AUDIO/STREAM: clean; matches the fixed Azahar run, two benign differences

All audio/stream markers in the log:

- Line 25: `1_00_music.gro: 55 files` mounted.
- Lines 36–40: "Initializing sound…" — vorbisidec shared
  library loaded, ogg playing enabled; **"MPX playing
  disabled: Cannot load amp11lib shared library: unknown lib
  name"**; 1 device detected ("System audio output device").
- Lines 55–60: a single `SDL audio initialization` —
  opened device "SDL audio stream", **11025 Hz, 16 bit,
  stereo, mix-ahead 0.2 s, output buffers 2 × 2048 bytes,
  mpx decode 36864 bytes**.
- No other audio lines for the remaining ~1,500 lines: no
  music-start, sound-play, underrun, or audio-error markers
  exist in this build's logging, in-world or otherwise.
- Stream side: **zero** `stream handling is not enabled`,
  zero CTSTREAM errors, zero FatalError — the Build 16
  Network-timer CTSTREAM fix holds on hardware. **Zero
  Book.tex misses** (see below).

Against the clean Azahar Build 17 run
(evidence-20261204-100534, described in night-shift-1.md):

- **MPX disabled is identical in Azahar** (same amp11lib
  line) — a standing platform condition, not a hardware
  anomaly. Ogg/vorbis enabled in both.
- Azahar shows *two* SDL audio inits: a first-time-startup
  init at 44100 Hz (2 × 8192, mpx decode 35840) followed by
  "Setting sound format …" and a second init at exactly the
  hardware run's values (11025 Hz, 2 × 2048, mpx decode
  36864). Hardware shows only the second because this was
  not a first-time start (line 46: "didn't shut down
  properly last time" — saved settings already carried the
  format). **End state is identical; not an anomaly.**
- The one real divergence is Book.tex: the Azahar run logged
  hundreds of `TexturesMP/Computer/Map/Book.tex` "Cannot
  open file" misses; the hardware log has **none**. The miss
  is the tolerated errno kind in Azahar (night-shift Lane I:
  the NETRICSA map-data requester; the fatal escalation came
  from the stream-thread bug Build 16 fixed, and neither run
  shows it). Zero misses on hardware means that request path
  was not exercised the same way this session (or the file
  resolved on Nate's SD) — the log cannot distinguish those,
  and nothing about it is an error either way.
- No in-world audio/stream anomaly of any kind appears
  before the BREAK, and the BREAK's context is draw/staging
  (Q2), not audio or streams.

**Verdict Q4:** audio and stream are clean and consistent
with the fixed Azahar Build 17 run. The only open audio fact
is the standing one: MPX music is disabled on this platform
(amp11lib absent) in both environments; ogg is the enabled
path, and this log carries no marker proving music actually
played in-world.

---

**Bottom line:** Build 17 is the first build to load, render,
save, and play on hardware — the enum fix, the stream fix,
and the memorystream fix all hold on the real machine. It
then dies at frame ~7,500 in a libctru panic on the heels of
the session's first staging-ring rewind burst: that burst is
the next bug. The lavender verdict still rides on the one
observation the spec named — a photo of the hardware screen
at Hatshepsut game-on — which this run did not include.
