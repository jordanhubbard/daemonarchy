#include "build/tools/distindex.h"

#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <algorithm>
#include <cstring>
#include <iostream>
#include <map>
#include <tuple>

#include "build/tools/distlib.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/hash.h"

namespace bt {
namespace {

using dnix::Json;

Json jstr(const std::string &s) { Json j; j.type = Json::String; j.s = s; return j; }

std::vector<std::string> lines_of(const std::string &path) {   // [l.rstrip("\n") for l in f if l.strip()]
  std::vector<std::string> out;
  std::string text = read_file(path);
  size_t b = 0;
  while (b < text.size()) {
    size_t e = text.find('\n', b);
    std::string l = text.substr(b, e == std::string::npos ? std::string::npos : e - b);
    if (!strip(l).empty()) out.push_back(l);
    if (e == std::string::npos) break;
    b = e + 1;
  }
  return out;
}

std::vector<std::string> ws_split(const std::string &s) {   // str.split()
  std::vector<std::string> out;
  std::string cur;
  for (unsigned char c : s) {
    if (c == ' ' || (c >= '\t' && c <= '\r') || (c >= 0x1c && c <= 0x1f)) { if (!cur.empty()) out.push_back(cur); cur.clear(); }
    else cur += (char)c;
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

// the destination path an install.list row names (f: `f store real dest`; h and s: `h dest target`), or false
bool row_dest(const std::string &line, std::string *dest) {
  auto t = ws_split(line);
  if (t.size() == 4 && t[0] == "f") { *dest = t[3]; return true; }
  if (t.size() >= 3 && (t[0] == "h" || t[0] == "s")) { *dest = t[1]; return true; }
  return false;
}

struct Sig { std::string a, b, c, d; bool operator!=(const Sig &o) const { return a != o.a || b != o.b || c != o.c || d != o.d; } };

}  // namespace

std::vector<IndexRow> read_rows(const std::string &list_file) {
  std::vector<IndexRow> rows;
  for (const auto &l : lines_of(list_file)) {
    auto f = split(l, '\t');
    if (f.size() != 7 && f.size() != 8) {
      std::string shown;
      for (size_t i = 0; i < f.size(); i++) shown += (i ? ", " : "") + std::string("'") + f[i] + "'";
      throw Fail("mkindex: " + list_file + ": expected 7 or 8 tab-separated fields: (" + shown + ")");
    }
    IndexRow r{f[0], f[1], f[2], f[3], f[4], f[5], f[6]};
    if (f.size() == 8) { r.has_perms = true; r.perms = f[7]; }
    rows.push_back(r);
  }
  return rows;
}

namespace {

// Packages of a world may install the same path (a component moved from the old taxonomy to pkgs/ and left behind, a man page both
// components list). One owner may keep it when every owner installs the same bytes and mode (or the same link): the others stop
// installing it. Returns the paths each ref skips and the conflicts (a path with different content, which no set can carry).
void dedupe(const std::vector<IndexRow> &sorted_rows, bool allow_conflicts, std::map<std::string, std::set<std::string>> *skip,
            std::vector<std::string> *conflicts) {
  std::vector<std::string> order;
  std::map<std::string, std::vector<std::pair<std::string, Sig>>> owners;
  for (const auto &r : sorted_rows) {
    for (const auto &line : split(read_file(r.manifest), '\n')) {
      std::string d;
      if (!row_dest(line, &d)) continue;
      auto t = ws_split(line);
      Sig sig;
      if (t[0] == "f") {
        std::string data = read_file(join(r.tree, d));
        sig = {"f", sha256_hex_of(data), t[1], t[2]};
      } else {
        sig = {t[0], t[2], "", ""};
      }
      if (!owners.count(d)) order.push_back(d);
      owners[d].push_back({r.ref, sig});
    }
  }
  for (const auto &d : order) {
    const auto &o = owners[d];
    if (o.size() < 2) continue;
    bool differ = false;
    for (const auto &x : o) if (x.second != o[0].second) differ = true;
    if (differ) {
      std::string c = d + ": ";
      for (size_t i = 0; i < o.size(); i++) c += (i ? ", " : "") + o[i].first;
      conflicts->push_back(c);
      if (!allow_conflicts) continue;
    }
    for (size_t i = 1; i < o.size(); i++) (*skip)[o[i].first].insert(d);
  }
  std::sort(conflicts->begin(), conflicts->end());
}

// Copy src to dst keeping modes; the content hash is returned. Bazel shows a directory artifact to an action as symbolic links to its
// files, so a link is a link of the package only when `links` (the `s` rows of install.list) names it; any other link is followed.
void copy_tree(const std::string &src, const std::string &dst, const std::set<std::string> &links, const std::set<std::string> &skip,
               dnix::Sha256 *h) {
  std::vector<WalkDir> walked;
  walk(src, &walked);
  for (const auto &w : walked) {
    mkdir_p(w.rel == "." ? dst : dst + "/" + w.rel);
    for (const auto &name : w.files) {
      std::string s = join(w.path, name);
      std::string d = (w.rel == "." ? dst : dst + "/" + w.rel) + "/" + name;
      std::string r = w.rel == "." ? name : w.rel + "/" + name;
      if (skip.count(r)) continue;
      if (is_symlink(s) && links.count(r)) {
        std::string target = readlink_str(s);
        if (symlink(target.c_str(), d.c_str()) != 0) throw Fail(d + ": " + strerror(errno));
        std::string rec = "l" + r + std::string(1, '\0') + target + std::string(1, '\0');
        h->update(rec.data(), rec.size());
        continue;
      }
      std::string data = read_file(s);
      write_file(d, data);
      struct stat st;
      if (stat(s.c_str(), &st) != 0) throw Fail(s + ": " + strerror(errno));
      unsigned mode = st.st_mode & 07777;
      chmod(d.c_str(), mode);
      std::string rec = "f" + r + std::string(1, '\0') + octal(mode, 0) + std::string(1, '\0');
      h->update(rec.data(), rec.size());
      auto dg = dnix::sha256(data.data(), data.size());
      h->update(dg.data(), dg.size());
    }
  }
}

}  // namespace

// The index of the rows: `ref, pname, version, tree, install.list, needs.txt, provides.txt` and optionally `license_perms` (the port's
// LICENSE_PERMS words, comma separated; they go into the index and decide what a set may carry). `tree` is the component's `files`
// directory (store modes already applied by nix_install), `install.list` its rows (`f store real dest`, `h dest target`, `s dest target`)
// which become `nix-support/install-manifest`. The store directory is named `<32 nix32 chars>-<pname>-<version>` with the hash taken
// from the content, as installer-e2e's mkset does. `requires` of a package are the refs of the packages that provide the shared objects it
// needs (an unprovided soname, such as libc.so.7 from the base system, is not an edge).
Json build_index(std::vector<IndexRow> rows, const std::string &store, const std::vector<std::string> *world, bool allow_conflicts, std::string *log) {
  mkdir_p(store);
  std::map<std::string, std::string> provided;
  std::vector<IndexRow> sorted_rows = rows;
  std::sort(sorted_rows.begin(), sorted_rows.end(), [](const IndexRow &a, const IndexRow &b) {
    return std::tie(a.ref, a.pname, a.version, a.tree, a.manifest, a.needs, a.provides, a.has_perms, a.perms) <
           std::tie(b.ref, b.pname, b.version, b.tree, b.manifest, b.needs, b.provides, b.has_perms, b.perms);
  });
  std::map<std::string, std::set<std::string>> skips;
  std::vector<std::string> conflicts;
  dedupe(sorted_rows, allow_conflicts, &skips, &conflicts);
  if (!conflicts.empty() && allow_conflicts) {
    *log += "mkindex: " + std::to_string(conflicts.size()) + " paths are installed by several packages with different content; the first keeps each:\n  " + join_lines(conflicts, "\n  ") + "\n";
  } else if (!conflicts.empty()) {
    std::vector<std::string> first(conflicts.begin(), conflicts.begin() + std::min<size_t>(40, conflicts.size()));
    throw Fail("mkindex: " + std::to_string(conflicts.size()) + " paths are installed by more than one package with different content:\n  " + join_lines(first, "\n  "));
  }
  for (const auto &r : rows) {
    for (const auto &so : lines_of(r.provides)) {
      auto it = provided.find(so);
      if (it != provided.end() && it->second != r.ref) throw Fail("mkindex: " + so + " is provided by both " + it->second + " and " + r.ref);
      provided[so] = r.ref;
    }
  }
  Json pkgs;
  pkgs.type = Json::Object;
  std::set<std::string> have;
  std::map<std::string, std::vector<std::string>> requires_of;
  for (const auto &r : rows) {
    if (have.count(r.ref)) throw Fail("mkindex: " + r.ref + " is listed twice");
    std::string tmp = join(store, ".mkindex-" + std::to_string(getpid()) + "-" + r.pname);
    std::string text = read_file(r.manifest);
    std::set<std::string> mine;
    auto it = skips.find(r.ref);
    if (it != skips.end()) mine = it->second;
    if (!mine.empty()) {   // another package installs these paths (the same bytes): this one leaves them out
      std::string kept;
      for (const auto &l : splitlines(text)) {
        std::string d;
        if (row_dest(l, &d) && mine.count(d)) continue;
        kept += l + "\n";
      }
      text = kept;
    }
    std::set<std::string> links;
    bool any_dest = false;
    for (const auto &l : splitlines(text)) {
      if (l.rfind("s ", 0) == 0) { auto t = ws_split(l); links.insert(t.size() > 1 ? t[1] : ""); }
      std::string d;
      if (row_dest(l, &d)) any_dest = true;
    }
    if (!mine.empty() && !any_dest) continue;   // everything it installs is installed by another package: no package
    dnix::Sha256 h;
    copy_tree(r.tree, tmp, links, mine, &h);
    mkdir_p(tmp + "/nix-support");
    write_file(tmp + "/nix-support/install-manifest", text);
    h.update(text.data(), text.size());
    auto dg = h.finish();
    std::string final_path = join(store, dnix::nix32(dg.data(), 20) + "-" + r.pname + "-" + r.version);
    if (rename(tmp.c_str(), final_path.c_str()) != 0) throw Fail(final_path + ": " + strerror(errno));
    std::set<std::string> req;
    for (const auto &s : lines_of(r.needs)) {
      auto p = provided.find(s);
      if (p != provided.end() && p->second != r.ref) req.insert(p->second);
    }
    Json e;
    e.type = Json::Object;
    e.set("store", jstr(abspath(final_path)));
    Json reqj;
    reqj.type = Json::Array;
    for (const auto &x : req) reqj.a.push_back(jstr(x));
    e.set("requires", reqj);
    std::set<std::string> words;
    if (r.has_perms) for (const auto &w : split(r.perms, ',')) if (!w.empty()) words.insert(w);
    if (!words.empty()) {
      Json wj;
      wj.type = Json::Array;
      for (const auto &w : words) wj.a.push_back(jstr(w));
      e.set("license_perms", wj);
    }
    pkgs.set(r.ref, e);
    have.insert(r.ref);
  }
  for (auto &kv : pkgs.o) {   // an edge to a package that had nothing left of its own is not an edge
    Json *req = nullptr;
    for (auto &f : kv.second.o) if (f.first == "requires") req = &f.second;
    std::vector<Json> kept;
    for (auto &x : req->a) if (have.count(x.s)) kept.push_back(x);
    req->a = kept;
  }
  Json out;
  out.type = Json::Object;
  out.set("format", jstr(kIndexFormat));
  if (!conflicts.empty()) {
    Json c;
    c.type = Json::Object;
    for (const auto &line : conflicts) {
      size_t sep = line.find(": ");
      Json refs;
      refs.type = Json::Array;
      // "a, b".split(", "): split on ", " exactly
      std::string rest = line.substr(sep + 2);
      size_t b = 0;
      for (;;) {
        size_t e = rest.find(", ", b);
        refs.a.push_back(jstr(rest.substr(b, e == std::string::npos ? std::string::npos : e - b)));
        if (e == std::string::npos) break;
        b = e + 2;
      }
      c.set(line.substr(0, sep), refs);
    }
    out.set("conflicts", c);
  }
  std::set<std::string> w;
  if (world) { for (const auto &x : *world) if (have.count(x)) w.insert(x); }
  else w = have;
  Json wj;
  wj.type = Json::Array;
  for (const auto &x : w) wj.a.push_back(jstr(x));
  out.set("world", wj);
  out.set("packages", pkgs);
  return out;
}

int mkindex_main(const std::vector<std::string> &args) {
  Opts o = parse_opts(args, {"--list", "--store", "--index", "--world"}, {"--allow-conflicts"});
  for (const char *req : {"--list", "--store", "--index"})
    if (!o.has(req)) throw Fail(std::string("the following arguments are required: ") + req);
  auto rows = read_rows(o.get("--list"));
  std::string log;
  std::vector<std::string> world = o.all("--world");
  Json idx;
  try {
    idx = build_index(rows, o.get("--store"), o.has("--world") ? &world : nullptr, o.flags.count("--allow-conflicts") > 0, &log);
  } catch (...) {
    std::cerr << log;
    throw;
  }
  std::cerr << log;
  write_file(o.get("--index"), idx.pretty(1, true) + "\n");
  std::cerr << "mkindex: " << rows.size() << " packages\n";
  return 0;
}

}  // namespace bt
