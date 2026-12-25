// nixtool stage and nixtool port: see nixtool.h. The semantics are those of build/nix/stage.py and build/nix/ports/nixport.py, which
// this replaces; the outputs are byte for byte the same.
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <map>
#include <regex>
#include <set>

#include "build/tools/elf.h"
#include "build/tools/gz.h"
#include "build/tools/nixtool.h"
#include "build/tools/tar.h"
#include "build/tools/util.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/json.h"

namespace fs = std::filesystem;

namespace bt {

namespace {

// Path(dest).parts joined: empty and "." components drop, ".." is refused
std::string validate_rel_dest(const std::string &dest) {
  if (dest.empty() || dest[0] == '/') throw Fail("destination must be relative, got '" + dest + "'");
  std::vector<std::string> parts;
  for (const auto &c : split(dest, '/')) {
    if (c.empty() || c == ".") continue;
    if (c == "..") throw Fail("unsafe destination path '" + dest + "'");
    parts.push_back(c);
  }
  return join_lines(parts, "/");
}

std::string store_mode(const std::string &real_mode_octal) {
  long mode = parse_octal(real_mode_octal);
  return octal((mode & 0111) ? 0555 : 0444, 4);
}

const char *kForbidden[] = {"bazel-out", "execroot", "/tmp/", "/var/tmp/"};

void check_runpaths(const std::string &dest, const std::vector<std::string> &rps) {
  for (const auto &rp : rps)
    for (const char *m : kForbidden)
      if (rp.find(m) != std::string::npos) throw Fail(dest + ": forbidden build-tree RUNPATH/RPATH '" + rp + "'");
}

void copy_file(const std::string &src, const std::string &dst) {
  write_file(dst, read_file(src));
}

struct State {
  std::map<std::string, char> seen;
  std::vector<std::string> rows;
  std::set<std::string> needs, provides;
};

void note_elf(State &st, const std::string &dest, const std::string &out_file) {
  std::string data = read_file(out_file);
  Dyn64 d = parse_elf64_dynamic(data);
  check_runpaths(dest, d.runpaths);
  st.needs.insert(d.needed.begin(), d.needed.end());
  st.provides.insert(d.sonames.begin(), d.sonames.end());
  std::string name = base_name(out_file);
  if (name.find(".so.") != std::string::npos && d.sonames.empty()) {
    if (data.size() >= 4 && memcmp(data.data(), "\x7f" "ELF", 4) == 0) st.provides.insert(name);
  }
}

void stage_from_spec(const std::string &spec_path, const std::string &tree, State &st) {
  for (const auto &raw : splitlines(read_file(spec_path))) {
    if (strip(raw).empty()) continue;
    auto f = split(raw, '\t');
    if (f.size() != 4) throw Fail("bad stage spec row '" + raw + "'");
    const std::string &kind = f[0], &src = f[1];
    std::string dest = validate_rel_dest(f[2]);
    const std::string &real_mode = f[3];
    if (st.seen.count(dest)) throw Fail("duplicate destination '" + dest + "'");
    st.seen[dest] = 'f';
    std::string sm = store_mode(real_mode);
    std::string out_file = join(tree, dest);
    mkdir_p(dir_name(out_file));
    if (kind == "gz") write_file(out_file, gzip_deterministic(read_file(src)));
    else if (kind == "cp") copy_file(src, out_file);
    else throw Fail("unknown stage kind '" + kind + "'");
    chmod(out_file.c_str(), (mode_t)parse_octal(sm));
    note_elf(st, dest, out_file);
    st.rows.push_back("f " + sm + " " + octal((unsigned)parse_octal(real_mode), 4) + " " + dest);
  }
}

void stage_from_root(const std::string &root, const std::string &tree, State &st) {
  std::vector<std::string> items;   // relative paths
  std::vector<WalkDir> walked;
  walk(root, &walked);
  for (const auto &w : walked) {
    auto rel = [&](const std::string &n) { return w.rel == "." ? n : w.rel + "/" + n; };
    for (const auto &n : w.files) items.push_back(rel(n));
    for (size_t i = 0; i < w.dirs.size(); i++)
      if (w.dir_is_link[i]) items.push_back(rel(w.dirs[i]));
  }
  std::sort(items.begin(), items.end());
  for (const auto &relp : items) {
    std::string dest = validate_rel_dest(relp);
    if (st.seen.count(dest)) throw Fail("duplicate destination '" + dest + "'");
    std::string src = root + "/" + relp;
    std::string out_path = join(tree, dest);
    mkdir_p(dir_name(out_path));
    if (is_symlink(src) && starts_with(readlink_str(src), "/")) {
      // a sandboxed action sees each file of a tree artifact as an absolute symlink to the same path in the output tree
      std::string real = realpath_str(src);
      if (is_file(real) && ends_with(real, "/" + dest)) src = real;
    }
    if (is_symlink(src)) {
      st.seen[dest] = 's';
      st.rows.push_back("s " + dest + " " + readlink_str(src));
      continue;
    }
    struct stat sb;
    if (lstat(src.c_str(), &sb) != 0) throw Fail(src + ": " + strerror(errno));
    std::string real_mode = octal((unsigned)(sb.st_mode & 07777), 4);
    std::string sm = store_mode(real_mode);
    copy_file(src, out_path);
    chmod(out_path.c_str(), (mode_t)parse_octal(sm));
    st.seen[dest] = 'f';
    note_elf(st, dest, out_path);
    st.rows.push_back("f " + sm + " " + real_mode + " " + dest);
  }
}

std::set<std::string> word_set(const std::string &text) {
  std::set<std::string> out;
  for (const auto &l : splitlines(text)) {
    std::string s = strip(l);
    if (!s.empty()) out.insert(s);
  }
  return out;
}

dnix::Json str_array(const std::set<std::string> &v) {
  dnix::Json a;
  a.type = dnix::Json::Array;
  for (const auto &s : v) {
    dnix::Json j;
    j.type = dnix::Json::String;
    j.s = s;
    a.a.push_back(j);
  }
  return a;
}
dnix::Json jstr(const std::string &s) {
  dnix::Json j;
  j.type = dnix::Json::String;
  j.s = s;
  return j;
}

void write_tar(const std::string &tree, const std::string &tar_path) {
  std::vector<WalkDir> walked;
  walk(tree, &walked);
  std::vector<std::string> entries;
  for (const auto &w : walked) {
    auto rel = [&](const std::string &n) { return w.rel == "." ? n : w.rel + "/" + n; };
    for (const auto &n : w.files) entries.push_back(rel(n));
    for (size_t i = 0; i < w.dirs.size(); i++)
      if (w.dir_is_link[i]) entries.push_back(rel(w.dirs[i]));
  }
  std::sort(entries.begin(), entries.end());
  TarWriter tw(tar_path);
  for (const auto &rel : entries) {
    std::string p = tree + "/" + rel;
    struct stat st;
    if (lstat(p.c_str(), &st) != 0) throw Fail(p + ": " + strerror(errno));
    if (S_ISLNK(st.st_mode)) tw.add_symlink(rel, readlink_str(p));
    else tw.add_file(rel, (unsigned)(st.st_mode & 07777), read_file(p));
  }
  tw.close();
}

}  // namespace

int stage_main(const Args &argv) {
  Opts o = parse_opts(argv,
                      {"--pname", "--version", "--origin", "--owner", "--stratum", "--spec", "--root", "--links", "--symlinks", "--modes", "--rdeps",
                       "--compiled-deps", "--aliases", "--license-perms", "--kbi-requires", "--kbi-provides", "--out-tree", "--out-tar",
                       "--out-manifest", "--out-needs", "--out-provides", "--out-rdeps", "--out-meta"},
                      {});
  for (const char *req : {"--pname", "--version", "--origin", "--owner", "--out-tree", "--out-tar", "--out-manifest", "--out-needs", "--out-provides",
                          "--out-rdeps", "--out-meta"})
    if (!o.has(req)) throw Fail(std::string("the following arguments are required: ") + req);
  std::string tree = o.get("--out-tree");
  std::error_code ec;
  fs::remove_all(tree, ec);
  mkdir_p(tree);

  State st;
  if (!o.get("--spec").empty()) stage_from_spec(o.get("--spec"), tree, st);
  if (!o.get("--root").empty()) stage_from_root(o.get("--root"), tree, st);

  auto nonblank = [](const std::string &text) {
    std::vector<std::string> out;
    for (const auto &l : splitlines(text)) if (!strip(l).empty()) out.push_back(l);
    return out;
  };
  for (const auto &pair : nonblank(o.get("--links"))) {
    size_t c = pair.find(':');
    if (c == std::string::npos) throw Fail("not enough values to unpack: '" + pair + "'");
    std::string dst = validate_rel_dest(pair.substr(0, c)), tgt = validate_rel_dest(pair.substr(c + 1));
    if (!st.seen.count(tgt)) throw Fail("hard link '" + dst + "' target '" + tgt + "' is not installed");
    if (st.seen.count(dst)) throw Fail("hard link destination '" + dst + "' already exists");
    st.seen[dst] = 'h';
    st.rows.push_back("h " + dst + " " + tgt);
  }
  for (const auto &pair : nonblank(o.get("--symlinks"))) {
    size_t c = pair.find(':');
    if (c == std::string::npos) throw Fail("not enough values to unpack: '" + pair + "'");
    std::string dst = validate_rel_dest(pair.substr(0, c)), tgt = pair.substr(c + 1);
    if (st.seen.count(dst)) {
      std::string pre = "s " + dst + " ";
      st.rows.erase(std::remove_if(st.rows.begin(), st.rows.end(), [&](const std::string &r) { return starts_with(r, pre); }), st.rows.end());
    }
    st.seen[dst] = 's';
    st.rows.push_back("s " + dst + " " + tgt);
  }
  static const std::regex mode_re("[0-7]{3,4}"), name_re("[A-Za-z0-9_][A-Za-z0-9_.-]*");
  for (const auto &entry : nonblank(o.get("--modes"))) {
    auto parts = split(entry, ':');
    if (parts.size() != 2 && parts.size() != 4) throw Fail("invalid mode entry '" + entry + "'; expected 'dest:mode[:owner:group]'");
    std::string dst = validate_rel_dest(parts[0]);
    auto it = st.seen.find(dst);
    if (it == st.seen.end() || it->second != 'f') throw Fail("mode entry '" + entry + "': '" + dst + "' is not an installed file");
    if (!parts[1].empty()) {
      if (!std::regex_match(parts[1], mode_re)) throw Fail("mode entry '" + entry + "': bad mode");
      for (auto &r : st.rows) {
        // f = r.split(" ", 3); f[0] == "f" and f[3] == dst
        size_t p1 = r.find(' '), p2 = p1 == std::string::npos ? p1 : r.find(' ', p1 + 1), p3 = p2 == std::string::npos ? p2 : r.find(' ', p2 + 1);
        if (p3 != std::string::npos && r.compare(0, p1, "f") == 0 && r.substr(p3 + 1) == dst)
          r = "f " + store_mode(parts[1]) + " " + octal((unsigned)parse_octal(parts[1]), 4) + " " + dst;
      }
    }
    if (parts.size() == 4) {
      if (!std::regex_match(parts[2], name_re) || !std::regex_match(parts[3], name_re)) throw Fail("mode entry '" + entry + "': bad owner or group");
      st.rows.push_back("o " + parts[2] + " " + parts[3] + " " + dst);
    }
  }

  auto read_kbi = [](const std::vector<std::string> &items) {
    std::set<std::string> out;
    for (const auto &entry : items) {
      size_t eq = entry.find('=');
      if (eq == std::string::npos) throw Fail("not enough values to unpack: '" + entry + "'");
      std::string digest_file = entry.substr(eq + 1);
      std::string digest = strip(read_file(digest_file));
      if (digest.empty()) throw Fail("empty KBI digest in " + digest_file);
      out.insert(entry.substr(0, eq) + ":" + digest);
    }
    return out;
  };
  auto kbi_req = read_kbi(o.all("--kbi-requires")), kbi_prov = read_kbi(o.all("--kbi-provides"));
  auto rdeps = word_set(o.get("--rdeps")), aliases = word_set(o.get("--aliases")), license_perms = word_set(o.get("--license-perms"));
  auto compiled_deps = word_set(o.get("--compiled-deps"));
  for (const auto &entry : compiled_deps) {
    size_t c = entry.find(':');
    if (c == std::string::npos || entry.substr(c + 1).find('@') == std::string::npos)
      throw Fail("invalid compiled_dep '" + entry + "'; expected '<ecosystem>:<name>@<version>[:<license>[:<sha256>]]'");
  }

  write_tar(tree, o.get("--out-tar"));
  write_file(o.get("--out-manifest"), st.rows.empty() ? "" : join_lines(st.rows, "\n") + "\n");
  write_file(o.get("--out-needs"), sorted_join(st.needs));
  write_file(o.get("--out-provides"), sorted_join(st.provides));
  write_file(o.get("--out-rdeps"), sorted_join(rdeps));

  dnix::Json meta;
  meta.type = dnix::Json::Object;
  meta.set("pname", jstr(o.get("--pname")));
  meta.set("version", jstr(o.get("--version")));
  meta.set("origin", jstr(o.get("--origin")));
  meta.set("owner", jstr(o.get("--owner")));
  meta.set("stratum", jstr(o.get("--stratum", "system")));
  meta.set("aliases", str_array(aliases));
  meta.set("license_perms", str_array(license_perms));
  meta.set("rdeps", str_array(rdeps));
  meta.set("compiled_deps", str_array(compiled_deps));
  meta.set("needs", str_array(st.needs));
  meta.set("provides", str_array(st.provides));
  meta.set("kbi_requires", str_array(kbi_req));
  meta.set("kbi_provides", str_array(kbi_prov));
  write_file(o.get("--out-meta"), meta.pretty(2, true) + "\n");
  return 0;
}

// nixtool port ROOT PLIST TAR INSTALL.LIST NEEDS PROVIDES PLIST-COPY
int port_main(const Args &a) {
  if (a.size() != 7) throw Fail("usage: nixtool port ROOT PLIST TAR INSTALL.LIST NEEDS PROVIDES PLIST-COPY");
  const std::string &root = a[0], &plist = a[1], &tar_out = a[2], &lst = a[3], &needs_out = a[4], &prov_out = a[5], &plist_out = a[6];
  const std::string prefix = "usr/local";
  write_file(plist_out, read_file(plist));
  std::string rr = realpath_str(root);
  auto resolve = [&](std::string p) {
    while (is_symlink(p)) {
      std::string t = readlink_str(p);
      if (starts_with(t, rr + "/") || t.find("/bazel-out/") != std::string::npos) p = t;
      else break;
    }
    return p;
  };
  std::set<std::string> needs, prov;
  std::vector<std::string> rows;
  struct F { std::string dest; unsigned mode; std::string data; };
  std::vector<F> files;
  for (const auto &l : splitlines(read_file(plist))) {
    if (strip(l).empty()) continue;
    std::string dest = prefix + "/" + l;
    std::string src = resolve(join(root, dest));
    if (is_symlink(src)) { rows.push_back("s " + dest + " " + readlink_str(src)); continue; }
    if (!is_file(src)) throw Fail("nixport: " + dest + " is in the plist but not in the package tree");
    std::string data = read_file(src);
    unsigned mode = 0444;
    DynPort d;
    if (parse_elf_port(data, &d)) {
      mode = 0555;
      needs.insert(d.needed.begin(), d.needed.end());
      if (d.has_soname && !d.soname.empty()) prov.insert(d.soname);
    } else if (data.size() >= 2 && data[0] == '#' && data[1] == '!') {
      mode = 0555;
    }
    rows.push_back("f 0" + octal(mode, 0) + " 0" + octal(mode, 0) + " " + dest);
    files.push_back({dest, mode, std::move(data)});
  }
  std::string text;
  for (const auto &r : rows) text += r + "\n";
  write_file(lst, text);
  write_file(needs_out, sorted_join(needs));
  write_file(prov_out, sorted_join(prov));
  std::sort(files.begin(), files.end(), [](const F &x, const F &y) { return x.dest < y.dest; });
  TarWriter tw(tar_out);
  for (const auto &f : files) tw.add_file(f.dest, f.mode, f.data);
  tw.close();
  return 0;
}

}  // namespace bt
