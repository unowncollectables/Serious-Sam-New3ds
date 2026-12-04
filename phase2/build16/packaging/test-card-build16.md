# Sam Build 16 — test card

**Build 16 = the convergence build: short-enum ROOT-CAUSE fix
+ stream FatalError fix + FREEGUARD v5 + terrain B4**
(patch 22; analyses: phase2/night-shift/trigger-message-audit.md,
booktex-stream-audit.md, terrain-texmtx-audit.md).
CIA: `sam3ds-BUILD16-178.cia` — CTR-P-SAM17, title
0x00040000053A1100. Installs ALONGSIDE Build 15; data folder
unchanged (`sdmc:/sam3ds/data/`, including the `Levels` folder).

## What this build is for

Lane J convicted the sprayer, and it was never a sprayer:
the 3DS build was compiled with **short enums**, so every
enum entity field was 1 byte — but the property reader
stores every enum property as a 4-byte INDEX. In CTrigger,
the last of ten 1-byte event-type fields sits 3 bytes
before the Message string's buffer pointer; its 4-byte
store zeroed the pointer's low byte, and the Message read
then freed `ptr & ~0xFF`. That's every crash since Build 11:
the 256-aligned "record addresses", the bulk-data headers,
the migrating death points. Build 16 gives the N3DS CMake
branch the `-fno-short-enums` flag the Vita branch always
had (full rebuild — class layouts change).

Also in this build:

- **Post-load stream fix (Lane I):** Build 15's Azahar run
  completed the load, then died — the network timer thread's
  stream-handling bracket was clearing a process-wide flag
  (3DS has no real thread-locals), and the next memory
  stream called FatalError. The bracket is now neutralised
  on 3DS. This build should play *past* "game on".
- **FREEGUARD v5:** all v3/v4 protections kept, plus
  per-class uncapped skip counters (printed at state done
  and at exit) and an exemption for the dlmalloc bin
  sentinel that made v4 leak legitimate frees. With the
  root cause fixed, the counters should read ~zero — they
  are the proof instrument, not the fix.
- **Terrain B4:** the terrain texture-matrix path no longer
  calls NULL GL pointers (no TFE level has terrain; this
  unblocks TSE/mod worlds later).

## Before you launch — controls preset (one copy)

Copy `Controls0.ctl` from `builds/sd-controls/` to the SD
card at `sam3ds/data/Controls/Controls0.ctl` (create the
`Controls` folder if needed) — see
`builds/sd-controls/README.txt`. It's the 3DS joystick
controls preset (Circle Pad move/strafe, C-Stick look,
R=fire, A=jump, X=use, L=crouch, Y=next weapon,
D-Down=prev weapon, B=reload). With it in place, this first
hardware load is **also the first controls test**: once
you're in the level, try moving, looking, jumping and
firing.

## Retest (~3 min)

1. Install Build 16, launch, let the menu come up.
2. **NEW GAME → Tourist → Hatshepsut.**
3. Expect the load to complete with **ZERO Trigger/Message
   catches** — and this time expect to actually spawn and
   stay alive (no post-load fatal).
4. Photo the spawn view; turn 180° and photo again. Try the
   controls (move / look / jump / fire). Watch for
   see-through walls, inside-out geometry, spiky garbage.
5. Play a minute or two if it holds, then HOME / resume /
   exit as usual (a clean exit prints the v5 counters).
6. Send back `sdmc:/sam3ds/build16.log` either way — plus
   any new Luma dump if it still crashes.

**Do NOT open Video options. Do NOT quicksave.**

## What the log should show

- `SAM3DS B16 LAYOUT sizeof(EventEType)=4 offsetof(CTrigger,m_strMessage)=320 sizeof(CTrigger)=384`
  — once, right around the load (first Trigger init). If it
  reads `=1` / `=292`, the flag didn't land — stop and tell me.
- `LOAD state done / game on (freeguard skipped=N)` with N
  at or near zero, followed by
  `SAM3DS B16 FREEGUARD v5 counts (LOAD state done): insane=0 regsize=… regmiss=… neighbour=… total-skipped=…`
  — `insane=0` is the headline: Build 15 had 56 Trigger/
  Message insane catches; this build should have none.
- **No** `stream handling is not enabled for this thread`
  and **no** `FatalError:` after game-on (Build 15's Azahar
  death). The `Book.tex` "Cannot open file" lines may still
  appear — they're the tolerated stock kind (missing TSE
  texture in a TFE build), not the fatal kind.
- On clean exit: `SAM3DS B16 FREEGUARD v5 counts (exit): …`.
- Still zero `C3D_TexInit … failed` lines (texpad, Build 12).

## Questions

- (a) Did you reach the spawn view — and did you STAY alive
  past it this time (walk around, no crash)?
- (b) Did the controls work in-game (move/look/jump/fire)?
- (c) If it crashed: before or after the parchment screen?
  Any dump?
- (d) Menu still good (readable, selection moving)?
