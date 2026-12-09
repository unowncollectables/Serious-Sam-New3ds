# SERIOUS SAM — the "frame explosion," identified

**Date:** Dec 7, 2026. **Kind:** FORENSICS only — filed records,
packets and logs re-read; no code changed, no build.
**Brief:** Nate's words for what killed his B36 run: *"the same
exact frame explosion killed the ds again."* The "again" is
load-bearing — he is naming one recurring visible event he has
watched across runs. This report pins that event in engine
terms: what the frame contains, what the log shows at the same
second, where it has appeared, and which mechanism candidates
remain standing with their falsifiers.

**Answer, in one paragraph:** the frame explosion is the
**visible ignition** — the moment the screen's texture content
corrupts catastrophically and suddenly, while the frame loop
is still alive. Its three beats are attested independently by
Nate's eyes (B29), by the only film of it (B31's video), and
by Nate's B36 photograph: **(1)** a coherent frame becomes
garbage in one step — textures garbled, solid, or
wrong-channel ("exploded"); **(2)** frames keep completing
briefly with the garbage still changing; **(3)** the frame
loop dies and the DS locks. The flood tail (Shape A) and the
begin-parks (Shape C / M2) that fill twenty verdicts are the
two *death certificates* that follow the ignition — the
programme has filed certificates for two years and never the
ignition itself, because no instrument reads texture-binding
state at the moment of corruption, and the Witness's captures
of the event are format-scrambled distress reads, not
photographs (§3). In B36 the full sequence is visible in one
run for the first time: menu blowout photographed → flood
tail in the flushed log → terminal begin-park on the live
witness.

---

## 1. The signature in pixels — the two true records

Only two records show the presented screen itself (as opposed
to a capture of a distressed buffer): Nate's B31 video and
Nate's B36 photograph. Everything in this section is from
those two, plus Nate's verbatim words.

### 1.1 B29/B31 — the in-world form

Nate, B29, verbatim: *"i literally watched the moment the
textures exploded and the ds locked up in the cutsecen."*
B31's verdict (§5) reads his 19.8 s video frame by frame: the
first seconds show **a coherent view drifting** (the intro
flyover, camera moving); by ~16 s the screen is **the wedge
explosion** — and the wedge composition **differs between the
16 s and 19 s frames**, i.e. frames were still completing
while the content was already garbage. The verdict's sentence
is the signature's spine: **content death first, frame-loop
death one frame later** — after the explosion, exactly one
more textbook frame cycle completed, and the next frame never
began.

### 1.2 B36 — the menu form (Nate's photograph)

Nate's photo of the B36 run (bottom screen reading IN MENU)
shows the main menu in the exploded state:

- **Menu text is gone.** Every menu item is a solid **white
  bar** — the text quads present, the glyph texture's content
  reading as uniform white.
- **The central emblem is a solid green silhouette** — hugely
  blown out, pure green, its internal detail gone.
- **The background survives** as a dark green radial field —
  darkened and green-shifted, but structurally present.
- **The bottom screen is clean and legible** ("SERIOUS SAM /
  IN MENU", the KB+MOUSE tile) in the same photograph. The
  corruption is confined to the engine's textured content;
  the port's own separately-presented UI is untouched. This
  is a load-bearing discriminator (§5).

The B34 menu frames are the same family's **mild form**:
a real menu, text present and legible in layout, but rendered
green-only (channel census: R and B zero across ~94% of
pixels; B34 verdict §3). B36's photo is that corruption taken
to completion: the font texture no longer resolves as glyphs
at all, and the emblem resolves as a flat green shape. One
family, two severities — and the direction of travel across
builds is toward the worse one.

### 1.3 What the signature is, stated precisely

> A frame whose **texture sampling has broken at scale**:
> textured surfaces present with wrong content — glyphs as
> solid bars, detailed textures as single-channel silhouettes,
> world views as the changing garbage "wedge" — while
> geometry, layout, frame timing and the untextured UI remain
> correct. The break is sudden (one frame coherent, the next
> exploded), the exploded content keeps animating for a few
> frames, and the frame loop dies immediately after.

Every timing instrument in B36 read the exploded menu as
healthy (PHASE2 menu window `hist=8/8/11`, normal frame
times). The corruption lives in texture *content*, where no
counter the programme flies can see it — which is why it was
named by the only sensor that could: Nate's eyes.

## 2. The signature in the log at the same second — B36

B36 is the first run carrying both a flushed engine log and
the live witness through the whole event. The timeline
(session seconds from the packet digest; engine-log line
numbers from `build36.log`):

| When | What the log shows |
|---|---|
| Menu window (~10–25 s; a second menugate window sits at 298–314 s — the photo cannot be timed between them from the packet) | PHASE2 menu readings normal (`hist=8/8/11`). Bottom UI: IN MENU. The explosion is already on screen and **no line in either log remarks on it**. |
| Load, 26.0–171.1 s | Completes: crash pair `load end`, `LOAD state done / game on` (build36.log:3327), 145.1 s. |
| Post-load window | Heartbeats read `paa=12` (WaitForever), `chain=3`, `open=1` to the end (HB2, lines 3542/3546) — the engine sat in the cinematic/session machinery, **not free play**. `live=MOVE` appears zero times in the run. This is the log's own corroboration of Nate's correction: no gameplay was ever presented. |
| ~341–359 s | PHASE2 still healthy on its face: dense frames `hist=30/34/35`, `gpu_proc` 21.9–24.6 ms (line 3548, t=359,068 ms is the last). DEEPCHK first-binds interleave (lines 3522–3525, 3549) — the distress weather. |
| **Ignition window** | **The flushed log's tail is a textbook Shape A flood tail**: RINGFENCE #1–#8 (lines 3554–3573), staged total climbing **663 MB → 735 MB**, ring rewinds ×8, `gxq` 2–3/32, `cmdbuf` ~45 KB, no sync timeouts — one frame's draw/upload stream iterating. One more DEEPCHK at line 3581, *after* rewind #8: `readback == stageddeep` — **the texture data being uploaded is byte-correct even inside the tail**. An M5 mip-defer line (tex=762) sits in the same window. |
| Terminal, session 365.3–500.1 s | Witness Episode 2: frame 12,675's tick completes (`TK_EXIT`), the next FrameBegin never returns, `gxpend` pinned **4/32**, vblanks advancing ~59.8/s, the probe's fresh entry added and never completed (slotidx=2, type=1). The begin-park death certificate, filed by the B36 verdict §1. |

So at the second Nate names, the log shows: **healthy
counters → flood-tail staging storm → begin-park**, with
texture data verified good throughout. The succession
flood-tail → begin-park within one ending is itself new:
`flood-m2-reread.md` §2.1 recorded that no filed flood tail
had ever transitioned into a begin; B36's two instruments
together catch the transition (the flushed log ends
mid-flood, as in B29; the unbuffered witness narrates what
came next).

## 3. What the B36 packet's saved frames actually are

Frames 6/7/8 (16:26:47/52/57) and pinned-park.png were
captured **during Episode 2's park** (park began 16:26:40) —
they are not, and cannot be, pictures of the explosion Nate
photographed. Their census, measured for this report:

- Washed pink/cream field, mean RGB **(238, 220, 213)**;
  every dominant colour has **R pinned at 255**; ~2.6% of
  pixels pure black in a dotted pattern.
- Dark dashed horizontal banding with a ~37-row period at
  half-res; a faint central ghost motif — content present
  but read through a scramble.
- Frames 6 and 7 **differ in ~55% of pixels** — the captured
  content was still changing during the park's first ~10 s;
  frame 8 and pinned-park are **byte-identical** — frozen
  thereafter.

Reading: the capture path (whose pre-drain and transfer run
against a wedged queue — the hazard
`display-transfer-comparison.md` flagged) read a distressed
framebuffer through a format/stride mismatch while the
display pipeline was already dead, catching the buffer's
contents mid-scramble and then frozen. **These frames are
evidence about the capture path under distress, not about
the presented screen** — the B36 verdict §5's caution
("distressed-buffer artefact") was right, and this report
adds what the artefact is. The presented screen during the
park was in all likelihood the last presented frame — the
exploded one — held by the display, which is what Nate saw
when the run died.

## 4. Appearances across builds

| Build | Form observed | Death certificate that followed |
|---|---|---|
| B23–B25 | Flood tails in log; B25's verdict reads the era's photo as "the flood's frozen frame" | Shape A tail (one frame drawn forever) |
| B27 | Flood at the spawn view after the skipped chain ended | Shape A tail |
| B29 | **Nate's verbatim "textures exploded"**, ignition mid-cinematic, un-skipped; tail: engstall 30→218 ms, RINGFENCE ×8, staged 475→550 MB | Shape A tail (file ends mid-flood) |
| B31 | **Video**: coherent flyover → wedge explosion, composition changing across frames → one more frame cycle | SWAP_RET park (Shape C seat) |
| B34 | Menu frames: real menu, text present, green-only colour (mild form) | PARLOAD crash in load (a different death; the menu corruption was already on screen) |
| B35 | No saved frames in packet; menu park ~27 frames in | M2 begin-park, `lsub=disp` (Shape C) |
| B36 | **Photo: menu blowout** (text → white bars, emblem → green silhouette, bottom UI clean); no gameplay presented (HB2 `paa=12`/`chain=3`) | Flood tail in flushed log, then FRAME_BEGIN park, `gxpend` 4/32 (Shapes A → C in one ending) |

The constant across every row: **the visible texture
break comes first; the loop's death — by whichever
certificate — comes after.** The variable is only which
certificate a given build's instruments were able to file.

## 5. What the explosion is not

- **Not the flood tail itself.** The tail is a log shape
  (draws staging inside one un-completed frame). The
  explosion is a screen shape, and in B36 it was on screen
  in the menu ~340 s before the tail existed. The tail is
  one of the explosion's two known sequels, not its synonym.
- **Not M2.** M2 is a begin-park bookkeeping shape; it
  explains a death certificate (B35's, and B36 Episode 2's
  seat), and `flood-m2-reread.md` already excludes it from
  the flood's tail. Neither says anything about why the
  *content* broke, which is the explosion's whole substance.
- **Not a capture/screenshot artefact.** Nate's photograph
  is of the physical screen; the bottom screen in the same
  photo is clean, which also acquits the shared present path
  as the corruption's home — a present-path format fault
  would garble both screens' output uniformly, and the
  bottom UI's own transfers stayed crisp.
- **Not bad texture data.** DEEPCHK's hardware record is
  107/107 clean across B24–B29 and 12/12 in B36 — including
  one readback inside B36's own tail. What is staged is
  byte-correct. The corruption is downstream of the data:
  in which texture is fetched, how it is sampled, or what
  state the fetch reads — the standing class-42 signature
  ("wrong-texture fetch"), now with a face.

## 6. Mechanism candidates, ranked, with falsifiers

**C1 — Texture binding/sampling state corruption at scale
(the class-42 seat).** A first-bind burst (the distress
weather: first-bind storm + engstall climb + RINGFENCE
exhaust, which precedes every ignition on file) leaves the
backend's binding/sampler state wrong — textures fetched
from wrong storage, wrong format interpretation, or wrong
sampler parameters — so every textured surface samples
garbage while geometry and data stay correct. Fits: the
menu blowout (few textures, all wrong in content-specific
ways), the wedge (world textures wrong at scale), data
readbacks clean, timing instruments blind, bottom UI
(separate path) clean. **Falsifier:** SAMPLERCHK's settled-
queue readback, collected in a run whose screen explodes,
showing bound-texture identity, format and sampler state all
correct at the moment of corruption — that kills C1 and
promotes C2. (SAMPLERCHK has been built since B35 and has
never yet collected a settled readback — B36 armed it and
got NOREAD by design on a distressed queue. Its first true
reading is the single most valuable missing measurement in
the programme.)

**C2 — In-place corruption of already-bound texture memory
(a runaway write into texture storage).** A stray writer
(the model path is under separate investigation) stomps
bound textures in place; sampling state stays correct, the
bytes change. Fits the suddenness and the content-specific
damage. Weaker fit: B31's wedge kept *changing* composition
across completed frames — stomped-static bytes would
present as static garbage, whereas per-frame resampling of
wrong state re-rolls the garbage each frame. Not excluded:
a continuing writer also changes the picture.
**Falsifier:** a pre/post readback census of bound textures
across an explosion (SAMPLERCHK's deep leg) showing bytes
unchanged while the screen is exploded — kills C2 and
convicts C1. C1 and C2 are split by exactly this one
measurement, read two ways.

**C3 — The un-completed frame's draw stream as the visual
(Shape A seen from the screen).** In-world, the flood
tail's iterating draws/uploads would overdraw the screen
into garbage — a candidate for the wedge's *final seconds*
only. It cannot explain the B36 menu blowout (no tail in
the menu window; frames completing at normal times), so it
is at most a sequel's appearance, not the ignition.
**Falsifier:** already half-filed — an exploded screen with
frames completing normally (B36's menu) excludes C3 as the
general mechanism; it survives only as a description of
what a tail looks like from the couch.

**C4 — Present-path / display-transfer corruption.**
Ranked last and largely acquitted by §5's bottom-screen
discriminator and by the content-specific (not uniform)
shape of the damage. **Falsifier of the acquittal:** an
explosion in which the bottom UI corrupts in the same
moment, or a known-good-path capture at explosion time
showing a clean frame the screen didn't show.

## 7. The settling measurement

One run — any run that explodes — carrying **SAMPLERCHK
armed early enough to take its settled readback in the menu
before the start**, plus one Witness capture requested at
the first exploded frame, splits C1 from C2 and gives the
ignition its first instrumented reading. Until that run, the
honest filing is:

> **The frame explosion is a texture-sampling break that
> presents suddenly, animates briefly, and is followed
> within frames by the frame loop's death — by flood tail,
> by begin-park, or (B36) by both in succession. Its data
> is clean, its timing is clean, its seat is downstream of
> both: in the fetch. Class 42 has had the right name all
> along; it has never had its reading.**

## 8. Sources

- `ghostpacket-SAM-36-20261207-162035.zip` (summary, digest,
  frames 6/7/8 + pinned-park — censused §3), `build36.log`
  (lines 3327, 3522–3586), `build36-witness.log` (W31PARK /
  SHOTSTAT / W31XF lines), Nate's B36 photograph
  (`A7AF34A6-…-photo-….jpg`).
- `hardware-verdict-build36.md` (incl. the correction
  header: Nate's verdict, `live=MOVE` zero times),
  `hardware-verdict-build31.md` §§2–5 (the video; content
  death first), `hardware-verdict-build29.md` §§1–2 (the
  verbatim quote; the tail's numbers),
  `hardware-verdict-build34.md` §3 (the mild form, channel
  census), `hardware-verdict-build35.md` §7.1 (M2).
- `flood-m2-reread.md` (the three shapes; the succession
  that had never been observed — B36 §2 above is its first
  instance), `fence-distress-research.md` (the weather),
  `display-transfer-comparison.md` (the capture path's
  pre-drain hazard), `colour-mechanism-research.md` (the
  green channel's shape).
