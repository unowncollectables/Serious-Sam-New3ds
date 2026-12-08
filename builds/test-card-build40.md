# SERIOUS SAM — Build 40 HARDWARE DIAGNOSTIC (not a delivery)

**Build:** sam3ds-BUILD40-178.cia — v1.40.0, title 0x00040000053A1300 (TMD parse-back verified)
**SD data:** unchanged — your card is already complete.
**Why this run exists:** B40 passed selector / menu / load in Azahar and the HUD is healed there, but the first-person world still renders as flat slabs in the emulator. Seven experiments proved every CPU-checkable fact about the suspect pass (the shadow pass) is correct — the failure lives in the GPU fetch span *inside Azahar*, which also behaved inconsistently across runs. This run answers the one question the emulator can't: **what does the world look like on the real GPU?**

## The run (≈2 minutes)
1. Install the CIA, boot, pick **THE FIRST ENCOUNTER** at the selector.
2. Menu should be fully legible (proven). Note the bottom screen's pill now reads **SEL:KB** — new in this build: the pill is display-only now, and **SELECT** toggles the keyboard/mouse overlay while in menus.
3. NEW GAME → let it load → get into first-person in Hatshepsut and look around for ~30 seconds.

## The one question
- **Does the world render textured** — recognisable temple stone, sky, ground — **or flat slabs** (white/grey/gold facets, rainbow column, streaks) like the Azahar frames?
- Either answer is a verdict we can use:
  - *Textured* → the fetch failure is an Azahar artefact; the gate standard gets an emulator-divergence note and the hunt closes.
  - *Flat* → the fault is real on hardware; the VISCHK-class instruments ride the Witness and the hunt resumes against hardware.

## Also worth your eyes
- **HUD:** heart icon + numbers should be textured and legible (healed in Azahar — confirm on hardware).
- **Bottom screen in-game:** in Azahar its text degraded to solid tiles after the load. On hardware: crisp or tiled?
- Anything else that looks wrong — a photo beats a description, as always.

## Send back
The Ghost Packet from the Witness app (as usual) + your one-line verdict on the world. No re-runs needed; whatever this run shows decides the next lane.
