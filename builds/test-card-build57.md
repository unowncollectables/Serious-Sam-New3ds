# Serious Sam: The First Encounter · New 3DS preview 1.57.0 (Build 57)

**Not built yet.** Source only. Build it with
[the 1.57.0 build steps](../phase2/build57/BUILDING.md), from a fresh
engine checkout. A compile error log is just as useful to send back.

| Identity | Value |
|---|---|
| In-game log banner | Serious Sam 3DS Build 57 Dot QA0 |
| Main log | `sdmc:/sam3ds/build57-dotqa0.log` (TSE: `sdmc:/sam3ds-tse/build57-dotqa0.log`) |
| Title ID | `00040000053A1300` (same app, installs over 1.56.0) |
| Raw title version | `1936` |

## What changed since 1.56.0

1.56.0's log (Alley of Sphinxes) shows quiet play at 10-16 ms a frame
(60-100 fps) and the slow spots at 30-46 ms (about 22-33 fps), all in big
fights. In those fights model drawing alone took 10-25 ms a frame, against
3-5 ms in quiet play: every enemy's mesh is animated on the CPU each frame.

- **Busy fights draw enemies with less detail.** When model drawing gets
  heavy, enemies switch to their lower-detail models closer to you than
  usual, then switch back as the fight thins out. Quiet scenes keep full
  detail. Enemies never disappear earlier than before, and your gun is
  never affected. It changes gradually, a little each frame.
  - Video Options > PREFERENCES sets how far it goes: **Speed** the most,
    **Normal** (the default) a medium amount, **Quality** not at all.
- **Stutter line in the log.** A single frame that takes at least 45 ms
  and twice the recent average writes one `SAM3DS B57 SLOW` line naming
  where the time went (game logic, world drawing, models, buffer swap,
  other). At most one line every 2 seconds. Nothing on screen, and no
  background log writer (the Build 53 one stays out).
- **Unchanged:** the 1.52.0 loading and level-change code that 1.56.0
  brought back, the Options menus and saving from 1.55.0, the R apply,
  NETRICSA pad and network sockets from 1.54.0.

## Before packaging (Ghost or Dot)

Run the ELF check in BUILDING.md. All six lines must say ok. The packaging
script makes the same check. Then diff the tree against 1.56.0's manifest:
only `Sam3DSBuild.h`, `Gfx_CTR.cpp`, `Model.cpp`, `Render.cpp` and
`SeriousSam.cpp` should differ.

## Azahar check before Nathan tests (Ghost or Dot)

1. The CIA must be `Serious-Sam-Dot-QA-1.57.0.cia` (raw version 1936).
2. Boot: `SAM3DS ZIPINDEX entries=2515` near the top, then
   `SAM3DS B57 MODELDETAIL busy-fight cap=1.5 (normal)`.
3. Start Hatshepsut and play through the first big fight. Every 300
   frames there is a `SAM3DS B57 LODBIAS` line after the RSPLIT lines:
   - quiet stretches: `avg=0.00`, `lowered=0`;
   - in the fight: `avg` above 0 and `lowered` above 0, and the RSPLIT
     `models=` value lower than 1.56.0 showed for a fight of that size.
   - Watch the enemies: no enemy should vanish or flicker. Some may look
     a little blockier at middle distance during the fight only.
4. Pause, set PREFERENCES to Quality, apply: the log shows
   `MODELDETAIL busy-fight cap=0.0 (quality)` and the next LODBIAS lines
   show `avg=0.00`. Set it back to Normal (`cap=1.5`).
5. `SAM3DS B57 SLOW` lines: a few at most, never more than one per 2 s,
   nothing on screen.
6. Play into Sand Canyon (or load a save near the end of Hatshepsut):
   the level change still shows `readahead=off reason=level-transition`
   and loads.

## What to try on the console

1. Back up `sdmc:/sam3ds/data/SaveGame/` and install over 1.56.0.
2. Play the busiest fights you know (Alley of Sphinxes worked well last
   time). Do they feel smoother than in 1.56.0? Do any enemies look too
   blocky?
3. If you want more speed, try PREFERENCES > Speed in a big fight; for
   full detail always, Quality.
4. Send back `build57-dotqa0.log`. The SLOW lines in it show what the
   remaining stutters are made of.

## Reading the log

- `SAM3DS B57 LODBIAS n=300 avg=A max=M cap=C lowered=N mdlema=E ms`:
  A and M how much detail was lowered (0 = none, 1.0 = lower models at
  half the usual distance), C the preset's limit, N how many model draws
  used a lower model than usual, E the smoothed model drawing time.
- `SAM3DS B57 SLOW ms=F avg=A tick= view= scene= walk= swap= other=
  render= models= gpu=`: one slow frame F against the recent average A,
  then where its time went in ms. A big `tick` is game logic; a big
  `models` is enemy drawing; a big `other` is outside the game frame
  (sound, input, waiting).

See [the patch record](../phase2/patches/63-build57.md).
