# Build 20 — controls audit (interim, Dec 4 2026)

Trigger: Nate's B19 hardware run — "tried to skip the intro cutscene and
landed in a menu with NO WAY OUT." Parent's log analysis (exact dead
state) in flight; this note is the machinery map + the defects already
convicted from source. Fix list to be completed when the analysis lands.

## The two input layers

1. **Menu layer (MSG pump translation)** — `SeriousSam/SeriousSam.cpp`
   `JoyMenuEvent()` + `JoyButtonToMenuKey()`. SDL joystick buttons
   (index == libctru HID bit position) translate to keyboard MSGs:
   A(0)→Return, B(1)→Escape, SELECT(2)→F1, START(3)→Escape,
   D-RIGHT(4)→Right, D-LEFT(5)→Left, D-UP(6)→Up, D-DOWN(7)→Down,
   R(8)→F24, L(9)→F23, X(10)→Backspace, Y(11)→unknown.
   **Gate:** translation happens only if `bMenuActive || bComputerOn ||
   button==START || console!=CS_OFF`. START is always translated
   ("so it can toggle the menu / leave the quit screen").
2. **In-world layer (.ctl)** — `builds/sd-controls/Controls0.ctl`
   "Joy 1 Button N" entries (same HID-bit numbering): A(0)=Jump,
   B(1)=Reload, D-DOWN(7)=PrevWeapon, R(8)=Fire, L(9)=Duck,
   X(10)=Use/Invoke NETRICSA, Y(11)=NextWeapon.

## Convicted defects

### D-1: the intro/demo skip keys can never fire from the pad
Main loop (SeriousSam.cpp ~1550): during GM_DEMO/GM_INTRO,
VK_RETURN/VK_SPACE as WM_KEYDOWN = "any key" → skip; VK_ESCAPE → stop
to menu. From the pad, A (=Return) and B (=Escape) are NOT translated
while the gate is closed (no menu, no computer, console off) — only
START produces a key message, and its Escape semantics are "stop the
demo AND open the menu" (bMenuForced at GM_NONE). So: the natural skip
buttons do nothing; the one working button lands you in the menu
system instead of just skipping. **Fix:** widen the JoyMenuEvent gate
for GM_INTRO/GM_DEMO so A and B also translate (A→Return = skip,
B→Escape = stop-to-menu), i.e. translate whenever
`_gmRunningGameMode==GM_INTRO || _gmRunningGameMode==GM_DEMO`.

### D-2: PLACT_USE has no physical button (.ctl)
`EntitiesMP/Player.es:554`: `pctlCurrent.bUse` sets
PLACT_USE|PLACT_USE_HELD; `:559` `bUseOrComputer` sets only
PLACT_USE_HELD (+ NETRICSA toggle at :565). In the shipped
Controls0.ctl the "Use" button is Key1/Key2 = None/None — unbound.
Free joy buttons: 2 (SELECT), 3 (START), 4/5/6 (D-pad — no; they are
also axes-less buttons but D-pad is movement-adjacent in menus only;
in-world D-pad buttons are otherwise unused by the .ctl).
**Fix (candidate):** bind "Use" Key2 = `Joy 1 Button 2` (SELECT).
In-world the MSG gate is closed, so SELECT stays a pure joystick
button there — no console interference (SELECT→F1 translation only
fires inside menus/console states, pre-existing behaviour).
Ship the corrected .ctl in the B20 package if adopted.

### D-3 (context, not a defect): in-level camera sequences
No button-skip exists for CCamera marker sequences anywhere in the
engine (Camera.es has no input check; sequences end at the last
marker, on damage via m_penOnBreak, or via triggers). Retail parity.
During a sequence, START opens the in-game menu over it (bMenuToggle).

## Menu-state exit map (source-verified)

- Main menu (root, GM_NONE): Escape at root → MenuGoToParent →
  ChangeToMenu(gmMainMenu) (stays); QUIT gadget → ExitConfirm →
  gmConfirmMenu ("ARE YOU SERIOUS?") → Escape = ConfirmNo → parent;
  A on NO = same; A on YES = ExitGame.
- In-game menu (root, game running): Escape at root → MenuGoToParent →
  StopMenus (back to game). Gadgets incl. QUICKLOAD/QUICKSAVE/LOAD/
  SAVE/OPTIONS/STOP/QUIT.
- Confirm menu: Escape handled explicitly (CConfirmMenu::OnKeyDown →
  ConfirmNo). Safe.
- NETRICSA (CS_ON): Escape → ComputerKeyDown → ExitRequested ✓
  (B/START both translate — bComputerOn opens the gate). A = fake
  mouse click at the virtual cursor (circle-pad axes move it via
  WM_JOYAXISMOTION → _flMouseDelta).
- Load/save menu: Escape is BLOCKED while
  `gmLoadSaveMenu.gm_bNoEscape` is set (MenuOnKeyDown early-return) —
  by design during an in-progress save/load; a state to watch if the
  operation can stall.
- Console (CS_ON, via SELECT/F1 in menus): eats keys as text;
  toggle key closes it. Not a menu, listed for completeness.
- Menu key dispatch requires `!_pInput->IsInputEnabled()`
  (SeriousSam.cpp:1471) — input is disabled while menus are active
  (the :317 reconsider logic), proven working on hardware B17–B19.

## The conviction (hardware-verdict-build19.md, Dec 4, 2026)

The parent's completed B19 verdict supersedes this note's interim
D-3 framing: the SDL numbering is VERIFIED against the in-tree SDL
2.32.10 (index == HID bit; the log's "23 buttons, 4 axes" matches
the driver exactly), the in-game menu's exit chain is verified at
every link — so the state that fits "no way out" is **NETRICSA**:
entered by one face button (X, via the shipped .ctl), ESCAPE inert
there on the frontend's menu path, its only pad exit re-pressing X.
And the "intro" is a **camera watch under GM_GAME** (Camera/
CameraMarker; no Cutscene entity exists in the TFE set), where no
skip press was consumed at all. The verdict's fix list (items 1,
3–7; item 2 = no numbering change) is B20's controls spec:

## Implemented in Build 20 (Dec 4, 2026)

- **Fix 1 — input logging.** JoyMenuEvent logs every pad
  press/release: `SAM3DS B20 INPUT joy=<idx> down|up trans=<key>
  gate=<0/1> menu=<..> comp=<..> console=<..> mode=<..>`.
  StartMenus/StopMenus log `SAM3DS B20 STATE menus-start/stop …`;
  ComputerOn/ComputerOff log `SAM3DS B20 STATE computer-on/off`.
  The next controls report is data, not anecdote.
- **Fix 3 — real skip.** Two layers: (a) D-1 (below) for genuine
  GM_INTRO/GM_DEMO sequences; (b) the camera watch itself: in
  `Entities/Player.es` + `EntitiesMP/Player.es` (the action
  composition), any action button or jump while `m_penCamera` is
  set ends the watch — mirroring ReceiveDamage's break exactly
  (OnBreak trigger if the camera has one, else detach) — logs
  `SAM3DS B20 SKIP camera watch ended by pad …`, and eats the
  tick's buttons so the skip press can't also fire/open NETRICSA.
  START during a watch still opens the in-game menu over it (the
  universal menu button; that menu's exit chain is verified) — the
  trap is gone because A/B/X-adjacent action buttons now end the
  watch itself.
- **Fix 4 — NETRICSA pad exit.** In JoyMenuEvent, while the
  computer is on, B (joy 1) and START deliver VK_ESCAPE **directly**
  to `CGame::ComputerKeyDown` (the computer-off path) and consume
  the message — no reliance on the main loop's Escape routing.
  Logged as `SAM3DS B20 INPUT netricsa-exit joy=<idx>`. The exit is
  documented for the player on the B20 test card (the computer's
  rendered help line is game-data text, not code — no render edit
  was made for the note).
- **Fix 5 — mouse-gate bypass.** JoyMenuEvent clears
  `_bMouseUsedLast` on every translated pad press, so pad keys are
  always offered to MenuOnKeyDown whatever the touch layer did
  last. (MenuOnKeyDown also recomputes the flag from the key at
  entry; the clear covers every other consumer.)
- **Fix 6 — .ctl audit, decided knowingly.** Against the verified
  numbering the shipped preset reads: A(0)=Jump, B(1)=Reload,
  SELECT(2)=— (menu layer: F1/console), START(3)=menu,
  D-pad(4–7)=menu arrows / (7)=Prev Weapon in-world, R(8)=Fire,
  L(9)=Duck, X(10)=Use/Invoke NETRICSA, Y(11)=Next Weapon.
  "Prev Weapon" on D-Down is a stock-file artefact — **kept
  knowingly**: in-world the D-pad buttons are otherwise unbound,
  prev/next on D-Down/Y brackets the weapon cycle, and the full
  map is printed on the B20 test card for Nate's verdict. One real
  change WAS made (D-2 below): "Use" had NO button at all.
- **Fix 7 — dead-state sweep (verified for B20).** In-game menu +
  submenus: B/START → Escape → parent chain → StopMenus ✓ (chain
  verified in the verdict; fix 5 keeps the Back gadgets
  pad-reachable). Load/Save via `sam_bMenuLoad` (`gm_bNoEscape`,
  parent NULL): exit = its on-screen Back gadget, pad-reachable
  via fix 5 ✓; Escape is inert there BY DESIGN while an operation
  runs — the one state to watch if a save/load ever stalls.
  Console: SELECT/F1 toggles it closed; Escape in CS_TALK closes
  ✓. NETRICSA: fix 4 ✓ (+ X re-press, retail). Camera watch:
  fix 3 ✓. Confirm-quit ("ARE YOU SERIOUS?"): Escape → No ✓.
  Main menu root: Escape stays at root by design (it's the top;
  QUIT gadget → confirm) ✓. Video Options: APPLY is defused by
  the MODELLOCK + Menu API mapping (patch 27) ✓.
- **D-1 (kept)** — JoyMenuEvent gate widened with `bDemoKeys`
  (GM_INTRO/GM_DEMO): A skips, B stops, as on PC.
- **D-2 (kept)** — `Controls0.ctl`: "Use" Key2 = `Joy 1 Button 2`
  (SELECT) — PLACT_USE previously had no physical button. Ships
  in the B20 sdcard zip for both roots.
