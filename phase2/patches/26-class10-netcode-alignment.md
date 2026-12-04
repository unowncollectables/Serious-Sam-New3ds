# Patch 26 — Class 10 (alignment) fix, netcode receive family

**Status: STAGED — NOT APPLIED. Target: Build 20 (the build
after Build 19). Do not apply to the in-flight Build 19
tree; Build 19's convergence does not include this patch.**

Source: cross-port bug-class registry sweep, class 10
(alignment faults from packed records) —
~/workspace/programme-support/audit-class10.md §1.2.
Sam's verdict: **PRESENT (latent)**. Sam's hot loaders
(.wld/.tex/.sav via CTStream) are CLEAN and out of scope —
the class survives only in the untested multiplayer /
session-diff code, in exactly Jak's shape (a word load at
≡1 mod 4 that stayed latent until a recompile changed
codegen). No Sam crash dump to date carries the class-10
signature (DFSR 0x1); all analysed dumps are translation
faults. Multiplayer is not live yet, so there is NO
hardware test for this patch — the evidence at apply time
is the patch itself + the codegen check in §4.

## 1. S-1 (headline) — UDP packet header at buffer+1

`Sources/Engine/Network/CPacket.cpp:125–165`, duplicated
verbatim in `Sources/Engine/Network/Packet.cpp:128–164`:

- `*(ULONG*)pubData = pa_ulSequence` at +1 (≡1 mod 4)
- `*(UWORD*)pubData = pa_adrAddress.adr_uwID` at +5 (≡1)
- `*(SLONG*)pubData = pa_slTransferSize` at +7 (≡3)

plus the mirror-image reads in `WriteToPacketRaw`
(CPacket.cpp:160–164). The buffer base is a `UBYTE[]`
member at object offset 32 (malloc-aligned, ≡0), so the
residues are as shown; on the receive path
(`CommunicationInterface.cpp:1325` →
`WriteToPacketRaw(aub, …)` on every received UDP packet)
the source pointer is a caller-supplied receive buffer
whose base alignment is not even the object's.

Build 18 ELF disassembly (`CPacket::WriteToPacketRaw`
@0x1c61ac) shows today's codegen is scalar — `ldr ip,
[r1, #1]`, `ldrh ip, [r1, #5]`, `ldr r3, [r1, #7]` — the
"scalar loads survived" state. The source is UB and one
recompile away from a fused/vectorised access.

**Fix:** stage every header field through `memcpy`, both
directions, in BOTH files (`memcpy(pubData,
&pa_ulSequence, 4)`, `memcpy(&pa_ulSequence, pubData,
4)`, and the UWORD/SLONG analogues). No wire-format
change — the on-wire layout is byte-identical.

## 2. S-2 — Acknowledgement array at ≡3 mod 4

`Sources/Engine/Network/ClientInterface.cpp:418` and
`:565`: `pulAck = (ULONG*)(ppaPacket->pa_pubPacketData +
MAX_HEADER_SIZE)` — MAX_HEADER_SIZE = 11, so pulAck sits
at object+43 ≡3 mod 4 and the following loop dereferences
it as `ULONG*` (the `slSize % sizeof(ULONG)` assert at
:415 checks size, not alignment).

**Fix:** consume each ack via `memcpy` into a local
`ULONG` (or through the fixed S-1 header-reader pattern).
No format change.

## 3. S-3 (lowest) — Session-diff byte scan

`Sources/Engine/Network/Diff.cpp`: `FindFirstEntity`
(:120–138) tests `*(ULONG*)pub == ENT4` at EVERY byte
offset (induction `pub++`; Build 18 ELF @0x1cb724 shows
`ldr r3, [r0]` in the +1 loop), plus `*(SLONG*)` at +8
and `*(ULONG*)` at 12 + a file-controlled `slSizeChunk`;
`MakeInfos` (:94–115) repeats the shape. Every residue
mod 4 is reachable by construction. Reachability is the
mitigation: session/demo diff tooling only
(`MakeDiff_t`/`ApplyDiff`), no world-load path.

**Fix:** `memcmp(pub, "ENT4", 4)` for the magic probe
and `memcpy` staging for the chunk-size reads. Byte-scan
semantics unchanged.

## 4. Evidence required when this patch is applied (Build 20)

1. The patch applied to all five sites (CPacket.cpp,
   Packet.cpp, ClientInterface.cpp ×2, Diff.cpp).
2. **Codegen check:** disassembly of
   `CPacket::WriteToPacketRaw`, `CPacket::WriteToPacket`,
   the two ClientInterface ack loops, and
   `Diff::FindFirstEntity` from the Build 20 ELF showing
   NO unaligned word loads on those paths (memcpy calls /
   byte-wise access only), diffed against the Build 18
   excerpts quoted in the audit.
3. No hardware test exists or is required (multiplayer
   not live). If multiplayer comes alive before Build 20,
   this patch's priority rises — flag it in that build's
   plan.

## 5. Explicitly out of scope

The stream-layer loaders (Stream.h `operator>>` /
Read_t), the ZIP reader's field-wise READ_ZIPFIELD
pattern, and the other `#pragma pack(1)` sites the audit
cleared (Vertex/Placement/TextureMapping in-memory
structs, the BrushImport/Export site aligned by
construction at offset 40, Object3D_IO's local-buffer
converts). Do not "fix" them — they are the safe pattern,
not the bug.
