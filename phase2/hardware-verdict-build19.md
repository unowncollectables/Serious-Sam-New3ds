# Build 19 — hardware verdict

Sources: `build19.log` (1,974 lines) + `boot-385fa968.log` (MARK ladder archive;
its final section is this boot) + Nate's photo of the bottom screen during the
load + Nate's verbal report (Dec 4, 2026). No new crash dump arrived — the
newest on the card remains 00000030 (Build 17's). Azahar proved boot/load/
instrumentation for this binary; everything below is the hardware record.

## Session shape — clean load, real play, PARKED end via HOME

- Boot: MARK ladder C0→M12, archives mounted in 1,671 ms, menu reached at
  t=40,446 ms (LOADTIMER). The `didn't shut down properly last time` warning
  at this boot is Build 18's forced power-off still on the flag, not a
  Build 19 event.
- Load: New Game → Hatshepsut. `LOAD state done / game on (freeguard
  skipped=0)`; FREEGUARD v5 counts insane=0 / regsize=0 / neighbour=0 /
  total-skipped=0, regmiss=117 (established-benign). LAYOUT exact:
  `sizeof(EventEType)=4`, `offsetof(CTrigger, m_strMessage)=320` — the enum
  fix holds on hardware for the third straight build.
- In-world: STAGE S0–S6 all present, first RenderScene fired (WORLDCLIP
  armed), quicksave written (`QuickSave000002.sav`), heartbeats to
  frame 4200, 136,921 draws booked, 252,067,472 B staged through the ring
  with **1 rewind and 0 splits**. This session played; it did not die.
- End: the final line of the log is
  `SAM3DS B19 EXIT: kind=parked site=WM_QUIT aptMainLoop=0` — Nate pressed
  HOME to escape the dead menu (see Controls), APT parked the process, and
  the class-44 exit-kind capture fired and classified correctly.

### Exit-evidence gap (stated plainly)

Patch 25's design has the parked path go on to print the six
`EXIT: SKIPPED … (parked)` lines in EndDriver_CTR, a naming line before
SDL_Quit, and Sam's first clean-exit marker at the end of End(). **None of
those lines are in this log.** The capture line is CPrintF (fflushed per
line by construction) and it IS present, so the process ended between the
WM_QUIT capture and End()'s completion — the signature of a HOME-menu
close, where APT terminates the process after the park handshake, not of a
teardown hang (no freeze reported, no dump, and Nate's complaint is the
menu, not a frozen console).

What Build 19 proved about class 44: (a) the exit kind is captured and
logged correctly on a real HOME exit; (b) the HOME exit produced no hang
and no dump. What it did NOT prove: the SKIPPED lines, the teardown
brackets, and the clean-exit marker — the voluntary-quit path was never
exercised this session (Nate never got out of the menu to quit), and the
parked path's downstream lines fall inside APT's kill window. Combined
crew: if the marker must be provable for HOME closes, emit the SKIPPED
lines at capture time; otherwise accept the kind line as the terminal
evidence for parked exits. Do not record the parked teardown as proven
beyond the capture.

## Controls — the session's blocker (Nate's report, convicted from source)

Nate: he tried to skip the intro cutscene and "ended up in the menu with
no way out." The log can neither confirm nor deny any of his presses:
**the port logs nothing on any input path** — the only input evidence in
1,974 lines is the startup enumeration (`joy 1: 'Nintendo 3DS', 4 axes,
23 buttons`). The conviction below is therefore from the shipped source
and the shipped Controls0.ctl, and fix item 1 exists precisely so the
next occurrence is data, not anecdote.

### What the source proves

1. **There is no cutscene-skip binding on the pad.** The only button
   translated outside a menu is START (`JOYBTN_START`, JoyMenuEvent in
   SeriousSam.cpp), and it translates to ESCAPE. In game, an ESCAPE
   keydown with the computer off is `bMenuToggle` (SeriousSam.cpp:1393)
   → `StartMenus()` → the in-game menu. So the natural skip press does
   not skip anything — it opens the menu. The GM_DEMO/GM_INTRO branch
   (SeriousSam.cpp:1550s) treats SPACE/RETURN as skip and ESCAPE as
   stop, but the Hatshepsut intro is an in-game camera watch (there is
   no Cutscene entity in the TFE set; Camera/CameraMarker only), running
   under GM_GAME, where nothing consumes a skip press at all.
2. **The other menu-shaped trap is NETRICSA.** The shipped .ctl binds
   `Joy 1 Button 10` (X, under the table's numbering) to
   "Use/Invoke NETRICSA". NETRICSA is not the menu system: it is
   `gm_csComputerState`, JoyMenuEvent special-cases it (A becomes a
   mouse click, axes drive a fake mouse), and the frontend loop makes
   ESCAPE inert while it is fully on (`bMenuToggle` requires
   CS_OFF/CS_ONINBACKGROUND). Its only pad exit is re-pressing the same
   invoke button that opened it. A state entered by one face button,
   whose exit is that same button and nothing else, is a "menu with no
   way out" by construction.
3. **The in-game menu's exit path is source-complete — on paper.** With
   the menu open, StartMenus sets `bMenuActive=TRUE` (Menu.cpp:794),
   the translation gate opens for every button, B and START both map to
   ESCAPE, and the menu dispatcher (Menu.cpp ~2405) routes an unhandled
   ESCAPE to MenuGoToParent(), which at the in-game root calls
   StopMenus() = resume. Per the shipped Controls0.ctl + the
   JoyButtonToMenuKey table, confirm should be **A** (Joy 0 → RETURN)
   and cancel/back should be **B** (Joy 1 → ESCAPE) or **START**
   (Joy 3 → ESCAPE). What the engine actually received from Nate's
   presses cannot be determined from this log (see the logging gap).
4. **The button numbering is VERIFIED — which sharpens the verdict.**
   The table's assumption (SDL joystick index == libctru HID bit
   position) is exactly what the port's own SDL does:
   `tools/SDL2-src` is SDL 2.32.10 (the version this port builds), and
   its n3ds joystick driver reports button `i` when HID `BIT(i)` is
   down (`SDL_sysjoystick.c`, UpdateN3DSPressedButtons), with
   NB_BUTTONS=23 and naxes=4 — matching this log's enumeration
   (`23 buttons`, `4 axes`) exactly. libctru: KEY_A=BIT(0),
   KEY_B=BIT(1), KEY_SELECT=BIT(2), KEY_START=BIT(3), D-pad=BIT(4–7),
   KEY_R=BIT(8), KEY_L=BIT(9), KEY_X=BIT(10), KEY_Y=BIT(11). So START
   really produces ESCAPE everywhere, B really produces ESCAPE in a
   menu, A really produces RETURN, the D-pad really produces arrows —
   and the in-game menu's exit chain (gate → dispatcher →
   MenuGoToParent → StopMenus) is verified at every link. **If Nate had
   been in the in-game menu, B or START would have backed him out.**
   That leaves NETRICSA (item 2) as the state that fits "no way out"
   exactly: entered by one face button (X), ESCAPE inert inside it by
   design, exit only via the button that opened it. The log cannot
   prove which state he was in — no input logging exists — which is
   what fix item 1 is for.
5. **A real but lesser defect: the mouse gate.** MenuOnKeyDown
   (Menu.cpp ~2400) offers keys to the menu only when
   `!_bMouseUsedLast || _pmgUnderCursor!=NULL`. On a touch-as-mouse
   port, any bottom-screen touch flips `_bMouseUsedLast` with the
   cursor parked off-gadget, after which D-pad and A presses are
   silently discarded before they reach the menu. ESCAPE survives via
   the dispatcher's fallback, so this gate explains dead navigation,
   not a total trap — but it will eat menu navigation in exactly the
   sessions where a player has touched the bottom screen (e.g. to look
   at the loading bar), so it is fixed alongside (item 5).

### Fix list for the combined crew (exact)

1. **Log input.** One flushed line per WM_JOYBUTTONDOWN/UP carrying the
   raw SDL index, the translated key, and the gate state
   (bMenuActive / computer state / console state); one line each on
   StartMenus, StopMenus, ComputerOn, ComputerOff. This converts every
   future controls report from anecdote to data and settles item 2 in a
   single run.
2. **Button numbering: verified, no change needed.** SDL index ==
   libctru HID bit position, proven from the port's own SDL 2.32.10
   source (see Controls item 4 above). Keep JoyButtonToMenuKey /
   JOYBTN_START as they are; item 1's logging should instead record
   which frontend state (menu / NETRICSA / console / game) each press
   was delivered to, since that — not the numbering — is the open
   question this session raised.
3. **Give the pad a real skip.** While a camera watch/intro is playing,
   A, START, or B ends the watch (mirror the GM_DEMO/GM_INTRO branch's
   any-key treatment); ESCAPE-menu applies only when no watch is
   playing. A skip press must never open a menu.
4. **NETRICSA gets a pad exit.** B and START close the computer
   (translate to the computer-off path) in addition to re-pressing the
   invoke control; note the exit on the computer's own help line.
5. **Pad keys bypass the mouse gate.** Joystick-translated keydowns are
   always offered to MenuOnKeyDown regardless of `_bMouseUsedLast`
   (mark translated messages, or clear `_bMouseUsedLast` on
   translation). Touch keeps its mouse behaviour; the pad must not be
   held hostage to the last touch position.
6. **.ctl audit.** The shipped Controls0.ctl is the stock PC preset.
   Against the now-verified numbering its joystick bindings read:
   0=A Jump, 8=R Fire, 9=L Duck, 1=B Reload, 10=X Use/NETRICSA,
   7=D-Down Prev Weapon, 11=Y Next Weapon. "Prev Weapon" on D-Down is
   a stock-file artefact — change it deliberately or keep it
   knowingly, don't inherit it silently.
7. **Dead-state sweep.** Enumerate every state reachable by pad from
   gameplay — in-game menu and submenus (including Load/Save entered
   via `sam_bMenuLoad`, which sets `gm_bNoEscape=TRUE` and parent NULL,
   Menu.cpp:1299/1315 — its on-screen Back gadget must stay pad-
   reachable, which depends on fix 5), the console state, NETRICSA —
   and verify each has a pad-only exit before the combined build ships.

## MIP / textures — the clamp never fired; the photo is still owed

- **MIPCLAMP lines: zero** in the entire log. The clamp logs once per
  texture when the upload's mip walk breaks on a level-size mismatch;
  across this load's uploads (412 by state-done, plus the 128-texture
  menu set) no texture took that path. The B18 prime suspect — uninit
...[truncated 6279 chars]