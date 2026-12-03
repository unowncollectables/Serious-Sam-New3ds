# Stream 3 — Performance Evidence: Serious Sam Classic (TFE/TSE) → New 3DS

**Date:** Dec 3, 2026 · **Stream:** 3 of the Serious Sam deep-research dossier
**Purpose:** replace the audit's UNVERIFIED folklore ("dozens, peaking around a hundred" simultaneous enemies) with sourced numbers wherever possible, for the Phase 0 CPU spike in `~/workspace/serious-sam-full-plan.md` (§2.4, §6.2/§6.3).
**Target context:** New 3DS — one usable ARM11 core @ 804 MHz for a mostly single-threaded engine, 176 MB RAM profile, 6 MB VRAM.

**Tagging:** every number is either cited to a URL/file or flagged **[UNVERIFIED]**. "Total" (all spawns in a level/encounter) and "simultaneous" (alive at one moment) are always distinguished — conflating them is exactly how the folklore happened.

---

## 0. What was pulled locally, and how it was used

Per Nate's explicit go-ahead, local clones were placed in `~/workspace/research_notes/serious-sam-deep/downloads/`:

| Directory | Source | State when inspected |
|---|---|---|
| `Croteam-official_Serious-Engine` | https://github.com/Croteam-official/Serious-Engine (GPL-2.0) | Working tree empty — only `.git` present; **not checked out** (see note below), so no files were read from this clone. |
| `tx00100xt_SeriousSamClassic` | https://github.com/tx00100xt/SeriousSamClassic (GPL-2.0) | Full working tree. **This is where all source citations below come from** — it carries the same Serious Engine 1.10 sources (`SamTFE/Sources/…`, `SamTSE/Sources/…`), the shipped demo files, GLSettings scripts, and the cvar documentation (`Help/ShellSymbols.txt`). |
| `fgsfdsfgs_Serious-Engine`, `ptitSeb_Serious-Engine` | Switch/Vita and Pandora lines | Present in downloads; not needed for this stream's questions. |

**Handling note:** the downloads tripped an execution-risk check, so nothing in them was run, built, extracted, or git-operated. All source evidence below is from **plain read-only viewing of text files** (`.es` entity sources, `.ini` scripts, `.des` demo labels, headers). The `.gro` archives (incl. `SE1_10b.gro` in the tx00100xt tree) were **not** extracted, so no level `.wld` spawn tables were parsed — see §7 for what that leaves open. File citations below are paths inside `downloads/tx00100xt_SeriousSamClassic/`.

**The single most important structural finding (from source, §1.1):** SE1 levels do not dump their hordes at once. The `EnemySpawner` entity drips enemies in **groups** separated by delays, and one spawner type exists solely to **maintain a fixed number of active enemies**. Simultaneous load is therefore a *designed, bounded* quantity — and the design ceiling is stated by Croteam's own creative director: **100 on screen at once was the explicit design target** (§1.2).

---

## 1. Entity counts

### 1.1 How spawning actually works — from `EnemySpawner.es` (PRIMARY SOURCE)

File: `SamTFE/Sources/EntitiesMP/EnemySpawner.es` (identical class ships in TSE's tree).

Spawner properties a level designer sets per spawner:

- `m_ctGroupSize` — "Count group": enemies per burst.
- `m_ctTotal` — "Count total": **max. number of spawned enemies** from that spawner, ever.
- `m_tmSingleWait` — delay between individual spawns inside one group (default 0.1 s; clamped to ≥0.05 s in `Main()`).
- `m_tmGroupWait` — delay between groups (default 0.1 s; clamped to ≥0.05 s).
- `m_tmDelay` — initial delay after trigger.

Spawner types (`enum EnemySpawnerType`):

| Type | Behaviour (from the source comments) |
|---|---|
| `EST_SIMPLE` | On trigger: spawn groups until total is exhausted. |
| `EST_RESPAWNER` | Respawn the group after it is killed. |
| `EST_DESTROYABLE` | Spawns until the spawner itself is killed. |
| `EST_TRIGGERED` | One group per trigger event. |
| `EST_TELEPORTER` | Teleports the template in once (no copies). |
| `EST_MAINTAINGROUP` | **"respawn by need to maintain the number of active enemies"** — in code, after the first group it sets group size to 1 and tops up one-for-one as enemies die. **This is a hard simultaneous-count cap authored into the level: the maintained group size.** |
| `EST_RESPAWNGROUP` | Respawn the whole group when the group is destroyed. |

Difficulty interaction, also in `Main()`: a spawner flagged `m_bDoubleInSerious` **doubles both group size and total** on Serious difficulty (`GD_EXTREME`), and a separate "Template for Serious" can substitute a tougher template. So Serious-difficulty simultaneous counts can be up to 2× the Normal counts *for spawners the designer flagged* — not globally.

**Consequence for the dossier:** a level's *total* kills = Σ spawner totals + hand-placed enemies. Its *simultaneous* peak = Σ (group sizes of concurrently-active spawners) + hand-placed actives, further clamped wherever `MaintainGroup` spawners are used. Neither number can be derived from the other; both must come from the `.wld` data (not extracted here — §7) or from observation. Everything in §1.3–§1.4 is labelled accordingly.

### 1.2 The design ceiling — Croteam's own number (PRIMARY TESTIMONY)

Davor Hunski (Croteam co-founder / Chief Creative Officer), Ars Technica *War Stories: Serious Sam — Saved by a Vertical Slice* (transcript):

> "Games at that time actually had something like few enemies actually on the screen, and probably max up to 10. But we aimed for 10 times more. **Actually, we aimed to reach 100 enemies on the screen at once.** And, when you add to that the amount of projectiles that those enemies fire…"

> "…we had to invent some systems that would enable us to run **hundreds, actually hundreds of enemies at the same time**, with them shooting projectiles which are really fast… on computers that are really really not that good at those times."

Source: https://cdn.arstechnica.net/wp-content/uploads/2018/10/05c5d45d-dc9b-46b1-b781-12ac4d8d7845mezzanine.txt

Reading: **100 simultaneous was the design target**; "hundreds at the same time" is the same speaker describing the engine's ambition/capability in looser language — it is **not** a per-encounter measurement. For Phase 0 purposes: design the spike for a **100-simultaneous ceiling**, expect real fights to sit below it (§1.4).

A contemporary preview quoting Croteam's own claim says the engine can "allow tons of enemies on screen at any one time", translating to "**well over 50** with hundreds of creatures populating any one level" — i.e. >50 simultaneous, hundreds *total* per level. Source: https://games4win.com/games/serious-sam-the-first-encounter/

### 1.3 Per-level TOTALS (all spawns; *not* simultaneous)

These come from the games' own kill counters as reported by players/researchers. Totals bound the *work over a level*, not the per-frame load.

| Level | Total kills | Difficulty | Source |
|---|---|---|---|
| TFE — Metropolis | **1,045** (a bugged campaign carry-over can show 922; loading the level directly shows 1,045) | Serious | Steam Community discussion w/ screenshot: https://steamcommunity.com/app/41000/discussions/0/4307086417514850014/ |
| TFE — Sacred Yards (secret) | **374** true maximum (358 reachable normally; the rest are Marsh Hoppers in an out-of-bounds template room) | Max% research | speedrun.com run notes by Tarakan3000, crediting decino's broken-spawner research: https://www.speedrun.com/sstfe/runs/zn5vow9z |
| TSE — Level 3 (City of the Gods) | **616** | Serious | TrueAchievements guide comment ("Push B… under 'kills.' Example, Level 3 has 616 enemies on Serious"): https://www.trueachievements.com/viewcomment.aspx?commentid=266226 |
| TSE — The Grand Cathedral | **1,048** (one TV Tropes page says "nearly 1,100" in another entry — treat as ~1,048–1,100, single-source family) | Normal | TV Tropes, Awesome Moments / TSE: https://tvtropes.org/pmwiki/pmwiki.php/Awesome/SeriousSamTheSecondEncounter |
| Generic TFE missions | "around **800** enemies in total" for the biggest missions | (guide-era, difficulty unstated) | JPaterson walkthrough FAQ (2001–02, the era's canonical guide): https://gamefaqs.gamespot.com/pc/661190-serious-sam-complete-pack/faqs/11084 |

**Broken-spawner caveat (applies to every total above):** decino's *Broken Kill Counts in Classic Serious Sam* research (YouTube, 2019; https://youtube.openinapp.link/watch?v=BF0UFuZsHvo&t=76s — transcript not machine-readable in this pass, cited as a claim) and the Max% runner both document that some Classic spawners are unattached/broken, so displayed totals ≠ achievable kills, and some spawners fire absurdly late — on **Dunes, two Minor Bio-mechanoid spawners are delayed by 100,000 seconds (27.8 hours)** (speedrun.com notes, above). A Fusion-era community list independently catalogues broken spawners per level with entity IDs: https://steamcommunity.com/app/564310/discussions/0/1639788130290706757/

### 1.4 The named worst fights — totals vs simultaneous

**TFE — Dunes (bull arena).** The plan's Phase 0 stress scene.
- Structure (walkthroughs): an opening desert skirmish (Bio-mechanoids, Werebulls, Gnaars), then the item-grab in the arena centre triggers successive waves — Werebulls, Kleers, "many, many" Kamikazes — then a fight around the building, then an indoor Lasergun room with pedestal Reptiloids. Sources: https://gamefaqs.gamespot.com/pc/661190-serious-sam-complete-pack/faqs/11084 and https://origin.ludo.guide/guide/serious-sam-the-first-encounter/serious-sam-the-first-encounter-part-13
- HD-edition changes confirm the Classic starting area has **2 Werebulls** (HD raised it to 3) and that the arena battle is a single gated fight whose spawn timing was reworked in HD. Source (SDA Knowledge Base): https://kb.Speeddemosarchive.com/index.php?title=Serious_Sam_HD/Game_Mechanics_and_Glitches&direction=prev&oldid=41603&printable=yes
- **Total for the level: [UNVERIFIED]** — no sourced figure found (the 100,000-second spawner anecdote above is the only Dunes-specific spawn data located).
- **Simultaneous: [UNVERIFIED] as a count.** The era's canonical guide describes Sam's wave design generally as "**the game will send out 40 enemies at once**… give you an ammo pack when they're all dead, then throw another 40 at you" and the player "battling **30–50 enemies**" at a time (same JPaterson FAQ, above). That is the best sourced characterisation of Dunes-class arena pacing: **waves of ~40, sustained simultaneous ≈30–50**, designer-confirmed ceiling 100 (§1.2).

**TFE — The Great Pyramid finale (Ugh-Zan III).**
- The pre-boss arena is **four sequential waves**, quantified by the walkthrough tradition: **Wave 1 ≈130 Kleer Skeletons; Wave 2 ≈100 Sirian Werebulls; Wave 3 ≈70 Bio-mechanoids; Wave 4 ≈30 Kleers** — **≈330 total** across the arena, *sequential*, so no wave's total is a simultaneous count. Source: https://origin.ludo.guide/guide/serious-sam-the-first-encounter/serious-sam-the-first-encounter-part-16 (a modern republication of the JPaterson guide line).
- After the waves: the run to the pyramid spawns Bio-mechanoid Minors/Majors, Kleers and Werebulls alongside Ugh-Zan; the boss himself has **no spawner reinforcements inside the final arena** in the Classic design (his fight is the spaceship-beam mechanic). Source: https://serioussam.fandom.com/wiki/Ugh-Zan_III
- **Simultaneous: [UNVERIFIED].** Upper bound by construction: a wave cannot exceed its own total (≈130 for the Kleer wave), and spawners drip groups (§1.1), so the live count at any instant is the wave total minus kills-so-far — realistically far below 130 unless the player deliberately doesn't shoot. Flagged, not estimated further.

**TSE — The Grand Cathedral finale (Mordekai the Summoner).** Now partially answerable **from source**:
- Level total **1,048 on Normal** (§1.3), of which the opening "Corridor of Death" accounts for **almost half (~500, total, sequential waves)**. Sources: TV Tropes (above) and https://tvtropes.org/pmwiki/pmwiki.php/YMMV/SeriousSamTheSecondEncounter
- The boss fight itself is governed by `Summoner.es` (`SamTFE/Sources/EntitiesMP/Summoner.es`; the class is shared by both games' trees): Mordekai has 15,000 HP and summons in **volleys** on a 3.0 s fire period, per this hard-coded scheme (health-% threshold → per-group min–max, 3 template groups):

  | Health ≥ | Group 1 | Group 2 | Group 3 | Max per volley |
  |---|---|---|---|---|
  | 100% | 4–7 | 0 | 0 | **7** |
  | 90% | 3–5 | 2–4 | 0 | **9** |
  | 70% | 3–4 | 3–4 | 0 | **8** |
  | 50% | 1–3 | 3–5 | 1 | **9** |
  | 30% | 1–2 | 2–3 | 2 | **7** |
  | 15% | 1 | 2–4 | 2–3 | **8** |

- Summons are additionally **throttled by a score budget** ("fuss"): firing is disabled while the summed score value of live summoned enemies exceeds `m_fMaxCurrentFuss` (default property range 10,000 at full health rising to 60,000 near death; the level may override these), and re-enabled below 40% of budget. A fallback path guarantees action: if fewer than 6 enemies are alive he spawns ⌈(6−count)/2⌉. **So the boss arena's simultaneous count is score-capped, not count-capped — the exact ceiling depends on the level's property overrides and template score values, which live in the un-extracted `.wld`/template data [exact count UNVERIFIED], but the volley size (≤9) and the fuss gate mean the arena cannot spike the way the corridor does.** The corridor, not Mordekai, is TSE's real peak-load candidate.

**TSE — Sierra de Chiapas / City of the Gods.**
- City of the Gods total: **616 on Serious** (§1.3). Its signature fights are *small*: e.g. a bait health pill spawns **3 Bio-mechanoids, one after another**; a corridor trap spawns **1 Werebull** at point-blank. Source (contemporary play diary): https://www.wurb.com/stack/archives/62 — consistent with the spawner group-size model (§1.1): TSE's Mayan levels are trap-sequences, not horde arenas.
- Sierra de Chiapas: no sourced total or simultaneous figure found. **[UNVERIFIED]** Its benchmark fame is as a *timedemo* (§4), not a horde peak.

**TSE — The Pit (Kukulkán boss arena).**
- The level's climax is the Kukulkán fight: support enemies arrive in **phased sets keyed to boss damage** — Zorg Mercenaries/Commanders first, escalating through Werebulls, Minor Bio-mechanoids, Kamikazes, Kleers, ending with Major Bio-mechanoids and medium Lava Golems. No counts are published. Sources: https://serioussam.fandom.com/wiki/Kukulk%C3%A1n,_the_Wind_God and the Enemy/Boss FAQ: https://gamefaqs.gamespot.com/xbox360/619016-serious-sam-hd-the-first-and-second-encounters/faqs/36543
- **Simultaneous: [UNVERIFIED].** Structurally a boss-plus-trickle arena (same family as Mordekai), not a Dunes-class wave arena.

**TSE — Werebull stampede / Kamikaze waves (the famous ones).**
- No level-specific sourced counts exist in the material found. The Enemy/Boss FAQ describes Werebulls attacking "in stampedes" and Kamikazes in groups where "3 of them" already warrants a weapon change, i.e. these are *tactical* group sizes in guide language, while the *arena* waves that make them famous are the §1.4 Dunes/Pyramid/Cathedral fights. Source: https://gamefaqs.gamespot.com/xbox360/619016-serious-sam-hd-the-first-and-second-encounters/faqs/36543 — **any specific stampede size is [UNVERIFIED].**

### 1.5 What this means for the Phase 0 spike (synthesis, labelled as such)

- **Design ceiling to test against: 100 simultaneous** (Croteam's stated target, §1.2) — testing beyond it tests a game that doesn't exist.
- **Expected real sustained peak: ~30–50** in wave arenas (era guide's "40 at once / battling 30–50"), with transient excursions toward the ceiling only if spawner group sizes stack across concurrent triggers — which the `.wld` parse (§7) would settle definitively.
- Boss arenas (Mordekai, Kukulkán) are **not** the peak: their summon logic is volley-sized (≤9) and budget-gated **by source**.

---

## 2. Model / geometry load

### 2.1 The model system (SDK documentation)

- Serious Modeler "implements level of detail (LOD) generation. **Model can have up to 32 precalculated LODs**", with per-LOD switch-distance control. All animation frames of a model share one vertex/polygon count (vertex-animated `.mdl` format). Source (Serious Engine SDK, mirrored): http://dmi-1407.bplaced.net/doc/pages/000%20Serious%20Engine%20SDK/003%20Serious%20Modeler/000%20Serious%20Modeler%20Overview.html
- Model scripts (`.scr`) carry the LOD list explicitly (`MIP_MODELS n` + one file per LOD) and a `TEXTURE_DIM` (texture size in metres). Worked SDK example: the multi-variant Beheaded ("Headman") model compiles to **~90 KB** total. Source: http://dmi-1407.bplaced.net/doc/pages/000%20Serious%20Engine%20SDK/003%20Serious%20Modeler/002%20Model%20Creation/002%20Creating%20Models%20and%20Scripts.html
- TSE-era skeletal (SKA) models are the second model class (SeriousSkaStudio); the audit already established their scale (small bone/vertex counts) — no contradicting data found.

### 2.2 Per-model polygon counts — NOT FOUND (flagged)

No published source located gives triangle counts for the player model, Werebull, Beheaded Kamikaze, Kleer, Bio-mechanoid, or Ugh-Zan III — not in the SDK docs, the wikis, Croteam talks, or modding docs. The models exist only inside the retail `.gro` data (not extracted here). **[UNVERIFIED — see §7.]** Indirect scale anchors that *are* sourced:

- The engine's whole selling point was rendering these models *by the hundred* on Pentium II/III hardware (§1.2, §4) — per-model counts are necessarily in the hundreds-to-low-thousands of triangles at LOD0, but that range is **inference, not a citation**.
- A community HD-era note observes the HD games still use "64, 128, 256, 512 resolutions for textures" and that HD's Kleer is close to Classic's (a mod "increased the number of polygons" from the Classic base without stating either number): https://steamcommunity.com/sharedfiles/filedetails/?id=3765999245

### 2.3 Level triangle counts — NOT DOCUMENTED for TFE/TSE levels

No per-level triangle counts were found in editor/modding docs or Croteam talks. **[UNVERIFIED — §7.]** What exists is benchmark *demo* identity, which pins down what the era's "typical level" benchmarks actually rendered:

- The shipped TFE autodemos (from the tx00100xt tree, `SamTFE/Demos/*.des`): **auto-demo0001 = "Dunes", auto-demo0002 = "Suburbs", auto-demoMP0002 = "Karnak Peaceful Night Coop"**. So the famous "Karnak demo" benchmark is a *co-op night demo*, and the PCStats "Dunes/Suburbs" CPU benchmarks (§4) are these exact recordings.
- TSE's standard GPU benchmark demo was the **Grand Cathedral demo** (iXBT 3Digest methodology, §4) — i.e. the finale level doubled as the era's canonical GPU stress test.

---

## 3. Texture memory per level

### 3.1 The `.tex` format and its size discipline (SDK + source)

- Texture dimensions **must be powers of two** ("64x64 or 8x256 or 1024x256"); textures are created at **32-bit** ("Textures are always 32bit when you create it"); mipmaps are authored/stored per texture, with the mip count adjustable per texture. Source (SDK, Serious Modeler textures tutorial): http://dmi-1407.bplaced.net/doc/pages/000%20Serious%20Engine%20SDK/003%20Serious%20Modeler/001%20Modeler%20Usage/003%20Textures%20and%20Mapping.html
- Engine source confirms the memory model: `#define BYTES_PER_TEXEL 4 // all textures in engine are 4 bytes per pixel`, `td_slFrameSize` = "sum of sizes of all mip-maps for one frame", and a `TEX_DISPOSED` flag for when "largest mip-map(s) has been left-out" — i.e. **the engine can shed top mip levels to save memory** (dynamic mipmaps, below). Source: `SamTFE/Sources/Engine/Graphics/Texture.h`.
- Practical size range for the retail set: the HD-texture-pack note above (§2.2) puts the games' texture resolutions at **64–512 px** — a 512×512×4 B texture with full mip chain ≈ 1.4 MB in system RAM; a 256×256 ≈ 0.35 MB. (Arithmetic from the sourced sizes/format, not a measured footprint.)

### 3.2 The engine's texture memory management (PRIMARY SOURCE — shipped scripts)

`SamTFE/Scripts/GLSettings/Initial.ini` (the defaults every install starts from) exposes the whole system:

- **Per-class size caps** (the `tex_i…Size` values are the engine's texture-size settings for each class): normal textures `tex_iNormalSize = 9`, animated `= 7`, effects `= 8`, fog `= 7`; quality/filtering per class separately (`tex_iNormalQuality = 22`, etc.). Shadow maps likewise: `shd_iStaticSize = 8`, `shd_iDynamicSize = 7`.
- **Dynamic mipmaps on:** `tex_bDynamicMipmaps = 1`, `shd_bDynamicMipmaps = 1` — top mips are disposed/rebuilt as needed (matches `TEX_DISPOSED` in source).
- **Compression:** `ogl_iTextureCompressionType = 1` (ARB/S3TC path), with `Help/ShellSymbols.txt` documenting types 0–4 (none / ARB / S3TC / FTX1 / old S3TC) and fallback order. This is how a 2001 game fit a 16–32 MB video card: textures upload compressed where the hardware allows.
- **RAM-tiered auto-quality:** the script reads `sys_iRAMPhys` and sets `iQualityIndex` 1–5, annotated in the script itself: index 2 = "64–96 MB, 4–8 MB video", index 3 = "128–192 MB, 16 MB video", index 4 = "192–224 MB, 32MB video", index 5 = ">224 MB, 64MB video". **The engine was explicitly designed to scale its texture/quality footprint down to a 4–8 MB video card at the lowest tier** — directly relevant to the 3DS's 6 MB VRAM: SE1's lowest authored tier is *that* tier.
- **Detail-texture shedding:** world detail textures live on the 3rd layer and are dropped by mip level under `wld_iDetailRemovingBias` (SDK, §5.2); presets set it to 5 (Speed) / 3 (default) / 2 (Quality).

### 3.3 Per-level texture footprints — NOT DOCUMENTED

No published per-level texture byte counts were found for any TFE/TSE level. **[UNVERIFIED — §7.]** The honest bounds: whole-game data is ~600 MB (TFE) / ~450–550 MB (TSE) installed (audit §2, Steam figures), levels load whole (no streaming), and the engine ran those levels within a 64 MB minimum / 128 MB recommended system-RAM envelope — so a single level's resident texture set is necessarily a *fraction* of 64 MB on PC, before the port's own downscale pass. Anything tighter requires parsing the `.gro`/`.wld` data.

---

## 4. Original performance behaviour

### 4.1 PC-era benchmarks (period sources)

**Hexus — Hercules Prophet III (GeForce 3) review, 2001.** CPU at 1,333 MHz; benchmark = the shipped "Karnak Peaceful Night Coop" demo (§2.3), `/dem_bprofile=1`, high details. Average FPS:

| Preset | 640×480 | 800×600 | 1024×768 | 1280×1024 | 1600×1200 |
|---|---|---|---|---|---|
| Speed | 87.1 | 85.6 | 82.8 | 70.3 | 55.4 |
| Quality | 83.5 | 79.6 | 75.5 | 61.2 | 45.7 |
| Quality + Quincunx AA | 68.8 | 60.7 | 45.1 | 29.1 | 19.8 |
| Quality + 4×FSAA | 71.2 | 56.4 | 39.2 | 23.9 | 7.9 |

Source: https://m.hexus.net/tech/reviews/graphics/197-hercules-prophet-iii/?page=6 — Note the flat Speed row from 640→1024: **CPU-bound at ~83–87 fps on a 1.33 GHz Athlon-class CPU in a co-op demo** — the era's own evidence that SE1's ceiling on period CPUs was the CPU, not the GPU.

**PCStats — Athlon XP 2000+ (1.67 GHz) vs Pentium 4 2.0 GHz, Jan 2002**, using the shipped Dunes/Suburbs autodemos (§2.3):

| Demo | Resolution | Athlon XP 2000+ | Pentium 4 2.0 GHz |
|---|---|---|---|
| Suburbs | 640×480 | 121.4 | 105.1 |
| Dunes | 640×480 | 152.7 | 126.3 |
| Suburbs | 1024×768 | 96.6 | 94.7 |
| Dunes | 1024×768 | 128.3 | 115.9 |

Source: https://www.pcstats.com/articles/914/6.html — These demos are *light* scenes (Dunes demo ≠ the arena fight at peak), so treat as upper-bound era numbers, not fight numbers.

**iXBT 3Digest (2002) methodology** — the era's standardised GPU test suite used **TSE v1.05, Grand Cathedral demo, Quality settings, S3TC OFF**, on Athlon XP 2000+ / Pentium 4 2.2 GHz testbeds at 1024×768–1600×1200 (results published as diagrams; the numbers are not machine-readable in the archived text — methodology sourced, figures **[not extracted]**): http://ixbtlabs.com/articles/digest3d/index.html

**AnandTech forum archive of period timedemo posts (Valley of the Jaguar, TSE)** — a GeForce 3 Ti 200 (overclocked) on an Athlon XP @1.67 GHz, 1024×768×32 Quality: **48.5 fps average, low peak 32.8 fps, low sustained 37.1 fps**; a GeForce 4 Ti 4400 on Athlon XP 1700+: 55.6 avg / 34.1 low peak / 38.3 low sustained. Source: https://forums.anandtech.com/threads/ge4-ti4600-fps-inferior-to-ge3-all-of-them.812905/page-2 — **This is the most decision-relevant period data point for the 3DS target:** on CPUs several times faster than one ARM11 core, TSE's own demo already *sustained-dips into the mid-30s*. The original game's lows, not its averages, are what a locked-30 port must beat.

**Modern retro-build synthesis (weaker source, flagged):** SpecPicks' period-rig guides report TFE at **45–75 fps, 1024×768 max, on a Pentium III 1.0 GHz + GeForce 3 Ti 200, "drops in big-enemy battles"**, and TSE `valley_of_the_jaguar` at 71 fps (Ti 500) vs 64 fps (Radeon 8500) on a P4 1.8 GHz. Sources: https://specpicks.com/reviews/pentium-iii-geforce-3-win98se-build-log-2026 and https://specpicks.com/reviews/geforce-3-ti-500-vs-radeon-8500-2001-showdown — editorial synthesis of period reviews, not first-party measurement; use only as corroboration of the period sources above.

### 4.2 Xbox version performance (2002)

No Digital Foundry-style measured retrospective exists for the OG Xbox version (DF's archive doesn't cover it; nothing equivalent found). What exists is period review testimony:

- GameSpot hands-on (pre-release): "dozens of enemies are still thrown at you in a single moment, and **there seems to be little to no effect on the frame rate**" — a preview claim, not a measurement. https://www.gamespot.com/articles/hands-onserious-sam/1100-2894787/
- GameSpot review (release): "you'll see the **frame rate take a hit when the action really heats up**". https://www.gamespot.com/reviews/serious-sam-review/1900-2897652/
- Game Chronicles review: the reviewer's PC "was less powerful than the Xbox and it **cranked out twice as many monsters on a single screen**" — a single reviewer's impression that the Xbox edit fields roughly half the PC's on-screen count; consistent with the audit's documented Xbox cuts (smaller/split levels for 64 MB) but **[UNVERIFIED] as a number**. http://www.gamechronicles.com/reviews/xbox/serious/body.htm — the same review also reports 60–90 s load pauses and mid-gameplay disc-access hitches on Xbox.

**Net:** Xbox ≈ variable, sub-PC-density, dipping in big fights — qualitatively the same performance *shape* the plan's §0.3 gate assumes for Nate's reference experience. No fps figure for the Xbox version is sourced anywhere found.

### 4.3 What the game's own quality knobs actually change (PRIMARY SOURCE)

From `SamTFE/Scripts/GLSettings/Default.ini` + `Initial.ini` (shipped scripts, identical system in TSE):

| Knob | Speed preset | Normal | Quality preset | What it does |
|---|---|---|---|---|
| `mdl_fLODMul` / `mdl_fLODAdd` | 1.2 / +1.0 (CPU <490 MHz); 1.1 / +0.5 above | 1.1 / +0.5 (<490 MHz only) | 1.0 / 0 (<490 MHz); 0.9 / −0.5 above | Scales model LOD switch distances — higher = cheaper models sooner. |
| `wld_iDetailRemovingBias` | 5 | 3 (initial) | 2 | Mip level at which world detail textures stop rendering (§3.2). |
| `gfx_iLensFlareQuality` | 2 | 3 (initial) | 3 | Flare quality tier. |
| `gfx_fEnvParticlesDensity` | 0.2 + CPUMHz/2000 (→0.3 + CPUMHz/1750) | 0.3 + CPUMHz/1750 (<490 MHz) | 0.4 + CPUMHz/1500, forced to 1.0 ≥490 MHz | **Environment particle density is literally a function of CPU MHz in the shipped presets** — at 804 MHz the Quality formula gives ~0.94, Speed ~0.6. |
| `gap_iTextureFiltering` | 21 (initial) | 21 | 22 | Texture filtering mode. |
| Shadows (`mdl_iShadowQuality`, `shd_i…` in Initial.ini) | — | quality 1, static/dynamic shadow sizes 8/7 | — | Shadow-map resolution/quality are cvars; the audit already established shadows scale to OFF in the game's own settings. |

The manual's own framing of the three add-on presets: "**Speed**: for lower rendering quality and higher speed / **Quality**: for higher rendering quality and lower speed" (TFE manual, archived: https://ia800309.us.archive.org/27/items/Serious_Sam_The_First_Encounter/Serious_Sam_The_First_Encounter.pdf).

**Takeaway for the port:** SE1's presets never touch spawn counts, AI, or simulation — *all* of Croteam's own scaling is presentational (LOD distance, detail textures, particles, flares, filtering, shadows). A 3DS "low" configuration built from these same knobs is fidelity-honest by construction; thinning hordes is not something the original ever did to itself (Serious difficulty goes the other way — §1.1).

---

## 5. The engine's own scaling systems (by design bounds)

### 5.1 Visibility: sector/portal traversal with ASER (SDK, PRIMARY DOC)

Serious Engine does **not** use a Quake-style BSP/PVS. The SDK's *Optimizing Rendering Performance* chapter describes it exactly:

- The world is built on one **zoning brush** whose **sectors** (groups of polygons) are visibility zones, linked by **portal polygons**; other polygons are occluders or non-occluding detail.
- Rendering starts from the sector(s) containing the camera, tests walls/portals for occlusion with **ASER — "advancing sorted edge rasterizer"** — and recursively adds sectors behind visible portals.
- "**Models are then rendered if the sector they are classified in is rendered**"; entities in an invisible sector "will not even be considered for rendering and will **spend 0 CPU time**" (rendering only — simulation still runs; the SDK is explicit this is a *rendering* saving).
- **Detail polygons** are excluded from visibility determination entirely (authoring guidance: anything that doesn't block view must be detail).
- **Mip-brushing**: brush geometry itself has LOD — a staircase's far mip is a plain slope; authors set the switch distance. Models used as architecture get "automatic LOD" the same way.
- **Mirrors/portals-as-surfaces**: a mirror re-renders everything visible through it — "results in 2x performance drop" (SDK's own warning).

Source: http://dmi-1407.bplaced.net/doc/pages/000%20Serious%20Engine%20SDK/001%20Serious%20Engine/002%20Optimizing%20Rendering%20Performance.html

**3DS implication:** open arenas (Dunes, Pyramid, Cathedral courtyard) are effectively *single-sector* spaces — portal culling buys almost nothing exactly where the hordes are, which is why the CPU spike (plan §2.4) is a *simulation* spike and the renderer spike uses an indoor/outdoor mix. Corridor levels (Cathedral's Corridor of Death is a chain of sectors) cull well.

### 5.2 LOD systems

- **Models:** up to 32 precalculated LODs per model, authored switch distances, runtime scaling via `mdl_fLODMul`/`mdl_fLODAdd`, and `mdl_iLODDisappear` (Initial.ini) governing far-end disappearance. (§2.1, §4.3.)
- **Brushes:** mip-brushing (§5.1).
- **Textures:** full mip chains + dynamic top-mip disposal + detail-layer shedding by mip bias (§3.2).
- **Shadows:** static/dynamic shadow-map size + quality cvars (§4.3).

### 5.3 Collision cost control (PRIMARY TESTIMONY)

Hunski (Ars, §1.2): projectiles/movers **cache their collision environment ~3–4 seconds ahead** and don't retest until something changes; collision geometry is approximated with **spheres, not boxes** ("a test with a cube is a really, really easy one" — the transcript's wording for the sphere/box approximation), which also enabled the multi-directional-gravity secret areas. This is the engine's answer to "hundreds of enemies × fast projectiles" on Pentium-era CPUs, and it's *in the shipped code the port inherits* — the single strongest structural reason the ARM11 spike is plausible.

### 5.4 Spawn-side bounds (from §1.1/§1.4 source)

- Group/delay drip-feed per spawner; `MaintainGroup` = authored simultaneous cap; `RespawnGroup` = waves gated on total group death.
- Mordekai: volley ≤9 + score-budget ("fuss") gate + minimum-alive fallback (~6).
- Serious difficulty: per-spawner opt-in doubling only.

### 5.5 What was looked for and NOT found in SE1 (do not import from later games)

- **Particle caps:** no global particle cap constant was found in the entity particle system headers (`SamTFE/Sources/EntitiesMP/Common/Particles.h` — effects are per-entity emitters with authored counts); the *scalable* particle control is the preset density cvar `gfx_fEnvParticlesDensity` (§4.3). A hard numeric cap is **[UNVERIFIED]**.
- **Projectile caps:** no cap found; projectiles are ordinary entities (`Projectile.es`, `Bullet.es`, `CannonBall.es`). **[UNVERIFIED — none located.]**
- **Corpse cleanup:** no "max corpses" setting exists in Classic SE1 (that knob belongs to Serious Sam 4's much later engine — do not cite it here). Enemy death in SE1 goes through gibbing/debris entities (`Debris.es`, `BloodSpray.es`); a corpse-persistence cap was **not located** in this pass. **[UNVERIFIED.]**
- **Entity activation/distance deactivation:** no distance-based *simulation* deactivation was found in docs/source read; the sector system gates *rendering* only (§5.1). Enemies are trigger/spawner-activated by level design, which is the de-facto activation system. **[No engine-level sim culling located.]**
- **Sound:** the audit already noted distant-enemy sound culling; `Summoner.es` shows per-entity 3D sound parameters (e.g. 1500/1000 falloff values) — no channel-count cap was located in this pass. **[UNVERIFIED, as in the audit.]**

---

## 6. Bottom line for Phase 0 (one paragraph)

The folklore is replaced by a three-layer answer: **(a)** Croteam designed for **100 simultaneous** and said so on the record; **(b)** the shipped spawn system (group/delay drip-feed, MaintainGroup caps, boss fuss budgets — all read from source) means real fights *sustain* far fewer, with the era's own guide putting arena combat at **~40 spawned at once, 30–50 being battled**; **(c)** level *totals* run 374–1,048+ per level and are irrelevant to frame cost except as pacing. The Phase 0 Dunes spike should therefore log against **100 as the fail-safe ceiling and ~50 as the expected peak**, and the plan's kill line (sim+anim >20 ms at "real peak") should be evaluated at both numbers. Period benchmarks say a 1.33–1.67 GHz x86 + GeForce 3 ran this engine at 75–153 fps in light demos but **sustained-dipped to ~33–38 fps in TSE's Jaguar demo** — the port's locked-30 target is calibrated to the original's *lows*, which is the right calibration.

---

## 7. Could not verify

1. **Exact simultaneous counts for any specific encounter.** No source (editor data, Croteam, community) publishes a measured max-alive figure for Dunes, the Pyramid waves, the Corridor of Death, Sierra de Chiapas, City of the Gods fights, or The Pit. The `.wld` spawn-table parse that would settle it (plan §2.4 item 1.1) requires extracting retail `.gro` data — the retail data is not in the local clones (only the free `SE1_10b.gro` engine pack is), and the downloads were handled read-only after an execution-risk flag, so no extraction was attempted even of that.
2. **Dunes level total kills** (any difficulty). Only the 100,000-second delayed-spawner anecdote is sourced.
3. **Per-model polygon counts** (player, Werebull, Kamikaze, Kleer, Bio-mechanoid, Ugh-Zan III) and per-model LOD counts actually shipped (the *system* allows up to 32; shipped counts per model are in the retail `.mdl` data).
4. **Per-level triangle counts and per-level texture footprints** for every level — no published source; requires the retail data + engine tooling.
5. **decino's per-level true-maximum table** (TFE) — the video research exists and is credited by the Max% community, but its transcript/numbers were not machine-readable in this pass; only the Sacred Yards (374) and Metropolis (1,045) figures were corroborated through other sources.
6. **Xbox version frame-rate figures** — no measured source exists; only qualitative period reviews.
7. **iXBT 3Digest Grand Cathedral fps figures** — methodology verified; the results are chart images in the archive, not extractable text in this pass.
8. **Hard caps** for particles, projectiles, corpses, and simultaneous audio channels in SE1 — none located (§5.5); absence of evidence here is not proof of absence in the full source.
9. **The TSE "werebull stampede" as a specific authored encounter with a count** — the famous stampedes are emergent from the wave arenas in §1.4; no distinct sourced count exists.
10. **Whether `tex_i…Size` values are log2 exponents in all engine paths** — the values (9/8/7) and the power-of-two texture discipline are sourced; the exact exponent interpretation was not confirmed from the texture code in this pass (Texture.h confirms 4 B/texel and mip-disposal, not the size-cvar semantics).

---

## 8. Final table — named worst encounters, best-evidence counts

| Encounter | Total spawns (sourced) | Max simultaneous — best evidence | Evidence quality |
|---|---|---|---|
| **TFE — Dunes arena** | [UNVERIFIED] (level total unknown; two spawners delayed 100,000 s) | ~40 per wave; sustained ≈30–50 (era guide's general arena figures); design ceiling 100 | Guide testimony + source spawn mechanics; no Dunes-specific count |
| **TFE — Great Pyramid, pre-boss waves** | ≈330 across 4 sequential waves (~130 Kleer / ~100 Werebull / ~70 Bio-mechanoid / ~30 Kleer) | ≤ wave total by construction; drip-fed, so realistically well under 130 — **[exact UNVERIFIED]** | Walkthrough-tradition wave totals (secondary) |
| **TFE — Great Pyramid, Ugh-Zan III chase + boss** | Boss + trickle reinforcements on the run; boss arena itself has no reinforcement spawners | Low — boss + handful of chasers **[UNVERIFIED count]** | Wiki structure description |
| **TSE — Grand Cathedral, Corridor of Death** | ≈500 (almost half of the level's 1,048, Normal) | [UNVERIFIED] — sequential sector-by-sector waves; the level's true peak-load section | Single-source family (TV Tropes) for totals |
| **TSE — Grand Cathedral, Mordekai boss arena** | Boss summons are open-ended (fuss-gated), plus level total above | **Volley ≤9 per 3 s; score-budget ("fuss") gate 10,000→60,000; minimum-alive fallback ≈6** — simultaneous is budget-capped **[exact count UNVERIFIED, mechanism PRIMARY]** | **Engine source (`Summoner.es`)** |
| **TSE — City of the Gods fights** | 616 (whole level, Serious) | Signature traps are 1–3 at a time (3 Bio-mechanoids sequential; 1 Werebull) | Contemporary play diary + total from guide comment |
| **TSE — Sierra de Chiapas** | [UNVERIFIED] | [UNVERIFIED] | — |
| **TSE — The Pit, Kukulkán arena** | [UNVERIFIED] | Phased damage-keyed support sets, escalating types; boss-plus-trickle structure **[count UNVERIFIED]** | Wiki/FAQ structure descriptions |
| **TSE — Werebull stampede / Kamikaze waves (generic)** | — (emergent from the arenas above) | [UNVERIFIED] — no distinct sourced count | FAQ qualitative only |
| **Engine-wide design target (all encounters)** | — | **100 on screen at once — Croteam's stated design goal**; ">50 on screen" in Croteam's contemporary preview claim | **Developer testimony (Ars War Stories) + period preview** |

*Prepared for the Serious Sam → New 3DS research dossier. Companion files: `~/workspace/serious-sam-audit.md`, `~/workspace/serious-sam-full-plan.md` (§2.4 spike design, §6.2/§6.3 budgets). No other file was edited.*
