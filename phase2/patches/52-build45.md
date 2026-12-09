# Patch 52 — Build 45 (v1.45.0): stage only what a draw uses, drop broken draws

Status: **source only; Gfx_wrapper.cpp (with Gfx_wrapper_CTR.cpp) and Gfx_CTR.cpp compile for ARM11 (not linked).** Verdict input: `phase2/hardware-verdict-build44.md`.

Delta vs build44:
1. `ctr_DrawElements`: the indices are scanned once. Only `[min..max]` is staged, and the indices are rebased. For a model drawn surface by surface this cuts staging from N whole copies to one slice per surface.
2. The same scan drops any draw with an index at or past `GFX_ctVertices` (`B45 BADIDX`). The staging loop drops any draw with a NaN/inf or >1e7 position (`B45 BADPOS`). Both lines name the bound texture and dimensions.
3. Per frame volume receipt: frames that stage over 1 MB print `B45 HEAVY` (draws, vertices handed vs staged, indices, the largest draw and its texture, running bad counts).
4. The W44 census now fires only while GPU work is pending (num≠last), up to 3 times.
5. `Sam3DSBuild.h`: 45; packaging renamed.

Falsifiers:
- `BADIDX` or `BADPOS` lines appear and the explosion and freeze are gone: convicted, and the texture named is the asset to chase.
- No BAD lines, no HEAVY lines, still explodes: the corruption is upstream of the wrapper's checks (engine-side transforms). Read W44CENSUS.
- HEAVY lines with `vtx_staged` ≪ `vtx_handed`: item 1 is doing the work; if it still freezes, the census names the stuck entries.
