# Build 47 — HARDWARE VERDICT (Dec 9, 2026)

Inputs: `build47.log` (4,596 lines), `build47-witness.log`, `boot.log`. Nate: "so instead of going to load the next level it closed the game . and fps still could use more improvement as well and maybe a way to aim with a stylus, like a toggle to switch aiming styles".

## What B47 fixed
- **Layout v47:** `B47 LAYOUT console layout v47 applied: 8/8 actions matched`. There was no NETRICSA loop this run.
- **Quick save:** `QSAVE name=... dirscan=517ms` → `SAVE written bytes=1198998 build=1008ms disk=767ms` → `Saved game` → `QSAVE done total=2455ms`. It used to freeze for 30 s or more. Now it is a 2.5 s hitch.
- **Pause menu:** pad presses arrive with the menu up.

## Level end → game closed (the bug)
- Level 1 ended normally: `PAA ShowStats` opened the stats screen in NETRICSA. Nate pressed A, then B (`INPUT joy=1 ... comp=1`, `netricsa-exit joy=1`). The very next line is `EXIT: kind=voluntary site=WM_QUIT aptMainLoop=1`, and the game shut down.
- Cause: the SDL event shim defines `WM_NULL` and `WM_CLOSE` as the **same value** (`SDL_FIRSTEVENT`). `JoyMenuEvent` "consumes" a press by setting `WM_NULL`. The main loop's quit test (`WM_QUIT || WM_CLOSE`) runs after `JoyMenuEvent`, so the consumed press read as WM_CLOSE and quit.
- This was latent since B21/B23. It never fired because joystick events were off whenever NETRICSA was up (until B47 turned them on). In B45, the level-end exit went through the raw-HID polled path and the level-2 load began.
- `aptMainLoop=1` rules out HOME.

## FPS: where the renderer's CPU goes (`B47 RSPLIT`, in-game)
- B47 printed these 1000× too large; the values below are corrected.
- Typical window: all ≈ 23 ms, **vis ≈ 15.7 ms**, models ≈ 1.6, particles ≈ 1.2, flares ≈ 0, rest ≈ 4.7.
- Visibility (sector/portal adding and the per-scanline edge scan) is about two-thirds of the render CPU. Models, particles and flares are small.
- In-game PHASE median: 45 ms/frame (p90 64), over a different stretch than B46.
