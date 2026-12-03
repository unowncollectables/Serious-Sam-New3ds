# PACKAGING STATUS — Serious Sam 3DS, Phase 1 Build 1 (Lane 3)

State as of 2026-12-03: **everything around the ELF is ready and dry-run
verified. The only missing input is Lane 1's engine ELF.** The moment
`ssam-tfe` lands, packaging is one command:

```
phase1/build1/packaging/build-cia-build1.sh        # auto-finds the ELF in
                                                   # phase1/build1/engine-build/
# or explicitly:
phase1/build1/packaging/build-cia-build1.sh /path/to/ssam-tfe
```

Outputs: `builds/sam3ds-BUILD1-178.cia` + `builds/sam3ds-BUILD1-178.3dsx`.

## Deliverables in this folder

| File | What it is |
|---|---|
| `build-cia-build1.sh` | ELF → CIA + .3dsx, same makerom flow as `repo/build0/build-cia.sh` |
| `sam3ds-build1-178.rsf` | Build 1 RSF: Build 0's proven 178 MB RSF with only title/product/UniqueId changed |
| `sd-layout-build1.md` | SD layout for Nate — same `sdmc:/sam3ds/` folder as Build 0, one copy step |
| `test-card-build1.md` | Nate's ~2-minute hardware test, house style of `phase0/test-card-build0.md` |
| `dist/` | Packaging intermediates (the generated `.icn` lands here when the script runs) |

## Title ID choice (documented per tasking)

Build 0 consumed the first two slots of the port's UniqueId block:

| Build | UniqueId | Product code | Full title ID |
|---|---|---|---|
| Build 0, 178 MB probe | 0x53A00 | CTR-P-SAM0 | 0x00040000053A0000 |
| Build 0, 124 MB control | 0x53A01 | CTR-P-SAM1 | 0x00040000053A0100 |
| **Build 1 (this)** | **0x53A02** | **CTR-P-SAM2** | **0x00040000053A0200** |

Next sequential slot — no collision with either Build 0 CIA, so Build 1
installs *alongside* the known-good probe instead of overwriting it, and
future builds continue 0x53A03, 0x53A04, … in order.

## Dry-run results (2026-12-03, no ELF required)

- **Script syntax**: `bash -n` clean. shellcheck is not installed on this VM;
  the script was reviewed by hand instead (quoted expansions, `set -euo
  pipefail`, no unguarded globs). It validates its inputs before doing any
  work: ELF presence + ARM-ELF check via `file`, and executable checks on
  makerom / smdhtool / 3dsxtool.
- **Missing-ELF behaviour**: running the script with no ELF present exits 1
  with a clear message naming where Lane 1's output belongs and how to pass
  a path explicitly. No partial outputs are produced.
- **Tools verified present and runnable**:
  - makerom: `tools/project_ctr/makerom/bin/makerom` — runs, reports
    CTR MAKEROM v0.19.0 (the same binary that built Build 0's CIAs).
  - smdhtool and 3dsxtool: `/opt/devkitpro/tools/bin/` — present, executable.
  - bannertool: still unavailable — Build 1 ships bannerless, exactly like
    Build 0, which installed fine via FBI.
- **RSF verified**: `diff` against `repo/build0/sam3ds-178.rsf` shows
  exactly three changed lines (Title, ProductCode, UniqueId) — the proven
  178 MB profile (SystemModeExt 178MB, 804 MHz, L2, core 2, service list,
  SVC list) is byte-identical otherwise.
- **End-to-end flow verified with a stand-in ELF**: every command the
  script runs was executed against Build 0's own ELF
  (`repo/build0/dist/BUILD0-178.elf`, same toolchain/specs family) with
  outputs redirected to `/tmp` — smdhtool produced the .icn from
  `repo/build0/icon.png`, 3dsxtool produced a .3dsx, and makerom produced a
  140,224-byte CIA using the **Build 1 RSF**. Byte inspection of that CIA
  confirms title ID `0x00040000053A0200` and product code `CTR-P-SAM2`
  embedded, with no trace of Build 0's identity. The stand-in outputs were
  kept out of `builds/` on purpose — **no file in `builds/` is a Build 1
  artifact yet**, so nothing there can be mistaken for the real thing.
- **Data file confirmed**: `builds/SE1_10b.gro` (2,783,834 bytes) is present
  from Phase 0 and is the file re-supplied loose alongside the Build 1 CIA.
  It is not, and will not be, inside any package.

## Blocked on the ELF (explicit list)

1. The real `builds/sam3ds-BUILD1-178.cia` and `.3dsx` — cannot exist until
   Lane 1's `ssam-tfe` links. Nothing else is outstanding.
2. One assumption to confirm when the ELF lands: that it is a plain
   devkitARM ELF linked with `-specs=3dsx.specs` (per the Phase 1 plan).
   The script's ARM-ELF check plus the makerom run will surface any
   mismatch immediately; the stand-in run proves the flow itself.
3. The test card's "menu reached" log marker wording follows Lane 2's
   startup-glue conventions for `build1.log`; if Lane 2's final log format
   differs, only the checklist wording in `test-card-build1.md` needs a
   touch-up — packaging itself is unaffected.
