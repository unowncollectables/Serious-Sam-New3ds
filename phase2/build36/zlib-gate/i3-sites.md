# I3 audit inputs — site enumeration ONLY (no verdicts)

Build 36 tree: `~/workspace/sam-3ds-port/phase2/build36/Sources/`
Enumerated Mon 2026-12-07 by grep over the full Sources tree.
This file lists sites; the race audit itself is NOT written here.

## 1. `zip_csLock` — every site (11 hits in 3 files)

Definition / declaration / init:

| file:line | context |
|---|---|
| `Engine/Engine.cpp:64` | `CTCriticalSection zip_csLock; // critical section for access to zlib functions` — the definition |
| `Engine/Engine.cpp:630` | `zip_csLock.cs_iIndex = -1;  // not checked for locking order` |
| `Engine/Base/Unzip.cpp:41` | `extern CTCriticalSection zip_csLock; // critical section for access to zlib functions` |
| `Engine/Network/Compression.cpp:23` | `extern CTCriticalSection zip_csLock; // critical section for access to zlib functions` |

Lock acquisitions (`CTSingleLock slZip(&zip_csLock, TRUE)` — 5 sites):

| file:line | enclosing function | what follows the lock |
|---|---|---|
| `Engine/Base/Unzip.cpp:184` | `CZipHandle::Clear(void)` | `inflateEnd(&zh_zstream); memset(&zh_zstream, 0, …)` + buffer free / fclose |
| `Engine/Base/Unzip.cpp:1017` | `UNZIPOpen_t(const CTFileName &fnm)` | z_stream field resets, then `inflateInit2(&zh.zh_zstream, -15)` at :1024 |
| `Engine/Base/Unzip.cpp:1121` | `UNZIPReadBlock_t(INDEX, UBYTE*, SLONG, SLONG)` | held across the reset-if-behind, the dummy-seek discard loop and the whole output inflate loop (function ends :1192) |
| `Engine/Network/Compression.cpp:427` | `CzlibCompressor::Pack(…)` (starts :417) | wraps the vendored `compress(…)` call |
| `Engine/Network/Compression.cpp:453` | `CzlibCompressor::Unpack(…)` (starts :443) | wraps the vendored `uncompress(…)` call |

Comment-only mentions (no code):

| file:line | context |
|---|---|
| `Engine/Base/Unzip.cpp:255` | `* by zip_csLock -- UNZIPReadBlock_t holds that one critical section` (B23 readahead-cache block comment) |
| `Engine/Base/Unzip.cpp:264` | `* takes zip_csLock, but it runs back-to-back pure inflate AHEAD of` (same block comment) |

Related but distinct (NOT `zip_csLock`, listed so the audit does not conflate them):
the B21 handle-table LightLock `Sam3DSZipGuard` — defined `Engine/Base/Unzip.cpp:245-248`,
used at `Engine/Base/Unzip.cpp:947` (`UNZIPOpen_t`) and `Engine/Base/Unzip.cpp:1198` (`UNZIPClose`).

## 2. `BUF_SIZE` in the inflate read path

Exactly ONE definition in the inflate read path; tree-wide, plain `BUF_SIZE`
(no prefix) is defined nowhere else — all other hits are `YY_BUF_SIZE` /
`YY_READ_BUF_SIZE` in generated flex scanners (`Engine/Base/Scanner.cpp`,
`Engine/Ska/smcScan.cpp`, `Ecc/Scanner.cpp`, `*.skl`), which are not in the
zip/inflate path.

| file:line | context |
|---|---|
| `Engine/Base/Unzip.cpp:141` | `#define BUF_SIZE  1024` — inside `class CZipHandle` declaration, above `UBYTE *zh_pubBufIn;` |

Uses of that definition (all in `Engine/Base/Unzip.cpp`):

| file:line | context |
|---|---|
| `Engine/Base/Unzip.cpp:1014` | `zh.zh_pubBufIn  = (UBYTE*)AllocMemory(BUF_SIZE);` (in `UNZIPOpen_t`) |
| `Engine/Base/Unzip.cpp:1138` | `SLONG slRead = fread(zh.zh_pubBufIn, 1, BUF_SIZE, zh.zh_fFile);` (inside the dummy-seek discard loop, §3) |
| `Engine/Base/Unzip.cpp:1177` | `SLONG slRead = fread(zh.zh_pubBufIn, 1, BUF_SIZE, zh.zh_fFile);` (inside the output inflate loop of `UNZIPReadBlock_t`) |

## 3. Dummy-seek discard path and its callers

The discard path itself — inside `UNZIPReadBlock_t`
(`Engine/Base/Unzip.cpp:1080-1192`): when the requested `slStart` is ahead of
the stream's `total_out`, it inflates into a throwaway buffer until the
stream catches up.

| file:line | context |
|---|---|
| `Engine/Base/Unzip.cpp:1124` | `if (slStart<zh.zh_zstream.total_out) {` — preceding reset branch (`inflateReset` + fseek to entry data start) |
| `Engine/Base/Unzip.cpp:1134` | `while (slStart>zh.zh_zstream.total_out) {` — the discard loop head |
| `Engine/Base/Unzip.cpp:1138` | `fread(zh.zh_pubBufIn, 1, BUF_SIZE, zh.zh_fFile)` — input refill inside the discard loop |
| `Engine/Base/Unzip.cpp:1147` | `// read dummy data from the output` |
| `Engine/Base/Unzip.cpp:1148` | `#define DUMMY_SIZE 256` |
| `Engine/Base/Unzip.cpp:1149` | `UBYTE aubDummy[DUMMY_SIZE];` |
| `Engine/Base/Unzip.cpp:1151` | `zh.zh_zstream.avail_out = Min(SLONG(slStart-zh.zh_zstream.total_out), SLONG(DUMMY_SIZE));` |
| `Engine/Base/Unzip.cpp:1152` | `zh.zh_zstream.next_out = aubDummy;` |
| `Engine/Base/Unzip.cpp:1153` | `int ierr = inflate(&zh.zh_zstream, Z_SYNC_FLUSH);` — the discarding inflate |

Every caller of the enclosing function `UNZIPReadBlock_t` in the tree
(these are the only routes into the discard path; the `slStart` argument
is quoted as written at each site):

| file:line | context |
|---|---|
| `Engine/Base/Stream.cpp:1029` | `UNZIPReadBlock_t(fstrm_iZipHandle, fstrm_pubZipBuffer, 0, fstrm_slZipSize);` — `CTFileStream::Open_t`, 3DS-timed branch, `slStart = 0` |
| `Engine/Base/Stream.cpp:1039` | `UNZIPReadBlock_t(fstrm_iZipHandle, fstrm_pubZipBuffer, 0, fstrm_slZipSize);` — `CTFileStream::Open_t`, non-3DS branch, `slStart = 0` |
| `Engine/Base/ParallelPreload.cpp:575` | `UNZIPReadBlock_t(iHandle, pub, 0, slSize);` — readahead producer fill, `slStart = 0` |
| `SeriousSam/LevelInfo.cpp:107` | `UNZIPReadBlock_t(iHandle, sam3ds_aubScanPrefix, 0, slRead);` — level-info prefix scan, `slStart = 0` |

Declaration: `Engine/Base/Unzip.h:35` —
`void UNZIPReadBlock_t(INDEX iHandle, UBYTE *pub, SLONG slStart, SLONG slLen);`

No other `UNZIPReadBlock_t` call sites exist in the Sources tree
(grep `UNZIPReadBlock_t(` over `*.cpp`, excluding the definition in
`Unzip.cpp` and comment mentions at `ParallelPreload.cpp:498`,
`Stream.cpp:62`, `LevelInfo.cpp:86`, `Unzip.h:54`).
