// nixtool abi and nixtool kbi: the two digests the cache partitioning and the driver packages stamp (build/abi/abi.bzl, build/rules/kbi.bzl).
#include <algorithm>

#include "build/tools/nixtool.h"
#include "build/tools/util.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/hash.h"

namespace bt {

// nixtool abi OUT OS CPU [kbi:KIND=FILE | file:NAME=FILE]...
// sha256 over "<os>\n<cpu>\n" and, for every item sorted as a string, "<tag>\n" and the file; writes "<os>-<cpu>-<12 hex>\n".
int abi_main(const Args &a) {
  if (a.size() < 3) throw Fail("usage: nixtool abi OUT OS CPU ITEM...");
  dnix::Sha256 h;
  std::string head = a[1] + "\n" + a[2] + "\n";
  h.update(head.data(), head.size());
  Args items(a.begin() + 3, a.end());
  std::sort(items.begin(), items.end());
  for (const auto &item : items) {
    size_t eq = item.find('=');
    if (eq == std::string::npos) throw Fail("not enough values to unpack: '" + item + "'");
    std::string tag = item.substr(0, eq) + "\n", body = read_file(item.substr(eq + 1));
    h.update(tag.data(), tag.size());
    h.update(body.data(), body.size());
  }
  write_file(a[0], a[1] + "-" + a[2] + "-" + dnix::hex(h.finish()).substr(0, 12) + "\n");
  return 0;
}

// nixtool kbi KIND OUT SYMBOLS [REL=PATH]...  (PATH a file or a directory: its files, sorted by relative path)
int kbi_main(const Args &a) {
  if (a.size() < 3) throw Fail("usage: nixtool kbi KIND OUT SYMBOLS [REL=PATH]...");
  dnix::Sha256 h;
  auto put = [&](const std::string &s) { h.update(s.data(), s.size()); };
  put("kbi:" + a[0] + "\n");
  put("symbols\n");
  put(read_file(a[2]));
  Args pairs(a.begin() + 3, a.end());
  std::sort(pairs.begin(), pairs.end());
  for (const auto &pair : pairs) {
    size_t eq = pair.find('=');
    if (eq == std::string::npos) throw Fail("not enough values to unpack: '" + pair + "'");
    std::string rel = pair.substr(0, eq), path = pair.substr(eq + 1);
    std::vector<std::pair<std::string, std::string>> files;
    if (is_dir(path)) {
      std::vector<WalkDir> w;
      walk(path, &w);
      for (const auto &d : w)
        for (const auto &n : d.files) {
          std::string r = d.rel == "." ? n : d.rel + "/" + n;
          files.push_back({rel + "/" + r, path + "/" + r});
        }
      std::sort(files.begin(), files.end());
    } else {
      files.push_back({rel, path});
    }
    for (const auto &f : files) {
      put("hdr:" + f.first + "\n");
      put(read_file(f.second));
    }
  }
  write_file(a[1], dnix::hex(h.finish()) + "\n");
  return 0;
}

}  // namespace bt
