# Build 15 scope note — startup progress indication (Nate, Dec 4, 2026)

Nate's request: a startup loading bar / progress indication
"or something" during long loads instead of black screens,
across the new ports. For Sam this applies **only where our
harness/boot path sits black** — the engine already has its
own loading visual (the parchment) for level loads, and the
in-game state read sits behind it. Priority: **below the
sprayer hunt** (Nate's instruction, and this note does not
displace it). Status: scoped, NOT implemented — Build 14 was
already built/packaged/pushed when the request arrived, and
(see §4) the engine tree is currently under an execution-risk
hold for code work.

## 1. Where Sam's screen is actually black

Boot marker sequence (boot.log, every run): C0-ctor →
M1-main → M2-common → M3-submain → M4-init → M5a-video →
M5b-audio → M5c-joy → M6-seinit → M7-engine → M8-fs →
M9-console → M10-timer → M11-streams → M12-gfxinit → menu.

- **Stretch A — launch → display up.** From CIA launch until
  the engine's video/gfx init completes, the process presents
  nothing; the OS shows black. The heavy part of this stretch
  is the filesystem/engine init (M7–M8), where the seven .gro
  archives are mounted from SD. **Our code cannot draw during
  most of this stretch with the current init order** — there
  is no framebuffer path until video init runs. Shortening
  it is possible (defer work), painting it is not — unless
  the display is brought up early (§2).
- **Stretch B — gfx up → menu interactive.** Short: first
  menu frame plus lazy menu asset loads. Minor.
- **Level loads:** covered by the engine's parchment screen
  already. No change.

## 2. Proposed design (early display + marker-driven bar)

1. **Early display bring-up.** Immediately after the boot
  constructor (C0), initialise the CTR display through the
  same citro3d context the engine will later use — created
  once, never torn down — and present a static frame:
  "SERIOUS SAM — LOADING" with an empty bar. This converts
  stretch A from black to painted for everything after C0.
2. **Marker-driven progress.** The boot-marker writer gains
  a side effect: if the early display is up, redraw the bar
  at marker n/12 (markers are coarse but honest — each one
  is a real completed init stage). The archive mount (M8)
  can report sub-steps: archives opened / 7.
3. **Handover at M12.** The engine's own gfx init adopts the
  existing context instead of creating a second one; the
  first engine frame replaces the loading frame.

## 3. The known risk (why this is a scoped note, not a patch)

Builds 3–7 were a five-build fight with exactly this class
of problem: GX queue desync when a discarded C3D_FrameBegin
result desynchronised the queue, and the window never
reopening after the GAT_CTR display upgrade (`_hwndMain`
NULL). An early-display handover touches the same machinery.
The safe variant is §2's single-context rule; anything that
creates, destroys, and recreates a display context mid-boot
is the shape that already bit us. Whoever implements this
should prototype the handover first, before wiring the bar.

Honesty rule for the bar itself: milestones only (markers,
archive count) — no fake percentage animation, no timer-based
fill. If a stage stalls, the bar stalls; that's information,
not a bug.

## 4. Blockers / sequencing

- **Execution-risk hold:** the engine source tree
  (`repo/fgs-psvita`) failed an execution-risk check during
  the Build 14 session; no editing/building/git operations
  in it without Nate's explicit approval. This gates ALL
  further Sam code work (this feature and the sprayer-hunt
  follow-ups alike), not just this note.
- **Sequencing:** sprayer hunt first (Build 14's registry
  verdict is the next hardware input). This feature rides in
  the first build after that, or alongside it if the handover
  prototype proves trivially safe.
- Nate's companion rule (same Dec 4 feedback): no manual
  config-file swapping to change levels/content in the
  harnesses — for Sam this is already satisfied (levels are
  chosen in the game's own menu); it binds the JK/Jak
  harnesses, not this port.
