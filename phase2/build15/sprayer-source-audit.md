# Sam Build 15 — Lane B: sprayer source audit (READ-ONLY)

Scope: identify the 256-byte records behind the FREEGUARD catches, audit
MI03 model-instance addressing (route 2), and audit entity lifecycle for
dangling read destinations. Engine source read-only at
`repo/fgs-psvita/Sources/`; CTR backend in `Engine/Graphics/Gfx_*_CTR.*`
(the `repo/platform3ds/` dir contains only the toolchain cmake file —
the backend lives in-tree). Builds on
`phase2/build14/lane-b-pattern-hunt.md`; nothing there is repeated
except where a verdict changes.

**Headline: the 256-byte record is a texture tile / texture row.**
The CTR texture upload path works in 8×8 RGBA8 tiles of exactly
256 bytes, its staging buffers are plain `malloc` on the same dlmalloc
heap, and — decisively — texture uploads fire *during* the state read,
not just at render time, because `CTextureData::Read_t` ends in an
upload-at-load. Every observed data flavour at mem−4 is a texel-buffer
flavour. The MI03/container relocation theory (route 3, and route 2 in
its container form) is **killed by the source**: every CTString-bearing
object in the load path is either heap-stable, constructed in place, or
deep-copied. What survives is narrower than Lane B's ranking: either a
writer stores texture-buffer interior pointers into string fields
(route 1, pointer-table spray), or a destination address is computed
into a texture buffer by a path not visible in the load-path source.

---

## Hunt 1 — the 256-byte records: candidates, sized and timed

### Candidate 1 (TOP): CTR tiled-texture staging buffer `pubStage`

- Site: `Engine/Graphics/Gfx_wrapper_CTR.cpp:1454` —
  `UBYTE *pubStage = malloc(slLevel + 64)`, filled by
  `CTR_SwizzleLevel` (:1463, defined :898), consumed by
  `C3D_TexLoadImage` (:1529 area), freed immediately after each mip
  level of each upload.
- Element arithmetic: the PICA tiled layout is 8×8-texel tiles,
  Morton-ordered, 64 texels × 4 B = **256 B per tile**. The backend's
  own offset arithmetic states it verbatim at :1480–1481:
  `slT = (pixTY * (pixLW/8) + pixTX) * 256 + MortonIndex(x%8, y%8) * 4`.
  Any tile-start pointer inside this buffer is base + k·256, and the
  word at pointer−4 is the previous tile's last texel (Morton index
  63 = texel (7,7)).
- Companion buffer: `pubLin` (:1420, `malloc(pixLW*pixLH*4)`), the
  linear padded RGBA staging — rows are 256 B whenever the padded
  width is 64 texels, contents are the same texels pre-swizzle in
  A,B,G,R byte order.
- When filled during Load_t: **continuously, interleaved with the
  state read.** `CTextureData::Read_t` (Graphics/Texture.cpp:689)
  ends at :1035 with `if (!_bExport && bHasContext &&
  !(td_ulFlags&TEX_STATIC)) SetAsCurrent();` — upload-at-load.
  `SetAsCurrent` (:1207) calls `gfxUploadTexture` (:1405/:1410) →
  `UploadTexture_CTR`. Texture reads are triggered by: dictionary
  preload of every `.tex` (Base/Stream.cpp:786–808,
  `DictionaryPreload_t`), brush texture loads, every MI03 texture
  instance (`ti.ti_toTexture.SetData_t(fnTex)`,
  Base/ReplaceFile.cpp ReadMeshInstances_t), and every model-object
  texture in pass 2. The catch brackets (dense 896–1145, empty
  288–512 / 768–896) are exactly the brackets where rt-3 entities
  force fresh texture loads/uploads per entity.
- Reader walks it? The upload loop itself walks it tile by tile
  (`CTR_SwizzleLevel` writes it; the ORIENT probe reads it back at
  :1470–1500). No string code reads it — see mechanism section.

### Candidate 2: engine texture pixel buffer `CTextureData::td_pulFrames`

- Sites: `Engine/Graphics/Texture.cpp:781` (`AllocMemory(slTexSize)`),
  :903, :1276; frame size from `GetMipmapOffset(15, w, h) *
  BYTES_PER_TEXEL` (:334; `BYTES_PER_TEXEL` = 4, Texture.h:26). One
  contiguous buffer holds all frames × all mips, ULONG texels.
- Element arithmetic: a mip row is 256 B whenever that mip's width is
  64 texels — level 0 of every 64-wide texture (the commonest model
  texture size in this game), and the 64-wide mip of every 128/256/
  512-wide texture. Row starts are base + k·256 within that mip.
- When filled: same triggers as Candidate 1 (preload + pass-2
  SetData_t), but the buffer **persists** for the life of the texture
  (stock-held), unlike the transient staging. Clusters spanning
  0x080C5000–0x09190700 across six heap regions fit several persistent
  texture buffers better than one transient staging allocation.
- mem−4 flavours: RGBA ULONG texels — 0xff...... (opaque texel),
  0xff0000ff / 0x0000ff00 (channel-mask-like texels), 0xFFFFFF-tailed
  words, zeros (transparent/black texels), and the repeated
  0xA9616161 (a flat-colour texel repeated across a tile boundary —
  the identical word at both 0x8859600 and 0x8859700 is exactly what
  two adjacent rows/tiles of a flat or gradient texture produce).

### Candidate 3: brush shadow-layer buffers `bsl_pubLayer`

- Site: `Engine/Brushes/BrushShadows.cpp:227` and :326 —
  `bsl_pubLayer = (UBYTE*)AllocMemory(slLayerSize)`, read during the
  brush phase (`CBrushArchive::Read_t`, before the state phase).
- Arithmetic: UBYTE intensity maps; row stride = layer width in
  bytes, 256 only for a 256-wide layer. Contents are intensity bytes:
  0xFF-runs and small values fit; the structured texel words
  (0xff0000ff) fit only as coincidence of four bytes. **Verdict:
  possible contributor, poor fit, wrong phase** (filled before pass 2
  begins; catches are episodic *within* pass 2).

### Candidate 4: sound sample buffer `CSoundData::sd_pswBuffer`

- Site: `Engine/Sound/SoundData.cpp:171` —
  `(SWORD*)AllocMemory(slBufferSize+8)`, filled when a sound object
  with SOF_PLAY is read (75 SOUNDOBJECT reads in Window B).
- Arithmetic: 256 B = 128 SWORD samples; no record structure.
  mem−4 would be two sample values; 0xff0000ff / 0xA9616161 as sample
  pairs are implausible. **Verdict: rejected as the record owner**
  (kept only because Window B's sound density correlates with
  catches — but so does its texture density, which fits the data).

### Checked and eliminated (no 256-byte element, or not heap, or not load-path)

| Candidate | Why not |
|---|---|
| Ska `MeshVertex`/`MeshNormal` (Ska/Mesh.h:34/:58) | 16 B each (3 floats + dummy). 16 vertices = 256 B but mem−4 would be a dummy/coord word, not texel flavours; mesh arrays are stock-held from `.bmd` reads in preload, not episodic in pass 2. |
| `MeshVertexWeight` 8 B, `MeshTriangle` 12 B, `MeshVertexMorph` 32 B (Mesh.h:145/:118/:171) | No divisor relationship that yields identical mem−4 words at stride neighbours. |
| Old-model `CModelData` arrays (Models/ModelData.h:82–90) | Frame vertices are 8/16-bit packed (3–6 B); no 256 B element. (Confirms the brief: model vertices are not it — and neither is anything else in CModelData.) |
| CTR vertex staging ring `CTR_pubStage` (Gfx_wrapper_CTR.cpp:529–550) | `linearAlloc` — ctrulib **linear heap, not the dlmalloc heap** the bad pointers live in (0x080C–0x0919 region, break ≈0x91D2000). Also `CTRVtx` is 44 B (:523–527), not a 256 divisor pattern. Exonerated, consistent with the Build 11 audit. |
| `CTR_aTex[1024]` texture-object table (:624–625) | Static BSS, not heap; `CTRTexObj` ≈ 64 B (ULONG + C3D_Tex + flags/dims), not 256 B. |
| `CFontData::fd_fcdFontCharData[256]` (Graphics/Font.h:57) | 256 is the *count*; `CFontCharData` is 16 B (4 PIX). Fonts load at engine init, outside the Load_t registry window. |
| `CWorld` info arrays `wo_attTextureTransformations.New(256)` etc. (World/World.cpp:100–105) | 256 is the count; elements are small settings structs read once in ReadInfo_t (WorldIO.cpp:378/:492), not walked during pass 2. |
| `CStaticStackArray` allocation step 256 (Templates/StaticStackArray.cpp:33; DynamicStackArray.cpp:33) | 256 *elements*, and growth is element-wise `operator=` (StaticArray.cpp:50–68) — see Hunt 2. A red herring worth naming because "256" greps hit it first. |
| LayerMixer light tables (Light/LayerMixer.cpp) | 256-entry intensity LUTs are stack/static mixing tables, not heap record arrays walked in pass 2. |

### The single most probable owner

**The RGBA8 texture pixel-data family — `td_pulFrames` (persistent)
and the CTR upload staging pair `pubLin`/`pubStage` (transient) —
with `pubStage`'s 8×8-tile geometry the exact stride source.**
It is the only candidate that simultaneously gives: exact 256 B
records; texel-shaped mem−4 words in all four observed flavours
(opaque 0xff……, mask-like 0xff0000ff/0x0000ff00, …FFFFFF tails,
zeros); identical mem−4 words at stride neighbours (flat texture
areas); multiple clusters across the heap (many textures); cluster
addresses just below the break late in the load (big recent texture
allocations); and episodic, pass-2-interleaved fill timing
(upload-at-load, Texture.cpp:1035). The two imperfect flavours —
the plausible-float word and dump 28's 17-18-19-20 run — are single
words in single dumps; as texel bytes they are unremarkable (a texel
whose bytes are 11 12 13 14 is a dark bluish texel), whereas under
every non-texture candidate the *texel* words are the ones needing
excuses.

---

## Hunt 2 — route-2 addressing audit: MI03 model-instance reads

### How MI03 destinations are addressed (all stable)

`ReadModelInstance_t` (Base/ReplaceFile.cpp:858) dispatches MI03 →
`ReadModelInstanceNew_t` (:830). Every CTString read in the block
lands in one of these destinations:

1. **The instance name** — read into a *stack local*
   `CTString strModelInstanceName` (:843–844), then
   `mi.SetName(strModelInstanceName)`. The `mi` itself is either the
   entity's member instance (`PROPERTY(ep_slOffset, CModelInstance)`,
   Entities/EntityProperties.cpp:382), the entity's heap instance
   (`*GetModelInstance()`, Entities/Entity.cpp:3342, created by
   `CreateModelInstance("Temp")` at :3340), or a heap child (below).
   No string read ever writes directly into `mi_strName` from the
   stream.
2. **Texture-instance IDs** — stack local `CTString strTexID`
   (ReadMeshInstances_t, ReplaceFile.cpp ~:713), consumed by
   `TextureInstance::SetName(CTString&)` — by **reference**
   (Ska/ModelInstance.h:88) — which only hashes it into the string
   table. The texture itself is loaded by
   `ti.ti_toTexture.SetData_t(fnTex)` into a `CTextureObject` that
   lives inside `MeshInstance::mi_tiTextures`, a
   `CStaticArray<TextureInstance>` sized once by `New(ctti)` —
   elements **constructed in place** by `new Type[n+1]`
   (Templates/StaticArray.cpp:37–47), never moved afterwards.
3. **Collision-box names** — stack local `CTString strName`
   (ReadColisionBoxes_t, ReplaceFile.cpp ~:815), then
   `cb.SetName(strName)` where `cb` is an element of
   `mi.mi_cbAABox`, a `CStaticArray<ColisionBox>` sized once by
   `New(ctcb)` — again constructed in place, never relocated.
4. **Played-anim IDs / parent-bone ID** — stack locals
   (`strPlayedAnimID`, `strParenBoneID`), hashed only.
5. **Children** — `CreateModelInstance("Temp")` heap-allocates each
   child (Ska/ModelInstance.cpp ~:48), the pointer is added to
   `mi.mi_cmiChildren`, a `CDynamicContainer<CModelInstance>` =
   `CStaticStackArray<CModelInstance*>` — a **pointer** container
   (Templates/DynamicContainer.cpp:75: `this->Push() = ptNewObject`).
   The child object never moves; recursion reads into `*pcmi`.

**There is no placement construction, no array of CModelInstance by
value, and no relocation of any CTString-bearing object anywhere in
the MI03 path.** `CModelInstance`'s copy ctor and `operator=` are
explicitly forbidden stubs (Ska/ModelInstance.cpp, "Forbiden /
ASSERT(FALSE)") — in a release build a hypothetical copy would
produce an *uninitialised* object, but no container in the path ever
copies one: children are pointers, mesh/collision arrays hold only
their own small structs, constructed in place.

### Every by-value / copy / move site for CTString-bearing objects in the load path

| Site | Form | Verdict |
|---|---|---|
| `CModelInstance::SetName(CTString strName)` — Ska/ModelInstance.h:216, Ska/ModelInstance.cpp:859; called from ReplaceFile.cpp:845 (MI03 name), ModelInstance.cpp:~54 (CreateModelInstance) | By value | **Safe.** CTString has a real copy ctor that StringDuplicates (Base/CTString.inl, copy ctor). Param dtor frees the param's own duplicate; `mi_strName = strName` duplicates again before freeing (CTString.inl operator=). No shared ownership at any instant. |
| `ColisionBox::SetName(CTString strName)` — Ska/ModelInstance.h:52 (inline); called from ReadColisionBoxes_t and `CModelInstance::AddColisionBox` (ModelInstance.cpp:229) | By value | Safe, same reasoning. |
| `CreateModelInstance(CTString strName)` — Ska/ModelInstance.h:274, ModelInstance.cpp:~48; called from ReplaceFile.cpp (old-format reader ~:671, ReadOffsetAndChildren_t ~:855) and Entity.cpp:3340 | By value | Safe, same reasoning; object itself is `new`'d and pointer-held forever after. |
| `TextureInstance::operator=` — Ska/ModelInstance.h:76–85 | Hand-rolled **move**: copies the ID, re-sets its own texture by name, then `SetData(NULL)` on the *source* | The one genuinely dangerous copy in the Ska headers — it mutates its source. **Not exercised in the load path:** `mi_tiTextures` is only ever `New()`'d and indexed (ReadMeshInstances_t); `CStaticArray::Expand` (the only assignment-driven relocation, StaticArray.cpp:59–63) is never called on it during a read. Flagged for the record; cannot explain the catches. |
| `CStaticArray<Type>::Expand` — Templates/StaticArray.cpp:50–68 | Realloc-move via element-wise `operator=` + `delete[]` | Proper copies for every element type used in the load path (CTString deep-copies; AnimList's stack-array member deep-copies via CopyArray). Exercised in the load path only by `CStaticStackArray<AnimList>::Push(ctal)` (ReadAnimQueue_t) — PlayedAnim is POD. **Not bitwise, not a stale-pointer source.** |
| `CDynamicStackArray<CTFileName> strm_afnmDictionary` growth — Base/Stream.h:84, Stream.cpp ReadDictionary_intenal_t (`Push(ctFileNamesNew)`) | Block-list array (Templates/DynamicArray.cpp / DynamicStackArray.cpp:57–72) | Elements live in fixed blocks and **never move**; `operator[]` walks a pointer table. The name table (`strm_ntDictionary`) holding pointers into these elements is therefore safe across growth. Eliminated. |
| `CSoundObject::Read_t`'s `so_sp = so_spNew` — Sound/SoundObject.cpp | Member assignment | CSoundParameters holds no CTString (floats/flags only). Non-issue. |
| `CTString::operator+` / `operator+=` temporaries — Base/CTString.cpp | By-value returns with deep copy ctor | Sound in isolation; the lone Build 13 `operator+` catch (0x80621C0, the only non-256-aligned pointer) remains a *victim* of the same bad state, not a mechanism — its input string was already holding a non-chunk pointer when the temporary was freed. |

**Hunt 2 verdict:** route 2 in its container/relocation/by-value
forms is **dead**. MI03 destinations are stack locals, in-place array
elements, or pointer-held heap objects, and every copy in the path
deep-copies. If a destination is ever wrong, it is wrong at the
`PROPERTY(this + ep_slOffset)` step for entity-member reads
(Entities/EntityProperties.h:132) — i.e. entity base or class-table
offset — not inside the model-instance machinery. Note this also
weakens Lane B's "rt-3 correlation ⇒ MI03 destination" inference:
the MI03 correlation is at least as well explained by MI03's *side
effects* (per-entity texture loads → uploads → staging churn) as by
its destinations.

---

## Hunt 3 — entity lifecycle: is any walked destination dangling?

### Where the pass-2 walk comes from

- Pass 1 (World/WorldIO.cpp:643): `CreateEntity_t(plPlacement,
  fnmClass)` for all 1585 entities → `CWorld::CreateEntity`
  (World/World.cpp:247–258 area) adds each entity to
  `wo_cenEntities` and `wo_cenAllEntities`, both
  `CDynamicContainer<CEntity>` (World/World.h:66, :186) — pointer
  containers; entities are individually heap-allocated by their
  class's creation function and **never move or die during the
  load**.
- Pass 2 (WorldIO.cpp:676–685): `wo_cenAllEntities[iEntity].Read_t
  (istr)` — index into the pointer container, in pass-1 creation
  order. The container's pointer array may `Expand` during pass 1
  (element-wise pointer copies, StaticArray.cpp:50–68) but the
  pointees are stable.
- Post-pass-2 (WorldIO.cpp:699–710): entities flagged ENF_DELETED
  are `RemReference()`'d and removed from `wo_cenEntities` — the
  only entity destruction in ReadState_new_t, and it happens
  **after** every Read_t has run. It cannot dangle a pass-2
  destination.

### Created-and-destroyed earlier in the same load

1. **Dictionary preload serials** — `DictionaryPreload_t`
   (Stream.cpp:786) obtains every dictionary `.tex`/`.mdl` into the
   stocks; `DictionaryReadEnd_t` (Stream.cpp:766–808) **releases**
   the preloaded copies the world didn't keep. This runs twice —
   after the brush phase (WorldIO.cpp:233) and after the state
   phase (WorldIO.cpp:308) — i.e. *between* phases, never during
   pass 2. It frees texture/model data (plausibly recycling heap
   into later `td_pulFrames` allocations — relevant to *where*
   texture buffers land, not to dangling destinations).
2. **Skip-path stack dummies — the only destruction inside pass 2.**
   For properties present in the file but not in the loaded class,
   ReadProperties_t's not-found branch uses stack dummies:
   `CTString strDummy` (safe), `SkipModelInstance_t`
   (ReplaceFile.cpp:876: a stack `CModelInstance miDummy` fully read
   — meshes, textures, children heap-created via CreateModelInstance
   — then destroyed at scope exit), `SkipSoundObject_t` (:941),
   `SkipModelObject_t` (:312). Notes: (a) `CModelInstance`'s
   destructor body is **empty** (ModelInstance.cpp) — member arrays
   destruct normally, but the heap children in `mi_cmiChildren` are
   *leaked*, not freed (the pointer container's dtor frees only the
   pointer array), so skip-dummies cannot produce use-after-free of
   a walked destination either; (b) a skip-dummy's reads are into
   the dummy's own live members — destinations valid by
   construction. **Eliminated as a dangling source**, but recorded:
   it is the one place pass 2 creates and destroys model instances,
   and its texture loads add to the Hunt-1 churn.
3. **Brush-phase temporaries** — brushes/sectors/polygons are
   archive-held (`wo_baBrushes.ba_abrBrushes`, indexed by
   `CEntity::Read_t` for RT_BRUSH, Entity.cpp:3313); shadow layers
   are list-held by their shadow maps. Nothing brush-side is
   destroyed before or during pass 2 (`RemoveDummyLayers` runs
   after, WorldIO.cpp:725).
4. **Per-entity allocations in Read_t itself** — RT_MODEL/
   RT_EDITORMODEL entities `new CModelObject` + `new CShadingInfo`
   (Entity.cpp:3326–3327); RT_SKAMODEL entities
   `CreateModelInstance("Temp")` (:3340). Assigned once, into
   members of a fresh entity whose pointers were NULL from pass-1
   construction. No prior occupant, no double-read in the file
   (offline parser lockstep). Eliminated.

**Hunt 3 verdict:** no entity or model instance walked by pass 2 is
created-and-destroyed earlier in the load. The walked list is
pass-1-created, pointer-held, and stable; the only in-pass
destruction is of stack skip-dummies whose destinations die with
them and are never re-walked. **The dangling-destination theory is
dead.** Combined with Hunt 2, the destination object and its address
are exonerated at every site the source can see — which pushes the
remaining probability mass onto the *contents*: the word in
`str_String` was written there by something other than the string's
own constructor/assignment (route 1), with texture-buffer interior
pointers as the written values.

---

## Ranked candidate mechanisms (consolidated)

1. **Route 1, pointer-valued spray from the texture path: string
   fields are overwritten with interior pointers of texture pixel
   buffers (`td_pulFrames` / CTR staging), by a writer in or around
   the upload-at-load path.** *Explains:* 256 alignment and stride
   clusters (tile/row geometry, Gfx_wrapper_CTR.cpp:1480); all
   texel flavours at mem−4; identical mem−4 at stride neighbours;
   episodic brackets tracking per-entity texture churn in the rt-3
   range; catches from entity ~129 onward (first texture-heavy
   stretch); migrating death point (whichever DTRS free first meets
   a guard-passing fake header); the file's innocence. *Fails /
   open:* no writing instruction has been identified — the upload
   code writes texels, never pointers, into its own buffers, and no
   source-visible path copies a texture-buffer pointer into a
   CTString. The writer is still unnamed; this mechanism says
   *what the values are*, not yet *who wrote them*.
2. **Route 2 residue: `PROPERTY(this + ep_slOffset)` addressing is
   wrong for a subset of entity-member string reads, landing the
   "CTString" inside a texture buffer.** *Explains:* the same
   geometry, if the mis-addressed word happens to be a stored
   texture pointer. *Fails:* requires the entity base or the
   ecc-generated class offset table to be wrong *episodically*
   (same class, same property — Trigger prop[21] — reads fine in
   most entities and the offline layout is uniform); no
   source-visible defect; Hunt 2/3 exonerated every other
   addressing step. Demoted below #1 but not eliminable by reading
   alone — the discriminating experiment below separates them.
3. **Route 3 (bitwise relocation / by-value corruption in MI03 or
   containers).** *Eliminated by this audit* (Hunt 2): deep copy
   ctor, in-place array construction, pointer containers,
   block-stable dictionary array. The one dangerous copy
   (TextureInstance::operator=) is unreachable in the load path.
4. **Dangling destination from load-time lifecycle.** *Eliminated
   by this audit* (Hunt 3).
5. **dlmalloc header corruption / bad file data.** Already demoted /
   ruled out in Lane B; nothing in this audit rehabilitates them.

## The discriminating experiment

**Registry-tag the texture buffers + watchpoint one string field.**
Two cheap instrumentations in one build, both inside the existing
registry window:

1. In `UploadTexture_CTR` (Gfx_wrapper_CTR.cpp, at the `pubStage`
   malloc :1454 and `pubLin` malloc :1420) and in
   `CTextureData::Read_t`'s frame allocation (Texture.cpp:781),
   log `base..base+size` of every texture pixel buffer live during
   the state phase into a static range table (pointer + size +
   kind + texture name). Extend the FREEGUARD print: when it catches
   a bad free, test the pointer against the range table and print
   `TEXHIT kind=<frames|lin|stage> tex=<name> off=<ptr-base>
   off%256=<n>` when it lands inside one.
2. At the entity-896 marker, snapshot the `str_String` word of the
   *next* Trigger's `m_strMessage` (or simply: in
   `operator>>` (CTString.cpp:320), before freeing, if the pointer
   is a TEXHIT, also print the destination address
   `&strString.str_String` and the owning entity index/class).

Outcomes: if catches print TEXHIT with `off%256 == 0` inside
`td_pulFrames`/staging of a *named, recently loaded* texture,
mechanism #1's value-origin is convicted and the follow-up is a
hardware watchpoint (or a canary entity) on that string field to
catch the writer PC. If catches are TEXHIT-negative, the texture
theory dies in one run and route 2 residue (#2) becomes the lead —
in which case the destination-address print from step 2 (entity
base + offset vs the member's true address, checkable against the
class layout) convicts or clears the addressing directly. Either
way one build settles what three builds of pattern analysis could
not: **whether the bad pointer was ever inside a texture buffer,
and whether the field it came from is the field the class table
claims.**
