/* gate_inflate.c -- I2 corpus gate inflate tool (host only).
 *
 * Compiled TWICE by run_gate.sh: once linked against the OLD vendored
 * zlib sources, once against the NEW ones. It walks every .gro (ZIP)
 * archive given on the command line, raw-inflates (windowBits -15,
 * exactly as the engine's UNZIPReadBlock_t does via inflateInit2(-15))
 * every DEFLATED (method 8) member in central-directory order, writes
 * the decompressed bytes concatenated to the dump file, and writes a
 * TSV index: archive <TAB> member <TAB> uncomp_size <TAB> crc32
 * <TAB> dump_offset. run_gate.sh then cmps the two dumps byte for
 * byte and, on any difference, maps the first differing offset back
 * to a named member via the index.
 *
 * The CRC32 here is a private implementation (the vendored 1.1.3 tree
 * ships no crc32.c), identical in both builds; it is a cross-check
 * aid only -- the verdict rests on the byte-for-byte cmp.
 *
 * Usage: gate_inflate <dump_out> <index_out> <archive.gro> [...]
 * Exit:  0 = every deflated member inflated cleanly to its stated size
 *        2 = a member failed (named on stderr; index still written
 *            up to the failure)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "zlib.h"

static uint32_t crc_table[256];
static int crc_table_done = 0;
static void make_crc_table(void) {
  for (uint32_t n = 0; n < 256; n++) {
    uint32_t c = n;
    for (int k = 0; k < 8; k++) c = (c & 1) ? 0xedb88320u ^ (c >> 1) : (c >> 1);
    crc_table[n] = c;
  }
  crc_table_done = 1;
}
static uint32_t my_crc32(uint32_t crc, const unsigned char *buf, size_t len) {
  if (!crc_table_done) make_crc_table();
  crc ^= 0xffffffffu;
  for (size_t i = 0; i < len; i++) crc = crc_table[(crc ^ buf[i]) & 0xff] ^ (crc >> 8);
  return crc ^ 0xffffffffu;
}

static uint16_t rd16(const unsigned char *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const unsigned char *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

#define IN_CHUNK  262144
#define OUT_CHUNK 262144
static unsigned char inbuf[IN_CHUNK];
static unsigned char outbuf[OUT_CHUNK];

int main(int argc, char **argv) {
  if (argc < 4) {
    fprintf(stderr, "usage: %s <dump_out> <index_out> <archive.gro> [...]\n", argv[0]);
    return 1;
  }
  FILE *dump = fopen(argv[1], "wb");
  FILE *index = fopen(argv[2], "w");
  if (!dump || !index) { fprintf(stderr, "cannot open outputs\n"); return 1; }
  fprintf(stderr, "decoder zlib version: %s\n", zlibVersion());

  uint64_t dump_off = 0;
  int failures = 0;

  for (int ai = 3; ai < argc; ai++) {
    const char *apath = argv[ai];
    FILE *f = fopen(apath, "rb");
    if (!f) { fprintf(stderr, "FAIL open archive %s\n", apath); failures++; continue; }
    fseek(f, 0, SEEK_END);
    long fsize = ftell(f);

    /* locate End Of Central Directory */
    long tail = fsize < 65558 ? fsize : 65558;
    unsigned char *tailbuf = malloc(tail);
    fseek(f, fsize - tail, SEEK_SET);
    if (fread(tailbuf, 1, tail, f) != (size_t)tail) { fprintf(stderr, "FAIL read tail %s\n", apath); free(tailbuf); fclose(f); failures++; continue; }
    long eocd = -1;
    for (long i = tail - 22; i >= 0; i--) {
      if (rd32(tailbuf + i) == 0x06054b50u) { eocd = i; break; }
    }
    if (eocd < 0) { fprintf(stderr, "FAIL no EOCD in %s (not a ZIP?)\n", apath); free(tailbuf); fclose(f); failures++; continue; }
    uint32_t cd_count = rd16(tailbuf + eocd + 10);
    uint32_t cd_off = rd32(tailbuf + eocd + 16);
    free(tailbuf);

    long pos = cd_off;
    for (uint32_t mi = 0; mi < cd_count; mi++) {
      unsigned char hdr[46];
      fseek(f, pos, SEEK_SET);
      if (fread(hdr, 1, 46, f) != 46 || rd32(hdr) != 0x02014b50u) {
        fprintf(stderr, "FAIL central header %s at %ld\n", apath, pos); failures++; break;
      }
      uint16_t method = rd16(hdr + 10);
      uint32_t csize = rd32(hdr + 20);
      uint32_t usize = rd32(hdr + 24);
      uint16_t nlen = rd16(hdr + 28), elen = rd16(hdr + 30), clen = rd16(hdr + 32);
      uint32_t loff = rd32(hdr + 42);
      char *name = malloc(nlen + 1);
      if (fread(name, 1, nlen, f) != nlen) { fprintf(stderr, "FAIL name read %s\n", apath); free(name); failures++; break; }
      name[nlen] = 0;
      pos += 46 + nlen + elen + clen;
      if (method != 8) { free(name); continue; }  /* deflated members only */
      if (csize == 0xffffffffu || usize == 0xffffffffu || loff == 0xffffffffu) {
        fprintf(stderr, "FAIL ZIP64 member unsupported by gate: %s :: %s\n", apath, name);
        failures++; free(name); continue;
      }
      /* local header -> data offset */
      unsigned char lh[30];
      fseek(f, loff, SEEK_SET);
      if (fread(lh, 1, 30, f) != 30 || rd32(lh) != 0x04034b50u) {
        fprintf(stderr, "FAIL local header %s :: %s\n", apath, name); failures++; free(name); continue;
      }
      long doff = (long)loff + 30 + rd16(lh + 26) + rd16(lh + 28);
      fseek(f, doff, SEEK_SET);

      z_stream strm; memset(&strm, 0, sizeof(strm));
      int err = inflateInit2(&strm, -15);
      if (err != Z_OK) { fprintf(stderr, "FAIL inflateInit %s :: %s err %d\n", apath, name, err); failures++; free(name); continue; }
      uint32_t crc = 0;
      uint64_t produced = 0, remaining_in = csize;
      int stream_end = 0, bad = 0;
      /* Completion rule (matches the engine, which stops when its
       * output block is full and never waits for Z_STREAM_END):
       * success = produced == stated uncompressed size with no data
       * error. zlib 1.1.3 in particular may hold buffered bits with
       * avail_in==0 and still owe output, and may not raise
       * Z_STREAM_END until fed a further byte -- so inflate must be
       * called even with avail_in==0, and Z_BUF_ERROR only fails the
       * member when the stated size has not been reached. */
      while (!stream_end && produced < usize) {
        if (strm.avail_in == 0 && remaining_in > 0) {
          uInt want = remaining_in < IN_CHUNK ? (uInt)remaining_in : IN_CHUNK;
          uInt got = (uInt)fread(inbuf, 1, want, f);
          if (got == 0) { bad = 1; break; }
          remaining_in -= got;
          strm.next_in = inbuf; strm.avail_in = got;
        }
        strm.next_out = outbuf; strm.avail_out = OUT_CHUNK;
        err = inflate(&strm, Z_NO_FLUSH);
        uInt have = OUT_CHUNK - strm.avail_out;
        if (have) { fwrite(outbuf, 1, have, dump); crc = my_crc32(crc, outbuf, have); produced += have; }
        if (err == Z_STREAM_END) stream_end = 1;
        else if (err == Z_OK) { /* keep going */ }
        else if (err == Z_BUF_ERROR && produced >= usize) { /* complete anyway */ }
        else { bad = 1; break; }
      }
      inflateEnd(&strm);
      if (bad || produced != usize) {
        fprintf(stderr, "FAIL inflate %s :: %s produced %llu expected %u\n",
                apath, name, (unsigned long long)produced, usize);
        failures++; free(name); continue;
      }
      fprintf(index, "%s\t%s\t%u\t%08x\t%llu\n", apath, name, usize, crc,
              (unsigned long long)dump_off);
      dump_off += produced;
      free(name);
    }
    fclose(f);
  }
  fclose(dump); fclose(index);
  return failures ? 2 : 0;
}
