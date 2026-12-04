# SERIOUS SAM — Build 20 test card (combined title: TFE + TSE in ONE install)

**Files:** `sam3ds-BUILD20-COMBINED-178.cia` + `sam3ds-BUILD20-sdcard.zip`
**Time:** ~5 minutes total. **Send back:** the photos asked for +
`sam3ds/build20.log`, `sam3ds-tse/build20.log`, `sam3ds/boot.log`
from the SD card.

## Setup (one time)

1. Install the CIA with FBI — it installs **over Build 19** (same
   title, version 1.20.0). The old TSE test icon on your HOME menu
   is the retired standalone probe; you can delete that title, the
   combined build is the only Sam install now.
2. Extract `sam3ds-BUILD20-sdcard.zip` at the SD card root. It only
   drops the corrected controls preset into both game folders
   (`sam3ds/data/Controls/Controls0.ctl` +
   `sam3ds-tse/data/Controls/Controls0.ctl`) — the fix for the Use
   button (now on SELECT). **No game data moves.** Your `sam3ds/`
   and `sam3ds-tse/` folders stay exactly as they are — including
   the Warped mod archives in the TSE folder: **leave them**, the
   new build never scans level files at boot, so they can't hurt
   anything anymore.

## The test

1. **Boot → the selector.** One title boots into a game-select
   screen: top screen shows the highlighted game's logo art, bottom
   screen the two games. 📸 **Photo of BOTH screens** — this checks
   the art, the layout, and that everything reads the right way up
   (the Build 19 rotated-bar fix uses the same fix).
2. **Pick TSE first** (D-pad down, A). This is TSE's first real run
   inside the combined build. **Time the boot to the menu** if you
   can — no long black screen, no hang. The menu should just be
   TSE's own menu, as itself.
3. **TSE: start "In the last episode"** and let it load. During the
   load: the **top screen shows the game's own loading picture** and
   the **bottom screen shows the loading bar the right way up**
   (landscape, text readable — Build 19's rotation fixed). 📸 Photo
   mid-load if you catch it. Get in-world, even briefly.
4. **HOME out**, then relaunch and **pick TFE** this time (it should
   be the remembered highlight's neighbour — the selector remembers
   your last pick as the default).
5. **TFE regression, in passing:** New Game → Hatshepsut loads,
   plays, quicksave (F5-equivalent per your preset) still works.
6. **Controls checks (the Build 19 trap):**
   - At the intro cutscene: **any action button ends it** (A, B, X,
     R — new; in B19 nothing on the pad could). START opens the
     menu over it, as always.
   - **NETRICSA (X): B or START now closes it** (new — in B19 the
     only way out was pressing X again).
   - In-world: START opens the menu, B backs out of menus — every
     menu you open, you can leave with the pad.
   - SELECT is now **Use** (doors/switches) in-world.
   - Pad map for your verdict (in-world): A=Jump, B=Reload,
     X=Use/NETRICSA, Y=Next Weapon, D-Down=Prev Weapon, R=Fire,
     L=Duck, SELECT=Use, START=menu. The log now records every pad
     press (`SAM3DS B20 INPUT …`), so if anything feels dead, the
     log will say which state it reached.
7. **HOME-exit from each game** once (the parked-exit path).

## Standing warning (unchanged)

- Video Options is **safer than it was** — this build locks the
  display to the native 400×240 and the real renderer, so APPLY can
  no longer kill the screen. Still, don't go APPLY-ing resolutions
  for fun on this test; one deliberate check is enough if you feel
  like it (open Video Options, APPLY without changing anything,
  game should stay visible).

## What I'm reading in the logs

- Selector lines (`SAM3DS B20 SELECT …`) + which game booted.
- The load ladder (LOADTIMER) for both games + the new heap/IO
  lines (`heap tag=load-end`, `IOTIMER … mbps=`).
- `MODELLOCK` lines — should NOT appear unless a settings path
  asked for a non-native mode.
- Ring sync (B19 regression): `synctimeouts=0`, no lock.
- Exit lines: voluntary quits end with the clean-exit marker;
  HOME exits print the parked SKIPPED lines.
