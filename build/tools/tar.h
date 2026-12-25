// A tar writer that produces what Python's tarfile does with format=PAX_FORMAT for the entries the Nix stagers write:
// owner 0, no names, mtime 0, regular files and symbolic links, a pax extended header only where ustar cannot hold a field
// (a name or link over 100 bytes, non-ASCII, a size over 8 GiB), the end blocks and the padding to 10240 bytes.
#pragma once
#include <cstdio>
#include <string>

namespace bt {

class TarWriter {
 public:
  explicit TarWriter(const std::string &path);
  ~TarWriter();
  void add_file(const std::string &name, unsigned mode, const std::string &data);
  void add_symlink(const std::string &name, const std::string &target);   // mode 0777, size 0
  void close();                                                           // writes the end blocks; the destructor closes too

 private:
  void entry(const std::string &name, unsigned mode, char type, const std::string &linkname, unsigned long long size);
  void put(const std::string &bytes);
  FILE *f_ = nullptr;
  unsigned long long offset_ = 0;
  std::string path_;
};

}  // namespace bt
