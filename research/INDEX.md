# Serious Sam Classic → New 3DS — Deep Research Dossier

**Compiled:** Dec 3, 2026 (overnight research programme commissioned by Nate)
**Start here:** [SYNTHESIS.md](SYNTHESIS.md) — the wake-up document: verdict, what changed, risks, and what Phase 0 Build 0 should now be.
**Foundation documents (pre-existing, NOT edited by this programme):** `~/workspace/serious-sam-audit.md`, `~/workspace/serious-sam-full-plan.md`

## Stream files

| File | Stream | One-line summary |
|---|---|---|
| [stream1-source-deep-dive.md](stream1-source-deep-dive.md) | Source deep dive | The GFX seam is a 50-pointer function table with a state cache; a null backend already exists upstream; shadows are CPU shadowmaps + planar projections, not GPU shadow mapping; Ecc supports a prebuilt host binary (`-DECC=`). |
| [stream2-port-precedents.md](stream2-port-precedents.md) | Port precedent teardowns | No port anywhere blames entity logic — every complaint is dynamic lights, shadowmaps, GPU load, or I/O. notaz's NEON work was render-adjacent (BSP tests, texcoord loop, ray casting), and its non-NEON half transfers to ARM11 intact. No numeric fps exists for any low-end port. |
| [stream3-performance-evidence.md](stream3-performance-evidence.md) | Performance evidence | Folklore replaced: Croteam's design ceiling is 100 simultaneous (Hunski, Ars Technica); shipped spawner mechanics (drip-feed, MaintainGroup caps, boss "fuss" budgets) sustain ~30–50 in real fights. Level totals (374–1,048) are pacing, not frame cost. |
| [stream4-3ds-ground-truth.md](stream4-3ds-ground-truth.md) | 3DS ground truth | Plan's platform claims mostly confirmed, six corrections: 6 TEV stages (fog is free), ~178 MB per 3dbrew (not 176), VRAM texture budget ~4 MiB but FCRAM textures are legal, NDSP format is DSP-ADPCM (no DSP Vorbis), stereo measured at +20% in homebrew precedent, apps get cores 0 + 2 + ~30% of 1. |
| [stream5-plan-stress-test.md](stream5-plan-stress-test.md) | Plan stress-test | Adversarial ledger over the full plan: 0 clean CONFIRMED of the ten assigned, 2 BROKEN (music premise; TSE-as-one-binary), 8 WEAKENED — most corrections land in the port's favour (shadows, mirrors, VFS seam), three land against it (TSE pricing, per-tick budgets, Build 0 premise). |

## Downloads (what was pulled, and from where)

All under `downloads/` in this folder. Nate explicitly authorised downloads for this programme. Repos were read as source; retail game data was **not** downloaded (only the free `SE1_10.gro`/`SE1_10b.gro` packs that ship inside the repos).

| Folder | Source | Used by |
|---|---|---|
| `Croteam-official_Serious-Engine` | github.com/Croteam-official/Serious-Engine @ b408e88 | Streams 1, 3, 5 |
| `tx00100xt_SeriousSamClassic` | github.com/tx00100xt/SeriousSamClassic @ 80b9893 | Streams 1, 2, 3, 5 |
| `ptitSeb_Serious-Engine` | github.com/ptitSeb/Serious-Engine @ e6d0536 | Streams 2, 5 |
| `fgsfdsfgs_Serious-Engine` | github.com/fgsfdsfgs/Serious-Engine @ 13c4a1a | Streams 2, 5 |
| `aarcangeli_Serious-Sam-Android` | github.com/aarcangeli/Serious-Sam-Android | Stream 2 |
| `Skyrimus_Serious-Sam-Android` | github.com/Skyrimus/Serious-Sam-Android | Stream 2 (working tree was unpopulated at inspection — flagged in stream 2; covered via its aarcangeli ancestor + changelog) |
| `citro3d` | github.com/devkitPro/citro3d | Stream 4 |
| `libctru` | github.com/devkitPro/libctru | Stream 4 |
| `ioQuake3DS` | github.com/masterfeizz/ioQuake3DS | Stream 4 |
| `3ds-examples` | github.com/devkitPro/3ds-examples | Stream 4 |

## Method note

Streams read cloned trees by direct file reading. Two streams reported that an execution-risk notice attached to the cloned trees barred running scripted tree searches (grep/git/build) inside them; those streams worked by reading individual files, so tree-wide LOC totals and an exhaustive asm census remain undone (listed as unverified in the synthesis). Nothing in this dossier was built or executed.
