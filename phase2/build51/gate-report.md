# SERIOUS SAM — BUILD 51 Azahar visual gate (CIA boot)

**Build:** sam3ds-BUILD51-178.cia — 4,104,640 B, SHA1
5dcfe16ed0910b4d9f2009174748be35867f659d; TMD parse-back
(parser control-validated against B47's CIA → raw 1776 =
1.47.0): title 0x00040000053A1300, version raw 1840 =
**1.51.0**. ELF banner "Serious Sam 3DS Build 51";
boot.log self-stamps "SAM3DS BUILD 51".
**Gate:** tools/azahar-visual-gate.sh --rom <the .cia>
--build 51 — the CIA was installed into the run's emulated
SD and the installed title booted (178 MB exheader mode),
never the .3dsx. Evidence:
gate-ship/evidence-20261210-005314/ (frames + logs; the
harness was stopped after the outcome below was fully
determined — Azahar had returned to its title list and
its A presses were landing in the UI filter box — and the
SD logs were copied into the evidence dir in the harness's
stead). The gate is additive reporting under Nate's Claude
hand-back rule; it does not hold delivery.

## Verdict: the gate run DIED IN THE LEVEL-1 LOAD — a
## regression against B50 on this same gate

- **shot-1-selector — PASS.** Both games found, TFE
  highlighted, "BOTH GAMES FOUND / A PLAY" legible.
- **shot-3-menu-b — PASS.** Main menu legible after the
  soak (SINGLE PLAYER / NETWORK / SPLIT SCREEN / DEMO /
  MODS / HIGH SCORES / OPTIONS / QUIT); bottom screen
  "SERIOUS SAM / IN MENU", SEL:KB pill.
- **The load — FAILED.** After load-begin, the game died
  during **preload-textures** (PARLOAD texture items
  ~52–63; the Witness stream's last live read is
  bracket=newgame, loaddesc=loading_world_textures,
  loadpct=82) with a game-side fatal error, and Azahar
  returned to its title list (shot-load-8 and shot-load-12
  show the list, not a load screen):

  ```
  SAM3DS B21 ALLOCFAIL site=AllocMemory size=699048
  caller=0x185c44 stage=boot sbrk=0xbfaf000
  heapbase=0x8008000 heapspan=66744320 arena=66744320
  inuse=57587280 freearena=9157040 keepcost=36600
  reglive=44 regactive=1
  FatalError: Not enough memory (699048 bytes needed)!
  ```

  A 699,048 B AllocMemory failed with 9,157,040 B of
  arena free — the free space had no contiguous piece
  big enough. **'LOAD state done / game on' never
  appeared (count 0), so there is no gate L1 load time
  this run** — against B50's ~315 s of polling to
  game-on on this same gate, and B50's gate log carries
  ALLOCFAIL 0 across the full path. In-game was never
  reached: no intro, no Hatshepsut frames.

## The named receipts (build51.log, 2,518 lines)

- **The one-block pool reservation fired as designed.**
  `B50 POOL` at all four LOADTIMER marks (archives,
  gfx-init, menu, load-begin) reads **chunks=24** —
  B51's single 24 MB region — with **chunkfail=0** (the
  reservation succeeded) and fallback/bad/double/cut
  all zero on every line. The pool did not malfunction;
  it served 316,562 allocs by load-begin. The failure
  is the reservation's *cost*: 24 MB is spoken for from
  the first allocation, where B50's pool grew
  incrementally and held chunks=13 at state-done.
- **B51 MEM fired at every mark** (the new heap census):
  archives linfree=104,372 KB heapfree=156 KB
  heapinuse=24,931 KB; gfx-init 94,321 / 978 / 28,981;
  menu 89,625 / 3,070 / 30,117; **load-begin
  linfree=89,997 KB heapfree=6,180 KB
  heapinuse=26,915 KB** — the heap went into the
  texture preload with only ~6 MB free outside the
  reservation and in-use blocks.
- **Sky-fix receipts: NO GATE READ.** RSPLIT2 (whose
  bg= the portal-cache fix targets) prints only
  in-world; the run died in the load, so RSPLIT2 count
  is 0 and bg= is unmeasured. BRUSHLOAD likewise 0 —
  the death preceded preload-brushes. Whether the sky
  fix works is a hardware question this run cannot
  inform (Claude's falsifier stands: missing sky or
  missing areas through doorways → the portal cache is
  wrong).
- Carried systems live: VTXWIN receipt present (178 MB
  mode); LAYOUT v47 8/8 fired; B50 SHARPTURN fired
  (8 profiles switched); INFLATESPLIT at load-begin
  decode 1,199 / refill 1,876 (B49 refill fix present).
  FIRSTBEGIN 0 / HEAL 0 / TexInit failures 0 /
  W44CENSUS 0 / MEMFAIL 0; BADIDX/BADPOS/HEAVY 0
  (carried B45 draw validation strings-proven in the
  binary; no in-game frames existed to exercise it).

## Reading of the failure

This is Claude's own B51 falsifier territory — "an
ALLOCFAIL again: memory, not fragmentation; read B51
MEM before changing the split" — except it fired one
level earlier than the hardware question he aimed it
at: his B50 pool fragmented the heap by grabbing 1 MB
chunks at random times; B51's cure reserves 24 MB up
front, and in Azahar the texture preload then starves
for a contiguous 699 KB with 9.1 MB free in pieces.
The allocator layout is the game's own and the
sequence is structural, so this reads as a build
property, not a host artifact — but Azahar is not the
console, timings and addresses differ, and the
hardware run (card 51: time the level-2 load again;
watch the sky and doorways; say whether level 1 feels
smoother than B50) remains the verdict that counts.
If hardware's level-1 load completes, Azahar's heap
pressure is the divergence; if it dies the same way,
the B51 MEM lines above are the data Claude asked for
before anyone moves the 64/114 heap/linear split.
