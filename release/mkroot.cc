#include "release/mkroot.h"

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace mkroot {

namespace {

[[noreturn]] void fail(const std::string &m) { throw std::runtime_error(m); }

// Names of pkgs/core/etc/master.passwd and group (the base system's accounts).
const std::map<std::string, unsigned> kIds = {
    {"root", 0},   {"wheel", 0},    {"daemon", 1},  {"operator", 2}, {"bin", 3},    {"tty", 4},     {"kmem", 5},    {"sys", 3},
    {"mail", 6},   {"games", 7},    {"news", 8},    {"man", 9},      {"ftp", 14},   {"staff", 20},  {"sshd", 22},  {"smmsp", 25},
    {"mailnull", 26}, {"guest", 31}, {"bind", 53}, {"unbound", 59},  {"proxy", 62}, {"authpf", 63}, {"_pflogd", 64}, {"_dhcp", 65},
    {"uucp", 66},  {"dialer", 68},  {"network", 69}, {"pop", 68},    {"audit", 77}, {"auditdistd", 78}, {"www", 80}, {"ntpd", 123},
    {"hast", 845}, {"nogroup", 65533}, {"nobody", 65534},
};

// users and groups that differ in number: "operator" is user 2 and group 5, "bin" is user 3 and group 7, "kmem" is user 5 and group 2, "sys" group 3.
unsigned user_id(const std::string &n) {
  if (n == "kmem") return 5;
  if (n == "operator") return 2;
  return id_of(n);
}
unsigned group_id(const std::string &n) {
  if (n == "kmem") return 2;
  if (n == "operator") return 5;
  if (n == "bin") return 7;
  if (n == "sys") return 3;
  if (n == "mail") return 6;
  if (n == "pop") return 68;
  return id_of(n);
}

std::string clean(const std::string &p) {
  if (p.empty() || p[0] == '/') fail("not a relative path: '" + p + "'");
  std::string out;
  std::istringstream in(p);
  std::string part;
  while (std::getline(in, part, '/')) {
    if (part.empty() || part == ".") continue;
    if (part == "..") fail("path with '..': " + p);
    out += (out.empty() ? "" : "/") + part;
  }
  if (out.empty()) fail("empty path");
  return out;
}

std::vector<std::string> words(const std::string &line) {
  std::vector<std::string> w;
  std::istringstream in(line);
  std::string x;
  while (in >> x) w.push_back(x);
  return w;
}

unsigned octal(const std::string &s) {
  char *end = nullptr;
  unsigned long v = std::strtoul(s.c_str(), &end, 8);
  if (s.empty() || *end || v > 07777) fail("bad mode '" + s + "'");
  return (unsigned)v;
}


// mtree(5) writes the characters its syntax uses, and anything unprintable, as a backslash and three octal digits (vis(3) VIS_OCTAL)
std::string vis(const std::string &s) {
  std::string out;
  for (unsigned char c : s) {
    if (c <= 32 || c >= 127 || c == '\\' || c == '#' || c == '=' || c == '*' || c == '?' || c == '[' || c == ']' || c == '"' || c == '\'') {
      char b[8];
      std::snprintf(b, sizeof b, "\\%03o", c);
      out += b;
    } else {
      out += (char)c;
    }
  }
  return out;
}

std::string abs_path(const std::string &p) { return fs::absolute(p).lexically_normal().string(); }

std::string mode4(unsigned m) {
  char b[8];
  std::snprintf(b, sizeof b, "%04o", m);
  return b;
}

}  // namespace

unsigned id_of(const std::string &name) {
  auto i = kIds.find(name);
  if (i == kIds.end()) fail("unknown user or group '" + name + "'");
  return i->second;
}

void Root::add_file(const std::string &dest, const std::string &source, unsigned mode) {
  Node n;
  n.kind = Node::File;
  n.mode = mode;
  n.source = abs_path(source);
  nodes_[clean(dest)] = n;
}

void Root::add_link(const std::string &dest, const std::string &target) {
  Node n;
  n.kind = Node::Link;
  n.mode = 0755;
  n.target = target;
  nodes_[clean(dest)] = n;
}

void Root::add_dir(const std::string &dest, unsigned mode) {
  Node n;
  n.kind = Node::Dir;
  n.mode = mode;
  nodes_[clean(dest)] = n;
}

void Root::add_tree(const std::string &dest, const std::string &dir) {
  std::string base = dest.empty() || dest == "." ? "" : clean(dest);
  if (!fs::is_directory(dir)) fail("not a directory: " + dir);
  // our own walk, so that a path below the tree is dir/rel however the input is linked (a sandbox presents its inputs as links, and
  // symbolic links are followed: the trees here, the loader files and the set's chunks, hold none of their own)
  std::vector<std::pair<std::string, std::string>> todo{{base, dir}};  // destination, source directory
  while (!todo.empty()) {
    auto cur = todo.back();
    todo.pop_back();
    std::vector<std::string> names;
    for (auto &e : fs::directory_iterator(cur.second)) names.push_back(e.path().filename().string());
    std::sort(names.begin(), names.end());
    for (auto &nm : names) {
      std::string src = cur.second + "/" + nm, d = cur.first.empty() ? nm : cur.first + "/" + nm;
      struct stat st;
      if (::stat(src.c_str(), &st) != 0) fail("cannot read " + src);
      if (S_ISDIR(st.st_mode)) {
        add_dir(d, 0755);
        todo.push_back({d, src});
      } else if (S_ISREG(st.st_mode)) {
        add_file(d, src, (st.st_mode & S_IXUSR) ? 0755 : 0644);
      } else {
        fail("not a regular file or directory: " + src);
      }
    }
  }
}

void Root::add_store(const std::string &store) {
  std::vector<fs::path> pkgs;
  for (auto &e : fs::directory_iterator(store))
    if (fs::is_directory(e.path())) pkgs.push_back(e.path());
  std::sort(pkgs.begin(), pkgs.end());
  for (auto &pkg : pkgs) {
    std::ifstream in(pkg / "nix-support" / "install-manifest");
    if (!in) fail("no nix-support/install-manifest in " + pkg.string());
    std::string line;
    int ln = 0;
    while (std::getline(in, line)) {
      ++ln;
      auto w = words(line);
      if (w.empty()) continue;
      std::string where = pkg.string() + " line " + std::to_string(ln) + ": ";
      try {
        if (w[0] == "f" && w.size() == 4) {
          std::string src = (pkg / w[3]).string();
          struct stat st;
          if (::stat(src.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) fail("not a regular file: " + src);   // stat: a sandbox links its inputs
          add_file(w[3], src, octal(w[2]));
        } else if (w[0] == "o" && w.size() == 4) {
          owners_[clean(w[3])] = {w[1], w[2]};
        } else if (w[0] == "h" && w.size() == 3) {
          hard_[clean(w[1])] = clean(w[2]);
        } else if (w[0] == "s" && w.size() == 3) {
          add_link(w[1], w[2]);
        } else if (w[0] == "d" && w.size() == 3) {
          add_dir(w[2], octal(w[1]));
        } else {
          fail("cannot read '" + line + "'");
        }
      } catch (const std::exception &e) {
        fail(where + e.what());
      }
    }
  }
}

void Root::stage(const std::string &dir) {
  spec();   // resolves hard links, owners and parents
  for (auto &n : nodes_) {
    fs::path p = fs::path(dir) / n.first;
    switch (n.second.kind) {
      case Node::Dir: fs::create_directories(p); break;
      case Node::Link: fs::create_directories(p.parent_path()); fs::create_symlink(n.second.target, p); break;
      case Node::File: {
        fs::create_directories(p.parent_path());
        std::error_code ec;
        // a hard link when the input is on the same file system (no copy), else a copy; the mode and owner come from the specification
        if (::link(fs::canonical(n.second.source).c_str(), p.c_str()) != 0) fs::copy_file(n.second.source, p, fs::copy_options::overwrite_existing);
        break;
      }
    }
  }
}

std::string Root::spec() {
  // hard links become copies of the contents (makefs makes each its own file)
  for (auto &h : hard_) {
    std::string t = h.second;
    for (int i = 0; i < 16; ++i) {   // a hard link to a hard link or to a symbolic link: follow to the file
      if (hard_.count(t) && !nodes_.count(t)) t = hard_[t];
      else if (nodes_.count(t) && nodes_[t].kind == Node::Link) t = nodes_[t].target;
      else break;
    }
    auto it = nodes_.find(t);
    if (it == nodes_.end() || it->second.kind != Node::File) fail("hard link " + h.first + " -> " + h.second + ": the target is not a file of the set");
    Node n = it->second;
    nodes_[h.first] = n;
  }
  for (auto &o : owners_) {
    auto it = nodes_.find(o.first);
    if (it == nodes_.end()) fail("owner row for a file no package installs: " + o.first);
    it->second.uid = user_id(o.second.first);
    it->second.gid = group_id(o.second.second);
  }
  // parents
  std::set<std::string> need;
  for (auto &n : nodes_) {
    std::string p = n.first;
    for (size_t s; (s = p.rfind('/')) != std::string::npos;) {
      p = p.substr(0, s);
      need.insert(p);
    }
  }
  for (auto &p : need) {
    auto it = nodes_.find(p);
    if (it == nodes_.end()) add_dir(p, 0755);
    else if (it->second.kind != Node::Dir) fail("a file or link is also a directory: " + p);
  }
  std::string out = "#mtree\n/set type=file uid=0 gid=0 mode=0644\n. type=dir mode=0755\n";
  for (auto &n : nodes_) {
    const Node &v = n.second;
    out += "./" + vis(n.first);
    if (v.kind == Node::Dir) out += " type=dir";
    else if (v.kind == Node::Link) out += " type=link link=" + vis(v.target);
    else out += " type=file";
    out += " uid=" + std::to_string(v.uid) + " gid=" + std::to_string(v.gid) + " mode=" + mode4(v.mode);
    out += "\n";
  }
  return out;
}

}  // namespace mkroot
