# Sam Build 5 — test card

**What it is:** Build 4 + the B5 frame discipline (crash-analysis-build4.md).
Build 4 proved the first frame renders (green fill + the display-mode
text line) but died minutes later in the same libctru GX-queue panic
as Build 3. Build 5 makes that panic structurally impossible inside
the backend (self-healing frame begin + a GX submission budget), and
if anything still dies, the log now records the mechanism.

**Install:** `sam3ds-BUILD5-178.cia` via FBI. It installs ALONGSIDE
Builds 0–4 (its own title, CTR-P-SAM6) — nothing is overwritten.
**Data folder: unchanged.** Same `sdmc:/sam3ds/data/` as always.

**Run (~2 minutes):** launch Serious Sam 3DS Build 5, let it sit at
whatever it shows, try the D-pad / A if a menu appears, then HOME →
resume → close (or let it run until it misbehaves).

**Tell me what you SEE (this is the verdict that matters):**
1. Menu visible? Background picture / Sam logo / menu items?
2. Any text legible? Which lines?
3. Upright, or rotated / sideways / upside-down?
4. Colours right, or red/blue swapped?
5. D-pad moves a highlight? A selects?
6. If it crashes: roughly how long did it run first?

**⚠️ Don't open Video options in the menu** — that path is still
unported and may hang or crash for unrelated reasons.

**Send back (delete nothing):**
- `sdmc:/sam3ds/boot.log`
- `sdmc:/sam3ds/build5.log`
- any new `crash_dump_*.dmp` from `sdmc:/luma/dumps/arm11/`

**What the log will tell us either way:** `SAM3DS B5 endframe N`
lines prove frame pairing; a `stale-frame ended at begin` or
`gx-budget reset` line names the accumulation Build 4 died of; a
`SAM3DS BREAK` line names any libctru panic directly.
