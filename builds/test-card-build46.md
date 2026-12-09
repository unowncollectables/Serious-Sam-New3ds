# Test card — Build 46 (v1.46.0)

One run on the console, from the CIA:
1. Boot → TFE → NEW GAME → Hatshepsut. Play a few minutes, including a fight.
2. **New console layout** (set up automatically on first boot):
   - R or ZR: fire. A or L: jump. B or ZL: crouch. X: use.
   - Y or D-pad right: next weapon. D-pad left: previous weapon. D-pad down: reload. D-pad up: flip weapon.
   - SELECT: NETRICSA. START: menu.
   - Circle pad: move. C-stick: look.
   **Sticks:** circle pad up should walk forward, right should strafe right. C-stick up should look up, and the C-stick should turn about twice as fast as B45. Say which ones (if any) still feel wrong.
3. **FPS:** does it feel smoother than B45, especially in fights? A video helps.
4. Exit via HOME.

Bring back `build46.log`, `build46-witness.log`, `boot.log`.

Log lines that matter: `SAM3DS B46 LAYOUT ... 9/9 actions matched` (layout applied), `SAM3DS B46 PERF` (the render budget applied), `B28 PHASE ... meaneng=` (frame time per 300 frames; B45's median was 49 ms).
