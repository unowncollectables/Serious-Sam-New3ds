# Task 6 — New 3DS big-memory mode: evidence reconciliation + two-minute hardware test protocol

Round 2, hands-on. Purpose: close (or precisely bound) the Round 1
disagreement recorded as **R-NEW-1** in `../SYNTHESIS.md` — the dossier's
own streams disagreed on (a) whether the top New 3DS memory mode gives
**176 MB or 178 MB**, and (b) what it costs in HOME-Menu behaviour
(3dbrew-flavoured stream 4: applets reduced + a mode reboot; Copetti-
flavoured stream 5: the title boots **without the HOME Menu**). Desktop
evidence can settle (a) and most of the mechanism; only hardware settles
(b). This file does the desktop half and writes the exact hardware half.

---

## 1. The two naming systems — most of the confusion lives here

There are **two different enumerations** that both get called "the memory
mode", and Round 1's streams were each looking at a different one:

1. **Exheader system mode** — per-title, set at build time in the NCCH
   extended header (RSF `SystemMode` for Old 3DS, `SystemModeExt` for
   New 3DS). This is what a CIA requests.
2. **Config-memory `APPMEMTYPE`** — the value the kernel/NS actually
   instantiates at boot/launch, visible in the FCRAM layout table. NS
   translates the exheader request into an APPMEMTYPE, rebooting the
   console into the matching layout when it differs from the current one.

They are related but **not numerically equal** (exheader Dev1 = 2,
APPMEMTYPE Dev1-equivalent = 7 on New 3DS). Any sentence that says
"APPMEMTYPE mode" without saying which enumeration it means is
un-citable — that includes, on a strict reading, both Round 1 streams.

## 2. Evidence, source by source

### 2.1 libctru exheader definitions (cloned source — primary)

`downloads/libctru/libctru/include/3ds/exheader.h`, `SystemMode` enum:

```c
SYSMODE_O3DS_PROD = 0,  ///< 64MB of usable application memory
SYSMODE_N3DS_PROD = 1,  ///< 124MB of usable application memory. Unusable on O3DS
SYSMODE_DEV1      = 2,  ///< 97MB/178MB of usable application memory
SYSMODE_DEV2      = 3,  ///< 80MB/124MB of usable application memory
SYSMODE_DEV3      = 4,  ///< 72MB of usable application memory. Same as "Prod" on N3DS
SYSMODE_DEV4      = 5,  ///< 32MB of usable application memory. Same as "Prod" on N3DS
```

(Paired numbers are Old3DS/New3DS.) The same header places the fields:
`ExHeader_Arm11CoreInfo` carries `n3ds_system_mode : 4` and
`o3ds_system_mode : 4`, plus `use_cpu_clockrate_804MHz : 1` and
`enable_l2c : 1` — i.e. memory mode, 804 MHz and L2 are sibling bits in
one exheader struct, set together via RSF.

### 2.2 3dbrew ExHeader page (web, checked this round)

https://3dbrew.org/w/index.php?title=NCCH/Extended_Header&oldid=12959
(latest revision, Nov 2025) — Flag2 bits 0–3, **New3DS System Mode**:

| Value | Name | Usable app memory |
|---|---|---|
| 0 | Legacy (use Old3DS system mode) | layout = N3DS Prod, *reported* size reduced to the Old3DS figure |
| 1 | Prod | **124 MB** |
| 2 | Dev1 | **178 MB** |
| 3 | Dev2 | 124 MB ("Same as Prod?" in older revisions) |
| 4–7 | Undefined | "Same as Prod?" |

And the Old3DS table (Flag0 bits 4–7): 0 Prod 64 MB, 1 ?, 2 Dev1 96 MB,
3 Dev2 80 MB, (4 Dev3 72 MB, 5 Dev4 32 MB per libctru §2.1).
Constraint, verbatim in substance: *the exheader value must be ≤ the
AccessDesc value, otherwise the invalid-exheader error is returned* —
for homebrew CIAs both copies come from the same RSF, so this is
self-consistent; it only bites when repacking someone else's title.

### 2.3 3dbrew Memory layout page (web, checked this round) — the APPMEMTYPE table

https://www.3dbrew.org/w/index.php?title=Memory_layout&diff=next&oldid=10444
— FCRAM region layout by Configmem-APPMEMTYPE value:

| APPMEMTYPE | APPLICATION region | Notes |
|---|---|---|
| 0 | 64 MB (0x4000000) | default with regular (Old) 3DS kernel; used when type is not 2–5 |
| 2 | 96 MB | |
| 3 | 80 MB | |
| 4 | 72 MB | |
| 5 | 32 MB | |
| 6 | **124 MB** (0x7C00000) | **default on New 3DS**; the type used when the value is not 7 |
| 7 | **178 MB** (0xB200000) | APPLICATION base 0, SYSTEM shrinks to 0x2E00000 (46 MB), BASE 32 MB |

Verbatim context: *"Support for type 6/7 was implemented in NS with
8.0.0-18, these are only supported in the New_3DS ARM11-kernel… These
two types are the only ones supported by the New3DS kernel."*

So on New 3DS there are exactly **two** live layouts: APPMEMTYPE 6
(124 MB) and APPMEMTYPE 7 (178 MB). The extra 54 MB for type 7 comes
entirely out of the SYSTEM region (110 MB → 46 MB) — that shrinkage is
the mechanism behind every "applets unavailable/reduced" claim: the
applets and HOME-side services live in SYSTEM.

### 2.4 libctru runtime handling (cloned source — primary)

- **libctru never sets the mode.** Grep of the clone finds no APPMEMTYPE
  setter for the *current* process: the mode is fixed by the exheader
  before `main()` runs. The only APPMEMTYPE-adjacent API is
  `NS_RebootToTitle(u8 mediatype, u64 titleid, u8 appmemtype)`
  (`libctru/source/services/ns.c`, `include/3ds/services/ns.h` —
  "Reboots to a title… The memory type a title should be launched
  under"), which is precisely the reboot-into-a-mode mechanism: a title
  (or loader) asks NS to reboot the console and launch a title under a
  chosen type. This corroborates stream 4's "switching modes costs a
  system reboot into the mode at launch".
- **libctru sizes itself to whatever mode it booted in.**
  `libctru/source/system/allocateHeaps.c` (`__system_allocateHeaps`):
  queries the process resource limit (`svcGetResourceLimitLimitValues`,
  RESLIMIT_COMMIT — commented in code: *"for APPLICATION this is equal
  to APPMEMALLOC at all times"*), takes `remaining = maxCommit −
  currentCommit`, and splits it between the app heap and the linear heap
  (defaults: half/half, app heap capped at 24 MiB before spilling to
  linear, linear capped at 32 MiB, app heap finally capped at the
  96 MiB heap-area window `OS_HEAP_AREA_END − OS_HEAP_AREA_BEGIN`).
  **Practical consequence for the port:** the same binary automatically
  gets a bigger heap under Dev1 — no code change — but the *default
  split is wrong for a game*: a Serious port wants an explicit
  `__ctru_heap_size` / `__ctru_linear_heap_size` (the weak-symbol
  overrides this file exposes), because the auto-split parks tens of MB
  in the linear heap the engine will never use at that scale. This is
  also exactly the measurement the test build in §5 uses: log
  `maxCommit` and the resulting heap sizes under each mode.
- **.3dsx caveat (from stream 4, consistent with the above):** a .3dsx
  inherits its host title's mode. A .3dsx test of "178 MB" run under a
  124 MB host proves nothing. **The §5 test must be CIA builds.**

### 2.5 ioQuake3DS RSF (cloned source — the working precedent)

`downloads/ioQuake3DS/cia.rsf` (and identically `cia_oa.rsf`) — a
shipped, working New 3DS homebrew FPS port — requests the full profile:

```
SystemMode                    : 80MB   # Old3DS field: 64MB(Default)/96MB/80MB/72MB/32MB
SystemModeExt                 : 178MB  # Legacy(Default)/124MB/178MB
CpuSpeed                      : 804MHz
EnableL2Cache                 : true
CanAccessCore2                : true
```

Notes: (i) the RSF comment itself enumerates `SystemModeExt` as
**Legacy / 124MB / 178MB** — an in-the-wild, build-system-level
confirmation of the 178 figure, independent of 3dbrew; (ii) its Old3DS
`SystemMode: 80MB` = exheader Dev2, paired with New Dev1 — the RSF
spelling of "give me the big mode on each platform"; (iii) the same
codebase creates its render thread on core 2 on New 3DS
(`code/ctr/ctr_glimp.c`: `threadCreate(..., isN3DS ? 2 : 1, ...)`) under
`CanAccessCore2: true` — the core-2 precedent cited in task 5.
No other clone in `downloads/` contains a `SystemModeExt` (grep this
round: only ioQuake3DS's two RSFs) — it is the sole big-profile
precedent in the local evidence set, and it is a strong one: this title
installs and runs on retail CFW hardware with these exact values.

### 2.6 Copetti (the 176 MB / no-HOME-Menu claim)

Copetti's 3DS OS write-up (cited by stream 4/5 as
https://blink.copetti.org/writings/consoles/nintendo-3ds/operating-system/)
is the source of both disputed numbers: "up to **176 MB**" via
`APPMEMTYPE`, and (per stream 5's reading) the big mode booting the
title **without the HOME Menu**. Assessment:

- **176 vs 178:** every primary source this round — libctru's header
  (§2.1), 3dbrew's exheader table (§2.2), 3dbrew's FCRAM table where
  0xB200000 = 178.0 MiB exactly (§2.3), and ioQuake3DS's RSF comment
  (§2.5) — says **178**. No primary source says 176. 176 is best
  explained as a secondary-source rounding/derivation (e.g. 178 MB
  minus ~2 MB of reservations, or a MiB/MB slip propagated by copying).
  **Verdict: the mode is 178 MB; 176 survives only as a conservative
  self-imposed budget cap, and documents should say which they mean.**
- **"Without the HOME Menu":** no primary source this round states that
  the HOME Menu is absent in APPMEMTYPE 7. What the primary sources do
  support: the SYSTEM region shrinks to 46 MB (§2.3), dev-unit
  documentation for snake Dev1 says **"No browser/Miiverse"** (stream 4,
  citing 3dbrew's dev-unit software page), and mode switches reboot via
  NS (§2.4). "HOME Menu doesn't run *while the title runs*" is true of
  every 3DS title (HOME is suspended, not concurrent) — Copetti's
  phrasing appears to elevate that, plus the applet loss, into "boots
  without HOME Menu". Whether **HOME suspend/resume still works** in
  Dev1 — the thing the port actually depends on — is *not* answered by
  any source read this round. That is the genuine residual unknown, and
  it is exactly what §5 measures.

## 3. Reconciled enumeration

**Exheader system modes** (libctru + 3dbrew, agreeing):

| Value | Name | Old 3DS app RAM | New 3DS app RAM |
|---|---|---|---|
| 0 | Prod (O3DS) / Legacy (N3DS field) | 64 MB | follows Old3DS field; layout = Prod, reported size reduced |
| 1 | N3DS Prod | — (unusable on O3DS per libctru) | **124 MB** |
| 2 | Dev1 | 96 MB (libctru comment says 97 MB — see §4) | **178 MB** |
| 3 | Dev2 | 80 MB | 124 MB |
| 4 | Dev3 | 72 MB | = Prod (124 MB) per libctru |
| 5 | Dev4 | 32 MB | = Prod (124 MB) per libctru |
| 6–7 (N3DS field) | Undefined | — | "Same as Prod?" per 3dbrew |

**APPMEMTYPE (kernel/boot-time, New 3DS kernel):** only **6 = 124 MB**
(default) and **7 = 178 MB** exist. NS maps the exheader request to one
of these at launch, rebooting if the running layout differs.

**What Dev1/178 costs (evidence-supported):** SYSTEM region 110 MB →
46 MB; browser/Miiverse-class library applets unavailable (dev-unit
docs via stream 4); a reboot into the mode at launch when coming from a
124 MB session (NS mechanism, §2.4); New-3DS-only (an Old 3DS applies
its own field instead — ioQuake3DS pairs it with 80 MB).

**What remains genuinely unknown from desktop evidence:** HOME-button
suspend/resume behaviour and exit-to-HOME under APPMEMTYPE 7 on a
*retail CFW* unit (all hard statements trace to dev-unit docs or
secondary summaries), and whether any *specific* applet the port might
want (e.g. software keyboard) survives the SYSTEM shrink.

## 4. Residual contradictions, flagged precisely

1. **176 vs 178 — RESOLVED in favour of 178** (§2.6). Four primary
   sources vs one secondary. Remaining action is editorial: plan/budget
   tables should re-base to 178 or explicitly label 176 as a cap.
2. **libctru's "97MB/178MB" for Dev1** (§2.1) vs 3dbrew's Old3DS Dev1 =
   96 MB and APPMEMTYPE 2 = 96 MB. A 1 MB discrepancy in a code comment,
   Old-3DS-side only, immaterial to a New-3DS-only port — flagged, not
   resolved; do not quote either Old3DS figure without the other.
3. **Dev2 on New 3DS:** current 3dbrew says flatly 124 MB; older 3dbrew
   revisions hedged ("Same as Prod?"); libctru says 124 MB. Treated as
   124 MB. Undefined values 4–7 in the *New3DS field* remain
   "Same as Prod?" — unresolved and irrelevant (never request them).
4. **HOME behaviour in Dev1 — UNRESOLVED from sources.** Stream 4
   (applets reduced, HOME suspend "still works") vs stream 5/Copetti
   (boots without HOME Menu). Neither cites a retail-hardware test.
   Settled only by §5.
5. **Reboot-at-launch user experience:** sources establish the NS reboot
   mechanism but not its visibility/duration on CFW (does the user see a
   black-screen bounce? how long?). §5 logs it observationally.

## 5. The two-minute hardware test protocol (for Nate)

Settles contradiction #4 (and confirms #1 on his actual unit). Two CIA
builds of one trivial test program; ~2 minutes on the 3DS once
installed. This extends the Build 0 log lines already called for in
`../SYNTHESIS.md` — it does not replace the SD-throughput and code-size
lines.

### 5.1 Build contents (build both from the same source)

One minimal libctru program ("memprobe") that, in order: initialises
`apt`, `gfx`, `ndsp` (cheap init only), logs everything in §5.3 to
`sdmc:/memprobe.log` (append, with a build tag per run) *and* to the
top-screen console, then waits for button input (START = clean exit,
HOME handled by the system). Log lines must flush per line (open/write/
close per line is fine at this size) so a hang or forced power-off
doesn't lose the record.

- **Build A — control.** RSF: `SystemModeExt: 124MB`,
  `CpuSpeed: 804MHz`, `EnableL2Cache: true`, `CanAccessCore2: true`.
  Log tag `MEMPROBE-A-124`.
- **Build B — test.** Identical except `SystemModeExt: 178MB`.
  Log tag `MEMPROBE-B-178`.
- Both: distinct title IDs, installed side by side as CIAs (FBI).
  **CIA only — .3dsx invalidates the test (§2.4).**
- In both builds set explicit heap overrides
  (`__ctru_heap_size` / `__ctru_linear_heap_size` weak symbols) to the
  *same* modest values (e.g. 16 MiB / 8 MiB) so the auto-split (§2.4)
  doesn't confound the free-memory reading; the log reports the
  resource-limit numbers *before* heap allocation as well as after.

### 5.2 Steps (Nate, on the 3DS — target ≤ 2 minutes of his time)

1. Install both CIAs with FBI (done once, ahead of the timed part).
2. From HOME, launch **Build A**. Note anything unusual about the
   launch itself (black screen length, any reboot-like bounce).
   Wait for the "READY — press HOME" line on screen (~seconds).
3. Press **HOME**. Observe: does the HOME Menu appear? Does suspend
   work (game visibly frozen behind the menu)? Press HOME again /
   resume. Then re-launch focus and press **START** to exit cleanly;
   confirm you're back at HOME.
4. Launch **Build B**. Same observations: launch behaviour first
   (any reboot bounce — start counting when the icon is tapped),
   wait for READY.
5. Press **HOME**. Observe: HOME Menu appears or not; suspend works or
   not; resume works or not. Try opening the **browser applet** icon
   from HOME while B is suspended (one tap; note opens / errors /
   unavailable — do not troubleshoot it).
6. Resume B, press **START**, confirm clean exit to HOME.
7. Send Ghost `sdmc:/memprobe.log` (both runs are in the one file) plus
   one line of his own words per build: "HOME worked / HOME didn't /
   launch bounced".

### 5.3 What each build logs

```
tag, build RSF SystemModeExt requested
osGetSystemModel / aptGetSystemModel-equivalent line (New 3DS confirm)
svcGetResourceLimitLimitValues  RESLIMIT_COMMIT  (== APPMEMALLOC)   <-- the mode verdict number
svcGetResourceLimitCurrentValues RESLIMIT_COMMIT (at start, after init)
__ctru_heap_size, __ctru_linear_heap_size actually allocated
linearSpaceFree() / linear heap free after init
malloc'd-test: largest single malloc that succeeds (binary probe, capped at remaining)
env/APT: aptIsHomeAllowed() or equivalent APT status if exposed
elapsed ms: main() start -> READY line
"READY" marker, then post-resume marker with timestamp when START is pressed
     (proves the process survived suspend and resumed)
clean-exit marker after apt/gfx/ndsp exit
```

Expected values: Build A `APPMEMALLOC ≈ 124 MiB` region commit;
Build B `≈ 178 MiB`. If B reports ~124, the mode request did not take
(RSF/AccessDesc mismatch — see §2.2) and the run is invalid, not a
negative result.

### 5.4 Decision table

| Result | Port adopts |
|---|---|
| B reports ~178 MB **and** HOME suspend/resume works **and** clean START exit | **Dev1 / 178 MB profile as the shipping default** (ioQuake3DS RSF values as-is). Browser/Miiverse loss accepted (port uses neither). Re-base budget tables to 178. R-NEW-1 closed. |
| B reports ~178 MB, HOME suspend works, but browser/applet launch errors while suspended | **Dev1 / 178 MB still adopted.** Applet loss matches dev-unit docs; port must simply never call a library applet (use an in-engine software keyboard if text entry is ever needed). Note it in the plan and move on. |
| B reports ~178 MB but **HOME does nothing / suspend broken / resume hangs** | **Decision point for Nate, with a default:** default to **124 MB Prod** for the shipping profile (HOME behaviour is a standing port assumption — suspend, exit-to-HOME, his other ports' habits) and treat 178 MB as a possible later opt-in "big mode" build variant only if a real level ever proves it needs >124 MB. Do not silently ship a build that traps the player. |
| B **fails to boot, black-screens, or the launch visibly reboots and fails** | 178 MB is dead on this unit/firmware: **124 MB Prod adopted**, R-NEW-1 closed the other way, and ioQuake3DS's RSF becomes a "works on *some* setups" data point to re-check (its title may rely on a loader path this test didn't replicate — record firmware/Luma versions from Nate's unit in the log header before concluding). |
| B reports ~124 MB (request ignored) | Test invalid, not a verdict. Fix the RSF/AccessDesc pair (both must carry Dev1, §2.2), rebuild B, rerun steps 4–6 only. |
| A (control) misbehaves in any of the above ways | The test program or the unit is at fault, not the memory mode. Fix A first; no conclusion about B is drawn. |

## Sources

- `downloads/libctru/libctru/include/3ds/exheader.h` — `SystemMode` enum (64/124/97-or-178/80-or-124/72/32 MB), `ExHeader_Arm11CoreInfo` bitfields (804 MHz, L2, both system-mode fields).
- `downloads/libctru/libctru/source/system/allocateHeaps.c` — resource-limit-driven heap sizing; comment equating RESLIMIT_COMMIT with APPMEMALLOC; weak `__ctru_heap_size` / `__ctru_linear_heap_size` overrides.
- `downloads/libctru/libctru/source/services/ns.c` + `include/3ds/services/ns.h` — `NS_RebootToTitle(mediatype, titleid, appmemtype)`.
- `downloads/ioQuake3DS/cia.rsf`, `cia_oa.rsf` — `SystemModeExt: 178MB`, `SystemMode: 80MB`, `CpuSpeed: 804MHz`, `EnableL2Cache: true`, `CanAccessCore2: true`; `code/ctr/ctr_glimp.c` core-2 render thread.
- 3dbrew, NCCH/Extended Header (latest rev., Nov 2025): https://3dbrew.org/w/index.php?title=NCCH/Extended_Header&oldid=12959 — New3DS mode table (Legacy/124/178/124), AccessDesc ≤ rule.
- 3dbrew, Memory layout: https://www.3dbrew.org/w/index.php?title=Memory_layout&diff=next&oldid=10444 — APPMEMTYPE FCRAM table (type 6 = 124 MB default on New 3DS, type 7 = 178 MB / 0xB200000, SYSTEM 46 MB), NS 8.0.0-18 note.
- Copetti, Nintendo 3DS operating system write-up (secondary; source of the 176 MB figure and the no-HOME-Menu phrasing): https://blink.copetti.org/writings/consoles/nintendo-3ds/operating-system/
- Round 1: `../stream4-3ds-ground-truth.md` §6.1, `../stream5-plan-stress-test.md` (176 MB/Copetti reading), `../SYNTHESIS.md` R-NEW-1.
