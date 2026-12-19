#pragma once
// libctru's GPUCMD_Add emits exactly one value/header pair without
// padding for a one-parameter command. Keep normal SDK handling for
// longer runs, absent buffers, and insufficient capacity.
static inline bool SamEmitOneGpuWord(u32 *buf,u32 size,u32 &off,u32 hdr,const u32 *v,u32 count)
{
  if(count>1 || !buf || off>size || size-off<2)return false;
  buf[off]=v?*v:0;
  buf[off+1]=hdr;
  off+=2;
  return true;
}
