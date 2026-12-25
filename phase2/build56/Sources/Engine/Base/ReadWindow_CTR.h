#pragma once
#ifdef PLATFORM_3DS
#include <Engine/Base/Stream.h>
#include <cstdlib>
#include <cstring>

// Bounded read-only window. Logical seeks between nearby fields do
// not reposition stdio. Only new pages touch the underlying file.
class Sam3DSWindowedFileReader final : public CTFileStream {
  static constexpr SLONG kPage=32*1024;
  UBYTE *bytes=nullptr;
  SLONG pos=0, size=0, base=-1, valid=0;
  unsigned fills=0;
  unsigned long long copied=0;
public:
  ~Sam3DSWindowedFileReader() override { free(bytes); }
  void EnableWindow() {
    if (bytes) return;
    pos=CTFileStream::GetPos_t();
    size=CTFileStream::GetStreamSize();
    if (pos>=0 && size>=pos) bytes=(UBYTE*)malloc(kPage);
  }
  bool IsWindowed() const { return bytes!=nullptr; }
  unsigned FillCount() const { return fills; }
  unsigned long long CopiedBytes() const { return copied; }
  SLONG GetPos_t() override { return bytes ? pos : CTFileStream::GetPos_t(); }
  SLONG GetStreamSize() override { return bytes ? size : CTFileStream::GetStreamSize(); }
  BOOL AtEOF() override { return bytes ? pos>=size : CTFileStream::AtEOF(); }
  void Seek_t(SLONG off, SeekDir dir) override {
    if (!bytes) { CTFileStream::Seek_t(off,dir); return; }
    const SLONG old=dir==SD_CUR ? pos : (dir==SD_END ? size : 0);
    const long long next=(long long)old+off;
    if (next<0 || next>size) Throw_t(TRANS("Invalid offset reading file"));
    pos=(SLONG)next;
  }
  void Read_t(void *out, SLONG count) override {
    if (!bytes) { CTFileStream::Read_t(out,count); return; }
    if (count<0 || count>size-pos) Throw_t(TRANS("Unexpected end of file"));
    UBYTE *dst=(UBYTE*)out;
    while (count>0) {
      if (base<0 || pos<base || pos>=base+valid) {
        const SLONG nextBase=pos & ~(kPage-1);
        const SLONG available=size-nextBase;
        const SLONG want=available<kPage ? available : kPage;
        CTFileStream::Seek_t(nextBase,SD_BEG);
        CTFileStream::Read_t(bytes,want);
        if (CTFileStream::GetPos_t()!=nextBase+want)
          Throw_t(TRANS("Could not read file data"));
        base=nextBase;
        valid=want;
        ++fills;
      }
      const SLONG left=base+valid-pos;
      const SLONG n=count<left ? count : left;
      memcpy(dst,bytes+(pos-base),n);
      dst+=n; pos+=n; count-=n;
      copied+=(unsigned)n;
    }
  }
};
#endif
