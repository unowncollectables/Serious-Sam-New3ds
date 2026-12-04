# Lane A-verify — Dump 28 / Build 13 trace: independent verification

Sources re-derived from scratch: `crash_dump_00000028.dmp` (3260 B), `phase2/runs/ssam-tfe-BUILD13.elf`,
devkitARM `addr2line`/`objdump`/`nm`, engine source in `repo/fgs-psvita/Sources`.
Dump layout used: registers at file 0x28–0x78 (r0…pc, CPSR, DFSR, IFSR, FAR), stack image at file 0xE4 = sp.

## 1. Verification table

| # | Coordinator claim | Verdict | Evidence |
|---|---|---|---|
| 1 | PC 0x004A1B5C = `_free_r+0x88` | ✅ Verified | Dump word @0x64 = 0x004A1B5C; `nm`: `_free_r` = 0x004A1AD4; 0x1B5C−0x1AD4 = 0x88 exactly. |
| 2 | Faulting instr `str r5,[r1,#12]` | ✅ Verified | objdump @0x4A1B5C: `e581500c str r5,[r1,#12]` (inside the backward-consolidation unlink in `_free_r`). |
| 3 | DFSR 0x805 = write translation fault | ✅ Verified | Dump @0x6C = 0x00000805: WnR bit (0x800) set = write; FS low bits 0x5 = translation fault. |
| 4 | FAR 0x1100000C | ✅ Verified | Dump @0x74 = 0x1100000C. Also = r1+12 (see #6), i.e. the `str` target itself. |
| 5 | Registers r0=0x00555160, r1=0x11000000, r2=0x00555158=`__malloc_av_`, r3=0x18, r4=0x08C89C0C, r5=0x12000000, ip=0x27, lr=0x08C89BE5, sp=0x08007438 | ✅ Verified, all 10 | Dump @0x28,0x2C,0x30,0x34,0x38,0x3C,0x58,0x60,0x5C respectively, byte-identical. `nm` confirms 0x00555158 = `__malloc_av_` (D). (Unmentioned regs also read: r6=0x00554CD8, r7=0x004BAA40, r8=0x004BAA5A, r9=0x005A49E4, r10=0x16, r11=0, CPSR=0x28000010.) |
| 6 | Freed mem = stack sp+4 = 0x08C89C00; chunk p = 0x08C89BF8 | ✅ Verified | Stack image (file 0xE4=sp): sp+4 = 0x08C89C00. p = mem−8 = 0x08C89BF8. |
| 7 | Masked size (field & ~1) = 0x14 | ✅ Verified (indirect) | r4 = 0x08C89C0C = p + 0x14 = next-chunk pointer computed by `_free_r` from the masked size. Heap itself is not in the dump, so the field is inferred from r4 — sound, but note the inference. |
| 8 | prev_size ([mem−8]) = 0x13; prev-chunk ptr = p−0x13 = 0x08C89BE5 | ✅ Verified | lr at fault = 0x08C89BE5, set by `sub lr,lr,r1` @0x4A1B40 after `ldr r1,[r1,#-8]` @0x4A1B38 loads prev_size; 0x08C89BF8−0x08C89BE5 = 0x13. |
| 9 | Prev chunk fd=[+8]=0x11000000, bk=[+12]=0x12000000 | ✅ Verified | `ldr r1,[lr,#8]` @0x4A1B48 → r1=0x11000000 (= FAR−12, the faulting store base); `ldr r5,[lr,#12]` @0x4A1B58 → r5=0x12000000 (the value being stored). Classic unlink write to a fake chunk whose fd/bk are 0x11000000/0x12000000. |
| 10 | Guard: `ulSize = field & ~7` → 0x10 for field 0x14, passes all checks; guard tests bit 1 (IS_MMAPPED) but not bit 2 (NON_MAIN_ARENA) | ✅ Verified | `Memory.cpp:219` `ulSize = ulSizeField & ~7UL`; `:221` only `(ulSizeField & 2UL)` tested. 0x14&~7=0x10: ≥16 ✓, ≤256 MB ✓, 8-aligned ✓, chunk+0x10 within break (chunk is a live heap address) ✓ → free proceeds. Bit 2 of 0x14 is set and unchecked. |
| 11 | 25-line log cap gates only the CPrintF; the skip `return` is unconditional | ✅ Verified | `Memory.cpp:230–238`: `if (ctB13FreeGuardLogged<25) { …CPrintF… }` then `return;` outside the `if`. (Minor: cap variable is the `static INDEX ctB13FreeGuardLogged` at :230, matching ELF local `ctB13FreeGuardLogged` @0x0055B3CC in `FreeMemory`.) |
| 12 | Chain: `operator>>(CTStream&,CTString&)` (sp+20=0x1278B8) ← `CEntity::ReadProperties_t` (0x13A368) ← `CEntity::Read_t` ← `CLiveEntity`/`CRationalEntity::Read_t` ← `CWorld::ReadState_new_t` (0x22E3E0) ← `ReadState_t` ← `Read_t` ← `Load_t` ← `StartPeerToPeer` ← `CGame::NewGame` | ✅ Verified (one soft link, see note a) | Stack slots + addr2line: sp+20=0x001278B8 → operator>>; sp+44=0x0013A368 → ReadProperties_t; sp+156=0x003524F4 → CEntity::Read_t; sp+204=0x00352810 → CLiveEntity::Read_t (0x3527FC base; CRationalEntity::Read_t base 0x352834, sp+220=0x00352848 also lands in it — both present, order consistent); sp+276=0x0022E3E0 → ReadState_new_t; sp+372=0x002300C8 → ReadState_t; sp+412=0x002301DC → Read_t; sp+440=0x0023035C → Load_t; sp+564=0x001C2988 → inside CNetworkLibrary::StartPeerToPeer_t (base 0x1C276C). |
| 13 | Chunk IDs DTRS/PRPS/WSTA/WRLD "at the same stack offsets as dumps 26/27" | ⚠️ Partially verified | IDs are in dump 28 at sp+24 (DTRS), sp+168 (PRPS), sp+384 (WSTA), sp+424 (WRLD). "Same as 26/27" cannot be checked — dumps 26/27 were not supplied to this lane. |
| 14 | Entity-index candidates sp+184 = sp+252 = 0x479 = 1145; total-count slot sp+296 = 0x631 = 1585 | ✅ Verified | Stack image: sp+184 = sp+252 = 0x00000479; sp+296 = 0x00000631. Arithmetic 0x479=1145, 0x631=1585 correct. (Interpretation as index/count remains a candidate, as the coordinator stated.) |
| 15 | Dump 28 additional-data title word = Build 13's 0x053A0E00 | ✅ Verified | See §4. |

### Notes / refinements (no outright refutations found)

- **(a) Soft link in the chain:** no return address into `CGame::NewGame` (base 0x337C2C) appears in the dumped stack image (scanned sp+0…+600). The last link rests on source, not the dump: `GameMP/Game.cpp:1175` — `CGame::NewGame` (defined :1138) calls `_pNetwork->StartPeerToPeer_t(...)`. Claim stands, but its evidence is source-level.
- **(b) Raw size field is exactly 0x14, not 0x15:** at 0x4A1B30 `_free_r` does `and r5,r5,#1; bne` (skip backward consolidation if PREV_INUSE set). Execution reached the prev_size load @0x4A1B38, so bit 0 was clear → field = 0x14 exactly: size 0x10, PREV_INUSE clear, NON_MAIN_ARENA (bit 2) set. This strengthens claim #10 — the field is not a plausible real dlmalloc main-arena chunk header at all.
- **(c) ip=0x27** is r12 *at fault time*, after `_free_r` had already accumulated chunk sizes into ip (`add ip,ip,r1` @0x4A1B44); it is not a caller-supplied value. No impact on the diagnosis.

**Bottom line: the coordinator's trace is correct in every checkable particular.** The crash is `_free_r`'s backward-consolidation unlink storing through a fake prev-chunk (fd=0x11000000) whose header the FREEGUARD cannot see, because the guard only inspects the *freed* chunk's own header (field 0x14 → masked 0x10, all checks pass) and never validates the prev chunk it will unlink — and bit 2 (NON_MAIN_ARENA), the one flag that marks this header as foreign, is the one flag the guard doesn't test (`Memory.cpp:221` tests only bit 1).

## 2. Second FREEGUARD caller 0x127324 — identified

`addr2line`: **CTString::operator+(CTString const&) const** (function base 0x1272E4, next symbol 0x12733C).

Disassembly of the site (Build 13 ELF):

```
127310: bl   StringDuplicate            ; duplicate the += result
127314: mov  r3, r0
127318: ldr  r0, [sp,#12]               ; the temporary CTString's buffer
12731c: str  r3, [r4]                   ; store duplicate into result object
127320: bl   FreeMemory (0x113608)      ; <-- frees the temporary's old buffer
127324: mov  r0, r4                     ; RETURN ADDRESS = 0x127324
```

So 0x127324 is the return address after the (first) `FreeMemory` call in `CTString::operator+`, freeing the intermediate temporary string's buffer produced by `CTString::operator+=` (called @0x127308). A second `FreeMemory` call exists in the same function @0x127334 in the exception cleanup landing pad (returns to 0x127338 → `__cxa_end_cleanup`); 0x127324 is the normal-path one. Note: 0x127324 does **not** appear in dump 28's stack image — its provenance is the FREEGUARD caller print (`__builtin_return_address(0)`, `Memory.cpp:234`), not this dump.

### Confirmation of 0x1278B8 (task 2, second half)

`operator>>(CTStream&, CTString&)` base = 0x12788C. Disassembly:

```
1278ac: blx  r3                         ; stream read of the length (vtable)
1278b0: ldr  r0, [r5]                   ; r0 = strString.str_String (old buffer)
1278b4: bl   FreeMemory (0x113608)      ; <-- the call
1278b8: ldr  r0, [sp,#4]                ; RETURN ADDRESS = 0x1278B8 (next: AllocMemory @0x1278C0)
```

✅ Confirmed: 0x1278B8 is the instruction immediately after a `bl FreeMemory` — specifically the free of the string's **old** buffer before `AllocMemory(iLength+1)`, matching source `CTString.cpp:320` (`FreeMemory(strString.str_String);` in `operator>>`, defined :311).

## 3. Guard-bypass audit — load path

Scope grepped: all of `repo/fgs-psvita/Sources/Engine` for raw `free(`, plus CTString dtor/`operator=`/stream code, `delete[]`, and the `realloc` family. The FREEGUARD exists **only** inside `FreeMemory` (`Memory.cpp:153–241`; its sole `free()` is :240).

**CTString buffer frees — all go through the guard (no bypass):**

| Site | Path |
|---|---|
| `CTString.inl` `~CTString()` (`FreeMemory(str_String)`) | Guarded |
| `CTString.inl:82,99` `operator=(const char*)` / `operator=(const CTString&)` | Guarded (both `FreeMemory(str_String)` after `StringDuplicate`) |
| `CTString.cpp:320` `operator>>` old-buffer free | Guarded — this is the dump-28 crash site; guard *passed* the bad header (see §1) |
| `CTString.cpp:390` (`ReadUntilEOF_t`), `:438` (`LoadKeepCRLF_t`) | Guarded |

**Bypasses found:**

| # | Site | What | Reachable from ReadState_new_t / ReadProperties_t / operator>> path? |
|---|---|---|---|
| B1 | `Engine/Base/Memory.cpp` `ResizeMemory()` — raw `realloc(*ppv, slSize)` (called by `GrowMemory`, same file) | **realloc bypasses the guard entirely**; realloc on a chunk with a corrupted header faults inside `_realloc_r` the same way free does in `_free_r`, with no header validation first. | **YES — the significant one.** Callers on string/stream buffers: `CTString.cpp:91` (`operator+=` → `GrowMemory(&str_String,…)`), `CTString.cpp:560` (`InsertChar` → GrowMemory on `str_String`), `CTString.cpp:504` (`VPrintF` buffer), `Stream.cpp:1202` (`GrowMemory(&fstrm_pubBuf,…)` — stream buffer growth during reads). `operator+=`/`InsertChar` are not in the observed dump-28 stack, but they operate on the same CTString buffers the state reader frees, so a corrupted CTString buffer resized (rather than freed) in this path evades the guard completely. |
| B2 | `Engine/Base/Stream.cpp:1033` `delete[] fstrm_pubZipBuffer` (in `CTFileStream` close) | operator delete[] → raw free, no guard. Buffer is `new UBYTE[…]`-allocated (`Stream.cpp:899`), a different allocator pairing than AllocMemory/FreeMemory. | Reachable at stream close after a zip-backed world load; not a CTString buffer, and its header is written by `new[]`, so it is a guard bypass in form but not the observed corruption class. |
| B3 | `Engine/Base/Stream.cpp:1277` `delete[] mstrm_pubBuffer` (`~CTMemoryStream`); `Stream.cpp:296` `delete[] strBuffer` (`CTStream::Throw_t` static buffer) | Same form as B2: raw delete[], no guard; both buffers are `new[]` (`Stream.cpp:1230/1248`, :296). | Memory-stream dtor is reachable around save/state handling; Throw_t only on the throw path. Not CTString buffers. |
| B4 | `Engine/Base/Shell.cpp:74–75` raw `free()` of shell buffer-stack name/contents; `Engine/Ska/smcScan.cpp:860–861` same pattern; `Engine/Base/Scanner.cpp:2318` / `smcScan.cpp:2392` flex `free()`; `Engine/Base/Timer.cpp:396` `free(buf)` (CPU-speed probe file buffer) | Raw `free()` with no guard. | **No** — none are reachable from `CWorld::ReadState_new_t`/`ReadProperties_t`/`operator>>`: shell/scanner frees run in console/script parsing, Timer's at timer init. Listed for completeness; not load-path risks. GameAgent `free()`s (`GameAgent.cpp:798+`) are network-browser code, likewise unreachable here. |

**Conclusion:** every CTString-buffer *free* in the state-read path is funnelled through `FreeMemory` — there is no raw-`free` evasion for the dump-28 failure mode. The one real evasion class in-path is **B1: `realloc` via `GrowMemory`/`ResizeMemory`**, which applies the same unguarded trust in the chunk header as pre-guard `free()` did. If a future fix validates headers, it should cover realloc'd CTString/stream buffers too, not only `FreeMemory`.

## 4. Boot log note (`boot-52f08f36.log`)

- The file is a **cumulative marker log spanning Builds 3–13** (repeated `MARK C0-ctor … M12-gfxinit` blocks, one banner per build). Its final block is **`SAM3DS BUILD 13 (freeguard break-bounds + state markers/32)`**, ending cleanly at `MARK M12-gfxinit` — consistent with dump 28 coming from a later run of the same Build 13 binary, after boot.
- **No memory-mode line, no FREEGUARD lines, and no anomaly markers appear anywhere in the file** — it records boot markers only (nothing past M12), so it can neither confirm nor contradict anything about heap state during ReadState. No title ID is printed in the log.
- Dump 28 title check (from the dump itself): additional-data section at file 0xCAC holds the ASCII title `Serious ` followed by title-ID low word bytes `00 0E 3A 05` = **0x053A0E00** (high word 0x00040000) — ✅ **matches the Build 13 title word 0x053A0E00** exactly.
