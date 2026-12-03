# Stream 5 — Plan Stress-Test: Serious Sam Classic → New 3DS

**Date:** Dec 3, 2026 · **Subject:** `~/workspace/serious-sam-full-plan.md`, tested against
`~/workspace/serious-sam-audit.md` and — primarily — against sources re-checked
independently for this stream.

**Method / sources pulled locally** (all in
`~/workspace/research_notes/serious-sam-deep/downloads/`, cloned for this and
sibling streams; HEADs verified during this stream):

- `Croteam-official_Serious-Engine` @ `b408e88` — full working tree incl. the real
  `SE1_10.gro` (83 MB) and `Sources/` (single-tree, TSE/MP-flavoured drop).
- `tx00100xt_SeriousSamClassic` @ `80b9893` — full tree: `SamTFE/` + `SamTSE/`
  duplicated source trees, CMake, `amp11lib/`, VFS code — read directly.
- `fgsfdsfgs_Serious-Engine` @ `13c4a1a` — single tree, `Sources/CMakeLists.txt`
  `-DTFE` option, `Sources/build-switch.sh`, `NX/ssam_tfe.jpg` + `ssam_tse.jpg`.
- `ptitSeb_Serious-Engine` @ `e6d0536` — Pandora line; `Sources/Engine/Base/Timer.cpp`.
- Also present in downloads (sibling streams): `citro3d`, `libctru`, `ioQuake3DS`,
  two Android lines — used only for spot hardware facts.

Code citations below are `repo:path:line-ish` against those clones. Web evidence is
URL-cited. Verdicts: **CONFIRMED** (plan survives as written) / **WEAKENED** (direction
right, evidence or mechanism wrong — correction needed) / **BROKEN** (as stated, it
does not survive contact with the source).

---

## 1. THE LOCKED-30 GATE (§0.3)

**Plan's assumption:** "The Xbox version and the Pandora port both lived at lower,
variable rates… Nate's reference experience of this game is a ~30 fps console game."
PASS = locked 30 mono; 60 is an aspiration for low-count scenes.

**Verdict: WEAKENED** — the gate itself is a legitimate Nate decision (and Q3 already
puts it to him), but its stated evidence base is folklore-grade, and one leg of it is
probably wrong.

**Evidence:**

- **Xbox (2002): no measured frame rate exists in any primary-ish source found.**
  Contemporary reviews contradict a "~30 fps console game" framing in both
  directions: GameSpot's review says "you'll see the frame rate take a hit when the
  action really heats up" (i.e. it was high enough to *take a hit from*), its hands-on
  said hordes had "little to no effect on the frame rate," Video Game Critic called
  the frame rate "smooth," and Game Chronicles noted the Xbox build has **no
  v-sync** (visible tearing/shimmer) — the signature of an *unlocked* renderer
  targeting the display rate and tearing rather than locking to 30.
  (gamespot.com reviews 1900-2897652 / 1100-2894787; gamechronicles.com/reviews/xbox/serious/body.htm)
  The honest statement is: Xbox = unlocked, variable, tearing, drops in hordes —
  **not** evidence for "30 is what Sam felt like."
- **Pandora: no frame-rate number has ever been published by the porter.** The
  package pages say only "runs ok on Gigahertz model… playable on Rebirth (even on
  CC)" and, for TSE, "FrameRate are globally a bit lower, but still playable"
  (repo.openpandora.org `serioussam1_ptitseb` / `serioussam2_ptitseb`). The one
  hard performance datum from the Pandora effort cuts the other way for comfort:
  ptitSeb's release thread credits notaz's NEON work with "**up to 40% speedup**"
  (pyra-handheld.com thread 77225, Build 05 notes) — i.e. the pre-NEON build was
  slow enough that a 40% uplift was headline news, on a 1 GHz Cortex-A8. That
  supports "30 is at risk," not "30 is the proven console experience."
- **PC original:** the engine's render cap is ~500 fps and its *logic* runs at
  20 ticks/s (see §4 below) — "the PC original targets 60" (§0.3) is also not a
  documented target; it's an inference from the recommended spec.

**Correction the plan needs:** keep the locked-30 gate (it's defensible on
*hardware-realism* grounds and on the "even pacing beats peak rate" argument, which
is the plan's strongest paragraph), but strike the claim that Nate's reference
experience is "~30 fps." Replace with the true statement: every console/handheld
version was *unlocked and variable with drops in hordes*; locked 30 would already
be *more consistent* than any version Nate has played. Also add the risk the plan
under-weights: the Pandora NEON datum means locked-30-through-Dunes is a genuine
question, not a formality — the STOP-AND-DECIDE band is the most likely Phase 0
outcome and the exit report should be written expecting it.

---

## 2. SHADOWS DOWNGRADE LADDER (§2.2)

**Plan's assumption:** "SE1 does real-time shadow rendering for characters/objects;
there is no clean PICA200 equivalent at this scale." Ladder: (a) shadows OFF —
"the engine's own lowest setting," (b) "cheap projected/blob shadows for actors,"
(c) evaluate the engine's shadow path reduced. "Full shadow parity is out of scope
for the whole port."

**Verdict: WEAKENED — mechanism mis-described in a way that makes the port look
harder than it is; the ladder survives, but reordered and renamed.** "Blob shadows"
were **not invented by the plan** — they are the engine's own quality-1 mode, which
the plan apparently didn't know existed. And the plan conflates two completely
different shadow systems:

**Evidence (tx clone, `SamTFE/Sources/`):**

- **System A — brush/world shadows are lightmap-style shadowmaps, not GPU shadow
  mapping.** `Engine/Graphics/ShadowMap.h/.cpp`: a `CShadowMap` per scene polygon —
  CPU-computed layers (`Engine/Light/LayerMaker.cpp`, `LayerMixer.cpp`) mixed into a
  cached texture and uploaded as a texture layer over the polygon. There is a cache
  with a size knob: `shd_fCacheSize = 8.0f` MB by default, clamped up to 128 MB
  (`Engine/Graphics/GfxLibrary.cpp:154,1740`), plus `shd_iStaticSize`,
  `shd_iDynamicSize`, flat-shadow optimisation (`shd_bAllowFlats`, `ReduceShadows()`).
  This system is **exactly the multitexture work PICA200 combiners do natively** —
  its cost on 3DS is CPU cache time + RAM + texture upload, *not* a missing GPU
  feature. The audit/plan claim "no clean PICA200 equivalent" is wrong for the
  system that produces most of the game's shadowing (architecture, statues,
  interiors).
- **System B — model shadows are planar projections, not shadow maps at all.**
  `Engine/Rendering/RenderModels.cpp:362–435`: `mdl_iShadowQuality` ∈ 0–3.
  **Quality 1 calls `CModelObject::AddSimpleShadow()`** (`Engine/Models/RenderModel.cpp:675`,
  `RenderModel_View.cpp:3355`): it projects the model's bounding box onto the floor
  plane and emits **one textured quad** — that is, definitionally, a blob shadow,
  shipped by Croteam in 2001. Quality 2 renders one projected *silhouette* of the
  model onto the floor plane from a virtual directional light
  (`RenderShadow_View`, `RenderModel_View.cpp:3097`); quality 3 repeats that per
  shadow-casting light. All of it is ordinary alpha-blended geometry submitted
  through the same vertex arrays as everything else — **a citro3d backend can
  implement qualities 1–3 as-is**; nothing here needs a depth texture or a
  render target.
- **Shadows-to-off is real:** low-end `Scripts/GLSettings/*.ini` presets (e.g. the
  3Dfx/ low-card profiles) set `mdl_iShadowQuality = 0`, and quality is a runtime
  shell variable — the plan's claim that "every step is a setting the original
  offers" is CONFIRMED for System B.

**Correction the plan needs:** rewrite the §2.2 shadows row as two rows.
(1) *Brush shadowmaps*: implement as multitexture; the real decisions are the
`shd_fCacheSize` budget and upload churn — move this from "downgrade path" to
"implement, budget the cache" (and add the cache to §6.2 — see §7 below).
(2) *Model shadows*: ladder is engine-native — quality 1 (simple/blob quad) →
quality 2 (single silhouette) → quality 3 (per-light); start at 1, expect 2 to be
affordable; delete "full shadow parity is out of scope for the whole port" —
parity here is plausibly *in* scope, and claiming otherwise pre-concedes a
fidelity item Nate may not have to give up.

---

## 3. PORTAL / MIRROR RARITY (§2.2, §6.1)

**Plan's assumption:** "True portal/mirror surfaces exist in the engine; PICA
render-to-texture exists but 6 MB VRAM makes live mirrors expensive; they are rare
in TFE/TSE." Phase 0: render as opaque/frozen or skip; converter counts occurrences
per level.

**Verdict: WEAKENED** — "rare" remains unproven in both directions (no level-by-level
census exists in any source found — the plan's converter-counting idea is the right
way to settle it and should stay), but the **cost mechanism stated in the plan is
wrong**, and the plan misses that mirrors are a *marketed TSE feature*, not an
edge case.

**Evidence:**

- **Mirrors are not render-to-texture in SE1.** `Engine/Rendering/Render.cpp:741–790`:
  the renderer collects `CMirror` surfaces (`re_amiMirrors`) and re-renders the
  scene through a reflected projection into a **sub-rectangle `CDrawPort` of the
  same framebuffer** (`dpMirror`), with mirror-plane clipping (`RendClip.cpp:345`).
  No texture, no VRAM allocation. On PICA the equivalent is a scissored/viewport
  re-render with a reflected view matrix — the cost is *re-submitted geometry for
  the mirror's screen area*, not VRAM. The plan's stated reason for degrading them
  ("6 MB VRAM makes live mirrors expensive") does not apply; the real cost driver
  is the same CPU submission budget as stereo, and should be measured the same way.
- **Mirrors are visible TSE content:** TSE reviews note "temples with mirror like
  floors" as a feature of the new locations (ggapp.io/grouvee review corpus), and
  the community patch project SamClassicPatch lists mirror-specific fixes
  ("no reflection of flames in a mirror," SuperProject 1.8 notes) — i.e. mirrors
  exist in shipped levels, are noticed by players, and are buggy enough to attract
  patches. No source gives a per-level count for TFE or TSE; TSE's reflective
  floors are the known concentration. TFE appears much sparser (no TFE mirror
  references found at all).
- **Terminology trap the plan walks into:** SE1 also has *warp* portals
  (`pr_bWarp`, `RendClip.cpp:345`) and portal polygons are part of ordinary brush
  rendering/visibility. The §2.2 row should specify it means *mirror/warp surfaces
  only* — a backend implementer reading "portals: degrade" could mis-scope it to
  the world's portal structure, which is not degradable.

**Correction the plan needs:** change the rationale from VRAM to CPU
re-submission; keep the converter census (it's the only way "rare" becomes a
number); flag TSE reflective-floor areas as a named Build-2-style measurement
scene for Phase 3 rather than assuming rarity; disambiguate "portal" in §2.2.

---

## 4. HORDE CPU BUDGET (§2.4, §6.3)

**Plan's assumption:** sim allocation ≤10 ms/**frame** at 30 fps; FAIL if
"simulation+animation alone exceeds ~20 ms/frame at real peak count"; the Dunes
spike (null/minimal renderer + scripted run) "measures sim, not pixels," including
an animation-ms line.

**Verdict: WEAKENED, with one part BROKEN.** The budget arithmetic conflates
per-tick and per-frame cost, and the spike as designed **cannot measure animation**
— the number its PASS band is written against.

**Evidence:**

- **The engine ticks at 20 Hz, decoupled from rendering.**
  `Sources/Engine/Base/Timer.cpp` (ptitSeb clone, same in tx):
  `const TIME CTimer::TickQuantum = TIME(1/20.0); // 20 ticks per second`.
  Independent analysis of the same code (staniks' Serious Engine networking
  analysis, github.com/staniks) confirms: logic 20 tps, rendering decoupled and
  internally capped ~500 fps, with **linear interpolation between ticks** for
  movement/animation. Consequences the plan misses:
  - Sim cost is incurred **per tick (every 50 ms)**, not per rendered frame. At a
    30 fps render rate, ticks land on roughly 2 of every 3 frames. A "≤10 ms/frame
    sim" line is the wrong unit: the meaningful figures are **ms per tick** and
    **ticks × ms per second of wall time**. A 10 ms tick = 200 ms of CPU per
    second (20% of one core); the >20 ms kill line = 400 ms/s (40%) — the kill
    line is actually *more* defensible than the plan's framing suggests, but for
    reasons the plan never states.
  - **Pacing:** tick frames will spike. A frame containing a 15 ms tick + full
    render submission can blow the §0.3 "≥99% of frames ≤33.3 ms" test even when
    averages look fine. The gate's histogram (§2.3) will show a bimodal
    distribution; the plan should predict and name this, or Phase 0 will
    "discover" it and misattribute it to the renderer.
- **Animation is render-side, so the null-renderer spike can't see it.** Model
  animation/skinning is evaluated in the render path
  (`Engine/Models/RenderModel_View.cpp` — `RenderShadow_View`, `AddSimpleShadow_View`
  and the model render all live there; SKA/model rendering is driven per-frame by
  the renderer, including tick interpolation). With the GFX backend nulled, Build 1
  measures *tick simulation only* — entity logic, collision, projectiles. The
  §2.4 PASS band ("sim+anim+collision sustained ≤10 ms") and §6.3's separate
  "Animation ≤3 ms" line are therefore **not measured by the spike designed to
  measure them**. Anim cost will first appear in Build 2 — in Hatshepsut, at
  level-1 entity counts, i.e. exactly where it *under*-represents Dunes.
  **That part is BROKEN as a measurement design.**
- **Peak-count folklore check:** Croteam's own design goal for the engine was
  "rendering up to a hundred enemies on screen at a time" on low-end Pentiums
  (engine history summaries, en.gamegpu.com / Serious Sam wiki). "Dozens, peaking
  around a hundred" survives as the right order of magnitude; the plan's
  count-from-data item (1.1) remains necessary and correct.
- **The scripted-run method is sound** — SE1's demo system is deterministic
  tick-recorded playback (`.dem` files record per-tick game stream blocks;
  staniks analysis), so a recorded Dunes demo *is* a reproducible stress harness.
  One caveat the plan doesn't list: record the demo **on the 3DS build itself** —
  cross-platform float differences can desync a PC-recorded demo (see New Risks).

**Correction the plan needs:** restate §6.3 in per-tick terms (sim ≤ *X* ms/tick
at 20 tps, with the per-second CPU share shown); split Build 1's bands into
*tick-sim* (null renderer, valid) and *anim/render-coupled* (measured in Build 2
and again in a Dunes-with-renderer run before Phase 0 exit — i.e. add the
"spikes combined" check that R5 currently defers to Phase 1); and add the
tick-spike pacing pattern to §0.3's expectations.

---

## 5. MUSIC TRANSCODE PLAN (§3.4, §6.1)

**Plan's assumption:** "TFE's music is MP3-via-amp11lib originally; TSE's is OGG."
Runtime MP3 decode is "a real but avoidable CPU tax" and is designed out via
build-time transcode; the community lines "carry a GPL reimplementation" of
amp11lib (§1.3).

**Verdict: BROKEN in its premise for the data source most users will actually
have; the transcode survives only as an option, not as a designed-in necessity.**
Three separate corrections:

**Evidence:**

- **TFE music format depends on the edition.** CD/retail TFE: MP3 (128 kbps
  44.1 kHz — HydrogenAudio's file-level inspection of `1_00_music.gro`;
  hydrogenaudio.org topic 7550). **Steam TFE: OGG.** ptitSeb, in the Pandora
  release thread (primary — the porter himself): "It seems CD versions of TFE
  have the music in MP3 format, where the Steam version use OGG. Here is a build
  with MP3 Decoder enabled" (pyra-handheld.com thread 77225). TSE is OGG in all
  versions (files carry `Xiphophorus libVorbis I 20010813` encoder tags;
  Wikipedia's TSE article lists Ogg Vorbis audio as a TSE feature).
  → For the dominant BYO sources (Steam/GOG digital copies — the ones the README
  instructions in every port point at), **both games are already OGG**, and the
  converter's MP3 path serves only CD owners. §3.4's flat "TFE's music is MP3"
  is wrong for the majority case.
- **Runtime Vorbis decode on ARM11 is cheap, measured.** Xiph's own Tremor data
  (lists.xiph.org, Vorbis/Tremor lists — primary): integer Tremor needs
  ~40–50 MHz of an ARM7TDMI for stereo decode. Scaled to an 804 MHz ARM11 that is
  roughly **5–7% of one core** — inside the plan's own ≤1 ms/frame audio line at
  30 fps (≈3% of frame) even before using the floating-point libvorbis on the
  VFP, a second core, or the DSP. 3DS homebrew practice agrees: ctrmus plays
  Vorbis/MP3/FLAC/Opus on-device (GameBrew, ctrmus — via libvorbisidec/Tremor and
  mpg123 from devkitPro portlibs), and the 2026 OpenDSP firmware decodes
  Vorbis/Opus/MP3 **on the Teak DSP itself** (GBAtemp release thread). "Runtime
  decode is a tax to design out" is not supported by any measurement found;
  nobody in the 3DS scene transcodes music to avoid Vorbis.
- **amp11lib is not a community reimplementation, and not GPL.** See §10.

**Correction the plan needs:** §3.4/§6.1 — make runtime OGG (Tremor, BSD-licensed)
the primary music path for both games; keep PC-side transcode only as the
CD-TFE-MP3 fallback (or decode MP3 at runtime via the in-tree amp11lib — legally
available, see §10 — accepting its CPU cost only for CD owners). This *shrinks*
the converter (one of §6.1's three jobs gets much smaller) and removes a
user-facing conversion step for most users.

---

## 6. TSE-AS-DATA-PACK (§5.1) — the one-binary idea

**Plan's assumption:** "The shipped application is built with both games' support
compiled in from the start… the 3DS build instead compiles the shared engine once
and selects the game by **which data is present** — one binary, one CIA."
Premise: upstream's `-DTFE=TRUE` is merely "a *build* variant."

**Verdict: BROKEN as stated.** Every upstream line and every shipped port produces
**two executables**; the games' *code* (not just data) differs; no port anywhere
does runtime game detection. The salvage is real but must be priced: the
divergence is small, so a merged build is conceivable — as its own engineering
item with a kill criterion, not as a `[judgement]` aside in §5.1.

**Evidence (all from the clones):**

- **tx00100xt (the plan's chosen baseline):** the top-level `CMakeLists.txt` does
  `add_subdirectory(SamTFE/Sources)` **and** `add_subdirectory(SamTSE/Sources)` —
  two near-duplicate source trees. Each tree's CMake sets `INTERNAL_NAME`
  (`serioussam` vs `serioussamse`), adds `-DFIRST_ENCOUNTER=1` for TFE, and builds
  its **own** `SeriousSam` executable plus its own `EntitiesMP` and `GameMP`
  **shared libraries** and its own `amp11lib` (CMakeLists targets:
  `add_library(${ENTITIESMPLIB} SHARED…)`, `add_library(${GAMEMPLIB} SHARED…)`,
  `add_executable(SeriousSam${MP}…)`, `add_library(amp11lib${MP} SHARED…)`).
  Installs land in different directories (`/usr/share/serioussam/` vs
  `/usr/share/serioussamse/`; user dirs `~/.local/share/Serious-Engine/serioussam{,se}`).
- **The trees genuinely differ in code**, not just branding — `diff -rq` of
  `SamTFE/Sources` vs `SamTSE/Sources` shows differences in `EntitiesMP/Player.es`
  (TSE adds HUD symbols), `EntitiesMP/MusicHolder.es` (TSE carries extra
  level-fix logic incl. light/texture fix functions), `Entities/Common/HUD.cpp`,
  `GameMP/Game.cpp`, `GameMP/Console.cpp`, `GameMP/CompModels.cpp`,
  `GameMP/LoadingHook.cpp`, `GameMP/Map.cpp`, `GameMP/Computer.cpp`, and two
  Engine files (`BrushArchive.cpp`, `Graphics.cpp`). `FIRST_ENCOUNTER` has ~30
  uses across GameMP/SeriousSam/Engine-adjacent files in the TFE tree.
  Entity *file lists* are identical (150 files each) and `PlayerWeapons.es` is
  byte-identical — TSE's extra weapons are already in the shared entity set —
  which is why a merge is *plausible*; but Player/Game/HUD behaviour is
  compile-time-forked today.
- **fgsfdsfgs (the devkitPro precedent the plan cites):** single tree, but the
  same shape — `option(TFE "Compile a The First Encounter version")` in
  `Sources/CMakeLists.txt` (lines 244+) gates compile-time code, and the Switch
  release ships **two separate builds** (`NX/ssam_tfe.jpg`, `NX/ssam_tse.jpg`;
  GameBrew likewise lists the TFE and TSE builds separately).
- **Retail/distribution reality:** Steam sells TFE and TSE as **two separate apps**
  (41050 / 41060) with separate installs; Gentoo packages `serioussam-tfe` and
  `serioussam-tse` separately; Pandora ships **two separate PND packages**; the
  Nov 2026 PS4 port ships "**one package each**" (Brewology release notes).
  Zero counter-examples of a unified runtime binary were found.

**Correction the plan needs:** §5.1 must choose, explicitly, one of:
(a) **Two builds, one repo** (upstream's shape): Phase 3 = build the TSE variant
from the same tree + full validation. Still far cheaper than a second port —
but it is a second CIA/executable, a second release artefact, and §5.3's
packaging/FBI registration must cover both. Phase 3's **L** sizing probably
survives; its description doesn't.
(b) **A merged-superset build** (runtime selection): a real spike — eliminate/
runtime-gate the ~30 `FIRST_ENCOUNTER` sites, merge the Player/MusicHolder/HUD/
GameMP diffs, and prove save/demo compatibility for both games. Precedent that
merged campaigns *can* exist: Serious Sam Classics: Revolution / XPLUS merge
TFE+TSE content at the mod level — but that's a content project built on one
game's binary, not evidence the two stock binaries merge cheaply.
What the plan may not do is keep (b)'s UX ("one binary, data presence selects")
at (a)'s price with a `[judgement]` tag.

**Knock-on for §1.1/§1.5:** tx's duplicated-tree structure means **every engine
fix must be applied twice** (SamTFE tree + SamTSE tree) for the life of the port.
The plan's repo layout (§1.5) shows a single `Sources/Engine/` — that layout
matches fgsfdsfgs/icculus, *not* the tx line the plan says to fork. Either the
layout changes, or the fork decision should be re-examined with this cost on the
table.

---

## 7. MEMORY BUDGET (§6.2)

**Plan's assumption:** a static 176 MB table — code 12 MB, engine core 24 MB,
level residency 56 MB, texture residency (FCRAM) 24 MB, audio 8 MB, save
workspace 4 MB, reserve 16 MB, **unallocated headroom 32 MB**.

**Verdict: WEAKENED** — the 176 MB profile is real, but the table's line items are
unanchored inventions, and the engine's memory behaviour (elastic caches) makes a
static table the wrong instrument. The 32 MB headroom is neither "sensible" nor
"fantasy" — it is currently *unfalsifiable*, which for Nate's standard is the
problem.

**Evidence:**

- **176 MB is confirmed, with a consequence the plan never mentions.** New 3DS
  apps get 124 MB by default and up to **176 MB via `APPMEMTYPE`** (Copetti's 3DS
  architecture analysis, blink.copetti.org — the standard reference; corroborated
  by 3dbrew's New 3DS memory layout). The mechanism: the flag "instructs the
  system to reboot the console and boot the game **without launching the HOME
  Menu**" — i.e. 176 MB = extended-memory mode (the Smash/Monster Hunter mode).
  **HOME-menu suspend/resume behaviour is different in this mode** — which
  collides head-on with Build 0's test protocol ("exit with HOME," §2.1) and
  §3.5's "HOME menu… follow libctru norms" (§3.5). The plan budgets the memory
  and never prices the UX/platform mode that comes with it.
- **No port publishes a measured footprint.** Pandora (256–512 MB machines),
  Vita, Switch, Android — none of the READMEs/package pages found report resident
  memory. The only anchors remain the era specs (64 MB min / 128 MB recommended
  PC; Xbox cut version in 64 MB total) — which suggest the *level+engine* core
  fits well under 124 MB, i.e. the plan's 56 MB level line is plausible but its
  precision (and the 24 MB "engine core" line) is theatre until Build 0 measures.
- **The engine's footprint is elastic by design.** Shadow-map cache alone:
  `shd_fCacheSize` default 8 MB, user-clampable to **128 MB**, with
  `ReduceShadows()` evicting under pressure (`GfxLibrary.cpp`). Texture data has
  its own cache/eviction and mip-skip machinery (§8). Sound data, entity and
  brush archives similarly cache. A 2001 engine written for 64–128 MB PCs with
  *configurable caches* will expand into whatever RAM it is given unless the
  port pins the knobs — so the real §6.2 work is a **cache-knob table**
  (shd_fCacheSize, texture cache, etc. with chosen values), not a static
  allocation table. The failure mode to fear is cache thrash/fragmentation in a
  long session, which no line in the current table captures.
- One line is checkable now and looks off: "Engine code + static data: 12 MB."
  The tx build produces an executable **plus** `Engine`, `EntitiesMP`, `GameMP`,
  `Shaders`, `amp11lib` shared libraries per game — on 3DS these fold into one
  static image; era PC installs put the full binary set in the low tens of MB on
  disk, but resident *code* will be a fraction of the file sizes (data segments,
  resources). 12 MB is a guess in the right zip code; Build 0 item 0.5 already
  measures it — the table should say "TBD by Build 0" instead of printing a
  number with a total that sums to exactly 176.

**Correction the plan needs:** keep 176 MB (and add the extended-memory-mode
consequence to §0.2, §2.1's protocol, and §3.5); re-issue §6.2 as (i) measured
anchors only, (ii) a cache-knob table with the values the port will pin, and
(iii) headroom stated as "whatever remains after Build 0/1/2 measurements,"
not a pre-allocated 32 MB.

---

## 8. CONVERTER NECESSITY (§6.1)

**Plan's assumption:** PC-side texture conversion is the chosen path
(`[judgement]`); the fallback (raw `.gro` + runtime scaling) triggers only "if a
Phase 0/1 measurement shows the converted layout is unnecessary"; and the
converted-over-raw override seam is a hope — "the override seam is a Phase 0
Build 0 finding: if the VFS can't layer converted-over-raw, the converter
repacks replacement `.gro`s instead."

**Verdict: the VFS seam is CONFIRMED — and stronger than the plan hoped. The
converter-first decision is WEAKENED: the engine already does most of what the
converter was going to do, so the fallback deserves promotion to co-primary.**

**Evidence (tx clone, `SamTFE/Sources/Engine/Base/`):**

- **Loose files override `.gro` contents by default.** `Stream.cpp:56`:
  `INDEX fil_bPreferZips = FALSE;` — and `ExpandFilePath_read()` (Stream.cpp:1514+)
  tries, in order: mod-dir loose file → mod zip → **base-dir loose file → base
  zip** → CD path. A converted texture placed loose in the data folder shadows
  the archived original with **zero repacking and zero engine changes**.
- **Archive-vs-archive priority also exists:** `UNZIPReadDirectoriesReverse_t()`
  (Unzip.cpp:485) sorts archives by location priority (mod `.gro` = 3 > base = 1 >
  CD = 0) then reverse-alphabetically — which is exactly how `1_04_patch.gro`
  overrides `1_00c.gro` in retail. So even the plan's fallback-to-repack path has
  a designed-in mechanism (name the converted pack to sort last/highest).
  **The "Phase 0 finding" is already answered: the seam exists, twice.**
- **Runtime texture downscaling is engine-native.** `Scripts/GLSettings/*.ini`
  presets set `tex_iNormalSize`, `tex_iAnimationSize`, `tex_iEffectSize` (texture
  size in MEX units per class); `Engine/Graphics/Texture.cpp` implements
  wanted-mip selection and mip removal (`td_iFirstMipLevel`,
  `CTextureData::RemoveMipmaps`-family code at Texture.cpp:561–607) — the engine
  loads a `.tex`, then *discards mip levels* to meet the configured size. Every
  ARM port running raw `.gro` (Pandora/Android/Vita/Switch) relies on exactly
  this. The converter is therefore **not** needed for size fitting.
- **What runtime reading does *not* solve — format, not size:** the engine uploads
  textures as uncompressed RGBA via GL. On PICA, textures may live in **FCRAM**
  (the GPU samples FCRAM directly; the 6 MB VRAM is the fast store, not the only
  store — Copetti, graphics chapter; citro3d allocates in VRAM by default but
  linear-memory textures are supported). Working-set math at 400×240: stereo
  framebuffers ≈ 0.75 MB; a level's *visible* texture set at era sizes
  (≤512×512, mip-skipped to 240p-appropriate levels) is single-digit MB in
  RGB565/RGBA — it fits FCRAM residency comfortably and VRAM opportunistically.
  What PC-side conversion uniquely buys is **ETC1 encoding** (¼ the bytes of
  RGBA8, ½ of RGB565) → less bus traffic on the 6.4 GB/s shared bus. That is a
  *bandwidth optimisation*, measurable in Build 2 — not a feasibility gate.

**Correction the plan needs:** §6.1's decision paragraph should be inverted:
default = raw `.gro` + engine mip-skip + runtime decode to a PICA format in
FCRAM (the path every existing ARM port proves), with the converter scoped to
(a) music for CD-TFE owners (see §5), (b) *optional* ETC1 pre-encoding if Build
2's bandwidth proxies show texture traffic is the binding constraint, and
(c) accounting/census duties (portal counts, spawn tables, per-level texture
bytes), which are valuable regardless. This also de-risks the patch-builder
integration in §5.3: the builder's mandatory path becomes "verify + copy,"
with conversion an opt-in optimisation.

---

## 9. BUILD 0's PREMISE (§2.1)

**Plan's assumption:** Build 0 boots "reading only the repo's free
`SE1_10.gro` resource pack — the pack Croteam ships precisely so the engine runs
standalone," reaching the menu with no game data.

**Verdict: WEAKENED** — boot-to-menu with only free resources is *plausible* but
is not what the pack is documented to do, not what any port does, and the
executable's startup path expects a world the pack does not contain. Build 0
needs a small redesign (cheap — do it on PC first).

**Evidence:**

- **The real `SE1_10.gro` is not the file the tx tree ships.** Croteam's repo
  (clone verified): `SE1_10.gro` = **83 MB, 2,151 files** — Models (866),
  ModelsMP (443), Textures, Classes, Sounds — and **zero `.wld` levels**.
  tx00100xt ships a trimmed **`SE1_10b.gro` (2.7 MB, 114 files**, mostly
  interface/computer textures) in each game folder **alongside the full folder
  scaffolding** (`Scripts/` incl. `Scripts/Menu`, `Data/`, `Controls/`, etc.).
  The plan's phrase "the repo's free SE1_10.gro" conflates the two.
- **The README's actual claim is narrower:** the pack lets you "freely use the
  engine without any additional resources required" — in context, for the
  *tools/editor*; the same paragraph says playing TFE/TSE levels requires the
  games' `.gro` files (Croteam README:53). No source documents a
  menu-boot-with-no-levels run.
- **Startup expects a world:** the executable sets
  `sam_strFirstLevel = "Levels\\LevelsMP\\1_0_InTheLastEpisode.wld"` (Croteam
  tree; TFE tree: `Levels\\01_Hatshepsut.wld`) and `sam_bAutoPlayDemos = TRUE`
  (tx `SeriousSam.cpp:134,171–184`) — the menu is presented over a
  demo/first-level world load. With no level and no demos present, that load
  fails; whether the engine degrades gracefully to a menu over nothing, or
  errors out, is **not documented anywhere found** — it is an empirical
  question, and it's answerable on a PC build of the tx line in an afternoon,
  *before* any 3DS work.
- **The newest port corroborates the scaffolding requirement:** the Nov 2026
  PS4 port's install instructions require, per game, `SE1_10b.gro` **plus** the
  whole `Scripts/` and `Data/` folders from the engine repo **plus** the game's
  own archives and `Levels/` files (Brewology, Serious Sam RADV v1.0.0) — i.e.
  even a 2026 port does not boot from a lone `.gro`.

**Correction the plan needs:** Build 0's content line becomes: engine + the
**repo's free scaffolding** (`SE1_10b.gro` + `Scripts/` + `Data/` from the tx
tree — all GPL/free repo content, no retail data) + a defined answer to the
first-level/demo load (ship a tiny test `.wld`? point `sam_strFirstLevel` at a
stub? accept the error path and log it?). Add a pre-Build-0 desktop check:
build tx on PC, run with only the free scaffolding, record what the menu does.
That converts Build 0's premise from an assumption into a known quantity for
the price of a PC build. Also fix the name: it's `SE1_10b.gro` in the chosen
baseline.

---

## 10. GPL / LICENCE DETAILS (§1.2)

**Plan's assumption:** engine GPL-2.0 with carve-outs "zlib, LightWave SDK,
libogg/libvorbis"; community lines carry "a GPL reimplementation" of amp11lib
(§1.3); THIRD_PARTY.md will list "the amp11lib reimplementation."

**Verdict: WEAKENED — one factual error with a real compliance wrinkle, plus
two traps the plan doesn't list.**

**Evidence:**

- **amp11lib is the *original* library, under LGPL-2.0 — not a reimplementation,
  and not GPL.** The tx tree's `SamTFE/Sources/amp11lib/COPYING` is the **GNU
  Library General Public License v2**; the library is © 1997–2001 Niklas Beisert
  & **Alen Ladavac** (Croteam's own CTO — amp11lib was written *for* Sam), with
  the source preserved in a backup repo (DanielGibson/amp11lib, "backup from"
  the original site) and used by icculus from 2001 (icculus.org SeriousSam
  CHANGELOG). tx's own README *mislabels* it "licensed under the GNU GPL v2
  (see amp11lib/COPYING)" — the plan inherited the README's error instead of
  reading the COPYING file. **The wrinkle:** LGPL-2.0 in a *statically linked*
  3DS binary (a CIA has no user-relinkable object files) triggers LGPL §6
  obligations (provide object files / a relinking path, or use a shared-library
  mechanism — neither natural on 3DS homebrew). This doesn't block anything,
  but THIRD_PARTY.md and the release process must handle it consciously;
  simplest clean paths: don't link amp11lib at all (Tremor is BSD; Steam/GOG
  music is OGG anyway — §5), or ship the object/relink materials with the
  release.
- **Confirmed clean:** libogg/libvorbis = BSD-style Xiph licence (headers in
  `Sources/External/libogg|libvorbis` and `Sources/libogg`); bundled SDL2
  (tx `External/SDL2`) = zlib licence; engine's bundled zlib = zlib licence;
  LightWave SDK appears only in the `LWSkaExporter` tool. No non-commercial
  clauses found anywhere in the tree.
- **Trap 1 — proprietary headers in the tree:** `Engine/Sound/` ships `DSOUND.H`
  (Microsoft) and `eax.h` (Creative EAX) headers. Legacy baggage; they must not
  be carried into the 3DS build/repo docs as if free. Low risk, but exactly
  what THIRD_PARTY.md exists to catch.
- **Trap 2 — `SE1_10.gro`/`SE1_10b.gro` are Croteam data, not GPL code.** The
  README grants use with the engine; it does not GPL the pack. The plan's
  code-only distribution (§0.1) is safe, but **Build 0 test artefacts must not
  bundle `SE1_10b.gro` into a public GitHub release CIA/zip** without a
  redistribution basis — test builds that need it should fetch/mount it like
  user data, or the release notes need the question answered first.

**Correction the plan needs:** §1.2/§1.3 — amp11lib: original source, LGPL-2.0,
by Beisert/Ladavac, preserved by the community (not reimplemented by it);
add the LGPL-static-link note and the DSOUND/EAX header exclusion to the
§1.3 strip list; add the SE1_10b redistribution question to Build 0's exit
items.

---

## Additional assumptions tested (beyond the assigned ten)

### A. §3.4's NDSP voice-allocation model — WEAKENED (architecture mismatch)
The plan allocates NDSP's 24 voices (1 music pair, 18 positional SFX, 2
reserved…). **SE1 does its own software mixing**: `Engine/Sound/SoundMixer.cpp`
(+ `SoundMixer386.asm` — an x86-asm mixer path, another `USE_ASM` tail item)
mixes all sound objects into a single output stream for DirectSound. The
natural NDSP backend is therefore **one stereo stream sink**, and the real
audio questions are (i) software-mixer CPU cost on ARM11 with dozens of active
sounds (unbudgeted anywhere in §6.3 — the ≤1 ms audio line was written for a
voice-feed model), and (ii) how many simultaneous sounds the mixer is
configured for. The 24-voice table should be deleted or reframed as "if the
mixer is bypassed, which is a bigger change than §3.4 admits."

### B. §1.1 fork choice — WEAKENED (see §6 knock-on)
Forking tx means inheriting **duplicated** SamTFE/SamTSE trees (double
cherry-picking, double patching, forever), while §1.5's layout describes the
single-tree shape of the fgs/icculus line. The plan should either price the
duplication or re-argue the fork with it on the table. (tx's advantages —
maintenance, CI, packaging — may still win; the plan just never counted this
cost.)

### C. §2.3/§6.2 VRAM framing — WEAKENED (see §8)
"6 MB VRAM" is the fast store, not a hard texture ceiling; FCRAM-resident
textures are sampleable. Several plan passages (portal rationale, texture
budget enforcement) treat VRAM as a wall. Recast as a bandwidth/placement
optimisation and the numbers get less scary and more honest.

### D. §0.2/§2.4 "Pandora at 800×480, ~⅓ the pixels" — CONFIRMED
Pandora is 800×480; 400×240 is ¼ of its pixels (the plan says ~⅓ — trivially
conservative, no correction needed beyond the arithmetic).

### E. §4.4/§1.3 split-screen & netcode descriptions — CONFIRMED
Split-screen present in source and working on Pandora (audit already verified);
netcode client-server in-tree. No new evidence against either.

---

## The three most important corrections overall

1. **§5.1 TSE-as-data-pack is BROKEN — re-price Phase 3.** No upstream line or
   port ships one runtime-switchable binary; TFE and TSE are separate
   executables + separate EntitiesMP/GameMP libraries, forked at compile time
   by `FIRST_ENCOUNTER` (~30 sites) with real code diffs (Player, MusicHolder,
   HUD, GameMP). Choose two-builds-one-repo (upstream's shape) or fund the
   merged-superset build as its own spike. Relatedly, the tx fork means living
   with duplicated source trees — §1.5's single-tree layout doesn't match the
   chosen baseline.
2. **The renderer chapter (§2.2) mis-describes the two systems it most fears —
   in the port's favour.** Brush shadows are CPU lightmap-style shadowmaps
   (multitexture-native on PICA; the cost is the `shd_fCacheSize` cache, which
   §6.2 doesn't even list), and model shadows are planar projections whose
   quality-1 mode *is* a blob shadow and whose quality-2/3 modes are cheap
   geometry a citro3d backend can implement as-is. Mirrors are reflected
   re-renders into a screen sub-rectangle, not render-to-texture — the VRAM
   rationale for degrading them is void. Rewrite §2.2 before it prices Phase 0
   wrong in both directions.
3. **The CPU measurement chapter (§2.4/§6.3) uses the wrong unit and a spike
   that can't see animation.** Logic ticks at 20 Hz decoupled from rendering
   (Timer.cpp, verified in two clones): budgets must be per-tick and
   per-second-of-CPU, tick frames will spike against the §0.3 pacing gate, and
   animation/skinning cost lives in the render path — invisible to the
   null-renderer Dunes spike whose PASS band claims to include it. Add a
   combined Dunes-with-renderer measurement to Phase 0, or Phase 0's exit
   verdict on the horde question will be measuring half the problem.

## New risks the plan doesn't list

- **R-NEW-1 — Extended-memory mode vs HOME.** The 176 MB profile is
  `APPMEMTYPE` extended-memory mode: the console boots the title *without* the
  HOME Menu. Build 0's protocol ("exit with HOME"), §3.5's HOME/suspend
  assumptions, and screenshot capture flows all need re-checking against how
  homebrew CIAs actually behave in that mode.
- **R-NEW-2 — Software sound mixer CPU.** SE1 mixes in software (with an x86
  asm variant in-tree). Dozens of simultaneous horde sounds through a scalar
  ARM11 mixer is an unbudgeted CPU line that lands on the same core as the
  sim — and it scales with exactly the horde density Build 1 stresses.
- **R-NEW-3 — Demo/harness determinism across floats.** The Dunes harness
  relies on `.dem` playback; demos are tick-deterministic *given identical
  float behaviour*. A demo recorded on PC may desync on ARM11 VFP. Record
  harnesses on-device (or make the harness input-scripted rather than
  demo-based) — the plan's item 1.2 leaves this open and it bites silently
  (a desynced run still produces a log; it just isn't Dunes at peak).
- **R-NEW-4 — Elastic-cache thrash.** The engine's shadow/texture/sound
  caches expand to configured limits and evict under pressure; on a
  176 MB profile with caches pinned high, long-session fragmentation and
  eviction churn (mid-frame shadowmap re-mixes are CPU spikes) are a pacing
  risk that the static §6.2 table cannot express. Needs a cache-knob table
  and a long-session soak in Phase 2 validation.
- **R-NEW-5 — Save-format coupling to the entity build.** SE1 saves embed the
  entity-class set; the §3.2 promise ("later builds must load Phase 1 saves")
  interacts with any TSE-merge or entity change in Phase 3 — a merged binary
  that alters class CRCs can orphan TFE saves. Worth one line in §5.1
  whichever option is chosen.
- **R-NEW-6 — TSE gravity/warp content.** TSE's multi-directional-gravity
  rooms and warp portals exercise renderer paths (inverted projections,
  `RMF_INVERTED`, non-down shadow planes) that TFE barely touches; the plan
  prices TSE as "TFE but a bit heavier." One TSE gimmick room (the
  cylindrical-gravity tower in The Citadel) should be a named Phase 3
  validation scene, not a surprise.

---

*End of Stream 5 ledger. No other file was edited; the plan and audit are
unchanged. Local evidence: clones under
`~/workspace/research_notes/serious-sam-deep/downloads/` (Croteam-official
@ b408e88, tx00100xt @ 80b9893, fgsfdsfgs @ 13c4a1a, ptitSeb @ e6d0536),
inspected directly for §§2, 4, 6, 8, 9, 10 and Additional A/B.*
