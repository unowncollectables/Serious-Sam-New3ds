# Task 2 — Fork Decision D-A, Settled With Evidence (Round 2, hands-on)

**Question:** fork **tx00100xt/SeriousSamClassic** (maintained, two duplicated game trees) or the **fgsfdsfgs/Serious-Engine** line (single tree, devkitPro console ports)?
**Method:** both repos cloned fresh Dec 3, 2026 into `round2/tx` and `round2/fgs`; all numbers below measured on those clones (commands in `logs/`), not read from READMEs.

---

## 1. The duplication, measured (tx)

Per-directory comparison of `SamTFE/Sources` vs `SamTSE/Sources` (`diff -rq`, full output method in session log):

| Tree | TFE files | TSE files | Files differing | Only in TFE | Only in TSE |
|---|---|---|---|---|---|
| Engine | 470 | 470 | **4** | 0 | 0 |
| Entities | 142 | 141 | 3 | 1 | 0 |
| EntitiesMP | 163 | 163 | 5 | 0 | 0 |
| GameMP | 27 | 30 | 9 | 0 | 3 |
| GameGUIMP | 44 | 44 | 3 | 4 | 4 |

- **Total code size (`.cpp`+`.h`+`.es`, `wc -l`):** tx = **1,326,021 lines across both trees**; SamTFE tree alone 663,370; SamTSE tree alone 662,651. The two trees are ~99% the same code carried twice.
- **`FIRST_ENCOUNTER` sites:** 67 occurrences across 23 files (both trees combined) — consistent with Round 1's "~30 sites" per tree.
- **Interpretation (this corrects the emotional framing of Round 1):** the trees have *barely diverged* — 24 differing files across the five main trees, concentrated in GameMP (the real per-game logic: Player, MusicHolder, HUD-adjacent code). The "every fix twice" cost is therefore **not** divergent-codebase maintenance; it is a *copy-the-patch* chore with a small conflict surface (the 24 files). It is real, permanent, and boring — roughly: any Engine fix must be applied, compiled, and CI'd twice, and the two copies *will* silently drift if discipline lapses (they already differ in 4 Engine files — e.g. version/platform details — which is how drift starts).

## 2. The single tree, measured (fgs)

- **One `Sources/` tree: 576,397 lines** — less than either tx tree alone is *not* true (tx per-tree 663k includes tools/editor duplication differences), but the point stands: one tree serves both games.
- **Game selection is a real, tested switch:** `option(TFE "Compile a The First Encounter version" FALSE)` tested at 7–8 sites in `Sources/CMakeLists.txt` (master: lines 244–1077; psvita branch: lines 310–1161). This is exactly the compile-time gate a merged tx would have to invent — **fgs already did the TSE-merge work** that Round 1 priced as a hypothetical spike for tx (decision D-D).
- **Branch reality (corrects "fgs is stale"):** `master` HEAD is 2020-05-12 ("switch: fix gcc10 build") — stale. But the **`psvita` branch HEAD is 2025-12-17** ("psvita: fix touch input in NETRICSA") — actively maintained two weeks ago, with `build-psvita.sh` and `build-switch.sh` in-tree. The live fgs line is the psvita branch, not master.
- **tx HEAD:** 2026-01-14 ("Fix github action build"), single `main` branch, GitHub Actions CI present (`.github/workflows/cibuild.yml`). tx is maintained *in the open, on the default branch, with CI* — the strongest maintenance posture of the two.

## 3. Platform-backend structure — what a 3DS platform dir looks like in each

**fgs (single tree, platform-as-#ifdef):**
- Platform support is woven through the single `Sources/CMakeLists.txt` as toolchain blocks: `SWITCH_LIBNX` appears at ~10 sites (lines 61–1045), adding `-D__SWITCH__`/`-DPLATFORM_SWITCH`, swapping source lists and link libs per platform. `build-switch.sh` sources `$DEVKITPRO/switchvars.sh` and uses the devkitPro CMake toolchain — **the same build-system family a 3DS (devkitARM) target would use**, and its script even documents the host-Ecc-first dance ("run another build script first to at least get a ecc binary for your host platform").
- Engine code touches platform macros in very few places (`PLATFORM_*` grep over `Sources/Engine` hits essentially `Base/Base.h` on master) — platforms are a *build-system* concern in this line, not an engine-code concern. A 3DS target = a new toolchain block + a new Gfx/Sound backend, following the Switch/Vita pattern file-for-file.
- The repo root is itself a runnable game directory (`SE1_10.gro`, `SE1_minimum.gro`, `Scripts/`, `Data/`, `Levels/` in-tree) — the free-scaffolding pre-check needs no assembly.

**tx (duplicated trees, platform-as-CMake-options):**
- Platform flavour is expressed as CMake options inside each game tree (`SamTFE/Sources/CMakeLists.txt`: `USE_ASM` (default TRUE), `PANDORA`, `PYRA`, `RPI4`, `USE_SINGLE_THREAD`, `USE_TREMOR`, `option(TFE)` at line 109 which Round 1 found untested in the top-level sense). Per-platform knowledge lives in the build scripts (`build-linux64.sh`, `build-appimage.sh`, flatpak/debian packaging) and in CI.
- A 3DS platform dir in tx means: add the platform **twice** (once per game tree), keep two CMake option sets in sync, and run two CIs. The Gfx backend itself is written once per tree but the trees' Gfx code is currently identical (Task 3 verified `Gfx_wrapper.h` is byte-identical across SamTFE/SamTSE), so the second application is a copy — cheap the first time, a drift risk forever.

## 4. Evidence table

| Criterion | tx00100xt | fgsfdsfgs | Edge |
|---|---|---|---|
| Maintenance posture | main branch, commit Jan 2026, GH Actions CI | live work on `psvita` branch, Dec 17 2025; master stale since 2020 | tx (visibility/CI), fgs (recency on its branch) |
| Tree structure | 2 trees, 1.326M LOC, 24 differing files in main trees | 1 tree, 576k LOC, `TFE` option tested at 7–8 sites | **fgs** |
| TSE story | Two executables (upstream shape) | One tree → two builds from one source (D-D pre-solved) | **fgs** |
| Console-port precedent in-tree | Pandora/Pyra/RPi CMake options | Working Switch + Vita devkitPro builds, maintained | **fgs** |
| 3DS platform work shape | New platform ×2 trees | New toolchain block ×1, following Switch/Vita pattern | **fgs** |
| Desktop/Linux packaging | AppImage, flatpak, debian, AUR | Minimal | tx |
| Fix-once discipline | Every engine fix applied twice; 4 Engine files already differ | Fix once | **fgs** |
| Risk | Drift between trees; double CI/build time | Single-maintainer branch risk; must fork the *psvita branch*, not master; fewer eyes | tx safer socially, fgs safer structurally |

## 5. Recommendation

**Fork the fgs line — specifically the `psvita` branch — as the 3DS baseline, and treat tx as the reference/upstream-oracle.**

Reasoning, in order of weight:
1. The D-A question was really "who pays the duplication tax forever?" Measured, the tax is not divergence (only 24 files differ) — it is *doubling every future platform task*, and the 3DS port is nothing but platform tasks. fgs's structure (one tree, tested `TFE` switch, platform-as-toolchain-block) is the structure the full plan's §1.5 already describes; Round 1 noticed the plan accidentally described fgs while choosing tx. Round 2 confirms that was not a coincidence — it's the right shape.
2. fgs has already solved, in production, the two structural problems the port faces: devkitPro console toolchains (Switch/Vita, maintained Dec 2025) and the TFE/TSE single-tree merge (D-D disappears).
3. tx remains valuable: it is the best-maintained desktop line and the natural oracle for "what does current upstream do" — the port should track tx's game-logic fixes by cherry-pick where the trees overlap (~99% of files), which the measured near-identity of the trees makes cheap.

**Caveat that must ride with the recommendation:** fgs's live line is one maintainer's branch. The fork should pin the psvita-branch commit, vendor it fully into Nate's repo (all-GitHub rule makes this natural), and not depend on upstream fgs continuing. That converts the social risk into a one-time import — after which the structure advantage is permanent and the maintenance risk is Nate's own, same as any fork.

*Cross-references: Task 1 (desktop build) used tx as the build subject — its build-system findings apply to tx's shape; the fgs tree's build was used for structure comparison. Task 3's GFX enumeration was done on tx but verified byte-identical for the wrapper header across both tx trees, and fgs carries the same wrapper files (`Sources/Engine/Graphics/Gfx_wrapper.*` present in fgs master listing).*
