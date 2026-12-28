// mkroot --out SPEC [--stage DIR] [--provenance FILE] { --store DIR | --tree DEST=DIR | --file DEST=SRC:MODE | --link DEST=TARGET | --dir DEST:MODE }...
// Later arguments replace what earlier ones put at the same path. See mkroot.h.
#include <cstdlib>
#include <fstream>
#include <iostream>

#include "release/mkroot.h"

namespace {

unsigned parse_mode(const std::string &s) {
  char *end = nullptr;
  unsigned long v = std::strtoul(s.c_str(), &end, 8);
  if (s.empty() || *end || v > 07777) throw std::runtime_error("bad mode '" + s + "'");
  return (unsigned)v;
}

std::pair<std::string, std::string> split_eq(const std::string &a) {
  auto p = a.find('=');
  if (p == std::string::npos) throw std::runtime_error("expected DEST=VALUE: " + a);
  return {a.substr(0, p), a.substr(p + 1)};
}

}  // namespace

int main(int argc, char **argv) {
  std::vector<std::string> args(argv + 1, argv + argc);
  std::string out, stage, provenance;
  mkroot::Root root;
  try {
    for (size_t i = 0; i < args.size(); ++i) {
      const std::string &a = args[i];
      auto val = [&]() -> const std::string & {
        if (i + 1 >= args.size()) throw std::runtime_error(a + " needs a value");
        return args[++i];
      };
      if (a == "--out") out = val();
      else if (a == "--stage") stage = val();
      else if (a == "--provenance") provenance = val();
      else if (a == "--store") root.add_store(val());
      else if (a == "--tree") { auto kv = split_eq(val()); root.add_tree(kv.first, kv.second); }
      else if (a == "--file") {
        auto kv = split_eq(val());
        auto c = kv.second.rfind(':');
        if (c == std::string::npos) throw std::runtime_error("--file DEST=SRC:MODE");
        root.add_file(kv.first, kv.second.substr(0, c), parse_mode(kv.second.substr(c + 1)));
      } else if (a == "--link") { auto kv = split_eq(val()); root.add_link(kv.first, kv.second); }
      else if (a == "--dir") {
        std::string v = val();
        auto c = v.rfind(':');
        if (c == std::string::npos) throw std::runtime_error("--dir DEST:MODE");
        root.add_dir(v.substr(0, c), parse_mode(v.substr(c + 1)));
      } else throw std::runtime_error("unknown argument " + a);
    }
    if (out.empty()) throw std::runtime_error("usage: mkroot --out SPEC [--stage DIR] [--provenance FILE] {--store DIR|--tree DEST=DIR|--file DEST=SRC:MODE|--link DEST=TARGET|--dir DEST:MODE}...");
    std::string spec = root.spec();
    if (!stage.empty()) root.stage(stage);
    std::ofstream(out, std::ios::binary) << spec;
    if (!provenance.empty()) {
      // one line per regular file of the medium: its path, a tab, and the file it was made from (a package of the set's store, or a file named on the command line)
      std::ofstream p(provenance, std::ios::binary);
      for (const auto &n : root.nodes())
        if (n.second.kind == mkroot::Node::File) p << n.first << '\t' << n.second.source << '\n';
    }
    std::cerr << "mkroot: " << root.nodes().size() << " entries\n";
  } catch (const std::exception &e) {
    std::cerr << "mkroot: " << e.what() << "\n";
    return 1;
  }
  return 0;
}
