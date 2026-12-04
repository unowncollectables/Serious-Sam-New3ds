# Sam Build 11 hardware verdict — Nate, Dec 4, 2026

Build 11 = ORIENT probe + swizzle row reversal + level-load path
(patch 17). Two runs matter:

**Menu run (log + video, earlier):** the menu is fully legible and
UNMIRRORED — logo correct, items reading left-to-right, navigation
through Single Player → New Game → difficulty all working on
camera. The Build 10 mirror is closed. New Game failed politely
("Cannot open file … Levels/01_Hatshepsut.wld") because the loose
`Levels` folder had never been copied to the card — a packaging
omission in our SD layout, not an engine bug.

**Level run (log build11-66c574db.log + photo + dump 26):** with
`Levels` copied in, Nate retried: the photo shows the Hatshepsut
intro parchment ("HATSHEPSUT TEMPLE") on screen — game start and
the intro sequence ran. The load then died in the world/texture
load phase: log shows `LOAD begin` → 315 `C3D_TexInit … failed`
lines → `LOAD brushes done` → crash (dump 00000026) in the
entity-state phase, before any world frame. Full analysis:
crash-analysis-build11.md. The ORIENT probe squares were not
photographed in either run (the menu reading correctly closed the
question they were built for; the probe's src/stg readout is in
the log).
