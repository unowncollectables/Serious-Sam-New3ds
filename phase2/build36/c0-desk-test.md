# SERIOUS SAM — Build 36, item C0: the D0 desk test (G1 field rotation)

**Paper/desk only.** No engine code touched, nothing built. Runs the
D0 test specified in `phase2/colour-mechanism-research.md` §3 against
bytes already on disk: frame 8 of the B34 Ghost Packet
(`~/workspace/user/files/ghostpacket-SAM-34-20261206-234531.zip`,
`frames/frame-8-001937.png`, 200×120 RGB).

**Verdict, up front: G1 is SEATED in its field-cycle form and KILLED
in its literal word-rotation form. The winner is NOT exactly ROTL-5.**
The transform that restores the menu is the 5/6/5 **field cycle**
`(R′,G′,B′) = (stored G's top 5 bits, stored B expanded 5→6, stored R)`
— i.e. exactly G1's verbal claim "decoded (R,G,B) ≈ true (B,R,G)".
The literal `ROTL-5` per word renders green speckle, not a menu
(§4). Anyone implementing the fix must implement the field cycle,
not the rotation.

---

## 1. Inputs and the search for raw bytes

- The packet contains **no raw frame bytes** — only the app's saved
  PNGs, `digest.txt`, `summary.txt`, and the session log. The log's
  only frame-8 record is the header line
  `W2SHOT frame=8 w=200 h=120 fmt=RGB565 chunks=35 bytes=48000`
  (48,000 B = 200×120×2, as expected); the chunk payloads were UDP
  and are not in the packet. A search of `~/workspace/the-witness/`
  found no `.bin`/`.raw`/`.565` frame dumps either. So the PNG is
  the only surviving form of the frame, and the words were recovered
  by inverting the app's decode (§2). Cross-checks that the PNG is
  the frame B34's verdict censuses:
  - Frame 10's PNG is byte-identical to frame 8's (md5
    `dae2b529e9c989335af83ec68590055f` both) — B34 §3: "frames 8/10
    identical." ✓
  - My census of the recovered words (§3, row 1) reproduces B34's
    structure exactly: R-or-B nonzero on **1,381 of 24,000 px
    (5.75%)** vs B34's "~1,400 of 24,000, ~94% zero." ✓
  - One quoting discrepancy, noted for the record: B34 quotes the
    dominant colours as (0,16,0), (0,12,0), (0,20,0). In true 565
    units the same pixels are **(0,4,0), (0,3,0), (0,5,0)** — B34's
    G values are exactly ×4 (a plain `g<<2` expansion), while its
    "max 255" white matches the 8-bit scale. Same pixels, same
    proportions; the ×4 is a scale artefact in B34's census, not a
    different frame. All numbers below are in true 565 units unless
    marked 8-bit.

## 2. Inverting the app's 565→8-bit expansion — verified exact

`wcore.rgb565_to_ppm` (the-witness/app/wcore.py) decodes a
little-endian word `v` as R=(v>>11)&0x1F, G=(v>>5)&0x3F, B=v&0x1F,
and expands by bit replication: `r8=(r5<<3)|(r5>>2)`,
`g8=(g6<<2)|(g6>>4)`, `b8=(b5<<3)|(b5>>2)`. `wframes.frame_png`
saves the PNG through this exact decode, so the PNG is that
expansion of the console's words.

The expansion is injective and its top bits are the field itself
(`exp5(v)>>3 == v`, `exp6(v)>>2 == v`, proved exhaustively for all
32/64 values), so the inverse is `r5=R8>>3`, `g6=G8>>2`,
`b5=B8>>3`. Precondition checked: every channel value present in
the PNG lies in the expansion's image (R: 32 distinct values, G: 62,
B: 32 — all valid expansion outputs).

**Verification: re-expanding the 24,000 recovered words through
`rgb565_to_ppm`'s exact formula reproduces the PNG pixel-for-pixel
— 0 mismatched pixels of 24,000.** The recovered word stream is
therefore exactly the stream the app decoded. It is saved as
`c0/frame8-recovered-words-le.bin` (48,000 B, little-endian).

## 3. Candidates and census

Eight candidates were censused and rendered (renders in `c0/`):
the textbook decode (baseline), ROTL-5, ROTR-5, and all five
non-identity field permutations of the (5,6,5) fields. Field
permutations use the faithful width adaptation a packing cycle
implies: a 6-bit field entering a 5-bit slot contributes its top 5
bits (`>>1`); a 5-bit field entering the 6-bit slot is expanded
`(x<<1)|(x>>4)`. (The two word rotations are the word-level forms;
the two 3-cycle permutations are the field-level forms. ROTL-5 was
run first among the transforms, per the brief.)

All values in 565 units. "R-or-B %" = pixels with R>0 or B>0.
"White" = exact (31,63,31) pixels.

| candidate | render | R>0 % | B>0 % | R-or-B % | mean (R,G,B) | exact white | top colours (565) |
|---|---|---|---|---|---|---|---|
| original (textbook) | `00-original-textbook.png` | 5.73 | 5.75 | 5.75 | 0.58, 6.75, 0.59 | 22 | (0,4,0) 73.2%, (0,3,0) 10.7%, (0,5,0) 1.1% |
| **ROTL-5** | `01-rotl5.png` | 100.0 | 5.73 | 100.0 | 3.28, 6.78, 0.58 | 22 | (2,0,0) 73.2%, **(1,32,0) 10.7%**, (2,32,0) 1.1% |
| ROTR-5 | `02-rotr5.png` | 5.75 | 99.75 | 99.9 | 0.59, 1.20, 5.69 | 22 | (0,0,4) 73.2% — the same picture in blue; dead |
| perm swap-GB (R,B,G) | `03-perm-swap-GB-RBG.png` | 5.73 | 100.0 | 100.0 | 0.58, 1.19, 3.28 | 28 | (0,0,2) 74.3% — blue-dominant; dead |
| perm swap-RG (G,R,B) | `03-perm-swap-RG-GRB.png` | 100.0 | 5.75 | 100.0 | 3.28, 1.18, 0.59 | 28 | (2,0,0) 74.3%, (1,0,0) 10.8% — sane; runner-up, §5 |
| **perm cycle (G,B,R)** | `03-perm-cycle-GBR-GBR.png` | 100.0 | 5.73 | 100.0 | 3.28, 1.19, 0.58 | 28 | (2,0,0) 74.3%, (1,0,0) 10.8%, (13,0,0) 0.9% |
| perm cycle (B,R,G) | `03-perm-cycle-BRG-BRG.png` | 5.75 | 100.0 | 100.0 | 0.59, 1.18, 3.28 | 28 | (0,0,2) 74.3% — blue-dominant; dead |
| perm swap-RB (B,G,R) | `03-perm-swap-RB-BGR.png` | 5.75 | 5.73 | 5.75 | 0.59, 6.75, 0.58 | 22 | identical census to original — still green; dead |

## 4. Why ROTL-5 fails, exactly

A 5-bit word rotation cannot cycle fields of widths 5/6/5: the
6-bit G field straddles the rotation boundary by one bit. ROTL-5
promotes the stored G field's **low bit into the recovered G
field's top bit (value 32)**. The background's stored shades are a
dithered dark surface — (0,4,0) on 73.2% of the frame, (0,3,0) on
10.7%, (0,5,0) on 1.1%, the minority shades scattered across all
120 rows and ~181 of 200 columns, intermixed with the majority
shade (not a region, band, or gradient). ROTL-5 maps those three
adjacent shades to the wildly discontinuous (2,0,0), **(1,32,0)**,
**(2,32,0)**: 4,798 px (20.0% of the frame) land at G≥16, rendering
as green speckle/streaks over the whole picture
(`01-rotl5.png`, `05-rotl5-4x.png` — visibly not a menu). The same
artefact appears in every other packet frame (ROTL-5 G≥16 coverage:
frame 1: 19.8%, frame 7: 19.8%, frame 12: 16.7%). No real menu has
a fifth of its pixels at mid-green scattered as single-pixel
speckle through a dark background, and G1's own §1 scoring — stored
G ≈ 2× true R for a dark warm background whose true G≈0–1 — gives
those odd-G pixels no home either: under the rotation they would
need true G≥32.

## 5. Why the field cycle wins — G1's predictions, scored

Winner: `(R′,G′,B′) = (stored G >> 1, (stored B << 1) | (stored B >> 4),
stored R)` — render `03-perm-cycle-GBR-GBR.png`, 4× view
`04-winner-cycle-GBR-4x.png`. It is a coherent, legible menu: dark
red background, white/grey text, red title and highlights — and the
same transform censuses coherently on frames 1, 7 and 12 (cycle
mean RGB (3.3, 0.8, 1.2), (3.4, 0.8, 1.3), (2.6, 0.8, 0.4)).

Against G1's stated predictions (§3 of the research):

- **Logo red/gold-dominant ✓.** In the title/logo band (y 0–50,
  x 40–160) the winner is R-strongest on 98.1% of pixels; on the
  frame's brightest stored pixels (stored G≥40, 343 px, the logo
  core) the winner's mean is (R 24.2, G 21.4, B 10.4) — red-led,
  gold-family, R-strongest on 76.1%.
- **Dominant background a dark warm tone ✓** — (2,0,0) in 565
  units = **(16,0,0) on the 8-bit scale the research's prediction
  was written in: R=16 ∈ [16,20], G=0 ∈ [0,2], B=0 ∈ [0,1]**,
  covering 74.3% of the frame. (The prediction's "R≈16–20" only
  reads as a miss if misread as 565 units; in 565 units the
  corresponding statement is R≈2, which is what the data gives —
  consistent with §1's own worked example once the ×4/×8 census
  scale of §1 above is accounted for.)
- **White text stays white ✓.** All 22 exact-white pixels of the
  original remain exact white (28 exact whites in total; the 5→6
  expansion promotes 6 near-whites).
- **R/B coverage rises to a normal menu profile ✓.** R>0 rises
  5.73% → 100.0%; R-or-B 5.75% → 100.0%. B>0 stays 5.73% — correct
  for this menu: blue lives only in text/highlights, the
  background is warm with B=0. (Under the winner, recovered G is
  carried by the stored B field at 5-bit precision; the stored
  word's remaining bit — stored G's low bit — behaves as the
  doubled R field's low/rescale bit, **not** as recovered G's top
  bit. That single bit is the entire difference between the winner
  and ROTL-5, and it is why recovered G has 5 usable bits, not 6.)

**Residual ambiguity, stated plainly:** the runner-up swap-RG
(new = (stored G, stored R, stored B), rescaled) renders
indistinguishably and differs from the winner on only **143 px
(0.6%)** — exactly the pixels where stored R≠B (stored R==B on
23,857 of 24,000 px). This frame cannot separate cycle from swap;
the cycle is named the winner because it is G1's stated mapping
(decoded ≈ true (B,R,G)) and because the two disagree only in
where true G and true B sit, which the research's B‴ authored-bars
arm separates trivially (gold (31,45,0): cycle reads G from the
B-field, swap reads it from the R-field). For any decode-side fix,
cycle-vs-swap changes at most those 143 px; for a sender-side fix
(capture RGBA8 + CPU convert, research §4) the question is moot.

## 6. Verdict

- **G1, field-cycle form: SEATED.** The stored RGB565 words are the
  true picture with their fields cycled — decoded stored
  (R,G,B) ≈ true (B,R,G) — and the field-cycle decode above
  restores frame 8 to a sane menu meeting every one of G1's
  predictions.
- **G1, literal word-rotation form ("stored = true rotated right
  by 5; apply ROTL-5"): KILLED.** ROTL-5 was run first, as
  specified, and it does not restore the menu (§4). The research's
  §3 phrasing — "apply ROTL-5 (the inverse of G1's rotation)" —
  must not be carried into any implementation brief as the fix.
- Consequence per the research's decision table: "D0 restores
  frame 8 → G1 (packing cycle), seat open; B′ still run once to
  seat it; fix is a decode/packing correction." That stands, with
  "decode/packing correction" now pinned to the field cycle above.

## Artefacts

- `c0/00-original-textbook.png` … `c0/03-perm-swap-RB-BGR.png` —
  all eight candidate renders at native 200×120.
- `c0/04-winner-cycle-GBR-4x.png`, `c0/05-rotl5-4x.png` — 4×
  nearest-neighbour views of the winner and of ROTL-5.
- `c0/frame8-recovered-words-le.bin` — the verified recovered
  16-bit word stream (48,000 B).
- `c0/c0-analyse.py`, `c0/c0-analyse2.py`, `c0/c0-analyse3.py` —
  the exact scripts (inversion + verification, censuses, spatial
  and cross-frame checks) so any later lane can re-run the test.
