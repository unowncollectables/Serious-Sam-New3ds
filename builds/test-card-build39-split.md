# SERIOUS SAM — Build 39 SPLIT TEST (one question, two minutes)

**Build:** sam3ds-BUILD39-178.cia — v1.39.0, title 0x00040000053A1300
**SD data:** unchanged.
**Why:** B40 parked on your hardware at the select screen, before its first frame. B39 is B40 *minus* its only two changes (the KEYS-pill arbitration and the SHDCHK gating fix) — it carries the texture fix and the HUD registry fix. This run bisects the fault:

- **B39 boots past the selector into the menu (and ideally the game)** → B40's delta is convicted as a set; the audit crew bisects the two changes in code.
- **B39 parks at the selector the same way** → the seat is in carried code (post-texture-fix init span); the instrumented B41 takes it from there.

## The run
1. Install, boot, pick **THE FIRST ENCOUNTER**.
2. Watch the first minute: does it reach the menu?
3. If it does — keep going: NEW GAME, let it load, get into Hatshepsut if it lets you. (Bonus intel, not required: what the world looks like in first-person — that's still an open question from the B40 attempt.)
4. If it stalls at the select screen again: **you do NOT need to wait 7 minutes this time.** Two minutes of no movement is the answer — the Witness stream records the dwell either way. Kill it and send the packet.

## Send back
The Ghost Packet as usual + one line: got to menu / got into game / stalled at select.
