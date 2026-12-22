#include "source.h"

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>

#include "apply.h"
#include "plan.h"

namespace dinst {
namespace {

const char *BEGIN = "# BEGIN daemonarchy compat links (installer-managed)", *END = "# END daemonarchy compat links";

bool lexists(const std::string &p) { struct stat st; return lstat(p.c_str(), &st) == 0; }
bool isdir(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }
bool islink(const std::string &p) { struct stat st; return lstat(p.c_str(), &st) == 0 && S_ISLNK(st.st_mode); }
std::string rstrip_slash(std::string s) { while (!s.empty() && s.back() == '/') s.pop_back(); return s; }
std::string dirname_of(const std::string &p) { size_t s = p.rfind('/'); return s == std::string::npos ? "" : p.substr(0, s); }
void mkdirs(const std::string &p) {
  if (p.empty() || isdir(p)) return;
  mkdirs(dirname_of(p));
  if (mkdir(p.c_str(), 0777) != 0 && errno != EEXIST) throw MapError("cannot create " + p + ": " + strerror(errno));
}
std::string read_all(const std::string &p, bool *ok) {
  std::ifstream f(p, std::ios::binary);
  *ok = (bool)f;
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}
void write_atomic(const std::string &path, const std::string &data) {
  mkdirs(dirname_of(path));
  std::string tmp = path + ".new";
  { std::ofstream f(tmp, std::ios::binary | std::ios::trunc); if (!f) throw MapError("cannot write " + tmp); f << data; }
  if (rename(tmp.c_str(), path.c_str()) != 0) throw MapError("cannot rename " + tmp);
}
std::vector<std::string> split(const std::string &s, char c) {
  std::vector<std::string> out;
  size_t a = 0;
  for (;;) {
    size_t b = s.find(c, a);
    out.push_back(s.substr(a, b == std::string::npos ? b : b - a));
    if (b == std::string::npos) break;
    a = b + 1;
  }
  return out;
}

bool safe(const std::string &rel) {
  if (rel.empty() || rel[0] == '/') return false;
  for (auto &p : split(rel, '/')) if (p.empty() || p == "." || p == "..") return false;
  return true;
}

// The set of tracked paths and of every directory above one, relative to the checkout; null when there is no .git.
std::unique_ptr<std::set<std::string>> git_tracked(const std::string &checkout) {
  if (!lexists(checkout + "/.git")) return nullptr;
  std::string out;
  try {
    out = default_exec_output({"git", "-C", checkout, "ls-files", "-z"}, nullptr);
  } catch (const StepError &e) {
    throw MapError("git ls-files failed in " + checkout + ": " + e.what());
  }
  auto set = std::make_unique<std::set<std::string>>();
  for (auto &f0 : split(out, '\0')) {
    std::string f = f0;
    while (!f.empty() && !set->count(f)) { set->insert(f); f = dirname_of(f); }
  }
  return set;
}

std::vector<std::string> read_record(const std::string &root) {
  bool ok;
  std::string t = read_all(rstrip_slash(root) + "/" + LINK_RECORD, &ok);
  std::vector<std::string> out;
  if (!ok) return out;
  try {
    Json j = Json::parse(t);
    if (const Json *l = j.find("links")) for (auto &x : l->a) out.push_back(x.s);
  } catch (const dnix::Error &) {}
  return out;
}

using Links = std::vector<std::pair<std::string, std::string>>;

std::pair<Links, std::vector<std::pair<std::string, std::string>>> plan_links(const std::string &root, const Links &links, const std::set<std::string> *tracked,
                                                                           const std::vector<std::string> &previous) {
  Links make;
  std::vector<std::pair<std::string, std::string>> conflicts;
  std::set<std::string> prev(previous.begin(), previous.end());
  std::string base = rstrip_slash(root), mount = SOURCE_MOUNT;
  for (auto &lt : links) {
    const std::string &link = lt.first;
    std::string path = base + link;
    if (link.rfind(mount + "/", 0) == 0) {
      std::string rel = link.substr(mount.size() + 1);
      if (tracked && tracked->count(rel)) { conflicts.emplace_back(link, "tracked by git"); continue; }
      std::string parent = dirname_of(rel), blocked;
      while (!parent.empty()) {   // a file (tracked or not) where a directory is needed
        std::string full = base + mount + "/" + parent;
        if ((tracked && tracked->count(parent) && !isdir(full)) || (lexists(full) && !isdir(full))) blocked = parent;
        parent = dirname_of(parent);
      }
      if (!blocked.empty()) { conflicts.emplace_back(link, blocked + " is not a directory"); continue; }
    }
    if (lexists(path) && !(islink(path) && prev.count(link))) { conflicts.emplace_back(link, "exists"); continue; }
    make.push_back(lt);
  }
  return {make, conflicts};
}

std::string glob_escape(const std::string &path) {
  std::string out;
  for (char c : path) { if (c == '\\' || c == '*' || c == '?' || c == '[') out += '\\'; out += c; }
  if (!out.empty() && out.back() == ' ') {
    std::string o2;
    for (char c : out) o2 += c == ' ' ? std::string("\\ ") : std::string(1, c);
    return o2;
  }
  return out;
}

void write_exclude(const std::string &checkout, std::vector<std::string> rels) {
  std::string path = checkout + "/.git/info/exclude";
  mkdirs(dirname_of(path));
  bool ok;
  std::string text = read_all(path, &ok);
  std::vector<std::string> keep;
  bool skip = false;
  std::istringstream in(ok ? text : "");
  std::string ln;
  while (std::getline(in, ln)) {
    if (ln == BEGIN) skip = true;
    else if (ln == END) skip = false;
    else if (!skip) keep.push_back(ln);
  }
  if (!rels.empty()) {
    std::sort(rels.begin(), rels.end());
    keep.push_back(BEGIN);
    for (auto &r : rels) keep.push_back("/" + glob_escape(r));
    keep.push_back(END);
  }
  std::string o;
  for (auto &l : keep) o += l + "\n";
  write_atomic(path, o);
}

void remove_previous(const std::string &root, const std::vector<std::string> &previous) {
  std::string base = rstrip_slash(root), mount = SOURCE_MOUNT;
  for (auto &link : previous) {
    std::string path = base + link;
    if (!islink(path)) continue;   // only what this tool made, and only if it still is a link
    unlink(path.c_str());
    std::string parent = dirname_of(path);
    std::string stop = link.rfind(mount + "/", 0) == 0 ? base + mount : base + PORTS_ROOT;
    while (parent.rfind(stop + "/", 0) == 0) {
      if (rmdir(parent.c_str()) != 0) break;   // an empty directory we made for it; one with anything in it stays
      parent = dirname_of(parent);
    }
  }
}

}  // namespace

std::vector<MapRow> parse_map(const std::string &text) {
  std::vector<std::string> lines;
  { std::istringstream in(text); std::string l; while (std::getline(in, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); lines.push_back(l); } }
  if (lines.empty()) throw MapError("empty taxonomy map");
  auto head = split(lines[0], '\t');
  std::string found;
  for (size_t i = 0; i < head.size(); i++) found += (i ? ", " : "") + head[i];
  size_t idx[4];
  const char *need[] = {"current", "new", "kind", "origin"};
  for (int k = 0; k < 4; k++) {
    auto it = std::find(head.begin(), head.end(), need[k]);
    if (it == head.end()) throw MapError(std::string("taxonomy map: expected columns current, new, kind, origin, found ") + found);
    idx[k] = (size_t)(it - head.begin());
  }
  size_t maxi = *std::max_element(idx, idx + 4);
  std::vector<MapRow> rows;
  for (size_t i = 1; i < lines.size(); i++) {
    auto f = split(lines[i], '\t');
    if (f.size() <= maxi) f.resize(maxi + 1);
    rows.push_back({f[idx[0]], f[idx[1]], f[idx[2]], f[idx[3]]});
  }
  return rows;
}

std::pair<Links, std::map<std::string, int>> compat_links(const std::vector<MapRow> &rows) {
  std::map<std::string, std::string> out;
  std::map<std::string, int> skipped;
  auto skip = [&](const std::string &why) { skipped[why]++; };
  for (auto &r : rows) {
    if (r.kind != "port" && r.kind != "src" && r.kind != "base") { skip("kind " + (r.kind.empty() ? std::string("none") : r.kind)); continue; }
    if (r.neu.empty() || r.origin.empty()) { skip("no destination"); continue; }
    if (!safe(r.neu)) { skip("unsafe destination"); continue; }
    std::string old, link;
    if (r.origin.rfind("src:", 0) == 0) { old = r.origin.substr(4); link = std::string(SOURCE_MOUNT) + "/" + old; }
    else if (r.kind == "port") { old = r.origin; link = std::string(PORTS_ROOT) + "/" + old; }
    else { skip("not a path origin"); continue; }
    if (!safe(old)) { skip("unsafe origin"); continue; }
    std::string target = std::string(SOURCE_MOUNT) + "/" + r.neu;
    if (target == link) { skip("already at the old path"); continue; }
    auto it = out.find(link);
    if (it != out.end()) { skip(it->second == target ? "duplicate" : "conflict"); continue; }
    out[link] = target;
  }
  Links kept;
  std::vector<std::string> prefixes;
  for (auto &lt : out) {   // sorted: a parent comes before its children
    bool below = false;
    for (auto &p : prefixes) if (lt.first.rfind(p + "/", 0) == 0) below = true;
    if (below) { skip("below another link"); continue; }
    prefixes.push_back(lt.first);
    kept.push_back(lt);
  }
  return {kept, skipped};
}

LinkReport regenerate(const std::string &root, const std::vector<MapRow> &rows, bool dry_run) {
  auto lk = compat_links(rows);
  std::string checkout = rstrip_slash(root) + SOURCE_MOUNT;
  auto tracked = git_tracked(checkout);
  auto prev = read_record(root);
  auto first = plan_links(root, lk.first, tracked.get(), prev);
  LinkReport rep;
  rep.skipped = lk.second;
  rep.exclude = tracked != nullptr;
  for (auto &m : first.first) rep.made.push_back(m.first);
  rep.conflicts = first.second;
  if (dry_run) return rep;
  remove_previous(root, prev);
  auto second = plan_links(root, lk.first, tracked.get(), {});   // again, now that the old links are gone
  rep.made.clear();
  for (auto &m : second.first) rep.made.push_back(m.first);
  rep.conflicts = second.second;
  for (auto &lt : second.first) {
    std::string path = rstrip_slash(root) + lt.first;
    mkdirs(dirname_of(path));
    if (symlink(lt.second.c_str(), path.c_str()) != 0) throw MapError("cannot link " + path + ": " + strerror(errno));
  }
  if (tracked) {
    std::vector<std::string> rels;
    std::string mount = std::string(SOURCE_MOUNT) + "/";
    for (auto &lt : second.first) if (lt.first.rfind(mount, 0) == 0) rels.push_back(lt.first.substr(mount.size()));
    write_exclude(checkout, rels);
  }
  Json rec = jobj();
  rec.set("format", jstr("daemonarchy-compat-links/1"));
  rec.set("links", jarr(rep.made));
  Json cs; cs.type = Json::Array;
  for (auto &c : rep.conflicts) { Json x = jobj(); x.set("link", jstr(c.first)); x.set("why", jstr(c.second)); cs.a.push_back(x); }
  rec.set("conflicts", cs);
  write_atomic(rstrip_slash(root) + "/" + LINK_RECORD, rec.pretty() + "\n");
  return rep;
}

}  // namespace dinst
