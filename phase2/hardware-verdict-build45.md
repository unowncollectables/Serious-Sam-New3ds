# SERIOUS SAM — Build 45 HARDWARE VERDICT: FIRST FULL LEVEL COMPLETED ON HARDWARE

**Run:** Dec 8, 2026, evening (Nate). Build 45 (corrected build — Claude's
complete commit, checksum-verified tree, draw validation strings-proven in
the binary). Packet: `build45.log` (6,081 lines), `build45-witness.log`
(13,807), `boot-8cd91e86.log` (845), in `~/workspace/user/files/`.
**Video:** Nate's gameplay video —
`~/workspace/user/media_library/video/cc/cc7ece8afdc5e187de6786c2380f903fb9e5425a908dca9cd93f85ff716127c1.mp4`
(causeway fight, kill + 100-point popup + Sam one-liner, clean bottom
screen on SERIOUS SAM / IN GAME).

## THE MILESTONE, STATED PLAINLY

**Nate played and beat level 1 (Hatshepsut) on hardware.** First full
level completed on hardware in the programme. B43's ceiling was 3,321
engine frames and a freeze ~10 s after the intro skip; B45 ran 21,600
windowed gameplay frames (24,654 session engine frames, 2,756,553 draws),
completed the level, triggered the level transition, and reached 78.6% of
the second level's load before Nate killed it at ~20 minutes. Nate's
words: "its actually a game" — "i didnt expect to even be this far lol".

Zero W44CENSUS, zero MEMFAIL, zero FIRSTBEGIN, zero HEAL, zero FONTHEAL
in the entire run. VTXWIN receipt present (B44's reservation, carried).
The freeze class that ended B43 did not recur across 18⅔ minutes of play.

## 1. THE LEVEL-1 RUN, PRICED

Session wall (Witness clock): 2,904,240 ms ≈ **48 min 24 s** boot→kill.
Engine clock anchors: archives 4,517 ms · gfx-init 23,806 · menu 31,395 ·
L1 load-begin complete 64,124 · L1 state-done 202,855 · L2 load-begin
1,320,389.

**Level-1 load: 138,731 ms (2 min 19 s)** load-begin→state-done. Nate's
watch said ~3 min NEW GAME→playing — consistent (the difference is the
32.7 s session-setup stage before load-begin). Stage table:

| stage | dt (ms) | notes |
|---|---|---|
| preload-textures | 13,345 | |
| preload-brushes | 29,031 | 553 opens, 39,618,636 slurp B, inflate 11,730 (decode 1,785 / refill 14,977); uploads 439 tex / 1,377 levels / 12,089,792 texels in 4,898 ms |
| brushes-done | 90 | |
| state-preload | 18,746 | |
| entities-created | 5,120 | |
| state-done | 72,397 | cumulative uploads 905 tex / 2,789 levels / 18,617,152 texels, 6,364 ms |

**Gameplay duration: 1,117,534 ms = 18 min 37.6 s** (state-done → L2
load-begin), ending in level completion and the transition.

### The FPS story in numbers (B28 PHASE windows, 300 frames each)

72 gameplay windows = 21,600 frames over 1,175.9 s windowed wall →
**18.4 fps average**. One outlier window (79.8 s, of which 73.8 s
untraced — the unskipped intro / first-area stretch) drags the mean;
excluding it: 21,300 frames / 1,096.1 s = **19.4 fps, mean 51.5 ms**.

Window-mean frame-time distribution:

| | ms | ≈ fps |
|---|---|---|
| min (opening area) | 10 | 100 |
| p10 | 12 | 83 |
| **median** | **49** | **20** |
| p90 | 94 | 11 |
| max (outlier window) | 265 | 4 |

The shape behind Nate's "fps is wack": it is not uniformly slow, it is
wildly variable — sustained 11–15 ms windows (65–90 fps) in light areas,
28–31 ms in mid areas, and 40–117 ms windows in combat / big vistas.
Frame-time components (share of windowed wall): scene 347.8 s (29.6%),
walk 302.3 s (25.7%), untraced 251.7 s (21.4%), view 137.8 s (11.7%),
tick 123.8 s (10.5%), swap 12.5 s (1.1%), shadow ≈ 0. Render-side work
(scene + walk + view) is ≈ 67% of frame time. Draw volume swings just
as hard: ~16 draws/frame in light stretches (HB frames 9600→9900) vs
~477 draws/frame in the heaviest (frames 11100→11400: +142,926 draws,
cmdbuf peak 104,176/262,144).

### BADPOS — the draw validation's first hardware catch

19 printed lines, throttled: #1–#16 on consecutive frames 16,578–16,593,
then #256 (frame 17,054), #512 (17,227), #768 (18,398) → **≥768 catches**,
every one the identical signature:

`vtx=64 range=64 idx=96 tex=721 dims=512x64`

One draw, one texture (721, 512×64), asking for vertex position 96
against a range of 64 — caught and dropped every time it was submitted,
across at least 1,820 frames of the level. **BADIDX 0, HEAVY 0.** This is
the validation doing exactly its job on a real bad draw that every prior
build would have submitted blind.

## 2. THE LEVEL-2 LOAD ANATOMY

Completed stages: preload-textures dt=9,825 ms (stream counters
cumulative: 1,671 opens, 137,374,667 slurp B, inflate 41,204 ms); the
PARLOAD texture window ran 39 items in 2,901 ms, 0 failed, readahead
39/39 hits. Then:

**preload-brushes NEVER COMPLETED.** Nate killed the load at ~20 minutes
(his watch; he had watched it reach 78% and judged it still moving). The
Witness load bracket at the kill: kind=1, desc=`loading_brushes`,
**255 of 256 items done, byte-weighted progress 786/1000 = 78.6%** —
matching the 78% Nate read off the bottom bar.

Priced against level 1:

- L1's whole brush stage: **29,031 ms** (553 opens ≈ 52 ms/open).
- L2: 255 items counted done over ≥20 minutes → **≥4.7 s per item
  average, ~90× L1's per-item cost** — and the stage still never exited.
- The cost is not uniform slowness, it is extreme skew. The stall trace's
  tracked-operation maxima: **51,710 ms** for the lead slot vs 143 / 55 /
  173 / 2 / 0 / 306 ms for every sibling (Witness tkmax=51,700 agrees).
  One tracked item's single operation ate **51.7 s**; the tail of rare
  giant items is the sink, not the median item.

End state: engine frames frozen at **24,654** — only +54 frames across
the entire L2 load (an early load window ran 300 frames at 203 ms mean,
≈5 fps load screen, then frames stopped completing). Watchdog episodes
during the load opened and closed repeatedly (frames resumed at 24,643,
24,644) before the final freeze. At the tail: draws creeping +1 per
stall print (2,756,536 → 2,756,550) while engframes never move — the
sampler / load-bar path still alive inside a frame that never ends;
gxq=2/32, inframe=1, live=STILL. Final FRAME_BEGIN dwell on the Witness:
1,607,753 ms (the log's upper bound on the stuck frame's span, counted
from the load frame's begin; Nate's ~20 min at the console is the human
number). No error line ends the log — the last word is the stall trace.
Killing it was the right call; nothing in the trace suggests the stage
was about to exit.

## 3. CONTROLS — NATE'S HARDWARE VERDICT (the log cannot show these)

1. **Controls inverted.** Nate's verdict from play. The log carries no
   input trace; this stands on his hands alone, which outrank the log.
2. **C-stick nub sensitivity needs raising ~×2** — Nate's words: "needs
   to be upped for the nub by like x2". He played the whole level
   working the nub (visible in the video), so this is a calibrated ask,
   not a guess.

**Likely seat (NOTE for Claude's next pass — not a fix, nothing
changed):** both items live in the CTR input path — the shim where the
circle-pad / C-stick (nub) axes are signed and scaled into the engine's
look/move axes. The inversion is that shim's axis sign convention; the
sensitivity is the nub's scale factor in the same place. One address,
two adjustments.

## 4. WHAT THIS RUN SETTLES AND WHAT IT NAMES NEXT

Settled: the park is dead (B43), the post-intro freeze is dead (B45 —
full level, no census fire, no stall in play), the world renders
textured and combative on hardware, B44's heap rebalance + VTXWIN hold
under a full level (zero MEMFAIL), and Claude's draw validation catches
real bad draws (≥768) instead of exploding.

Named next, in the order Nate hit them:
1. **Controls inverted** (§3.1).
2. **C-stick nub sensitivity ×2** (§3.2).
3. **FPS variance** — median 49 ms / p90 94 ms windows; scene+walk ≈ 55%
   of frame time (§1).
4. **Level-2 brush load cost** — ~90× L1's per-item price with a 51.7 s
   single-item outlier; the stage never exits (§2).

B44 was never run on hardware — superseded untested by the corrected
B45, which carried all of it.
