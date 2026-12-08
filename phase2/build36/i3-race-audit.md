# I3 worker-race audit — removal of the global `zip_csLock` (Build 36, patch 43)

Gate document for brief item I3. Rule (inflate-acceleration-research §C1,
worker-race-audit.md): the global lock comes out only when every site it
covered carries a written verdict and **no row is UNVERDICTED**.
Enumeration source: `zlib-gate/i3-sites.md` (child prep, Dec 7 2026) —
11 hits in 3 files: 1 definition, 1 init, 2 extern declarations,
5 `CTSingleLock` acquisitions, 2 comment mentions. Verdicts below are
from reading each site in the build36 tree.

## What the lock could have been protecting

zlib (both the vendored 1.1.3 and the 1.3.1 drop-in, I2) keeps **all**
inflate/deflate state inside the caller-owned `z_stream`. Neither
version mutates any library-global during inflate/deflate/compress/
uncompress: the default allocator (`zcalloc`/`zcfree` in zutil.c) calls
the platform malloc/free, which is lock-internal in the devkitPro
newlib. There is no shared scratch, no global window, no global table
written at run time (the fixed Huffman tables are `static const`).
So the only state a `zip_csLock` acquisition could ever have protected
is **engine** state reachable from the call site. Each row names that
state and its ownership.

## Rows

### Row 1 — `Unzip.cpp` `CZipHandle::Clear` (was :184) — PER-HANDLE
State touched: `zh_zstream` (inflateEnd), `zh_pubBufIn`, `zh_fFile` —
all members of the handle being cleared. Handle lifetime is owned by
the handle-table discipline: `UNZIPClose` runs under the B21
`Sam3DSZipGuard` table lock, and a handle is only cleared after its
owning `CTFileStream` is done with it (stream close precedes handle
close in every caller). No other thread can hold a live reference to
a handle being cleared: preload workers open their **own** handles
(ParallelPreload RA fills call `UNZIPOpen_t` per fill; the consumer's
slurp uses the stream's own handle). Verdict: **PER-HANDLE** — the
per-handle `LightLock zh_lockSelf` taken in Clear covers the
inflateEnd against a hypothetical same-handle reader; cross-handle
parallelism is unrestricted.

### Row 2 — `Unzip.cpp` `UNZIPOpen_t` (was :1017) — PER-HANDLE
State touched: the fresh handle's `zh_zstream` fields + inflateInit2.
Slot allocation/reuse is serialised by the B21 handle-table lock
(`Sam3DSZipGuard`, held across the whole open), so the handle being
initialised cannot be concurrently read or re-opened. The z_stream is
memset at construction and written only here before `zh_bOpen` is set.
Verdict: **PER-HANDLE** — per-handle lock held across field setup +
inflateInit2, released explicitly before the error throw.

### Row 3 — `Unzip.cpp` `UNZIPReadBlock_t` (was :1121) — PER-HANDLE (single-owner per handle)
State touched: the handle's `zh_zstream` (total_out/avail/next),
`zh_pubBufIn`, `zh_fFile` (fseek/fread). Ownership: one handle = one
open archive entry = one owning `CTFileStream`; two different files
always use two different handles. Same-handle concurrent reads do not
occur in the engine: a stream is read by the thread that owns it; the
RA producer reads through its **own** handle for the same archive
entry (separate open, separate FILE*, separate z_stream) and
publishes immutable bytes into the RA cache. The RA cache itself is
out of this lock's scope and already correct: publication is under
`_lockRA`, published buffers are immutable, reads retain a refcount
under the table lock held only for lookup/retain (never across the
copy), and a drop frees only at refcount 0 (`Sam3DSRADrop` /
`Sam3DSRAFreeLocked`) — **refcount discipline verified in this audit**
(Unzip.cpp RA section, read in full). Verdict: **PER-HANDLE** —
replaced by an RAII guard on `zh.zh_lockSelf`; different handles now
inflate fully in parallel, which is the C1 prize.

### Row 4 — `Compression.cpp` `CzlibCompressor::Pack` (was :427) — PER-CALL
`compress()` builds a stack-local `z_stream` inside zlib, operates
only on the caller's src/dst buffers. No engine state, no handle.
Verdict: **PER-CALL** — lock deleted, nothing replaces it.

### Row 5 — `Compression.cpp` `CzlibCompressor::Unpack` (was :453) — PER-CALL
As row 4, for `uncompress()`. Verdict: **PER-CALL** — lock deleted.

### Non-acquisition hits
- Definition (`Engine.cpp:64`) + init (`Engine.cpp:630`): the
  `CTCriticalSection zip_csLock` object **remains defined** (other
  legacy references compile against the extern declarations in
  Unzip.cpp:41 / Compression.cpp:23, which also remain). It is simply
  no longer acquired on any zip read or compression path. Removing
  the object itself is a separate cleanup, deliberately not bundled
  into a load-path change.
- Comment mentions (Unzip.cpp RA block): historical explanation of
  why the RA cache exists; left as the historical record.
- The B21 handle-table `Sam3DSZipGuard` LightLock sites
  (Unzip.cpp:947/1198 + def) are a **different lock** (slot table),
  untouched by I3.

## Dummy-seek caller census (attached per brief I1/I3)
`UNZIPReadBlock_t` call sites (tree-wide grep, child prep):
`Stream.cpp` (CTFileStream::Open_t slurp, `slStart=0`),
`Stream.cpp` (second slurp branch, `slStart=0`),
`ParallelPreload.cpp` (RA fill, `slStart=0`), `LevelInfo.cpp`
(`slStart=0`). **All four pass slStart = 0**: the dummy-seek discard
loop (Unzip.cpp, `DUMMY_SIZE 256`) is unreachable from every current
caller — a fresh handle starts at total_out = 0 and every read is a
full from-zero slurp. The loop is retained (now Z_NO_FLUSH + timed)
for the general contract, at zero hot-path cost.

## Verdict summary
Rows: 5 acquisitions — 3 PER-HANDLE, 2 PER-CALL, **0 UNVERDICTED**.
Gate 2 of the brief is satisfied. Implementation: per-handle
`LightLock CZipHandle::zh_lockSelf` (init in the handle constructor;
RAII guard in UNZIPReadBlock_t; explicit lock/unlock pair in Clear
and UNZIPOpen_t), lock acquisitions deleted in Compression.cpp.
