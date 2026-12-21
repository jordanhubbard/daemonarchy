// dnix: the Nix/DIST-001 package client of Daemonarchy 1.7. This first slice reads and verifies sets from directory
// sources and installs them (unpack into the store, lay out into a root, verify the records). No Python.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "dist.h"
#include "layout.h"

using namespace dnix;

namespace {

const char *kUsage =
    "usage: dnix VERB [options]\n"
    "  verify  SET --from SRC... --key NAME:B64... [--allow-unsigned-dev]   fetch and check everything, write nothing\n"
    "  unpack  SET --from SRC... --store DIR --key ...                      rebuild the paths of SET that DIR lacks\n"
    "  install SET --from SRC... --root DIR --key ...                       unpack into ROOT/nix/store and lay out into ROOT\n"
    "  check   --root DIR                                                   verify the install records of ROOT\n"
    "A SRC is a directory. Keys are public (Nix form name:base64); the set must carry a valid trusted signature.\n";

struct Args {
  std::string verb, set, store, root;
  std::vector<std::string> from, keys;
  bool dev = false;
};

bool parse(int argc, char **argv, Args *a) {
  if (argc < 2) return false;
  a->verb = argv[1];
  for (int i = 2; i < argc; i++) {
    std::string s = argv[i];
    auto val = [&](std::string *out) {
      if (i + 1 >= argc) return false;
      *out = argv[++i];
      return true;
    };
    std::string v;
    if (s == "--from") { if (!val(&v)) return false; a->from.push_back(v); }
    else if (s == "--key") { if (!val(&v)) return false; a->keys.push_back(v); }
    else if (s == "--store") { if (!val(&a->store)) return false; }
    else if (s == "--root") { if (!val(&a->root)) return false; }
    else if (s == "--allow-unsigned-dev") a->dev = true;
    else if (s.rfind("--", 0) != 0 && a->set.empty()) a->set = s;
    else return false;
  }
  return true;
}

std::vector<std::string> store_bases(const Json &set, Sources &src) {
  std::vector<std::string> out;
  for (const auto &d : set.at("paths").a) {
    std::string sp = src.manifest("paths", d.s).at("storePath").s;
    out.push_back(sp.substr(sp.find_last_of('/') + 1));
  }
  return out;
}

int run(const Args &a) {
  if (a.verb == "check") {
    if (a.root.empty()) return fputs(kUsage, stderr), 2;
    auto problems = verify_records(a.root, a.root + "/nix/store");
    for (auto &p : problems) printf("%s\n", p.c_str());
    if (problems.empty()) puts("ok: the install is whole");
    return problems.empty() ? 0 : 1;
  }
  bool unpack_verb = a.verb == "unpack", install = a.verb == "install", verify = a.verb == "verify";
  if (!(unpack_verb || install || verify) || a.set.empty() || a.from.empty() || (unpack_verb && a.store.empty()) || (install && a.root.empty()))
    return fputs(kUsage, stderr), 2;
  Keys keys = Keys::parse(a.keys);
  Sources src(a.from);
  Json set = src.manifest("sets", a.set);
  std::string status = set_signature_status(set, a.set, keys, a.dev);
  if (status == "unverified") throw Error("the set manifest carries no valid signature from a trusted key");
  const Keys *path_keys = status == "unsigned-dev" ? nullptr : &keys;
  std::string store = install ? a.root + "/nix/store" : a.store;
  auto log = [](const std::string &m) { printf("%s\n", m.c_str()); };
  UnpackResult r = unpack(a.set, src, verify ? "" : store, path_keys, log);
  printf("set %s: %d paths unpacked, %d already present, %ld chunks, signature %s\n", r.set_name.c_str(), r.paths, r.skipped, r.chunks, status.c_str());
  if (install) {
    auto bases = store_bases(set, src);
    auto records = lay_out(store, bases, a.root, false);
    write_records(a.root, a.set, bases, records);
    printf("laid out %zu files\n", records.size());
  }
  return 0;
}

}  // namespace

int main(int argc, char **argv) {
  Args a;
  if (!parse(argc, argv, &a)) return fputs(kUsage, stderr), 2;
  try {
    return run(a);
  } catch (const std::exception &e) {
    fprintf(stderr, "dnix: %s\n", e.what());
    return 1;
  }
}
