// gzip as Python's gzip.GzipFile(filename="", mode="wb", mtime=0) writes it: level 9, no name, mtime 0, XFL 2, OS 255.
#pragma once
#include <string>

namespace bt {
std::string gzip_deterministic(const std::string &data);
}
