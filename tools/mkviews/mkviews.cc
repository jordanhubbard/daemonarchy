// SPDX-License-Identifier: BSD-2-Clause
// mkviews: build the /usr/src and /usr/ports compatibility symlink views of the Daemonarchy monorepo directly in C++17.
//
//   mkviews [--root MONOREPO] [--as INSTALLED-PATH] [--src DIR] [--ports DIR]
//
// Reads import provenance (build/fetch/provenance/daemonarchy-{src,ports}/*.tsv) plus, for ports, native port origins
// (pkgs/*/*/SOURCE.json, pkgs/*/*/*/SOURCE.json, pkgs/*/*/BUILD.bazel, and build/fetch/taxonomy-map.tsv).
// Creates symlink trees in-process without spawning shell pipelines, writes structured mapping metadata to .daemonarchy-view
// for the C++ /usr/bin/make shim (system/farmd-cpp/make_shim.cpp), and writes minimal delegation Makefiles so invoking bmake
// directly forwards to the same single C++ shim implementation.

#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

struct Node {
  std::map<std::string, std::unique_ptr<Node>> kids;
  std::string new_path;
  std::string dirnew;
  std::string mapped;
  bool fromdir = false;
  bool leaf = false;
};

std::vector<std::string> split_path(const std::string &p) {
  std::vector<std::string> out;
  size_t i = 0;
  while (i < p.size()) {
    while (i < p.size() && p[i] == '/') i++;
    size_t j = p.find('/', i);
    if (j == std::string::npos) j = p.size();
    if (j > i) out.push_back(p.substr(i, j - i));
    i = j;
  }
  return out;
}

std::string dirname_of(const std::string &p) {
  size_t s = p.rfind('/');
  return s == std::string::npos ? "" : p.substr(0, s);
}

std::string basename_of(const std::string &p) {
  size_t s = p.rfind('/');
  return s == std::string::npos ? p : p.substr(s + 1);
}

int count_slashes(const std::string &p) {
  int n = 0;
  for (char c : p) if (c == '/') n++;
  return n;
}

std::string strip_trailing_slashes(std::string s) {
  while (s.size() > 1 && s.back() == '/') s.pop_back();
  return s;
}

bool valid_origin(const std::string &o) {
  size_t slash = o.find('/');
  if (slash == std::string::npos || slash == 0 || slash + 1 >= o.size()) return false;
  if (o.find('/', slash + 1) != std::string::npos) return false;
  auto ok = [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           c == '.' || c == '_' || c == '+' || c == '-';
  };
  for (size_t i = 0; i < o.size(); i++) {
    if (i == slash) continue;
    if (!ok(o[i])) return false;
  }
  return true;
}

bool path_exists_or_symlink(const fs::path &p) {
  std::error_code ec;
  auto st = fs::symlink_status(p, ec);
  return !ec && st.type() != fs::file_type::not_found;
}

std::string utc_timestamp() {
  std::time_t now = std::time(nullptr);
  std::tm gm{};
  gmtime_r(&now, &gm);
  char buf[32];
  std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &gm);
  return buf;
}

void scan_ports_metadata(const std::string &root, Node &tree, size_t &nmapped) {
  auto claim = [&](const std::string &origin, const std::string &new_dir) {
    if (!valid_origin(origin) || new_dir.empty()) return;
    Node *cur = &tree;
    auto parts = split_path(origin);
    bool taken = false;
    for (size_t i = 0; i < parts.size(); i++) {
      auto it = cur->kids.find(parts[i]);
      if (it == cur->kids.end()) {
        auto nn = std::make_unique<Node>();
        Node *raw = nn.get();
        cur->kids.emplace(parts[i], std::move(nn));
        cur = raw;
      } else {
        if (i + 1 == parts.size()) taken = true;
        cur = it->second.get();
      }
    }
    if (!taken) {
      cur->dirnew = new_dir;
      cur->fromdir = true;
      nmapped++;
    }
  };

  static const std::regex source_origin_re("\"origin\"\\s*:\\s*\"([^\"]+)\"");
  static const std::regex build_origin_re("^\\s*origin\\s*=\\s*\"([^\"]+)\"");

  auto extract_first = [](const fs::path &file, const std::regex &re, bool line_by_line) -> std::string {
    std::ifstream in(file);
    if (!in) return "";
    std::string line;
    std::smatch m;
    if (line_by_line) {
      while (std::getline(in, line)) {
        if (std::regex_search(line, m, re)) return m[1].str();
      }
      return "";
    }
    std::string all((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (std::regex_search(all, m, re)) return m[1].str();
    return "";
  };

  // Walk pkgs/<cat>/<name>[/<subname>] deterministically: SOURCE.json first, then BUILD.bazel.
  std::error_code ec;
  fs::path pkgs_dir = fs::path(root) / "pkgs";
  std::vector<fs::path> level2, level3;
  if (fs::is_directory(pkgs_dir, ec)) {
    std::vector<fs::path> cats;
    for (const auto &ce : fs::directory_iterator(pkgs_dir, ec)) {
      if (ce.is_directory(ec) && !ce.is_symlink(ec)) cats.push_back(ce.path());
    }
    std::sort(cats.begin(), cats.end());
    for (const auto &cat : cats) {
      std::vector<fs::path> subs;
      for (const auto &se : fs::directory_iterator(cat, ec)) {
        if (se.is_directory(ec) && !se.is_symlink(ec)) subs.push_back(se.path());
      }
      std::sort(subs.begin(), subs.end());
      for (const auto &sub : subs) {
        level2.push_back(sub);
        std::vector<fs::path> sub2s;
        for (const auto &s2 : fs::directory_iterator(sub, ec)) {
          if (s2.is_directory(ec) && !s2.is_symlink(ec)) sub2s.push_back(s2.path());
        }
        std::sort(sub2s.begin(), sub2s.end());
        for (const auto &s2 : sub2s) level3.push_back(s2);
      }
    }
  }

  for (const auto *vec : {&level2, &level3}) {
    for (const auto &dir : *vec) {
      fs::path sj = dir / "SOURCE.json";
      if (fs::is_regular_file(sj, ec)) {
        std::string orig = extract_first(sj, source_origin_re, false);
        if (!orig.empty()) {
          std::string rel = fs::relative(dir, root, ec).generic_string();
          claim(orig, rel);
        }
      }
    }
  }
  for (const auto &dir : level2) {
    fs::path bz = dir / "BUILD.bazel";
    if (fs::is_regular_file(bz, ec)) {
      std::string orig = extract_first(bz, build_origin_re, true);
      if (!orig.empty()) {
        std::string rel = fs::relative(dir, root, ec).generic_string();
        claim(orig, rel);
      }
    }
  }

  std::ifstream tax(fs::path(root) / "build/fetch/taxonomy-map.tsv");
  if (tax) {
    std::string line;
    bool first = true;
    while (std::getline(tax, line)) {
      if (first) { first = false; continue; }
      std::vector<std::string> cols;
      size_t p = 0;
      for (int c = 0; c < 5; c++) {
        size_t t = line.find('\t', p);
        if (t == std::string::npos) { cols.push_back(line.substr(p)); p = line.size(); break; }
        cols.push_back(line.substr(p, t - p));
        p = t + 1;
      }
      if (cols.size() >= 5) {
        const std::string &new_dir = cols[1];
        const std::string &kind = cols[3];
        const std::string &origin = cols[4];
        if (!new_dir.empty() && kind != "pruned" && kind != "port-pending" &&
            fs::is_regular_file(fs::path(root) / new_dir / "BUILD.bazel", ec)) {
          claim(origin, new_dir);
        }
      }
    }
  }
}

std::string resolve_tree(Node &node, const std::string &name) {
  if (node.fromdir) {
    node.mapped = node.dirnew;
    return node.mapped;
  }
  if (!node.new_path.empty()) {
    node.mapped = (basename_of(node.new_path) == name) ? node.new_path : "";
    node.leaf = true;
    return node.mapped;
  }
  bool ok = true;
  bool have_common = false;
  std::string common;
  for (auto &kv : node.kids) {
    std::string mc = resolve_tree(*kv.second, kv.first);
    if (mc.empty() || basename_of(mc) != kv.first) {
      ok = false;
      break;
    }
    std::string d = dirname_of(mc);
    if (!have_common) {
      common = d;
      have_common = true;
    } else if (common != d) {
      ok = false;
      break;
    }
  }
  if (ok && have_common && count_slashes(common) < 2) ok = false;
  if (!ok || !have_common || common.empty()) {
    for (auto &kv : node.kids) {
      if (kv.second->mapped.empty() && !kv.second->leaf) resolve_tree(*kv.second, kv.first);
    }
    node.mapped.clear();
    node.dirnew.clear();
    return "";
  }
  node.dirnew = common;
  node.mapped = common;
  return common;
}

std::string stub_makefile(const std::string &which, const std::string &linkroot, const std::string &label_or_view, bool is_root) {
  std::string s = "# Generated by mkviews (tools/mkviews) for " + label_or_view + ".\n"
                  "# On Daemonarchy 1.7 /usr/bin/make is the C++ shim (system/farmd-cpp/make_shim.cpp) and reads .daemonarchy-view directly.\n"
                  "# This thin stub forwards explicit bmake / host make invocations to that single shim implementation.\n"
                  "MONOREPO?=\t" + linkroot + "\n"
                  "DAEMONARCHY_MAKE?=\t/usr/bin/make\n"
                  "BAZEL?=\tbazel\n";
  if (!is_root) s += "LABEL=\t" + label_or_view + "\n";
  if (is_root && which == "src") {
    s += "\n.PHONY: all build buildworld world installworld buildkernel installkernel kernel test check clean cleandir distclean obj depend cleandepend\n"
         "all buildworld world:\n"
         "\t@MONOREPO=\"${MONOREPO}\" BAZEL=\"${BAZEL}\" \"${DAEMONARCHY_MAKE}\" buildworld\n"
         "installworld buildkernel installkernel kernel test check clean cleandir distclean obj depend cleandepend:\n"
         "\t@MONOREPO=\"${MONOREPO}\" BAZEL=\"${BAZEL}\" \"${DAEMONARCHY_MAKE}\" $@\n";
  } else if (is_root) {
    s += "\n.PHONY: all search clean\n"
         "all:\n"
         "\t@echo 'Build a port from its directory: make -C <category>/<port>'\n"
         "search clean:\n"
         "\t@MONOREPO=\"${MONOREPO}\" BAZEL=\"${BAZEL}\" \"${DAEMONARCHY_MAKE}\" $@\n";
  } else {
    s += "\n.PHONY: all build check test clean cleandir distclean obj depend cleandepend install reinstall deinstall package stage\n"
         "all:\n"
         "\t@MONOREPO=\"${MONOREPO}\" BAZEL=\"${BAZEL}\" \"${DAEMONARCHY_MAKE}\" all\n"
         "build check test clean cleandir distclean obj depend cleandepend install reinstall deinstall package stage:\n"
         "\t@MONOREPO=\"${MONOREPO}\" BAZEL=\"${BAZEL}\" \"${DAEMONARCHY_MAKE}\" $@\n";
  }
  return s;
}

bool write_text(const fs::path &p, const std::string &body) {
  std::ofstream out(p, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  out << body;
  return out.good();
}

bool check_dest_allowed(const std::string &dest) {
  fs::path dp(dest);
  if (!path_exists_or_symlink(dp)) return true;
  std::error_code ec;
  if (!fs::is_symlink(dp, ec) && fs::is_regular_file(dp / ".daemonarchy-view", ec)) return true;
  if (!fs::is_symlink(dp, ec) && fs::is_directory(dp, ec) && fs::is_empty(dp, ec)) return true;
  std::fprintf(stderr, "mkviews: %s exists and is not empty or a previous view; refusing\n", dest.c_str());
  return false;
}

bool build_view(const std::string &root, const std::string &linkroot, const std::string &which, const std::string &dest_raw) {
  std::string dest = strip_trailing_slashes(dest_raw);
  if (!check_dest_allowed(dest)) return false;

  fs::path prov_dir = fs::path(root) / "build/fetch/provenance" / ("daemonarchy-" + which);
  std::error_code ec;
  std::vector<fs::path> tsvs;
  if (fs::is_directory(prov_dir, ec)) {
    for (const auto &de : fs::directory_iterator(prov_dir, ec)) {
      if (de.path().extension() == ".tsv") tsvs.push_back(de.path());
    }
  }
  std::sort(tsvs.begin(), tsvs.end());
  if (tsvs.empty()) {
    std::fprintf(stderr, "mkviews: no provenance for %s under %s\n", which.c_str(), root.c_str());
    return false;
  }

  Node tree;
  size_t nfiles = 0, nmissing = 0, nmapped = 0;
  for (const auto &tsv : tsvs) {
    std::ifstream in(tsv);
    std::string line;
    while (std::getline(in, line)) {
      if (line.empty() || line[0] == '#') continue;
      size_t t1 = line.find('\t');
      if (t1 == std::string::npos) continue;
      size_t t2 = line.find('\t', t1 + 1);
      std::string new_p = line.substr(0, t1);
      std::string old_p = line.substr(t1 + 1, t2 == std::string::npos ? std::string::npos : t2 - (t1 + 1));
      if (new_p.empty() || old_p.empty()) continue;
      if (!path_exists_or_symlink(fs::path(root) / new_p)) {
        nmissing++;
        continue;
      }
      Node *cur = &tree;
      for (const auto &part : split_path(old_p)) {
        auto &ptr = cur->kids[part];
        if (!ptr) ptr = std::make_unique<Node>();
        cur = ptr.get();
      }
      if (cur->new_path.empty()) nfiles++;
      cur->new_path = new_p;
    }
  }

  if (which == "ports") {
    scan_ports_metadata(root, tree, nmapped);
  }

  for (auto &kv : tree.kids) resolve_tree(*kv.second, kv.first);

  fs::path dest_path(dest);
  fs::create_directories(dest_path.parent_path(), ec);
  std::string pid = std::to_string(getpid());
  fs::path tmp_dir = fs::path(dest + ".new." + pid);
  fs::path old_dir = fs::path(dest + ".old." + pid);
  fs::remove_all(tmp_dir, ec);
  if (!fs::create_directories(tmp_dir, ec) && ec) {
    std::fprintf(stderr, "mkviews: cannot create %s: %s\n", tmp_dir.c_str(), ec.message().c_str());
    return false;
  }

  size_t nlinks = 0;
  std::vector<std::pair<std::string, std::string>> component_map;

  auto emit_component = [&](const std::string &oldpath, const std::string &newdir) -> bool {
    fs::path comp_dest = tmp_dir / oldpath;
    fs::create_directories(comp_dest, ec);
    if (ec) return false;
    fs::path src_dir = fs::path(root) / newdir;
    std::vector<std::string> names;
    for (const auto &de : fs::directory_iterator(src_dir, ec)) {
      names.push_back(de.path().filename().string());
    }
    if (ec) return false;
    std::sort(names.begin(), names.end());
    for (const auto &entry : names) {
      if (entry == "Makefile") continue;
      fs::create_symlink(linkroot + "/" + newdir + "/" + entry, comp_dest / entry, ec);
      if (ec) return false;
      nlinks++;
    }
    component_map.emplace_back(oldpath, newdir);
    return write_text(comp_dest / "Makefile", stub_makefile(which, linkroot, "//" + newdir, false));
  };

  std::function<bool(const Node &, const std::string &)> emit = [&](const Node &node, const std::string &oldpath) -> bool {
    for (const auto &kv : node.kids) {
      std::string p = oldpath.empty() ? kv.first : (oldpath + "/" + kv.first);
      const Node &c = *kv.second;
      if (!c.new_path.empty() && c.leaf) {
        fs::path target_file = tmp_dir / p;
        fs::create_directories(target_file.parent_path(), ec);
        if (ec) return false;
        fs::create_symlink(linkroot + "/" + c.new_path, target_file, ec);
        if (ec) return false;
        nlinks++;
      } else if (!c.dirnew.empty()) {
        if (!emit_component(p, c.dirnew)) return false;
      } else {
        fs::create_directories(tmp_dir / p, ec);
        if (ec) return false;
        if (!emit(c, p)) return false;
      }
    }
    return true;
  };

  if (!emit(tree, "") ||
      !write_text(tmp_dir / "Makefile", stub_makefile(which, linkroot, "/usr/" + which, true))) {
    fs::remove_all(tmp_dir, ec);
    std::fprintf(stderr, "mkviews: failed while populating %s\n", dest.c_str());
    return false;
  }

  std::sort(component_map.begin(), component_map.end());
  std::string marker = "# daemonarchy " + which + " view of " + linkroot + " (built from " + root + ", " + utc_timestamp() + ")\n"
                       "format=daemonarchy-view/1\n"
                       "kind=" + which + "\n"
                       "monorepo=" + linkroot + "\n"
                       "# view_rel\tmonorepo_pkg\n";
  for (const auto &kv : component_map) {
    marker += kv.first + "\t" + kv.second + "\n";
  }
  if (!write_text(tmp_dir / ".daemonarchy-view", marker)) {
    fs::remove_all(tmp_dir, ec);
    return false;
  }

  if (path_exists_or_symlink(dest_path)) {
    fs::remove_all(old_dir, ec);
    fs::rename(dest_path, old_dir, ec);
    if (ec) {
      fs::remove_all(tmp_dir, ec);
      std::fprintf(stderr, "mkviews: cannot move aside %s\n", dest.c_str());
      return false;
    }
  }
  fs::rename(tmp_dir, dest_path, ec);
  if (ec) {
    if (path_exists_or_symlink(old_dir)) fs::rename(old_dir, dest_path, ec);
    fs::remove_all(tmp_dir, ec);
    std::fprintf(stderr, "mkviews: cannot move new view to %s\n", dest.c_str());
    return false;
  }
  fs::remove_all(old_dir, ec);
  std::printf("mkviews: %s view at %s: %zu links (%zu components, %zu provenance files, %zu skipped)\n",
              which.c_str(), dest.c_str(), nlinks, component_map.size(), nfiles, nmissing);
  return true;
}

}  // namespace

int main(int argc, char **argv) {
  std::error_code ec;
  std::string root = fs::current_path(ec).string();
  std::string linkroot, src, ports;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--root" && i + 1 < argc) root = argv[++i];
    else if (a == "--as" && i + 1 < argc) linkroot = argv[++i];
    else if (a == "--src" && i + 1 < argc) src = argv[++i];
    else if (a == "--ports" && i + 1 < argc) ports = argv[++i];
    else {
      std::fprintf(stderr, "usage: %s [--root MONOREPO] [--as INSTALLED-PATH] [--src DIR] [--ports DIR]\n", argv[0]);
      return 2;
    }
  }
  if (src.empty() && ports.empty()) {
    std::fprintf(stderr, "mkviews: give --src DIR and/or --ports DIR\n");
    return 2;
  }
  if (!root.empty() && root[0] != '/') {
    fs::path rp = fs::absolute(fs::path(root), ec);
    if (!ec && !rp.empty()) root = rp.string();
  }
  root = strip_trailing_slashes(root);
  if (linkroot.empty()) linkroot = root;
  else linkroot = strip_trailing_slashes(linkroot);

  if (!src.empty() && !build_view(root, linkroot, "src", src)) return 1;
  if (!ports.empty() && !build_view(root, linkroot, "ports", ports)) return 1;
  return 0;
}
