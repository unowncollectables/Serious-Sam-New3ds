# Patch 21 — Build 15: TEXHIT + FREEGUARD v4 neighbour guard + read ctx

Build 15 (UniqueId 0x53A10, CTR-P-SAM16, title
0x00040000053A1000). Inputs: `crash-analysis-build14.md`
(dump 29: the killer free passed FREEGUARD v3 and the
registry — its own header was fully legal, size field 0x29;
the fake was the NEXT chunk, "size" 0x100, fd =
`_ZTV17CModelDestruction`+8, bk = 5, and `_free_r` died on
the forward-unlink store to bk+8 = 0xD at entity #401, a
ModelHolder2 STRING read), and
`build15/sprayer-source-audit.md` (Lane B: the 256-byte
records behind every catch are texture pixel data — CTR
upload works in 8×8 RGBA8 tiles of exactly 256 B, staging
buffers `pubLin`/`pubStage` are dlmalloc, `td_pulFrames`
rows are 256 B at 64-wide mips, and uploads fire *during*
the state read via upload-at-load; routes 2-container and 3
and the dangling-destination theory are dead). All Build
12–14 machinery is kept (texpad, FREEGUARD v3, registry,
REGROW, state markers /32). All markers rebranded B14 → B15;
banner "SAM3DS BUILD 15 (texhit + neighbour guard + read
ctx)"; engine log `build15.log`.

## 1. TEXHIT range-tagging (Engine/Base/Memory.cpp, Memory.h)

While the registry window (`CWorld::Load_t`) is open,
texture pixel buffers are range-tagged in a static table
(4,096 entries: base, size, 64-char label, stale flag;
Memory.cpp:241–302):

- `CTextureData::td_pulFrames` allocations — Texture.cpp
  :788 (Read_t frame buffer, label `frames:<texfile>`),
  :915 (effect-source buffer, `frames-fx:<texfile>`), :1294
  (effect re-allocation, `frames-fx:<texfile>`).
- CTR upload staging — Gfx_wrapper_CTR.cpp :1430 (`pubLin`,
  label `lin:tex=<GL name> <w>x<h> lv<n>`), :1474
  (`pubStage`, `stage:…`; tag size excludes the 64-byte
  canary tail). The texture's file name is not reachable
  from the backend function, so the bound texture's GL name
  stands in.

Tags are removed when the buffer is freed: `FreeMemory`
untags on its normal path (Memory.cpp:703 — covers every
`td_pulFrames` free), `ResizeMemory` moves a tag to the new
address across a realloc (:783–789), and the wrapper untags
at each of its raw `free()` sites (Gfx_wrapper_CTR.cpp
:1461, :1480, :1519, :1528, :1545). Re-tagging the same base
refreshes the entry in place. Entries still live at window
close are marked **stale** (the buffers outlive the window
but nothing refreshes their tags outside it), and a stale
hit is printed as such. On table overflow the tagger counts
the overflow, prints `TEXFULL` once, and stops tagging —
the guard itself is unaffected. Window close now also
prints `tex=<live> texoverflow=<n>`.

Every guard catch line (FREEGUARD / REGSIZE / REGMISS /
NEIGHBOUR) gains, via `Sam3DSGuardSuffix` (Memory.cpp:404):

```
TEXHIT=<label>+0x<offset> off%256=<n> [stale]   (or TEXHIT=none)
CTX ent=<n> class=<...> prop=<...> dst=0x<...>
```

A catch whose pointer lands inside a named texture buffer
with `off%256 == 0` convicts Lane B's mechanism #1 (a writer
stores texture-buffer interior pointers into string
fields); uniformly `TEXHIT=none` catches kill the texture
theory in one run and promote the route-2 residue
(`PROPERTY(this+ep_slOffset)` addressing) — which the CTX
destination address then convicts or clears directly
against the class layout.

## 2. Read-context globals (EntityProperties.cpp, WorldIO.cpp)

Dump 29's entity (#401) had to be triangulated from three
stack slots; the /32 markers only bracket. Now the state
reader records its own position in plain globals
(Memory.cpp:334–345; declarations Memory.h:61–62), written
with no formatting on the hot path:

- `CWorld::ReadState_new_t` resets the entity ordinal to −1
  at entry (WorldIO.cpp:576) and sets it per pass-2
  iteration (WorldIO.cpp:677 — the loop already existed;
  pass 1 creates, pass 2 reads, in the same order).
- `CEntity::ReadProperties_t`, in the found branch, before
  the STRING read (EntityProperties.cpp:301) and before the
  STRINGTRANS DTRS+read (:313), stores the entity's class
  name (`en_pecClass->ec_pdecDLLClass->dec_strName`), the
  property name (`pepProperty->ep_strName`), and the
  destination field address
  (`&PROPERTY(pepProperty->ep_slOffset, CTString)` =
  entity base + `ep_slOffset`).

FreeMemory prints them on catches as the CTX part of the
suffix above.

## 3. FREEGUARD v4 neighbour sanity (Memory.cpp:441–472)

Validating the freed block (Builds 12–14's whole approach)
is structurally blind to dump 29's shape, so after a block's
own header passes v3 (and the registry cross-check),
`Sam3DSNeighbourInsane()` walks exactly the path `_free_r`
will — with bounds checks *before* every dereference beyond
the size words:

- next = chunk + (size field & ~1) — v3 already proved
  next ≤ break; the next chunk's size word is read only if
  next+8 ≤ break;
- after-next = next + (next size & ~3); validation is
  skipped entirely if after-next is out of window
  (after-next == break is the top chunk, which `_free_r`
  merges into without unlinking);
- forward consolidation engages iff after-next's
  PREV_INUSE bit is clear. Only then are the next chunk's
  fd/bk judged: both must be 8-aligned and inside
  [heap base (`__malloc_sbrk_base`), current break).

Dump 29's fake fails both tests (fd = 0x0054BA40, a .data
vtable; bk = 5). On failure the free is skipped, counted
with the other guard skips, and logged (64 printed):

```
SAM3DS B15 FREEGUARD NEIGHBOUR mem=… next=… fd=… bk=… TEXHIT=… CTX … -- free skipped
```

`ResizeMemory` gets the same check (Memory.cpp:736–742):
realloc consolidates exactly like free, so a sane-header /
insane-neighbour block takes the REGROW bypass instead of
reaching realloc.

Known cost, stated plainly: a *legitimate* free chunk
sitting at the head or tail of a dlmalloc bin has one of
fd/bk pointing at the bin sentinel inside `__malloc_av_`
(.bss), which is outside the heap window — such a
neighbour also trips v4 and the free is skipped (a bounded
leak). That is the accepted trade for this diagnostic
build: on the string path the skip is healed by the read
itself (operator>> writes the new buffer pointer into the
field), and the NEIGHBOUR line count in the log measures
exactly how often the trade was paid.

## 4. What success looks like

`REGWINDOW open` → `LOAD begin` → … → `LOAD state done /
game on (freeguard skipped=N)` → `REGWINDOW close: …
tex=…` → the Hatshepsut spawn view. The design hope
(night-shift-1.md) is that v4 lets the load *complete*
while TEXHIT + CTX gather the conviction evidence: every
skipped bad free on the string path is healed by the read
that triggered it. Second-best outcome: NEIGHBOUR lines
past entity 401 with TEXHIT naming the buffer and CTX
naming the field — the sprayer's values and victim in one
line. If catches print `TEXHIT=none` throughout, the
texture theory dies and the CTX destination address
becomes the lead evidence for the addressing residue.
