# Sam Build 13 — Lane WLD: offline .wld forensics on 01_Hatshepsut

File parsed: `~/workspace/user-data/sam-tfe/Levels/01_Hatshepsut.wld`
(2,925,991 B / 0x2CA5A7). Parser: `wldparse/wldparse.py` (this folder),
full per-property trace: `wldparse/full-trace.txt` (56,978 lines).
Engine source read-only from `repo/fgs-psvita/Sources/`.

## 1. Verdict

**The .wld file is not the bug. Nothing in the entity window 129–255 —
and nothing anywhere in the 1585-entity state stream — is anomalous.**

The parser walks the state stream in exact lockstep with
`CWorld::ReadState_new_t` (WorldIO.cpp:562) → `CEntity::Read_t`
(Entity.cpp:3267) → `ReadProperties_t` (EntityProperties.cpp:96),
asserting every chunk ID (`WSTA`, `WLIF`, `DTRS`, `BGVW`, `BRDP`,
`BDRO`, `VWPS`, `TBPS`, `ENs2`, `ENT4`, `PRPS`, `DTRS`, `LIGH`,
`MENT`, `MI03`/`MSHI`/`MESH`/`MITS`/`TITX`/`SKEL`/`ANAS`/`MIAQ`/
`AQAL`/`ALPA`/`MICB`/`AFBB`/`MIOF`/`MICH`/`ME03`, …), every
dictionary index, every string length, and every class-dependent
trailer length. Result:

- **SYNC: OK through all 1585 entities, zero desyncs.** The parse
  ends at file offset **0x2C43C9**, which is exactly the `ENOR`
  chunk (entity order, count 1537) that `ReadState_new_t` peeks for
  immediately after the entity loop (WorldIO.cpp:686). A single
  mis-sized property anywhere in 1585 entities would have destroyed
  that landing.
- Every string in the file is short and well-formed: 3,033
  `EPT_STRING` properties, maximum length **61**; 111
  `EPT_STRINGTRANS` (DTRS) properties, maximum length **65**; one
  `EPT_FILENAMENODEP` (a plain CTString). No oversized length, no
  length/stream disagreement, no non-ASCII payload anywhere in the
  window (see §5).

**The crashing entity is confirmed, and it is ordinary.** Lane
DUMP's candidate is proven by a value neither lane had connected:
dump 27's unidentified stack scalar sp+164 = **2216** and dump 26's
= **1515** (crash-analysis-build12.md §5). In the creation pass of
this file, entity **#141 has ulID 2216** and entity **#103 has
ulID 1515** — those slots hold the entity's `en_ulID`. Both
entities are `classes\Trigger.ecl`, and in both builds the in-flight
read was property **[21] `CTrigger.m_strMessage`
(EPT_STRINGTRANS)**, an **empty** translatable string:

| | entity #103 (Build 11 death) | entity #141 (Build 12 death) |
|---|---|---|
| class / uid | Trigger / 1515 | Trigger / 2216 |
| entity start (ENT4) | 0x1CB093 | 0x1D002A |
| prop[21] packed ID @ | 0x1CB226 (ulid 0x00CD0D, type 22) | 0x1D01C3 (ulid 0x00CD0D, type 22) |
| `DTRS` chunk @ | 0x1CB22A | 0x1D01C7 |
| length field @ | 0x1CB22E | 0x1D01CB |
| declared length | **0** | **0** |
| payload bytes | none | none |
| total bytes consumed by the read | 12 (4 packed + 4 DTRS + 4 len) | 12 |

The read that dies allocates **1 byte** (`AllocMemory(iLength+1)`,
CTString.cpp:320) and reads **zero** payload bytes. There is no
file content at this site that could corrupt anything: the only
heap operation that can fault is the one that precedes it —
`FreeMemory(strString.str_String)`, the free of the destination
string's *previous* buffer (CTString.cpp:319). For a freshly
created Trigger that buffer is the constructor's 1-byte `""`
duplicate. If that free walks garbage, the garbage was already in
the heap (or in the entity object) **before this read began** —
which is exactly Lane DUMP's conclusion from the dumps (§3/§8 of
both crash analyses), now confirmed from the file side.

## 2. Why the death moved from #103 to #141 — and why it is a Trigger both times

- #103 and #141 are the **2nd and 3rd Trigger entities in the
  level** (the 1st is #78, uid 1822). Their DTRS reads are the
  **4th and 5th DTRS reads of the whole load** (after #12 and #18,
  both `CDoorController.m_strLockedMessage`, len 0, and #78's
  `m_strMessage`, len 0).
- Entity #78's DTRS read is **byte-identical in form** to the two
  that died: same class, same property, same packed ID
  `16 0D CD 00`, same `DTRS` chunk (@0x1C80A9), same zero length
  (@0x1C80AD), same following properties. It survived both builds.
  Raw context, all three sites (packed ID │ DTRS │ len │ next
  packed ID │ …):
  - #78:  `160dcd00 44545253 00000000 030ecd00 00004040 …`
  - #103: `160dcd00 44545253 00000000 030ecd00 00004040 …`
  - #141: `160dcd00 44545253 00000000 030ecd00 0000a040 …`
- So the stream cannot explain why one of three identical reads
  dies. What differs between builds is heap state, not file state:
  the same file, parsed deterministically, gives the same bytes in
  the same order. A corruption whose *detection* point moves
  +38 entities between builds while its *cause* stays fixed is a
  pre-existing heap corruption (written during the brush phase or
  earlier state reads — the phase Lane DUMP already flagged as the
  other heavy allocator user), first *detected* by whichever
  CTString free happens to walk into the sprayed chunk. DTRS
  properties are simply the rarest string frees in the stream
  (111 in 1585 entities), and `m_strMessage` on an early Trigger
  is where the walk happened to reach the bad chunk in both runs.
- FREEGUARD's silence in Build 12 is consistent: at #103 the
  Build-11-style header (size 0x3C0000) also passes all three
  window checks (Lane DUMP §6), so Build 12 sailed through the
  entity that killed Build 11 and died at the next Trigger whose
  free touched a worse header.

**Shared trait of #103/#141, stated precisely:** same class
(Trigger), same property (prop[21] `m_strMessage`), same type
(STRINGTRANS/DTRS), same value (empty), consecutive DTRS-read
ordinals (4th, 5th). Every one of those traits is also shared by
entities that survived (#78; #196, #208, … later in the window).
There is no second, hidden trait: their full scalar property
values were compared against all 102 Triggers in the level — the
only population-unique values are their ENTITYPTR targets
(103 → uids 1516/1517/1519; 141 → uid 2217), which are ordinary
by-ID references to neighbouring entities and are read as plain
INDEXes, allocating nothing.

## 3. Entity #141 — full property-by-property profile

Entity 141: `classes\Trigger.ecl`, uid 2216, start 0x1D002A,
render type 5 (RT_EDITORMODEL — base-class model object parsed and
validated before PRPS), 37 properties, trailer 16 B
(rational: health + timer + state stack, 1 state). PRPS @0x1D0106.

| # | offset | property | type | value / note |
|---|--------|----------|------|--------------|
| 0 | 0x1D010E | CTrigger.m_strName | STRING | len 13 @0x1D0112 "Trigger voice" |
| 1 | 0x1D0123 | CTrigger.m_penTarget1 | ENTITYPTR | id |
| 2 | 0x1D012B | CTrigger.m_penTarget2 | ENTITYPTR | −1 (from value scan) |
| 3 | 0x1D0133 | CTrigger.m_penTarget3 | ENTITYPTR | −1 |
| 4 | 0x1D013B | CTrigger.m_penTarget4 | ENTITYPTR | id |
| 5 | 0x1D0143 | CTrigger.m_penTarget5 | ENTITYPTR | id |
| 6 | 0x1D014B | CTrigger.m_penTarget6 | ENTITYPTR | id |
| 7 | 0x1D0153 | CTrigger.m_penTarget7 | ENTITYPTR | id |
| 8 | 0x1D015B | CTrigger.m_penTarget8 | ENTITYPTR | id |
| 9 | 0x1D0163 | CTrigger.m_penTarget9 | ENTITYPTR | id |
| 10 | 0x1D016B | CTrigger.m_penTarget10 | ENTITYPTR | id |
| 11–20 | 0x1D0173–0x1D01BB | CTrigger.m_eetEvent1…10 | ENUM | |
| **21** | **0x1D01C3** | **CTrigger.m_strMessage** | **STRINGTRANS** | **DTRS @0x1D01C7, len 0 @0x1D01CB, ""** |
| 22 | 0x1D01CF | CTrigger.m_fMessageTime | FLOAT | |
| 23 | 0x1D01D7 | CTrigger.m_mssMessageSound | ENUM | 0 |
| 24 | 0x1D01DF | CTrigger.m_fScore | FLOAT | |
| 25 | 0x1D01E7 | CTrigger.m_fWaitTime | FLOAT | |
| 26 | 0x1D01EF | CTrigger.m_bAutoStart | BOOL | |
| 27 | 0x1D01F7 | CTrigger.m_iCount | INDEX | |
| 28 | 0x1D01FF | CTrigger.m_bUseCount | BOOL | |
| 29 | 0x1D0207 | CTrigger.m_bReuseCount | BOOL | |
| 30 | 0x1D020F | CTrigger.m_bTellCount | BOOL | |
| 31 | 0x1D0217 | CTrigger.m_bActive | BOOL | |
| 32 | 0x1D021F | CTrigger.m_fSendRange | RANGE | |
| 33 | 0x1D0227 | CTrigger.m_eetRange | ENUM | |
| 34 | 0x1D022F | CTrigger.m_iCountTmp | INDEX | |
| 35 | 0x1D0237 | CTrigger.m_penCaused | ENTITYPTR | id |
| 36 | 0x1D023F | CTrigger.m_ctMaxTrigs | INDEX | |

Neighbours (full listings in Appendix A): #138/#139/#140 are
WorldBase (uids 139/140/141, starts 0x1CFA51 / 0x1CFC40 /
0x1CFE2F; rt 4, 50 props, trailer 0), #142/#143/#144 are
WorldBase (uids 143/144/145, starts 0x1D0257 / 0x1D044B /
0x1D0640; rt 4, 50 props, trailer 0). Nothing in any of
them is unusual: WorldBase is the level's commonest class
(301 entities, all with the identical 50-property layout).

## 4. Entity #103 — full profile (Build 11 death)

Entity 103: `classes\Trigger.ecl`, uid 1515, start 0x1CB093,
rt 5, 37 properties, trailer 16 B — the identical layout to #141,
property for property (same ulids in the same order). Differences
from #141: `m_strName` = "Trigger" (len 7 @0x1CB17B),
`m_fMessageTime` differs, ENTITYPTR targets are uids
1516/1517/1519 (its creation-order neighbours). Its prop[21]:
packed @0x1CB226, DTRS @0x1CB22A, len 0 @0x1CB22E.
Neighbours: #100 WorldBase, #101/#102 AnimationChanger
(uids 2046/2045, 13 props, trailer 16), #104 Light (uid 688),
#105 ArmorItem (uid 1511), #106 AmmoItem (uid 1512) — all parsed
and trailer-validated, all ordinary.

## 5. DTRS census — the translatable-string population

Global (all 1585 entities): **111 DTRS properties.**
Length histogram: **103 × len 0**, and 27, 29, 29, 29, 31, 33, 50,
65 (1–3 each). The eight non-empty ones are all
`CTrigger.m_strMessage` on late entities (#1173, #1369, #1370,
#1372, #1389, #1504, #1556, #1580 — "Secret … has been found!"
style texts, plain ASCII); the other DTRS property in the file,
`CDoorController.m_strLockedMessage`, is len 0 in all 9 of its
occurrences. Longest DTRS in the file: 65 B, entity #1556
@0x2C041E. No DTRS anywhere has a length that disagrees with the
stream — the parser consumed every one and stayed in sync for the
remaining ~1400 entities after it.

In the death window **129–255**: exactly **8 DTRS properties, all
`CTrigger.m_strMessage`, all len 0** — entities 141, 196, 208,
218, 229, 246, 250, 254 (packed-ID offsets 0x1D01C3, 0x1D6DEA,
0x1D8828, 0x1D9D0B, 0x1DB678, 0x1DD9C6, 0x1DE4C4, 0x1DEF5F).
In the narrower range **128–160 there is exactly one DTRS:
entity #141's**. The reader's allocation behaviour at these sites
is `AllocMemory(len+1)` with len read from the stream
(CTString.cpp:316–320) — with len = 0 that is a 1-byte allocation;
no DTRS in the window declares a length its siblings don't
(0 is the modal length: 103 of 111).

Longest plain STRING in the window: 54 B (entity #248,
`CVoiceHolder.m_strDescription`). Global max: 61 B (entity #1001).
Nothing oversized exists to overflow anything.

First-of-class entities inside 120–260 (checked as a possible
"new code path" trigger): #129 StormController (the level's only
one — and the first entity after the 128 marker), #198
WorldSettingsController (only one), #207 BackgroundViewer (first
of 2). All three parse cleanly with ordinary properties;
StormController's 25 properties are 19 ENTITYPTRs, a 16-char name
and floats/bools — no strings beyond its name, no DTRS.

## 6. Window table — entities 120–260

Columns: index, class, uid (creation-pass `en_ulID`), entity start
offset, render type, property count, trailer bytes. Trailer
grammar: 0 = plain CEntity, 4 = CLiveEntity health, ≥12 =
CRationalEntity (+ CMovableEntity MENT block when present); every
trailer in the file validated against the next entity's ENT4.

| idx | class | uid | start | rt | props | trailer | note |
|-----|-------|-----|-------|----|-------|---------|------|
| 120 | WorldBase | 121 | 0x1cd751 | 4 | 50 | 0 |  |
| 121 | WorldBase | 122 | 0x1cd946 | 4 | 50 | 0 |  |
| 122 | WorldBase | 123 | 0x1cdb3b | 4 | 50 | 0 |  |
| 123 | WorldBase | 124 | 0x1cdd30 | 4 | 50 | 0 |  |
| 124 | WorldBase | 125 | 0x1cdf25 | 4 | 50 | 0 |  |
| 125 | WorldBase | 126 | 0x1ce11c | 4 | 50 | 0 |  |
| 126 | WorldBase | 127 | 0x1ce30b | 4 | 50 | 0 |  |
| 127 | WorldBase | 128 | 0x1ce500 | 4 | 50 | 0 |  |
| 128 | Light | 1194 | 0x1ce6ef | 5 | 26 | 0 |  |
| 129 | StormController | 611 | 0x1cea00 | 5 | 25 | 16 |  |
| 130 | WorldBase | 131 | 0x1cebcc | 4 | 50 | 0 |  |
| 131 | TouchField | 1514 | 0x1cedca | 8 | 10 | 16 |  |
| 132 | EnemySpawner | 1516 | 0x1cee85 | 5 | 18 | 16 |  |
| 133 | EnemySpawner | 1517 | 0x1cf086 | 5 | 18 | 16 |  |
| 134 | WorldBase | 135 | 0x1cf282 | 4 | 50 | 0 |  |
| 135 | WorldBase | 136 | 0x1cf477 | 4 | 50 | 0 |  |
| 136 | WorldBase | 137 | 0x1cf66c | 4 | 50 | 0 |  |
| 137 | WorldBase | 138 | 0x1cf862 | 4 | 50 | 0 |  |
| 138 | WorldBase | 139 | 0x1cfa51 | 4 | 50 | 0 |  |
| 139 | WorldBase | 140 | 0x1cfc40 | 4 | 50 | 0 |  |
| 140 | WorldBase | 141 | 0x1cfe2f | 4 | 50 | 0 |  |
| 141 | Trigger | 2216 | 0x1d002a | 5 | 37 | 16 | DTRS m_strMessage len=0 |
| 142 | WorldBase | 143 | 0x1d0257 | 4 | 50 | 0 |  |
| 143 | WorldBase | 144 | 0x1d044b | 4 | 50 | 0 |  |
| 144 | WorldBase | 145 | 0x1d0640 | 4 | 50 | 0 |  |
| 145 | WorldBase | 146 | 0x1d0835 | 4 | 50 | 0 |  |
| 146 | WorldBase | 147 | 0x1d0a2b | 4 | 50 | 0 |  |
| 147 | WorldBase | 148 | 0x1d0c21 | 4 | 50 | 0 |  |
| 148 | WorldBase | 149 | 0x1d0e17 | 4 | 50 | 0 |  |
| 149 | WorldBase | 150 | 0x1d1013 | 4 | 50 | 0 |  |
| 150 | WorldBase | 151 | 0x1d120f | 4 | 50 | 0 |  |
| 151 | WorldBase | 152 | 0x1d140f | 4 | 50 | 0 |  |
| 152 | WorldBase | 153 | 0x1d160f | 4 | 50 | 0 |  |
| 153 | WorldBase | 154 | 0x1d180a | 4 | 50 | 0 |  |
| 154 | WorldBase | 155 | 0x1d1a05 | 4 | 50 | 0 |  |
| 155 | WorldBase | 156 | 0x1d1c00 | 4 | 50 | 0 |  |
| 156 | WorldBase | 157 | 0x1d1dfb | 4 | 50 | 0 |  |
| 157 | WorldBase | 158 | 0x1d1ff6 | 4 | 50 | 0 |  |
| 158 | WorldBase | 159 | 0x1d21f1 | 4 | 50 | 0 |  |
| 159 | WorldBase | 160 | 0x1d23ec | 4 | 50 | 0 |  |
| 160 | WorldBase | 161 | 0x1d25db | 4 | 50 | 0 |  |
| 161 | WorldBase | 162 | 0x1d27ca | 4 | 50 | 0 |  |
| 162 | WorldBase | 163 | 0x1d29b9 | 4 | 50 | 0 |  |
| 163 | WorldBase | 164 | 0x1d2ba8 | 4 | 50 | 0 |  |
| 164 | WorldBase | 165 | 0x1d2d97 | 4 | 50 | 0 |  |
| 165 | WorldBase | 166 | 0x1d2f86 | 4 | 50 | 0 |  |
| 166 | WorldBase | 167 | 0x1d3182 | 4 | 50 | 0 |  |
| 167 | WorldBase | 168 | 0x1d3378 | 4 | 50 | 0 |  |
| 168 | WorldBase | 169 | 0x1d356c | 4 | 50 | 0 |  |
| 169 | WorldBase | 170 | 0x1d3760 | 4 | 50 | 0 |  |
| 170 | WorldBase | 171 | 0x1d395a | 4 | 50 | 0 |  |
| 171 | WorldBase | 172 | 0x1d3b4f | 4 | 50 | 0 |  |
| 172 | WorldBase | 173 | 0x1d3d44 | 4 | 50 | 0 |  |
| 173 | WorldBase | 174 | 0x1d3f39 | 4 | 50 | 0 |  |
| 174 | WorldBase | 175 | 0x1d412e | 4 | 50 | 0 |  |
| 175 | WorldBase | 176 | 0x1d4330 | 4 | 50 | 0 |  |
| 176 | WorldBase | 177 | 0x1d4526 | 4 | 50 | 0 |  |
| 177 | WorldBase | 178 | 0x1d4719 | 4 | 50 | 0 |  |
| 178 | WorldBase | 179 | 0x1d490e | 4 | 50 | 0 |  |
| 179 | WorldBase | 180 | 0x1d4b01 | 4 | 50 | 0 |  |
| 180 | WorldBase | 181 | 0x1d4cff | 4 | 50 | 0 |  |
| 181 | WorldBase | 182 | 0x1d4ef4 | 4 | 50 | 0 |  |
| 182 | WorldBase | 183 | 0x1d50e9 | 4 | 50 | 0 |  |
| 183 | WorldBase | 184 | 0x1d52de | 4 | 50 | 0 |  |
| 184 | WorldBase | 185 | 0x1d54cd | 4 | 50 | 0 |  |
| 185 | WorldBase | 186 | 0x1d56bc | 4 | 50 | 0 |  |
| 186 | WorldBase | 187 | 0x1d58ab | 4 | 50 | 0 |  |
| 187 | WorldBase | 188 | 0x1d5a9a | 4 | 50 | 0 |  |
| 188 | WorldBase | 189 | 0x1d5c95 | 4 | 50 | 0 |  |
| 189 | WorldBase | 190 | 0x1d5e88 | 4 | 50 | 0 |  |
| 190 | WorldBase | 191 | 0x1d6082 | 4 | 50 | 0 |  |
| 191 | WorldBase | 192 | 0x1d6280 | 4 | 50 | 0 |  |
| 192 | WorldBase | 193 | 0x1d6477 | 4 | 50 | 0 |  |
| 193 | WorldBase | 194 | 0x1d6670 | 4 | 50 | 0 |  |
| 194 | WorldBase | 195 | 0x1d6868 | 4 | 50 | 0 |  |
| 195 | WorldBase | 196 | 0x1d6a60 | 4 | 50 | 0 |  |
| 196 | Trigger | 612 | 0x1d6c50 | 5 | 37 | 16 | DTRS m_strMessage len=0 |
| 197 | Light | 499 | 0x1d6e7e | 5 | 26 | 0 |  |
| 198 | WorldSettingsController | 526 | 0x1d72cf | 5 | 32 | 0 |  |
| 199 | Light | 687 | 0x1d757c | 5 | 26 | 0 |  |
| 200 | WorldBase | 201 | 0x1d780d | 4 | 50 | 0 |  |
| 201 | SoundHolder | 615 | 0x1d79fc | 5 | 12 | 16 |  |
| 202 | WorldBase | 203 | 0x1d7bae | 4 | 50 | 0 |  |
| 203 | WorldBase | 204 | 0x1d7da9 | 4 | 50 | 0 |  |
| 204 | WorldBase | 205 | 0x1d7f98 | 4 | 50 | 0 |  |
| 205 | WorldBase | 206 | 0x1d8193 | 4 | 50 | 0 |  |
| 206 | WorldBase | 207 | 0x1d8387 | 4 | 50 | 0 |  |
| 207 | BackgroundViewer | 524 | 0x1d8576 | 5 | 5 | 0 |  |
| 208 | Trigger | 1740 | 0x1d868f | 5 | 37 | 16 | DTRS m_strMessage len=0 |
| 209 | WorldBase | 210 | 0x1d88bc | 4 | 50 | 0 |  |
| 210 | WorldBase | 211 | 0x1d8aba | 4 | 50 | 0 |  |
| 211 | WorldBase | 212 | 0x1d8cbc | 4 | 50 | 0 |  |
| 212 | WorldBase | 213 | 0x1d8eb7 | 4 | 50 | 0 |  |
| 213 | WorldBase | 214 | 0x1d90ae | 4 | 50 | 0 |  |
| 214 | WorldBase | 215 | 0x1d92a5 | 4 | 50 | 0 |  |
| 215 | WorldBase | 216 | 0x1d949a | 4 | 50 | 0 |  |
| 216 | WorldBase | 523 | 0x1d968f | 4 | 50 | 0 |  |
| 217 | ModelHolder2 | 686 | 0x1d9893 | 3 | 46 | 16 |  |
| 218 | Trigger | 1712 | 0x1d9b69 | 5 | 37 | 16 | DTRS m_strMessage len=0 |
| 219 | Light | 685 | 0x1d9d9f | 5 | 26 | 0 |  |
| 220 | Light | 520 | 0x1d9fb2 | 5 | 26 | 0 |  |
| 221 | ModelHolder2 | 689 | 0x1da332 | 3 | 46 | 16 |  |
| 222 | VoiceHolder | 1739 | 0x1da608 | 5 | 5 | 16 |  |
| 223 | Light | 684 | 0x1da742 | 5 | 26 | 0 |  |
| 224 | Light | 519 | 0x1da9d3 | 5 | 26 | 0 |  |
| 225 | VoiceHolder | 1709 | 0x1dad0a | 5 | 5 | 16 |  |
| 226 | ModelHolder2 | 1042 | 0x1dae3a | 3 | 46 | 16 |  |
| 227 | WorldBase | 228 | 0x1db0f5 | 4 | 50 | 0 |  |
| 228 | WorldBase | 229 | 0x1db2ea | 4 | 50 | 0 |  |
| 229 | Trigger | 1708 | 0x1db4df | 5 | 37 | 16 | DTRS m_strMessage len=0 |
| 230 | ModelHolder2 | 683 | 0x1db70c | 3 | 46 | 16 |  |
| 231 | WorldBase | 232 | 0x1db9e2 | 4 | 50 | 0 |  |
| 232 | WorldBase | 233 | 0x1dbbd2 | 4 | 50 | 0 |  |
| 233 | WorldBase | 234 | 0x1dbdc1 | 4 | 50 | 0 |  |
| 234 | WorldBase | 235 | 0x1dbfb0 | 4 | 50 | 0 |  |
| 235 | WorldBase | 236 | 0x1dc19f | 4 | 50 | 0 |  |
| 236 | WorldBase | 237 | 0x1dc39a | 4 | 50 | 0 |  |
| 237 | WorldBase | 238 | 0x1dc596 | 4 | 50 | 0 |  |
| 238 | WorldBase | 239 | 0x1dc792 | 4 | 50 | 0 |  |
| 239 | WorldBase | 240 | 0x1dc98e | 4 | 50 | 0 |  |
| 240 | WorldBase | 241 | 0x1dcb8a | 4 | 50 | 0 |  |
| 241 | WorldBase | 242 | 0x1dcd85 | 4 | 50 | 0 |  |
| 242 | WorldBase | 243 | 0x1dcf79 | 4 | 50 | 0 |  |
| 243 | WorldBase | 244 | 0x1dd16e | 4 | 50 | 0 |  |
| 244 | WorldBase | 245 | 0x1dd363 | 4 | 50 | 0 |  |
| 245 | ModelHolder2 | 1043 | 0x1dd558 | 3 | 46 | 16 |  |
| 246 | Trigger | 1710 | 0x1dd825 | 5 | 37 | 16 | DTRS m_strMessage len=0 |
| 247 | Light | 1044 | 0x1dda5a | 5 | 26 | 0 |  |
| 248 | VoiceHolder | 1706 | 0x1ddca3 | 5 | 5 | 16 |  |
| 249 | Light | 515 | 0x1dde00 | 5 | 26 | 0 |  |
| 250 | Trigger | 1705 | 0x1de32b | 5 | 37 | 16 | DTRS m_strMessage len=0 |
| 251 | WorldBase | 252 | 0x1de558 | 4 | 50 | 0 |  |
| 252 | Light | 514 | 0x1de748 | 5 | 26 | 0 |  |
| 253 | Light | 682 | 0x1debab | 5 | 26 | 0 |  |
| 254 | Trigger | 1913 | 0x1dedbe | 5 | 37 | 16 | DTRS m_strMessage len=0 |
| 255 | Light | 681 | 0x1deff3 | 5 | 26 | 0 |  |
| 256 | Light | 513 | 0x1df284 | 5 | 26 | 0 |  |
| 257 | GradientMarker | 690 | 0x1df6fb | 5 | 7 | 0 |  |
| 258 | EnemySpawner | 1914 | 0x1df83d | 5 | 18 | 16 |  |
| 259 | WorldBase | 260 | 0x1dfa34 | 4 | 50 | 0 |  |
| 260 | WorldBase | 261 | 0x1dfc24 | 4 | 50 | 0 |  |
## 7. Which property types in the window can hand free() a bad pointer

`operator>>(CTStream&, CTString&)` (CTString.cpp:311–327) is the
only property-read path that frees: it reads the length, then
`FreeMemory(strString.str_String)` on the destination's *old*
buffer, then `AllocMemory(len+1)`. The property types that route
into it, per `ReadProperties_t` (EntityProperties.cpp:96–411):

| EPT | type | in window 129–255 | free behaviour |
|-----|------|-------------------|----------------|
| 5 | STRING | 243 reads | frees old buffer, allocs len+1 |
| 22 | STRINGTRANS | 8 reads (all len 0) | `ExpectID DTRS`, then same as STRING |
| 20 | FILENAMENODEP (= CTString typedef, EntityProperties.h:61) | 0 (1 in whole file, entity outside window) | same as STRING |
| 8 | FILENAME | present (Lights, ModelHolders) | **no free**: dictionary enabled → a single INDEX read (FileName.cpp:262); the dictionary was preloaded at `DictionaryReadBegin_t` |
| 17/19/26 | MODELOBJECT / ANIMOBJECT / MODELINSTANCE | present (ModelHolder2 rt-3 base objects; Light ANIMOBJECTs) | contain CTFileName reads (dictionary INDEX, no free) and CTString reads only inside model-instance sub-blocks (name/texture-id/box-name on freshly built instances — same operator>>, same free of a fresh `""` buffer) |
| 21 | SOUNDOBJECT | present (items/spawners) | filename is a dictionary INDEX; body is 80 B of fixed scalars; no string free |
| all others | scalars/vectors | — | fixed-size reads, no allocation |

Two cross-reference notes for the fix lane:

1. **The free precedes the allocation and the payload read.** In
   `operator>>` the sequence is: read len → free old → alloc
   len+1 → read payload. A corrupt *destination pointer* faults
   at the free regardless of len; a corrupt *length* would fault
   later (oversized alloc/read) and would desync this parser. At
   #103/#141 len = 0 and the parser stays in sync for 1400+
   further entities — the length path is exonerated; the fault is
   in the pointer being freed, i.e. in state that existed before
   the read.
2. **The not-found branch has the same shape.** If a property is
   missing from the class table, STRINGTRANS is skipped via a
   local `CTString strDummy` (EntityProperties.cpp:178–183) —
   also a fresh `""` buffer free. There is no branch of
   ReadProperties_t in which the freed pointer comes from the
   file. The file supplies lengths and payload bytes only; it
   never supplies the pointer that `free()` receives. That
   pointer is `str_String` of a CTString member inside a
   heap-allocated entity object created in the pass-1 loop
   (WorldIO.cpp:628) — so a bad free at this site means the
   entity object's member field, or the 1-byte buffer it pointed
   to, was overwritten between creation and the pass-2 read.
   Both are heap writes by something other than this reader.

## 8. Mechanism implied

File side, proven: the state stream is a perfectly well-formed
serialization; the two death reads are the 4th and 5th instances
of the commonest DTRS pattern in the file (empty Trigger
message), byte-identical to a read (#78) that survives both
builds and to six more in the same window that Build 12 never
reached. Therefore:

- **No entity/property in 129–255 (or anywhere) is the trigger.**
  The named verdict for the window is: *nothing anomalous*.
- The corruption was written **before** the pass-2 read of
  #141 (Build 12) / #103 (Build 11) — during brushes, dictionary
  preload, pass-1 entity creation, or the pass-2 reads of
  earlier entities — and the DTRS free is only where it was
  **detected**. This matches Lane DUMP §8 and closes the
  file-content branch of the search: the sprayer is engine-side
  (or port-side), not data-side. Effort should go to the
  break-relative FREEGUARD (Lane DUMP §7) and to heap-canary
  instrumentation around the brush/preload/creation phases,
  not to anything in this .wld.
- One forward prediction this makes: with a guard that skips
  insane frees, the load should sail past #141 and finish —
  every subsequent entity parses cleanly offline, and the
  stream lands exactly on ENOR. If a guarded build still dies
  in the state loop, the death will again be a *detection*
  point, and its entity index will likely move again.

## Appendix A — entities 138–144, full property listings

From `wldparse/full-trace.txt` (offsets are the packed
property-ID offset; for STRING props `lenoff` is the length-field
offset, `dtrs` the DTRS chunk offset).

```text
ENTITY 138 uid=139 class=classes\WorldBase.ecl start=0x1cfa51 rt=4 props=50 trailer=0
  prop[0] @0x1cfaa1 ulid=0x006401 type=STRING(5) name=CWorldBase.m_strName len=5 lenoff=0x1cfaa5 val='bench'
  prop[1] @0x1cfaae ulid=0x006403 type=STRING(5) name=CWorldBase.m_strDescription len=10 lenoff=0x1cfab2 val='non zoning'
  prop[2] @0x1cfac0 ulid=0x006402 type=BOOL(2) name=CWorldBase.m_bZoning
  prop[3] @0x1cfac8 ulid=0x006404 type=BOOL(2) name=CWorldBase.m_bBackground
  prop[4] @0x1cfad0 ulid=0x006405 type=BOOL(2) name=CWorldBase.m_bAnchored
  prop[5] @0x1cfad8 ulid=0x00640a type=ENTITYPTR(7) name=CWorldBase.m_penGravity0
  prop[6] @0x1cfae0 ulid=0x00640b type=ENTITYPTR(7) name=CWorldBase.m_penGravity1
  prop[7] @0x1cfae8 ulid=0x00640c type=ENTITYPTR(7) name=CWorldBase.m_penGravity2
  prop[8] @0x1cfaf0 ulid=0x00640d type=ENTITYPTR(7) name=CWorldBase.m_penGravity3
  prop[9] @0x1cfaf8 ulid=0x00640e type=ENTITYPTR(7) name=CWorldBase.m_penGravity4
  prop[10] @0x1cfb00 ulid=0x00640f type=ENTITYPTR(7) name=CWorldBase.m_penGravity5
  prop[11] @0x1cfb08 ulid=0x006410 type=ENTITYPTR(7) name=CWorldBase.m_penGravity6
  prop[12] @0x1cfb10 ulid=0x006411 type=ENTITYPTR(7) name=CWorldBase.m_penGravity7
  prop[13] @0x1cfb18 ulid=0x006412 type=ENTITYPTR(7) name=CWorldBase.m_penGravity8
  prop[14] @0x1cfb20 ulid=0x006413 type=ENTITYPTR(7) name=CWorldBase.m_penGravity9
  prop[15] @0x1cfb28 ulid=0x006414 type=ENTITYPTR(7) name=CWorldBase.m_penFog0
  prop[16] @0x1cfb30 ulid=0x006415 type=ENTITYPTR(7) name=CWorldBase.m_penFog1
  prop[17] @0x1cfb38 ulid=0x006416 type=ENTITYPTR(7) name=CWorldBase.m_penFog2
  prop[18] @0x1cfb40 ulid=0x006417 type=ENTITYPTR(7) name=CWorldBase.m_penFog3
  prop[19] @0x1cfb48 ulid=0x006418 type=ENTITYPTR(7) name=CWorldBase.m_penFog4
  prop[20] @0x1cfb50 ulid=0x00641e type=ENTITYPTR(7) name=CWorldBase.m_penHaze0
  prop[21] @0x1cfb58 ulid=0x00641f type=ENTITYPTR(7) name=CWorldBase.m_penHaze1
  prop[22] @0x1cfb60 ulid=0x006420 type=ENTITYPTR(7) name=CWorldBase.m_penHaze2
  prop[23] @0x1cfb68 ulid=0x006421 type=ENTITYPTR(7) name=CWorldBase.m_penHaze3
  prop[24] @0x1cfb70 ulid=0x006422 type=ENTITYPTR(7) name=CWorldBase.m_penHaze4
  prop[25] @0x1cfb78 ulid=0x006428 type=ENTITYPTR(7) name=CWorldBase.m_penMirror0
  prop[26] @0x1cfb80 ulid=0x006429 type=ENTITYPTR(7) name=CWorldBase.m_penMirror1
  prop[27] @0x1cfb88 ulid=0x00642a type=ENTITYPTR(7) name=CWorldBase.m_penMirror2
  prop[28] @0x1cfb90 ulid=0x00642b type=ENTITYPTR(7) name=CWorldBase.m_penMirror3
  prop[29] @0x1cfb98 ulid=0x00642c type=ENTITYPTR(7) name=CWorldBase.m_penMirror4
  prop[30] @0x1cfba0 ulid=0x006432 type=ENTITYPTR(7) name=CWorldBase.m_penGradient0
  prop[31] @0x1cfba8 ulid=0x006433 type=ENTITYPTR(7) name=CWorldBase.m_penGradient1
  prop[32] @0x1cfbb0 ulid=0x006434 type=ENTITYPTR(7) name=CWorldBase.m_penGradient2
  prop[33] @0x1cfbb8 ulid=0x006435 type=ENTITYPTR(7) name=CWorldBase.m_penGradient3
  prop[34] @0x1cfbc0 ulid=0x006436 type=ENTITYPTR(7) name=CWorldBase.m_penGradient4
  prop[35] @0x1cfbc8 ulid=0x006437 type=ENTITYPTR(7) name=CWorldBase.m_penGradient5
  prop[36] @0x1cfbd0 ulid=0x006438 type=ENTITYPTR(7) name=CWorldBase.m_penGradient6
  prop[37] @0x1cfbd8 ulid=0x006439 type=ENTITYPTR(7) name=CWorldBase.m_penGradient7
  prop[38] @0x1cfbe0 ulid=0x00643a type=ENTITYPTR(7) name=CWorldBase.m_penGradient8
  prop[39] @0x1cfbe8 ulid=0x00643b type=ENTITYPTR(7) name=CWorldBase.m_penGradient9
  prop[40] @0x1cfbf0 ulid=0x00643c type=ENTITYPTR(7) name=CWorldBase.m_penGradient10
  prop[41] @0x1cfbf8 ulid=0x00643d type=ENTITYPTR(7) name=CWorldBase.m_penGradient11
  prop[42] @0x1cfc00 ulid=0x00643e type=ENTITYPTR(7) name=CWorldBase.m_penGradient12
  prop[43] @0x1cfc08 ulid=0x00643f type=ENTITYPTR(7) name=CWorldBase.m_penGradient13
  prop[44] @0x1cfc10 ulid=0x006440 type=ENTITYPTR(7) name=CWorldBase.m_penGradient14
  prop[45] @0x1cfc18 ulid=0x006441 type=ENTITYPTR(7) name=CWorldBase.m_penGradient15
  prop[46] @0x1cfc20 ulid=0x006442 type=ENTITYPTR(7) name=CWorldBase.m_penGradient16
  prop[47] @0x1cfc28 ulid=0x006443 type=ENTITYPTR(7) name=CWorldBase.m_penGradient17
  prop[48] @0x1cfc30 ulid=0x006444 type=ENTITYPTR(7) name=CWorldBase.m_penGradient18
  prop[49] @0x1cfc38 ulid=0x006445 type=ENTITYPTR(7) name=CWorldBase.m_penGradient19
ENTITY 139 uid=140 class=classes\WorldBase.ecl start=0x1cfc40 rt=4 props=50 trailer=0
  prop[0] @0x1cfc90 ulid=0x006401 type=STRING(5) name=CWorldBase.m_strName len=5 lenoff=0x1cfc94 val='bench'
  prop[1] @0x1cfc9d ulid=0x006403 type=STRING(5) name=CWorldBase.m_strDescription len=10 lenoff=0x1cfca1 val='non zoning'
  prop[2] @0x1cfcaf ulid=0x006402 type=BOOL(2) name=CWorldBase.m_bZoning
  prop[3] @0x1cfcb7 ulid=0x006404 type=BOOL(2) name=CWorldBase.m_bBackground
  prop[4] @0x1cfcbf ulid=0x006405 type=BOOL(2) name=CWorldBase.m_bAnchored
  prop[5] @0x1cfcc7 ulid=0x00640a type=ENTITYPTR(7) name=CWorldBase.m_penGravity0
  prop[6] @0x1cfccf ulid=0x00640b type=ENTITYPTR(7) name=CWorldBase.m_penGravity1
  prop[7] @0x1cfcd7 ulid=0x00640c type=ENTITYPTR(7) name=CWorldBase.m_penGravity2
  prop[8] @0x1cfcdf ulid=0x00640d type=ENTITYPTR(7) name=CWorldBase.m_penGravity3
  prop[9] @0x1cfce7 ulid=0x00640e type=ENTITYPTR(7) name=CWorldBase.m_penGravity4
  prop[10] @0x1cfcef ulid=0x00640f type=ENTITYPTR(7) name=CWorldBase.m_penGravity5
  prop[11] @0x1cfcf7 ulid=0x006410 type=ENTITYPTR(7) name=CWorldBase.m_penGravity6
  prop[12] @0x1cfcff ulid=0x006411 type=ENTITYPTR(7) name=CWorldBase.m_penGravity7
  prop[13] @0x1cfd07 ulid=0x006412 type=ENTITYPTR(7) name=CWorldBase.m_penGravity8
  prop[14] @0x1cfd0f ulid=0x006413 type=ENTITYPTR(7) name=CWorldBase.m_penGravity9
  prop[15] @0x1cfd17 ulid=0x006414 type=ENTITYPTR(7) name=CWorldBase.m_penFog0
  prop[16] @0x1cfd1f ulid=0x006415 type=ENTITYPTR(7) name=CWorldBase.m_penFog1
  prop[17] @0x1cfd27 ulid=0x006416 type=ENTITYPTR(7) name=CWorldBase.m_penFog2
  prop[18] @0x1cfd2f ulid=0x006417 type=ENTITYPTR(7) name=CWorldBase.m_penFog3
  prop[19] @0x1cfd37 ulid=0x006418 type=ENTITYPTR(7) name=CWorldBase.m_penFog4
  prop[20] @0x1cfd3f ulid=0x00641e type=ENTITYPTR(7) name=CWorldBase.m_penHaze0
  prop[21] @0x1cfd47 ulid=0x00641f type=ENTITYPTR(7) name=CWorldBase.m_penHaze1
  prop[22] @0x1cfd4f ulid=0x006420 type=ENTITYPTR(7) name=CWorldBase.m_penHaze2
  prop[23] @0x1cfd57 ulid=0x006421 type=ENTITYPTR(7) name=CWorldBase.m_penHaze3
  prop[24] @0x1cfd5f ulid=0x006422 type=ENTITYPTR(7) name=CWorldBase.m_penHaze4
  prop[25] @0x1cfd67 ulid=0x006428 type=ENTITYPTR(7) name=CWorldBase.m_penMirror0
  prop[26] @0x1cfd6f ulid=0x006429 type=ENTITYPTR(7) name=CWorldBase.m_penMirror1
  prop[27] @0x1cfd77 ulid=0x00642a type=ENTITYPTR(7) name=CWorldBase.m_penMirror2
  prop[28] @0x1cfd7f ulid=0x00642b type=ENTITYPTR(7) name=CWorldBase.m_penMirror3
  prop[29] @0x1cfd87 ulid=0x00642c type=ENTITYPTR(7) name=CWorldBase.m_penMirror4
  prop[30] @0x1cfd8f ulid=0x006432 type=ENTITYPTR(7) name=CWorldBase.m_penGradient0
  prop[31] @0x1cfd97 ulid=0x006433 type=ENTITYPTR(7) name=CWorldBase.m_penGradient1
  prop[32] @0x1cfd9f ulid=0x006434 type=ENTITYPTR(7) name=CWorldBase.m_penGradient2
  prop[33] @0x1cfda7 ulid=0x006435 type=ENTITYPTR(7) name=CWorldBase.m_penGradient3
  prop[34] @0x1cfdaf ulid=0x006436 type=ENTITYPTR(7) name=CWorldBase.m_penGradient4
  prop[35] @0x1cfdb7 ulid=0x006437 type=ENTITYPTR(7) name=CWorldBase.m_penGradient5
  prop[36] @0x1cfdbf ulid=0x006438 type=ENTITYPTR(7) name=CWorldBase.m_penGradient6
  prop[37] @0x1cfdc7 ulid=0x006439 type=ENTITYPTR(7) name=CWorldBase.m_penGradient7
  prop[38] @0x1cfdcf ulid=0x00643a type=ENTITYPTR(7) name=CWorldBase.m_penGradient8
  prop[39] @0x1cfdd7 ulid=0x00643b type=ENTITYPTR(7) name=CWorldBase.m_penGradient9
  prop[40] @0x1cfddf ulid=0x00643c type=ENTITYPTR(7) name=CWorldBase.m_penGradient10
  prop[41] @0x1cfde7 ulid=0x00643d type=ENTITYPTR(7) name=CWorldBase.m_penGradient11
  prop[42] @0x1cfdef ulid=0x00643e type=ENTITYPTR(7) name=CWorldBase.m_penGradient12
  prop[43] @0x1cfdf7 ulid=0x00643f type=ENTITYPTR(7) name=CWorldBase.m_penGradient13
  prop[44] @0x1cfdff ulid=0x006440 type=ENTITYPTR(7) name=CWorldBase.m_penGradient14
  prop[45] @0x1cfe07 ulid=0x006441 type=ENTITYPTR(7) name=CWorldBase.m_penGradient15
  prop[46] @0x1cfe0f ulid=0x006442 type=ENTITYPTR(7) name=CWorldBase.m_penGradient16
  prop[47] @0x1cfe17 ulid=0x006443 type=ENTITYPTR(7) name=CWorldBase.m_penGradient17
  prop[48] @0x1cfe1f ulid=0x006444 type=ENTITYPTR(7) name=CWorldBase.m_penGradient18
  prop[49] @0x1cfe27 ulid=0x006445 type=ENTITYPTR(7) name=CWorldBase.m_penGradient19
ENTITY 140 uid=141 class=classes\WorldBase.ecl start=0x1cfe2f rt=4 props=50 trailer=0
  prop[0] @0x1cfe7f ulid=0x006401 type=STRING(5) name=CWorldBase.m_strName len=17 lenoff=0x1cfe83 val='slanted pillar up'
  prop[1] @0x1cfe98 ulid=0x006403 type=STRING(5) name=CWorldBase.m_strDescription len=10 lenoff=0x1cfe9c val='non zoning'
  prop[2] @0x1cfeaa ulid=0x006402 type=BOOL(2) name=CWorldBase.m_bZoning
  prop[3] @0x1cfeb2 ulid=0x006404 type=BOOL(2) name=CWorldBase.m_bBackground
  prop[4] @0x1cfeba ulid=0x006405 type=BOOL(2) name=CWorldBase.m_bAnchored
  prop[5] @0x1cfec2 ulid=0x00640a type=ENTITYPTR(7) name=CWorldBase.m_penGravity0
  prop[6] @0x1cfeca ulid=0x00640b type=ENTITYPTR(7) name=CWorldBase.m_penGravity1
  prop[7] @0x1cfed2 ulid=0x00640c type=ENTITYPTR(7) name=CWorldBase.m_penGravity2
  prop[8] @0x1cfeda ulid=0x00640d type=ENTITYPTR(7) name=CWorldBase.m_penGravity3
  prop[9] @0x1cfee2 ulid=0x00640e type=ENTITYPTR(7) name=CWorldBase.m_penGravity4
  prop[10] @0x1cfeea ulid=0x00640f type=ENTITYPTR(7) name=CWorldBase.m_penGravity5
  prop[11] @0x1cfef2 ulid=0x006410 type=ENTITYPTR(7) name=CWorldBase.m_penGravity6
  prop[12] @0x1cfefa ulid=0x006411 type=ENTITYPTR(7) name=CWorldBase.m_penGravity7
  prop[13] @0x1cff02 ulid=0x006412 type=ENTITYPTR(7) name=CWorldBase.m_penGravity8
  prop[14] @0x1cff0a ulid=0x006413 type=ENTITYPTR(7) name=CWorldBase.m_penGravity9
  prop[15] @0x1cff12 ulid=0x006414 type=ENTITYPTR(7) name=CWorldBase.m_penFog0
  prop[16] @0x1cff1a ulid=0x006415 type=ENTITYPTR(7) name=CWorldBase.m_penFog1
  prop[17] @0x1cff22 ulid=0x006416 type=ENTITYPTR(7) name=CWorldBase.m_penFog2
  prop[18] @0x1cff2a ulid=0x006417 type=ENTITYPTR(7) name=CWorldBase.m_penFog3
  prop[19] @0x1cff32 ulid=0x006418 type=ENTITYPTR(7) name=CWorldBase.m_penFog4
  prop[20] @0x1cff3a ulid=0x00641e type=ENTITYPTR(7) name=CWorldBase.m_penHaze0
  prop[21] @0x1cff42 ulid=0x00641f type=ENTITYPTR(7) name=CWorldBase.m_penHaze1
  prop[22] @0x1cff4a ulid=0x006420 type=ENTITYPTR(7) name=CWorldBase.m_penHaze2
  prop[23] @0x1cff52 ulid=0x006421 type=ENTITYPTR(7) name=CWorldBase.m_penHaze3
  prop[24] @0x1cff5a ulid=0x006422 type=ENTITYPTR(7) name=CWorldBase.m_penHaze4
  prop[25] @0x1cff62 ulid=0x006428 type=ENTITYPTR(7) name=CWorldBase.m_penMirror0
  prop[26] @0x1cff6a ulid=0x006429 type=ENTITYPTR(7) name=CWorldBase.m_penMirror1
  prop[27] @0x1cff72 ulid=0x00642a type=ENTITYPTR(7) name=CWorldBase.m_penMirror2
  prop[28] @0x1cff7a ulid=0x00642b type=ENTITYPTR(7) name=CWorldBase.m_penMirror3
  prop[29] @0x1cff82 ulid=0x00642c type=ENTITYPTR(7) name=CWorldBase.m_penMirror4
  prop[30] @0x1cff8a ulid=0x006432 type=ENTITYPTR(7) name=CWorldBase.m_penGradient0
  prop[31] @0x1cff92 ulid=0x006433 type=ENTITYPTR(7) name=CWorldBase.m_penGradient1
  prop[32] @0x1cff9a ulid=0x006434 type=ENTITYPTR(7) name=CWorldBase.m_penGradient2
  prop[33] @0x1cffa2 ulid=0x006435 type=ENTITYPTR(7) name=CWorldBase.m_penGradient3
  prop[34] @0x1cffaa ulid=0x006436 type=ENTITYPTR(7) name=CWorldBase.m_penGradient4
  prop[35] @0x1cffb2 ulid=0x006437 type=ENTITYPTR(7) name=CWorldBase.m_penGradient5
  prop[36] @0x1cffba ulid=0x006438 type=ENTITYPTR(7) name=CWorldBase.m_penGradient6
  prop[37] @0x1cffc2 ulid=0x006439 type=ENTITYPTR(7) name=CWorldBase.m_penGradient7
  prop[38] @0x1cffca ulid=0x00643a type=ENTITYPTR(7) name=CWorldBase.m_penGradient8
  prop[39] @0x1cffd2 ulid=0x00643b type=ENTITYPTR(7) name=CWorldBase.m_penGradient9
  prop[40] @0x1cffda ulid=0x00643c type=ENTITYPTR(7) name=CWorldBase.m_penGradient10
  prop[41] @0x1cffe2 ulid=0x00643d type=ENTITYPTR(7) name=CWorldBase.m_penGradient11
  prop[42] @0x1cffea ulid=0x00643e type=ENTITYPTR(7) name=CWorldBase.m_penGradient12
  prop[43] @0x1cfff2 ulid=0x00643f type=ENTITYPTR(7) name=CWorldBase.m_penGradient13
  prop[44] @0x1cfffa ulid=0x006440 type=ENTITYPTR(7) name=CWorldBase.m_penGradient14
  prop[45] @0x1d0002 ulid=0x006441 type=ENTITYPTR(7) name=CWorldBase.m_penGradient15
  prop[46] @0x1d000a ulid=0x006442 type=ENTITYPTR(7) name=CWorldBase.m_penGradient16
  prop[47] @0x1d0012 ulid=0x006443 type=ENTITYPTR(7) name=CWorldBase.m_penGradient17
  prop[48] @0x1d001a ulid=0x006444 type=ENTITYPTR(7) name=CWorldBase.m_penGradient18
  prop[49] @0x1d0022 ulid=0x006445 type=ENTITYPTR(7) name=CWorldBase.m_penGradient19
ENTITY 141 uid=2216 class=classes\Trigger.ecl start=0x1d002a rt=5 props=37 trailer=16
  prop[0] @0x1d010e ulid=0x00cd01 type=STRING(5) name=CTrigger.m_strName len=13 lenoff=0x1d0112 val='Trigger voice'
  prop[1] @0x1d0123 ulid=0x00cd03 type=ENTITYPTR(7) name=CTrigger.m_penTarget1
  prop[2] @0x1d012b ulid=0x00cd04 type=ENTITYPTR(7) name=CTrigger.m_penTarget2
  prop[3] @0x1d0133 ulid=0x00cd05 type=ENTITYPTR(7) name=CTrigger.m_penTarget3
  prop[4] @0x1d013b ulid=0x00cd06 type=ENTITYPTR(7) name=CTrigger.m_penTarget4
  prop[5] @0x1d0143 ulid=0x00cd07 type=ENTITYPTR(7) name=CTrigger.m_penTarget5
  prop[6] @0x1d014b ulid=0x00cd14 type=ENTITYPTR(7) name=CTrigger.m_penTarget6
  prop[7] @0x1d0153 ulid=0x00cd15 type=ENTITYPTR(7) name=CTrigger.m_penTarget7
  prop[8] @0x1d015b ulid=0x00cd16 type=ENTITYPTR(7) name=CTrigger.m_penTarget8
  prop[9] @0x1d0163 ulid=0x00cd17 type=ENTITYPTR(7) name=CTrigger.m_penTarget9
  prop[10] @0x1d016b ulid=0x00cd18 type=ENTITYPTR(7) name=CTrigger.m_penTarget10
  prop[11] @0x1d0173 ulid=0x00cd08 type=ENUM(1) name=CTrigger.m_eetEvent1
  prop[12] @0x1d017b ulid=0x00cd09 type=ENUM(1) name=CTrigger.m_eetEvent2
  prop[13] @0x1d0183 ulid=0x00cd0a type=ENUM(1) name=CTrigger.m_eetEvent3
  prop[14] @0x1d018b ulid=0x00cd0b type=ENUM(1) name=CTrigger.m_eetEvent4
  prop[15] @0x1d0193 ulid=0x00cd0c type=ENUM(1) name=CTrigger.m_eetEvent5
  prop[16] @0x1d019b ulid=0x00cd32 type=ENUM(1) name=CTrigger.m_eetEvent6
  prop[17] @0x1d01a3 ulid=0x00cd33 type=ENUM(1) name=CTrigger.m_eetEvent7
  prop[18] @0x1d01ab ulid=0x00cd34 type=ENUM(1) name=CTrigger.m_eetEvent8
  prop[19] @0x1d01b3 ulid=0x00cd35 type=ENUM(1) name=CTrigger.m_eetEvent9
  prop[20] @0x1d01bb ulid=0x00cd36 type=ENUM(1) name=CTrigger.m_eetEvent10
  prop[21] @0x1d01c3 ulid=0x00cd0d type=STRINGTRANS(22) name=CTrigger.m_strMessage len=0 lenoff=0x1d01cb dtrs=0x1d01c7 val=''
  prop[22] @0x1d01cf ulid=0x00cd0e type=FLOAT(3) name=CTrigger.m_fMessageTime
  prop[23] @0x1d01d7 ulid=0x00cd0f type=ENUM(1) name=CTrigger.m_mssMessageSound
  prop[24] @0x1d01df ulid=0x00cd10 type=FLOAT(3) name=CTrigger.m_fScore
  prop[25] @0x1d01e7 ulid=0x00cd1e type=FLOAT(3) name=CTrigger.m_fWaitTime
  prop[26] @0x1d01ef ulid=0x00cd1f type=BOOL(2) name=CTrigger.m_bAutoStart
  prop[27] @0x1d01f7 ulid=0x00cd20 type=INDEX(9) name=CTrigger.m_iCount
  prop[28] @0x1d01ff ulid=0x00cd21 type=BOOL(2) name=CTrigger.m_bUseCount
  prop[29] @0x1d0207 ulid=0x00cd22 type=BOOL(2) name=CTrigger.m_bReuseCount
  prop[30] @0x1d020f ulid=0x00cd23 type=BOOL(2) name=CTrigger.m_bTellCount
  prop[31] @0x1d0217 ulid=0x00cd24 type=BOOL(2) name=CTrigger.m_bActive
  prop[32] @0x1d021f ulid=0x00cd25 type=RANGE(6) name=CTrigger.m_fSendRange
  prop[33] @0x1d0227 ulid=0x00cd26 type=ENUM(1) name=CTrigger.m_eetRange
  prop[34] @0x1d022f ulid=0x00cd28 type=INDEX(9) name=CTrigger.m_iCountTmp
  prop[35] @0x1d0237 ulid=0x00cd29 type=ENTITYPTR(7) name=CTrigger.m_penCaused
  prop[36] @0x1d023f ulid=0x00cd2a type=INDEX(9) name=CTrigger.m_ctMaxTrigs
ENTITY 142 uid=143 class=classes\WorldBase.ecl start=0x1d0257 rt=4 props=50 trailer=0
  prop[0] @0x1d02a7 ulid=0x006401 type=STRING(5) name=CWorldBase.m_strName len=10 lenoff=0x1d02ab val='World Base'
  prop[1] @0x1d02b9 ulid=0x006403 type=STRING(5) name=CWorldBase.m_strDescription len=10 lenoff=0x1d02bd val='non zoning'
  prop[2] @0x1d02cb ulid=0x006402 type=BOOL(2) name=CWorldBase.m_bZoning
  prop[3] @0x1d02d3 ulid=0x006404 type=BOOL(2) name=CWorldBase.m_bBackground
  prop[4] @0x1d02db ulid=0x006405 type=BOOL(2) name=CWorldBase.m_bAnchored
  prop[5] @0x1d02e3 ulid=0x00640a type=ENTITYPTR(7) name=CWorldBase.m_penGravity0
  prop[6] @0x1d02eb ulid=0x00640b type=ENTITYPTR(7) name=CWorldBase.m_penGravity1
  prop[7] @0x1d02f3 ulid=0x00640c type=ENTITYPTR(7) name=CWorldBase.m_penGravity2
  prop[8] @0x1d02fb ulid=0x00640d type=ENTITYPTR(7) name=CWorldBase.m_penGravity3
  prop[9] @0x1d0303 ulid=0x00640e type=ENTITYPTR(7) name=CWorldBase.m_penGravity4
  prop[10] @0x1d030b ulid=0x00640f type=ENTITYPTR(7) name=CWorldBase.m_penGravity5
  prop[11] @0x1d0313 ulid=0x006410 type=ENTITYPTR(7) name=CWorldBase.m_penGravity6
  prop[12] @0x1d031b ulid=0x006411 type=ENTITYPTR(7) name=CWorldBase.m_penGravity7
  prop[13] @0x1d0323 ulid=0x006412 type=ENTITYPTR(7) name=CWorldBase.m_penGravity8
  prop[14] @0x1d032b ulid=0x006413 type=ENTITYPTR(7) name=CWorldBase.m_penGravity9
  prop[15] @0x1d0333 ulid=0x006414 type=ENTITYPTR(7) name=CWorldBase.m_penFog0
  prop[16] @0x1d033b ulid=0x006415 type=ENTITYPTR(7) name=CWorldBase.m_penFog1
  prop[17] @0x1d0343 ulid=0x006416 type=ENTITYPTR(7) name=CWorldBase.m_penFog2
  prop[18] @0x1d034b ulid=0x006417 type=ENTITYPTR(7) name=CWorldBase.m_penFog3
  prop[19] @0x1d0353 ulid=0x006418 type=ENTITYPTR(7) name=CWorldBase.m_penFog4
  prop[20] @0x1d035b ulid=0x00641e type=ENTITYPTR(7) name=CWorldBase.m_penHaze0
  prop[21] @0x1d0363 ulid=0x00641f type=ENTITYPTR(7) name=CWorldBase.m_penHaze1
  prop[22] @0x1d036b ulid=0x006420 type=ENTITYPTR(7) name=CWorldBase.m_penHaze2
  prop[23] @0x1d0373 ulid=0x006421 type=ENTITYPTR(7) name=CWorldBase.m_penHaze3
  prop[24] @0x1d037b ulid=0x006422 type=ENTITYPTR(7) name=CWorldBase.m_penHaze4
  prop[25] @0x1d0383 ulid=0x006428 type=ENTITYPTR(7) name=CWorldBase.m_penMirror0
  prop[26] @0x1d038b ulid=0x006429 type=ENTITYPTR(7) name=CWorldBase.m_penMirror1
  prop[27] @0x1d0393 ulid=0x00642a type=ENTITYPTR(7) name=CWorldBase.m_penMirror2
  prop[28] @0x1d039b ulid=0x00642b type=ENTITYPTR(7) name=CWorldBase.m_penMirror3
  prop[29] @0x1d03a3 ulid=0x00642c type=ENTITYPTR(7) name=CWorldBase.m_penMirror4
  prop[30] @0x1d03ab ulid=0x006432 type=ENTITYPTR(7) name=CWorldBase.m_penGradient0
  prop[31] @0x1d03b3 ulid=0x006433 type=ENTITYPTR(7) name=CWorldBase.m_penGradient1
  prop[32] @0x1d03bb ulid=0x006434 type=ENTITYPTR(7) name=CWorldBase.m_penGradient2
  prop[33] @0x1d03c3 ulid=0x006435 type=ENTITYPTR(7) name=CWorldBase.m_penGradient3
  prop[34] @0x1d03cb ulid=0x006436 type=ENTITYPTR(7) name=CWorldBase.m_penGradient4
  prop[35] @0x1d03d3 ulid=0x006437 type=ENTITYPTR(7) name=CWorldBase.m_penGradient5
  prop[36] @0x1d03db ulid=0x006438 type=ENTITYPTR(7) name=CWorldBase.m_penGradient6
  prop[37] @0x1d03e3 ulid=0x006439 type=ENTITYPTR(7) name=CWorldBase.m_penGradient7
  prop[38] @0x1d03eb ulid=0x00643a type=ENTITYPTR(7) name=CWorldBase.m_penGradient8
  prop[39] @0x1d03f3 ulid=0x00643b type=ENTITYPTR(7) name=CWorldBase.m_penGradient9
  prop[40] @0x1d03fb ulid=0x00643c type=ENTITYPTR(7) name=CWorldBase.m_penGradient10
  prop[41] @0x1d0403 ulid=0x00643d type=ENTITYPTR(7) name=CWorldBase.m_penGradient11
  prop[42] @0x1d040b ulid=0x00643e type=ENTITYPTR(7) name=CWorldBase.m_penGradient12
  prop[43] @0x1d0413 ulid=0x00643f type=ENTITYPTR(7) name=CWorldBase.m_penGradient13
  prop[44] @0x1d041b ulid=0x006440 type=ENTITYPTR(7) name=CWorldBase.m_penGradient14
  prop[45] @0x1d0423 ulid=0x006441 type=ENTITYPTR(7) name=CWorldBase.m_penGradient15
  prop[46] @0x1d042b ulid=0x006442 type=ENTITYPTR(7) name=CWorldBase.m_penGradient16
  prop[47] @0x1d0433 ulid=0x006443 type=ENTITYPTR(7) name=CWorldBase.m_penGradient17
  prop[48] @0x1d043b ulid=0x006444 type=ENTITYPTR(7) name=CWorldBase.m_penGradient18
  prop[49] @0x1d0443 ulid=0x006445 type=ENTITYPTR(7) name=CWorldBase.m_penGradient19
ENTITY 143 uid=144 class=classes\WorldBase.ecl start=0x1d044b rt=4 props=50 trailer=0
  prop[0] @0x1d049b ulid=0x006401 type=STRING(5) name=CWorldBase.m_strName len=11 lenoff=0x1d049f val='wall pillar'
  prop[1] @0x1d04ae ulid=0x006403 type=STRING(5) name=CWorldBase.m_strDescription len=10 lenoff=0x1d04b2 val='non zoning'
  prop[2] @0x1d04c0 ulid=0x006402 type=BOOL(2) name=CWorldBase.m_bZoning
  prop[3] @0x1d04c8 ulid=0x006404 type=BOOL(2) name=CWorldBase.m_bBackground
  prop[4] @0x1d04d0 ulid=0x006405 type=BOOL(2) name=CWorldBase.m_bAnchored
  prop[5] @0x1d04d8 ulid=0x00640a type=ENTITYPTR(7) name=CWorldBase.m_penGravity0
  prop[6] @0x1d04e0 ulid=0x00640b type=ENTITYPTR(7) name=CWorldBase.m_penGravity1
  prop[7] @0x1d04e8 ulid=0x00640c type=ENTITYPTR(7) name=CWorldBase.m_penGravity2
  prop[8] @0x1d04f0 ulid=0x00640d type=ENTITYPTR(7) name=CWorldBase.m_penGravity3
  prop[9] @0x1d04f8 ulid=0x00640e type=ENTITYPTR(7) name=CWorldBase.m_penGravity4
  prop[10] @0x1d0500 ulid=0x00640f type=ENTITYPTR(7) name=CWorldBase.m_penGravity5
  prop[11] @0x1d0508 ulid=0x006410 type=ENTITYPTR(7) name=CWorldBase.m_penGravity6
  prop[12] @0x1d0510 ulid=0x006411 type=ENTITYPTR(7) name=CWorldBase.m_penGravity7
  prop[13] @0x1d0518 ulid=0x006412 type=ENTITYPTR(7) name=CWorldBase.m_penGravity8
  prop[14] @0x1d0520 ulid=0x006413 type=ENTITYPTR(7) name=CWorldBase.m_penGravity9
  prop[15] @0x1d0528 ulid=0x006414 type=ENTITYPTR(7) name=CWorldBase.m_penFog0
  prop[16] @0x1d0530 ulid=0x006415 type=ENTITYPTR(7) name=CWorldBase.m_penFog1
  prop[17] @0x1d0538 ulid=0x006416 type=ENTITYPTR(7) name=CWorldBase.m_penFog2
  prop[18] @0x1d0540 ulid=0x006417 type=ENTITYPTR(7) name=CWorldBase.m_penFog3
  prop[19] @0x1d0548 ulid=0x006418 type=ENTITYPTR(7) name=CWorldBase.m_penFog4
  prop[20] @0x1d0550 ulid=0x00641e type=ENTITYPTR(7) name=CWorldBase.m_penHaze0
  prop[21] @0x1d0558 ulid=0x00641f type=ENTITYPTR(7) name=CWorldBase.m_penHaze1
  prop[22] @0x1d0560 ulid=0x006420 type=ENTITYPTR(7) name=CWorldBase.m_penHaze2
  prop[23] @0x1d0568 ulid=0x006421 type=ENTITYPTR(7) name=CWorldBase.m_penHaze3
  prop[24] @0x1d0570 ulid=0x006422 type=ENTITYPTR(7) name=CWorldBase.m_penHaze4
  prop[25] @0x1d0578 ulid=0x006428 type=ENTITYPTR(7) name=CWorldBase.m_penMirror0
  prop[26] @0x1d0580 ulid=0x006429 type=ENTITYPTR(7) name=CWorldBase.m_penMirror1
  prop[27] @0x1d0588 ulid=0x00642a type=ENTITYPTR(7) name=CWorldBase.m_penMirror2
  prop[28] @0x1d0590 ulid=0x00642b type=ENTITYPTR(7) name=CWorldBase.m_penMirror3
  prop[29] @0x1d0598 ulid=0x00642c type=ENTITYPTR(7) name=CWorldBase.m_penMirror4
  prop[30] @0x1d05a0 ulid=0x006432 type=ENTITYPTR(7) name=CWorldBase.m_penGradient0
  prop[31] @0x1d05a8 ulid=0x006433 type=ENTITYPTR(7) name=CWorldBase.m_penGradient1
  prop[32] @0x1d05b0 ulid=0x006434 type=ENTITYPTR(7) name=CWorldBase.m_penGradient2
  prop[33] @0x1d05b8 ulid=0x006435 type=ENTITYPTR(7) name=CWorldBase.m_penGradient3
  prop[34] @0x1d05c0 ulid=0x006436 type=ENTITYPTR(7) name=CWorldBase.m_penGradient4
  prop[35] @0x1d05c8 ulid=0x006437 type=ENTITYPTR(7) name=CWorldBase.m_penGradient5
  prop[36] @0x1d05d0 ulid=0x006438 type=ENTITYPTR(7) name=CWorldBase.m_penGradient6
  prop[37] @0x1d05d8 ulid=0x006439 type=ENTITYPTR(7) name=CWorldBase.m_penGradient7
  prop[38] @0x1d05e0 ulid=0x00643a type=ENTITYPTR(7) name=CWorldBase.m_penGradient8
  prop[39] @0x1d05e8 ulid=0x00643b type=ENTITYPTR(7) name=CWorldBase.m_penGradient9
  prop[40] @0x1d05f0 ulid=0x00643c type=ENTITYPTR(7) name=CWorldBase.m_penGradient10
  prop[41] @0x1d05f8 ulid=0x00643d type=ENTITYPTR(7) name=CWorldBase.m_penGradient11
  prop[42] @0x1d0600 ulid=0x00643e type=ENTITYPTR(7) name=CWorldBase.m_penGradient12
  prop[43] @0x1d0608 ulid=0x00643f type=ENTITYPTR(7) name=CWorldBase.m_penGradient13
  prop[44] @0x1d0610 ulid=0x006440 type=ENTITYPTR(7) name=CWorldBase.m_penGradient14
  prop[45] @0x1d0618 ulid=0x006441 type=ENTITYPTR(7) name=CWorldBase.m_penGradient15
  prop[46] @0x1d0620 ulid=0x006442 type=ENTITYPTR(7) name=CWorldBase.m_penGradient16
  prop[47] @0x1d0628 ulid=0x006443 type=ENTITYPTR(7) name=CWorldBase.m_penGradient17
  prop[48] @0x1d0630 ulid=0x006444 type=ENTITYPTR(7) name=CWorldBase.m_penGradient18
  prop[49] @0x1d0638 ulid=0x006445 type=ENTITYPTR(7) name=CWorldBase.m_penGradient19
ENTITY 144 uid=145 class=classes\WorldBase.ecl start=0x1d0640 rt=4 props=50 trailer=0
  prop[0] @0x1d0690 ulid=0x006401 type=STRING(5) name=CWorldBase.m_strName len=11 lenoff=0x1d0694 val='tiny pillar'
  prop[1] @0x1d06a3 ulid=0x006403 type=STRING(5) name=CWorldBase.m_strDescription len=10 lenoff=0x1d06a7 val='non zoning'
  prop[2] @0x1d06b5 ulid=0x006402 type=BOOL(2) name=CWorldBase.m_bZoning
  prop[3] @0x1d06bd ulid=0x006404 type=BOOL(2) name=CWorldBase.m_bBackground
  prop[4] @0x1d06c5 ulid=0x006405 type=BOOL(2) name=CWorldBase.m_bAnchored
  prop[5] @0x1d06cd ulid=0x00640a type=ENTITYPTR(7) name=CWorldBase.m_penGravity0
  prop[6] @0x1d06d5 ulid=0x00640b type=ENTITYPTR(7) name=CWorldBase.m_penGravity1
  prop[7] @0x1d06dd ulid=0x00640c type=ENTITYPTR(7) name=CWorldBase.m_penGravity2
  prop[8] @0x1d06e5 ulid=0x00640d type=ENTITYPTR(7) name=CWorldBase.m_penGravity3
  prop[9] @0x1d06ed ulid=0x00640e type=ENTITYPTR(7) name=CWorldBase.m_penGravity4
  prop[10] @0x1d06f5 ulid=0x00640f type=ENTITYPTR(7) name=CWorldBase.m_penGravity5
  prop[11] @0x1d06fd ulid=0x006410 type=ENTITYPTR(7) name=CWorldBase.m_penGravity6
  prop[12] @0x1d0705 ulid=0x006411 type=ENTITYPTR(7) name=CWorldBase.m_penGravity7
  prop[13] @0x1d070d ulid=0x006412 type=ENTITYPTR(7) name=CWorldBase.m_penGravity8
  prop[14] @0x1d0715 ulid=0x006413 type=ENTITYPTR(7) name=CWorldBase.m_penGravity9
  prop[15] @0x1d071d ulid=0x006414 type=ENTITYPTR(7) name=CWorldBase.m_penFog0
  prop[16] @0x1d0725 ulid=0x006415 type=ENTITYPTR(7) name=CWorldBase.m_penFog1
  prop[17] @0x1d072d ulid=0x006416 type=ENTITYPTR(7) name=CWorldBase.m_penFog2
  prop[18] @0x1d0735 ulid=0x006417 type=ENTITYPTR(7) name=CWorldBase.m_penFog3
  prop[19] @0x1d073d ulid=0x006418 type=ENTITYPTR(7) name=CWorldBase.m_penFog4
  prop[20] @0x1d0745 ulid=0x00641e type=ENTITYPTR(7) name=CWorldBase.m_penHaze0
  prop[21] @0x1d074d ulid=0x00641f type=ENTITYPTR(7) name=CWorldBase.m_penHaze1
  prop[22] @0x1d0755 ulid=0x006420 type=ENTITYPTR(7) name=CWorldBase.m_penHaze2
  prop[23] @0x1d075d ulid=0x006421 type=ENTITYPTR(7) name=CWorldBase.m_penHaze3
  prop[24] @0x1d0765 ulid=0x006422 type=ENTITYPTR(7) name=CWorldBase.m_penHaze4
  prop[25] @0x1d076d ulid=0x006428 type=ENTITYPTR(7) name=CWorldBase.m_penMirror0
  prop[26] @0x1d0775 ulid=0x006429 type=ENTITYPTR(7) name=CWorldBase.m_penMirror1
  prop[27] @0x1d077d ulid=0x00642a type=ENTITYPTR(7) name=CWorldBase.m_penMirror2
  prop[28] @0x1d0785 ulid=0x00642b type=ENTITYPTR(7) name=CWorldBase.m_penMirror3
  prop[29] @0x1d078d ulid=0x00642c type=ENTITYPTR(7) name=CWorldBase.m_penMirror4
  prop[30] @0x1d0795 ulid=0x006432 type=ENTITYPTR(7) name=CWorldBase.m_penGradient0
  prop[31] @0x1d079d ulid=0x006433 type=ENTITYPTR(7) name=CWorldBase.m_penGradient1
  prop[32] @0x1d07a5 ulid=0x006434 type=ENTITYPTR(7) name=CWorldBase.m_penGradient2
  prop[33] @0x1d07ad ulid=0x006435 type=ENTITYPTR(7) name=CWorldBase.m_penGradient3
  prop[34] @0x1d07b5 ulid=0x006436 type=ENTITYPTR(7) name=CWorldBase.m_penGradient4
  prop[35] @0x1d07bd ulid=0x006437 type=ENTITYPTR(7) name=CWorldBase.m_penGradient5
  prop[36] @0x1d07c5 ulid=0x006438 type=ENTITYPTR(7) name=CWorldBase.m_penGradient6
  prop[37] @0x1d07cd ulid=0x006439 type=ENTITYPTR(7) name=CWorldBase.m_penGradient7
  prop[38] @0x1d07d5 ulid=0x00643a type=ENTITYPTR(7) name=CWorldBase.m_penGradient8
  prop[39] @0x1d07dd ulid=0x00643b type=ENTITYPTR(7) name=CWorldBase.m_penGradient9
  prop[40] @0x1d07e5 ulid=0x00643c type=ENTITYPTR(7) name=CWorldBase.m_penGradient10
  prop[41] @0x1d07ed ulid=0x00643d type=ENTITYPTR(7) name=CWorldBase.m_penGradient11
  prop[42] @0x1d07f5 ulid=0x00643e type=ENTITYPTR(7) name=CWorldBase.m_penGradient12
  prop[43] @0x1d07fd ulid=0x00643f type=ENTITYPTR(7) name=CWorldBase.m_penGradient13
  prop[44] @0x1d0805 ulid=0x006440 type=ENTITYPTR(7) name=CWorldBase.m_penGradient14
  prop[45] @0x1d080d ulid=0x006441 type=ENTITYPTR(7) name=CWorldBase.m_penGradient15
  prop[46] @0x1d0815 ulid=0x006442 type=ENTITYPTR(7) name=CWorldBase.m_penGradient16
  prop[47] @0x1d081d ulid=0x006443 type=ENTITYPTR(7) name=CWorldBase.m_penGradient17
  prop[48] @0x1d0825 ulid=0x006444 type=ENTITYPTR(7) name=CWorldBase.m_penGradient18
  prop[49] @0x1d082d ulid=0x006445 type=ENTITYPTR(7) name=CWorldBase.m_penGradient19
```

## Appendix B — parser coverage and limits

- Covered exactly: state header (WLIF/DTRS/NFID/BGVW/BRDP/BDRO/
  VWPS/TBPS), creation pass (ENs2 by-ID), ENT4/ENT3/ENT2/no-chunk
  entity headers, brush/terrain indices, PART, PRPS with all 26
  EPT types, model objects (MTEX/ATCH recursion), model instances
  (MI03 and legacy SKMI), anim/sound objects, LIGH shadow layers,
  and the plain/live/rational/movable trailer grammar incl. the
  CMovableEntity MENT block (MovableEntity.es:509).
- The trailer grammar is the one place the stream is not
  self-delimiting (length depends on the entity's C++ class
  chain). It was resolved against the ENT4 anchor scan (1585
  occurrences, first exactly at the creation-pass end) and every
  trailer was *validated* (state-count arithmetic / MENT
  structure), so a mis-sized property would still desync —
  none did.
- Classes with extra post-base stream reads that occur in other
  levels but **not** in this one (verified absent from the
  creation pass): CFireworks / CSummoner / CAirElemental
  (particle-emiter block) and CPlayer (message array). The
  parser would need those two formats added before being run
  on a level containing them.
- Property names come from the `*_tables.h` files under
  Sources/EntitiesMP, Sources/Entities and
  Sources/Engine/Classes (2,229 properties resolved; the few
  unresolved ulids are base-class internals and are printed as
  `name=None` in the trace).
