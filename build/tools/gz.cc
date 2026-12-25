#include "gz.h"

#include <zlib.h>

#include <cstdint>
#include <cstring>

#include "util.h"

namespace bt {

std::string gzip_deterministic(const std::string &data) {
  std::string out("\x1f\x8b\x08\x00\x00\x00\x00\x00\x02\xff", 10);
  z_stream z;
  memset(&z, 0, sizeof z);
  // zlib.compressobj(9, DEFLATED, -MAX_WBITS, DEF_MEM_LEVEL, 0): raw deflate
  if (deflateInit2(&z, 9, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) != Z_OK) throw Fail("deflateInit2 failed");
  z.next_in = (Bytef *)data.data();
  z.avail_in = (uInt)data.size();
  char buf[1 << 16];
  for (int flush : {Z_NO_FLUSH, Z_FINISH}) {
    for (;;) {
      z.next_out = (Bytef *)buf;
      z.avail_out = sizeof buf;
      int rc = deflate(&z, flush);
      if (rc != Z_OK && rc != Z_STREAM_END && rc != Z_BUF_ERROR) { deflateEnd(&z); throw Fail("deflate failed"); }
      out.append(buf, sizeof buf - z.avail_out);
      if (z.avail_out != 0 || rc == Z_STREAM_END) break;
    }
  }
  deflateEnd(&z);
  uLong crc = crc32(0L, Z_NULL, 0);
  crc = crc32(crc, (const Bytef *)data.data(), (uInt)data.size());
  uint32_t isize = (uint32_t)(data.size() & 0xffffffffu);
  for (int i = 0; i < 4; i++) out += (char)((crc >> (8 * i)) & 0xff);
  for (int i = 0; i < 4; i++) out += (char)((isize >> (8 * i)) & 0xff);
  return out;
}

}  // namespace bt
