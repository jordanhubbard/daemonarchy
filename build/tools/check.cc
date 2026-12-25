// nixtool check, gen-components and apply-exports: the maintenance tools of build/nix/world (were build/nix/check_nix.py,
// build/nix/gen_nix_components.py and build/nix/world/apply-exports.py).
#include <cstdio>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <map>
#include <set>

#include "build/tools/nixtool.h"
#include "build/tools/util.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/json.h"

namespace bt {
namespace {

// pre-rename component path -> its pkgs/<category>/<name> path (build/fetch/taxonomy-map.tsv)
std::map<std::string, std::string> taxonomy(const std::string &root) {
  std::map<std::string, std::string> mp;
  std::string path = root + "/build/fetch/taxonomy-map.tsv";
  if (!exists(path)) return mp;
  bool first = true;
  for (const auto &line : split(read_file(path), '\n')) {
    if (first) { first = false; continue; }
    auto c = split(line, '\t');
    if (c.size() > 1 && !c[1].empty()) mp[c[0]] = c[1];
  }
  return mp;
}

std::string renamed(const std::string &pkg, const std::map<std::string, std::string> &mp) {
  auto parts = split(pkg, '/');
  for (size_t n : {3u, 2u, 1u}) {
    if (n > parts.size()) continue;
    std::string key = join_lines(std::vector<std::string>(parts.begin(), parts.begin() + n), "/");
    auto it = mp.find(key);
    if (it != mp.end()) {
      std::string r = it->second;
      for (size_t i = n; i < parts.size(); i++) r += "/" + parts[i];
      return r;
    }
  }
  return pkg;
}

// current package dir -> the directory it came from, from the provenance of every import
std::map<std::string, std::string> source_dirs(const std::string &root) {
  auto mp = taxonomy(root);
  std::map<std::string, std::string> out;
  std::string base = root + "/build/fetch/provenance";
  for (const auto &d : list_dir(base)) {
    if (!is_dir(base + "/" + d)) continue;
    for (const auto &f : list_dir(base + "/" + d)) {
      if (!ends_with(f, ".tsv")) continue;
      for (const auto &line : split(read_file(base + "/" + d + "/" + f), '\n')) {
        if (!line.empty() && line[0] == '#') continue;
        auto cols = split(line, '\t');
        if (cols.size() >= 2) {
          std::string b = base_name(cols[0]);
          if (b == "BUILD.bazel" || b == "BUILD") out[renamed(dir_name(cols[0]), mp)] = dir_name(cols[1]);
        }
      }
    }
  }
  return out;
}

// the first quoted string of `line` after leading blanks and `prefix`, up to `stop`; false when the line is not of that shape
bool after_prefix(const std::string &line, const std::string &prefix, std::string *rest) {
  size_t i = 0;
  while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) i++;
  if (line.compare(i, prefix.size(), prefix) != 0) return false;
  *rest = line.substr(i + prefix.size());
  return true;
}

std::vector<std::string> member_labels(const std::string &path) {   // ^\s*"(//[^"]+)"
  std::vector<std::string> out;
  for (const auto &line : split(read_file(path), '\n')) {
    std::string rest;
    if (after_prefix(line, "\"//", &rest)) {
      size_t q = rest.find('"');
      if (q != std::string::npos && q > 0) out.push_back("//" + rest.substr(0, q));
    }
  }
  return out;
}

std::set<std::string> comp_dirs(const std::string &root, const std::string &except = "") {   // ^\s*"dir": "([^"]*)"
  std::set<std::string> out;
  std::string d = root + "/build/nix/world";
  for (const auto &f : list_dir(d)) {
    if (!starts_with(f, "comp_") || !ends_with(f, ".bzl")) continue;
    if (!except.empty() && d + "/" + f == except) continue;
    for (const auto &line : split(read_file(d + "/" + f), '\n')) {
      std::string rest;
      if (after_prefix(line, "\"dir\": \"", &rest)) {
        size_t q = rest.find('"');
        if (q != std::string::npos) out.insert(rest.substr(0, q));
      }
    }
  }
  return out;
}

const char *kHeader =
    "\"\"\"Install layouts derived from the rule kind of the members of a package by build/nix/gen_nix_components.py; do not edit.\n"
    "A package with a hand-kept entry in another comp_*.bzl is not repeated here.\"\"\"\n"
    "\n"
    "COMPONENTS = [\n";

std::string dest_of(const std::string &label, const std::string &kind) {
  std::string d;
  if (kind == "kmod_rule") d = "boot/modules:555";
  else if (kind == "kernel_build" || kind == "kernel_link") d = "boot/kernel:555";
  else if (kind == "cc_binary") d = "usr/bin:555";
  else return "";
  if (kind == "cc_binary") {
    size_t c = label.find(':');
    if (c != std::string::npos && label.substr(c + 1).find(".so") != std::string::npos) return "usr/lib:444";
  }
  return d;
}

std::vector<std::string> shlex_split(const std::string &s) {
  std::vector<std::string> out;
  std::string cur;
  bool in = false;
  char q = 0;
  for (size_t i = 0; i < s.size(); i++) {
    char c = s[i];
    if (q) {
      if (c == q) q = 0;
      else if (q == '"' && c == '\\' && i + 1 < s.size()) cur += s[++i];
      else cur += c;
    } else if (c == '\'' || c == '"') { q = c; in = true; }
    else if (c == '\\' && i + 1 < s.size()) { cur += s[++i]; in = true; }
    else if (c == ' ' || c == '\t' || c == '\n') { if (in || !cur.empty()) out.push_back(cur); cur.clear(); in = false; }
    else { cur += c; in = true; }
  }
  if (in || !cur.empty()) out.push_back(cur);
  return out;
}

}  // namespace

// every package that owns members of build/world_members.bzl must have a Nix component in build/nix/world/comp_*.bzl
int check_main(const Args &a) {
  std::string root = a.empty() ? "." : a[0];
  auto labels = member_labels(root + "/build/world_members.bzl");
  std::set<std::string> members;
  for (const auto &l : labels) {   // ^\s*"//([^:"]*):
    size_t c = l.find(':');
    if (c == std::string::npos) continue;
    members.insert(l.substr(2, c - 2));
  }
  auto comps = comp_dirs(root);
  auto src = source_dirs(root);
  auto covered = [&](const std::string &m) {
    auto it = src.find(m);
    const std::string &s = it == src.end() ? m : it->second;
    if (comps.count(s) || comps.count(m)) return true;
    for (const auto &c : comps) if (starts_with(c, m + "/")) return true;
    return false;
  };
  std::vector<std::string> missing;
  for (const auto &m : members) if (!covered(m)) missing.push_back(m);
  std::cout << "member directories: " << members.size() << "  with a Nix component: " << members.size() - missing.size() << "  components in all: " << comps.size() << "\n";
  for (const auto &m : missing) std::cout << m << "\n";
  return missing.empty() ? 0 : 1;
}

std::string render_components(const std::vector<std::string> &labels, const std::map<std::string, std::string> &kind_of,
                              const std::set<std::string> &have, std::vector<std::string> *skipped) {
  std::map<std::string, std::vector<std::string>> by_pkg;
  std::string out;
  auto kind = [&](const std::string &l) { auto it = kind_of.find(l); return it == kind_of.end() ? std::string() : it->second; };
  for (const auto &l : labels) {
    std::string k = kind(l);
    size_t c = l.find(':');
    std::string pkg = l.substr(2, c - 2), name = l.substr(c + 1);
    if (k == "data_install") {
      out += "    {\n        \"dir\": \"" + pkg + "/" + name + "\",\n        \"tests_tree\": \"" + l + "\",\n        \"tests_dir\": \".\",\n    },\n";
    } else if (k == "kernel_build" || k == "kernel_link") {
      out += "    {\n        \"dir\": \"" + pkg + "/" + name + "\",\n        \"tests_tree\": \"" + l + "\",\n        \"tests_dir\": \"boot/kernel\",\n    },\n";
    } else {
      by_pkg[pkg].push_back(l);
    }
  }
  for (auto &kv : by_pkg) {
    if (have.count(kv.first)) continue;
    std::sort(kv.second.begin(), kv.second.end());
    std::map<std::string, std::string> files;
    for (const auto &l : kv.second) {
      std::string d = dest_of(l, kind(l));
      if (d.empty()) { if (skipped) skipped->push_back(l); }
      else files[l] = d;
    }
    if (!files.empty()) {
      std::string body;
      for (const auto &f : files) body += "            \"" + f.first + "\": \"" + f.second + "\",\n";
      out += "    {\n        \"dir\": \"" + kv.first + "\",\n        \"files\": {\n" + body + "        },\n    },\n";
    }
  }
  return kHeader + out + "]\n";
}

int gen_components_main(const Args &argv) {
  Opts o = parse_opts(argv, {"--bazel", "--query-arg", "--root"}, {"--check"});
  const char *ws = getenv("BUILD_WORKSPACE_DIRECTORY");
  std::string root = o.get("--root", ws ? ws : ".");
  std::string outp = root + "/build/nix/world/comp_generated.bzl";
  const char *benv = getenv("BAZEL");
  auto bazel = shlex_split(o.get("--bazel", benv ? benv : "bazel"));
  auto labels = member_labels(root + "/build/world_members.bzl");
  std::set<std::string> uniq(labels.begin(), labels.end());
  labels.assign(uniq.begin(), uniq.end());

  // hand-kept dirs
  auto have_all = comp_dirs(root, outp);
  auto src = source_dirs(root);
  std::set<std::string> have;
  for (const auto &kv : src) if (have_all.count(kv.second) || have_all.count(kv.first)) have.insert(kv.first);
  for (const auto &d : have_all) if (d.find('/') != std::string::npos) have.insert(d);

  std::map<std::string, std::string> kind_of;
  for (size_t i = 0; i < labels.size(); i += 400) {
    std::vector<std::string> cmd = bazel;
    for (const char *x : {"query", "--keep_going", "--noshow_progress", "--output=label_kind"}) cmd.push_back(x);
    for (const auto &x : o.all("--query-arg")) cmd.push_back(x);
    std::string set = "set(";
    for (size_t j = i; j < std::min(labels.size(), i + 400); j++) set += (j > i ? " " : "") + std::string("\"") + labels[j] + "\"";
    cmd.push_back(set + ")");
    std::string out, err;
    int rc = run_capture(cmd, root, &out, &err);
    if (rc != 0 && rc != 3) { std::cerr << err; throw Fail("bazel query failed (" + std::to_string(rc) + ")"); }
    for (const auto &line : split(out, '\n')) {   // (\S+) rule (//\S+)$
      size_t r = line.find(" rule //");
      if (r == std::string::npos || line.find(' ') != r) continue;
      std::string label = line.substr(r + 6);
      if (label.find(' ') != std::string::npos) continue;
      kind_of[label] = line.substr(0, r);
    }
  }
  std::vector<std::string> skipped;
  std::string text = render_components(labels, kind_of, have, &skipped);
  for (const auto &l : skipped) std::cerr << "no layout for the kind of " << l << ": add a hand entry\n";
  if (o.flags.count("--check")) {
    std::string cur = exists(outp) ? read_file(outp) : "";
    if (cur != text) { std::cout << "comp_generated.bzl is out of date: run //build/tools:nixtool gen-components\n"; return 1; }
    return 0;
  }
  write_file(outp, text);
  size_t n = 0, pos = 0;
  while ((pos = text.find("\"dir\"", pos)) != std::string::npos) { n++; pos += 5; }
  std::cout << "comp_generated.bzl: " << n << " components\n";
  return 0;
}

// nixtool apply-exports TREE exports.json [OUTDIR]
int apply_exports_main(const Args &a) {
  if (a.size() < 2 || a.size() > 3) throw Fail("usage: nixtool apply-exports TREE exports.json [OUTDIR]");
  const std::string &tree = a[0];
  bool have_out = a.size() > 2;
  dnix::Json ex = dnix::Json::parse(read_file(a[1]));
  const std::string mark = "# nix: source files installed by the Makefile (nix/gen-components.py)\n";
  auto strip_nl_right = [](std::string s) { while (!s.empty() && s.back() == '\n') s.pop_back(); return s; };
  for (const auto &kv : ex.o) {
    const std::string &pkg = kv.first;
    std::string p = pkg.empty() ? tree + "/BUILD.bazel" : tree + "/" + pkg + "/BUILD.bazel";
    std::string t = read_file(p);
    size_t i = t.find(mark);
    if (i != std::string::npos) {   // drop only the block itself: later lines of the file are someone else's
      size_t j = t.find("])\n", i);
      std::string tail = j == std::string::npos ? (t.size() > 2 ? t.substr(2) : "") : t.substr(j + 3);   // t[j + 3:] (t[2:] for j == -1, as Python)
      size_t k = 0;
      while (k < tail.size() && tail[k] == '\n') k++;
      t = strip_nl_right(strip_nl_right(t.substr(0, i)) + "\n" + tail.substr(k)) + "\n";
      std::string r;
      for (size_t x = 0; x < t.size();) {
        if (t.compare(x, 3, "\n\n\n") == 0) { r += "\n\n"; x += 3; }
        else r += t[x++];
      }
      t = r;
    }
    std::set<std::string> have;   // the strings inside exports_files([ ... ]
    for (size_t x = t.find("exports_files(["); x != std::string::npos; x = t.find("exports_files([", x + 1)) {
      size_t e = t.find(']', x + 15);
      if (e == std::string::npos) break;
      std::string body = t.substr(x, e - x);
      for (size_t q = body.find('"'); q != std::string::npos;) {
        size_t q2 = body.find('"', q + 1);
        if (q2 == std::string::npos) break;
        if (q2 > q + 1) have.insert(body.substr(q + 1, q2 - q - 1));
        q = body.find('"', q2 + 1);
      }
    }
    std::vector<std::string> names;
    for (const auto &f : kv.second.a) names.push_back(f.s);
    std::sort(names.begin(), names.end());
    names.erase(std::remove_if(names.begin(), names.end(), [&](const std::string &n) { return have.count(n) > 0; }), names.end());
    if (names.empty()) continue;
    t = strip_nl_right(t) + "\n\n" + mark + "exports_files([\n";
    for (const auto &n : names) t += "    \"" + n + "\",\n";
    t += "])\n";
    std::string dst = p;
    if (have_out) {
      std::string rel = p.substr(tree.size() + (tree.empty() || tree.back() == '/' ? 0 : 1));
      dst = a[2] + "/" + rel;
      mkdir_p(dir_name(dst));
    }
    write_file(dst, t);
  }
  return 0;
}

}  // namespace bt
