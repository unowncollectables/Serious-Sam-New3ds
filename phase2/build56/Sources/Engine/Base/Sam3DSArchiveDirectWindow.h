#ifndef SE_SAM3DS_ARCHIVE_DIRECT_WINDOW_H
#define SE_SAM3DS_ARCHIVE_DIRECT_WINDOW_H
#include <cstdint>
#include <cstring>

// Small, bounded read window for large archive entries.
// ReadAt must either supply the entire requested block or throw.
struct Sam3DSArchiveDirectWindow {
  static constexpr std::int32_t Capacity=16*1024-8;
  std::int32_t begin=0;
  std::int32_t length=0;
  unsigned char bytes[Capacity];
  bool CopyIfResident(void *output, std::int32_t at, std::int32_t count) const {
    if (at<begin || count<=0 || count>length || at-begin>length-count) return false;
    std::memcpy(output,bytes+(at-begin),static_cast<std::size_t>(count));
    return true;
  }
  template<class ReadAt>
  bool Read(void *output,std::int32_t size,std::int32_t at,std::int32_t count,ReadAt readAt) {
    if (size<0 || at<0 || count<0 || at>size || count>size-at) return false;
    if (count==0 || CopyIfResident(output,at,count)) return true;
    auto *dst=static_cast<unsigned char *>(output);
    // Consume any cached prefix first. A large pixels read starting
    // inside the small header page then continues at its end rather
    // than rewinding the archive's inflater to replay header bytes.
    if (at>=begin && at-begin<length) {
      const std::int32_t cached=length-(at-begin);
      if (cached>0) {
        std::memcpy(dst,bytes+(at-begin),static_cast<std::size_t>(cached));
        dst+=cached;
        at+=cached;
        count-=cached;
      }
    }
    if (count>=Capacity) {
      readAt(dst,at,count);
      return true;
    }
    const std::int32_t fill= (size-at<Capacity)?size-at:Capacity;
    length=0; // A failed or partial read must never be published as valid.
    readAt(bytes,at,fill);
    begin=at;
    length=fill;
    std::memcpy(dst,bytes,static_cast<std::size_t>(count));
    return true;
  }
};
static_assert(sizeof(Sam3DSArchiveDirectWindow)==16*1024,"keep archive window within small-block pool");

#ifdef PLATFORM_3DS
BOOL Sam3DSZipIsStored(INDEX handle);
void Sam3DSZipReadStoredExact_t(INDEX handle, UBYTE *dst, SLONG at, SLONG count);
void Sam3DSZipReadDeflateExact_t(INDEX handle, UBYTE *dst, SLONG at, SLONG count);
#endif
#endif
