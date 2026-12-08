# I2 corpus gate — Serious Sam Build 36 prep (host only)

Purpose: before B36 swaps the engine's vendored zlib (stock 1.1.3, 1998)
file-for-file for a modern zlib, prove the new decoder produces
byte-identical output to the old one over the TOTAL real corpus.

## Corpus (verified: .gro files are plain ZIP archives)

- `~/workspace/user-data/sam-tfe/1_00c.gro` — 2,267 members, **2,146 deflated** (method 8), 121 stored
- every `~/workspace/user-data/sam-tse/*.gro` (8 archives) — 4,173 deflated members
- **Total: 6,319 deflated members, 872,133,860 decompressed bytes**

## How it works

- `gate_inflate.c` — one tool, compiled twice. It walks the ZIP central
  directories, raw-inflates each deflated member with `inflateInit2(-15)`
  (the engine's exact mode in `UNZIPReadBlock_t`), writes all decompressed
  bytes concatenated to a dump, plus a TSV index (archive, member, size,
  CRC32, dump offset). Its completion rule matches the engine's: success =
  produced == stated uncompressed size. (zlib 1.1.3 may sit on buffered
  bits with `avail_in==0` and may not raise `Z_STREAM_END` once the size
  is produced; an early harness version that demanded STREAM_END falsely
  failed 564 members — fixed, see git of this file's sibling source.)
- `run_gate.sh` — parameterised by `OLD_ZLIB_DIR` / `NEW_ZLIB_DIR`
  (defaults: build35 vendored tree = OLD; `./zlib-modern` = NEW).
  Builds both tools, runs both over the corpus, `cmp`s the two dumps
  byte for byte, diffs the indexes, and on any difference maps the first
  differing byte back to its named member.
- After the in-tree swap lands, re-run the real gate with:
  `NEW_ZLIB_DIR=$HOME/workspace/sam-3ds-port/phase2/build36/Sources/Engine/zlib ./run_gate.sh`

## Modern zlib source

- `./zlib-modern/` — **zlib 1.3.1**, pristine as extracted.
- Provenance: zlib.net itself returned a bot-check page from this host,
  so the tarball came from the official GitHub release
  (`github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz`),
  SHA-256 `9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23`
  (the hash published for the 1.3.1 release tarball).
- No zlib *source* existed on disk beforehand — only the built 1.3.1
  portlib (`/opt/devkitpro/portlibs/3ds`, headers + lib) — hence the download.

## Result of the preparation run (2026-12-07)

See `RESULT.txt`. Short version: **PASS** — both decoders exited 0,
indexes identical, dumps byte-identical, and every member's computed
CRC32 also matches the CRC32 stored in its archive (6,319/6,319).
The 832 MB dumps in `work/` are regenerable and were deleted after the
run; indexes and decoder logs are kept there.
