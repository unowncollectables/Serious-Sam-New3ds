# Build 46 — HARDWARE VERDICT (Dec 9, 2026)

Inputs: `build46.log`, `build46-witness.log`, `boot.log`. Nate: "i need better fps the game to respond to the controls when i use the pause menu . i crashed it by hitting quick save . and after i used the keyboard to exit the pause menu netrisca wouldnt stop popping up after".

## What B46 fixed
- **Layout applied:** `SAM3DS B46 LAYOUT console layout v46 applied: 9/9 actions matched`. Stick directions and C-stick speed drew no complaint.
- **FPS:** in-game PHASE windows went from a median of 63 ms/frame (B45, same stretch) to **39 ms** (about 16 → 26 fps). p90 went from 118 ms to 56 ms.
- About 11 minutes of play in the level, through fights, with no geometry fault.

## 1. Pad dead in the pause menu
- After START opened the menu (`menus-start mode=1`), there is **no `INPUT joy=` line at all** until the touch keyboard's ESC closed it.
- Cause: stock `CInput::DisableInput` calls `SDL_JoystickEventState(SDL_DISABLE)` (all platforms but the Vita). The game disables input whenever a menu opens. This port's menus are driven by SDL joystick **events** (`JoyMenuEvent`), so the pad went silent in every in-game menu. The main menu worked only because input had never been enabled yet.

## 2. NETRICSA loop
- The touch keyboard's ESC closed the menu. The very next line is `INPUT joy=2 down` (SELECT), and then `INVOKE source=key` → `computer-on` repeats after every `computer-off`.
- SELECT is also the touch keyboard's toggle (`TOUCHKB SELECT toggle`, in the same log). In B46 it was bound to the level-held "Invoke NETRICSA" action.
- Its release was lost. With joystick events off, SDL stops updating the stick state, and the n3ds driver reports releases as edges that are not replayed later. So the button stayed "held". Every time NETRICSA closed and input came back, the held SELECT was a fresh press.

## 3. Quick save "crash"
- Last main-log lines: `TOUCHKB key ENTER down` → `STATE menus-stop root=1 mode=1`. Then nothing: no `Saved game:` line.
- The witness kept sampling for 30 s with `live=STILL`: engine frames frozen at 38841 with the main thread inside `GameMainLoop` (last tick waypoint `TK_READ`). That is the quick-save step. It is a freeze, not a fault.
- The level-start autosave in the same run did succeed (`Saved game: .../QuickSave000021.sav`). The write path is unbuffered stdio onto the SD card: thousands of small writes, plus the seeks the stream dictionary makes, then fsync and rename.
- Why the second save stalled (slow I/O vs. a wait) is **not pinned** by this log, because no step inside the save reports. B47 builds the save in memory and writes it in one go, and adds a receipt for each step.

## 4. Where the frame goes now (in-game windows, per frame)
- scene (CRenderer::Render minus the drawing walks): **17–24 ms**
- walk (RenderScene drawing): 2–26 ms, tracking draws/frame (50–460)
- view 4–5 ms, untraced 6–8 ms, tick 1–8 ms
- GPU draw time 5–9 ms. **The GPU is not the bottleneck; the CPU side of the renderer is.**
