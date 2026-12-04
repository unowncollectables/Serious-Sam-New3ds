# Sam Build 13 hardware verdict — Nate's run, Dec 4, 2026

**The guard worked — 25 catches, load survived entity #141 —
then died at entity #1145 on a header the guard's arithmetic
laundered into legality.** Full analysis:
`crash-analysis-build13.md` (dump 28, symbolicated against the
Build 13 ELF; independently verified by Lane A-verify with
zero refutations).

- FREEGUARD fired exactly 25 times (its log cap; the true
  count is unknown and unknowable from this log — the cap
  gated only the printing, never the skipping, so protection
  held for every catch). First catch right after the
  entity-128 marker; catches continue past entity 1024.
- The catches are NOT uniform (correcting the coordinator
  brief): 24 via the `operator>>` old-buffer free
  (CTString.cpp:320), 1 via `CTString::operator+`'s temporary
  free; size fields include 0x00000000 (×11) but also ASCII
  'aaa' runs, 0xffffff-tailed colour-shaped words, arbitrary
  bit patterns and small integers; several freed pointers sit
  in consecutive 0x100 strides.
- Death: `_free_r + 0x88`, `str r5,[r1,#12]`, write
  translation fault, FAR 0x1100000C — backward consolidation
  through prev_size=0x13 to a "previous chunk" whose fd/bk
  were sprayed values 0x11000000/0x12000000.
- Why the guard passed it: the guard masked the size field
  with ~7 (0x14 → a legal-looking 16) while _free_r masks
  only bit 0 (0x14 = 20, not 8-aligned, never a real chunk
  size); flag bit 2 (set in 0x14, impossible in this
  dlmalloc) was untested; prev_size was never examined.
- Crashing entity **proven #1145** (index slots 1145 in the
  dump; uid slot 1590 = entity #1145's en_ulID): a Trigger,
  prop[21] `CTrigger.m_strMessage`, empty DTRS read — the
  third identical detection point (103 → 141 → 1145) on an
  innocent file. Detection tracks heap state, not content.
- texpad: still zero TexInit failures. The file remains
  innocent; the sprayer remains unconvicted.

**Build 14 (patch 20)** answers each hole by name: FREEGUARD
v3 validates the header as _free_r sees it (bit-0 mask,
8-alignment, both flag bits, prev_size legality); an
allocation registry over the whole Load_t window cross-checks
every freed block's size field against the value malloc wrote
(REGSIZE names changed headers with both callers); REGROW
closes the realloc() evasion Lane A-verify found on the
CTString/stream grow paths. Every skip is now counted, not
just the first 64 printed.
