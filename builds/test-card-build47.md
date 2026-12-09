# Test card — Build 47 (v1.47.0)

One run on the console, from the CIA:
1. Boot → TFE → NEW GAME (or load) → Hatshepsut. Play a few minutes, including a fight.
2. **Pause menu with the pad:** press START. Move with the D-pad, pick with A, back out with B. START closes it. The pad should work in every menu now.
3. **Quick save:** START → QUICK SAVE (with the pad). The game may hitch for a moment, then carry on. Do it twice. Then try QUICK LOAD.
4. **Layout v47** (applies itself once on first boot):
   - X: use (doors, switches). **Double-tap X: NETRICSA.** B or START closes NETRICSA.
   - SELECT: touch keyboard only. It no longer opens NETRICSA.
   - Everything else is unchanged: R/ZR fire, A/L jump, B/ZL crouch, Y/D-right next weapon, D-left previous, D-down reload, D-up flip.
   - Open and close NETRICSA a few times. It should stay closed.
5. **FPS:** does it feel smoother than B46?
6. Exit via HOME.

Bring back `build47.log`, `build47-witness.log`, `boot.log`.

Log lines that matter:
- `B47 LAYOUT ... v47 applied: 8/8`
- `B47 PERF`
- `B47 QSAVE` / `B47 SAVE` (timing of each save step)
- `B47 RSPLIT` (where the frame's CPU time goes)
- `B28 PHASE ... meaneng=` (B46's in-game median was 39 ms)
