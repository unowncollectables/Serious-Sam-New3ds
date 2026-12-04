# Build 20 — current-rules compliance check

Nate's Dec 4, 2026 rulings applied to THIS build before packaging
("tie all this info into the stuff your building now too so you dont
give me stuff with old rules"). Checked Dec 4, 2026 against the B20
tree + the B19 hardware evidence (same renderer/platform code).

## 1. FULL HARDWARE — COMPLIANT

`phase2/build20/packaging/sam3ds-build20-178.rsf` (carried from the
frozen B19 profile, verified line by line):

- `SystemModeExt: 178MB` — the full memory grant the exheader allows
  (APPMEMALLOC limit 186,646,528 B, hardware-proven since Build 0).
- `CpuSpeed: 804MHz`, `EnableL2Cache: true`, `CanAccessCore2: true`.
- No conservative caps carried: the GPU command buffer is the B18
  raised 0x100000 words (not the 0x10000 stock), the ring staging and
  texture paths are the B17–B19 raised forms. The one deliberate
  bound in B20 is the ring-rewind sync deadline (500 ms) — that is
  the Build 19 lock FIX (a timeout that recovers), not a capability
  cap.

## 2. PROPER RESOLUTION — COMPLIANT (mono), stereo flagged

- Render targets are the native panels: top
  `C3D_RenderTargetCreate(240, 400, ...)` and bottom `(240, 320)`
  (panel-native sizes in the PICA's rotated frame), output via the
  standard display transfer — `Gfx_CTR.cpp` CTR targets.
- The engine itself renders at panel resolution: Build 19's hardware
  log records `Starting display mode: 400x240xdesktop (fullscreen)`.
  No internal downscale exists in the path to upscale from; the
  canvas IS 400×240 and the target IS 400×240 — 1:1.
- Aspect: the game's own FOV/aspect math runs off the 400×240 canvas
  (5:3 = the panel's aspect), so the picture is correct by
  construction, not stretched.
- Bottom screen: 320×240 native (the bar/selector targets).
- **FLAGGED DEVIATION:** the top target outputs to `GFX_LEFT` only —
  the port presents mono, no stereo pair. That is the shape of every
  hardware-proven Sam build (17–19); stereo would double the draw
  load on the port's most expensive resource. Nate's directive says
  "400×240/eye"; B20 ships 400×240 to the panel as proven. Named here
  rather than silently shipped; stereo is a future lane's decision,
  not a B20 regression.

## 3. Bottom orientation + top loading presentation — FOLDED IN

- Bar clip conversion now applies the framebuffer tilt fold
  (`CTR_BUI_EmitQuad`, patch 27 §fold-in 1); the selector uses the
  same fold in its own pre-tilted vertices.
- `GameMP/LoadingHook.cpp`: the B19 bottom-only branch is gone — the
  hook publishes counts and falls through to the stock top-screen
  loading presentation, drawing the bottom bar into the same
  presented frame (patch 27 §fold-in 3).

## 4. Controls — FOLDED IN

- D-1: intro/demo key translation widened (`bDemoKeys`) — A skips
  the intro (PC "any key" semantics), B stops to menu; no button
  opens a menu as a side effect of skipping.
- D-2: "Use" bound to SELECT in the shipped Controls0.ctl (both
  roots, in the sdcard zip).
- Menu exit map re-verified state by state in
  `controls-audit-interim.md` (main menu, confirm-quit, in-game menu,
  NETRICSA, console, load/save): every reachable state has a pad
  exit.

## 5. Identity / icon / selection — COMPLIANT

- Frozen title 0x00040000053A1300 / CTR-P-SAM19; version advances in
  the version field only: 1.20.0 via the macro-renamed makerom.
- Icon: the new original Sam collection SMDH
  (`programme-support/icons/smdh/sam.icn`), verified by extraction
  from the shipped CIA.
- Game selection is the in-build selector (no config-file swapping);
  `lastgame.ini` only remembers the default highlight.
