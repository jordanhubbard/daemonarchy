#include "generation.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace dnix {
namespace {

std::string errno_text() { return std::strerror(errno); }

std::string read_text(const std::string &p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) throw Error(p + ": cannot read");
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

std::vector<std::string> lines(const std::string &t) {
  std::vector<std::string> out;
  std::stringstream ss(t);
  for (std::string l; std::getline(ss, l);) {
    while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
    if (!l.empty()) out.push_back(l);
  }
  return out;
}

void write_file(const std::string &path, const std::string &data, mode_t mode) {
  std::string tmp = path + ".new-" + std::to_string(getpid());
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    f << data;
    if (!f) throw Error(tmp + ": cannot write");
  }
  chmod(tmp.c_str(), mode);
  if (rename(tmp.c_str(), path.c_str()) != 0) throw Error(path + ": " + errno_text());
}

std::string gen_name(const std::vector<GenSet> &sets, const std::string &profile) {
  std::vector<std::string> d;
  for (auto &s : sets) d.push_back(s.digest);
  std::sort(d.begin(), d.end());
  std::string key;
  for (auto &x : d) key += (key.empty() ? "" : ",") + x;
  key += ":" + profile;
  auto h = sha256(key.data(), key.size());
  return nix32(h.data(), 20) + "-daemonarchy-system-" + profile;
}

std::string base_of(const std::string &path) { return path.substr(path.find_last_of('/') + 1); }

void make_tree_readonly(const std::string &dir) {
  for (auto it = fs::recursive_directory_iterator(dir); it != fs::recursive_directory_iterator(); ++it)
    if (it->is_directory() && !it->is_symlink()) chmod(it->path().c_str(), 0555);
  chmod(dir.c_str(), 0555);
}

std::string profiles_dir(const std::string &root) { return root + "/" + kProfiles; }
std::string store_dir(const std::string &root) { return root + "/" + kStore; }

bool has_boot_files(const std::string &store, const std::vector<std::string> &bases) {
  for (auto &b : bases)
    for (auto &e : package_entries(store, b))
      if (e.dest == "boot" || e.dest.rfind("boot/", 0) == 0) return true;
  return false;
}

// Undo make_generation for a generation that never became current (its activation failed).
void drop_generation(const std::string &root, int number, const std::vector<int> &before) {
  if (std::find(before.begin(), before.end(), number) != before.end()) return;      // it existed already: keep it
  std::string link = profiles_dir(root) + "/system-" + std::to_string(number) + "-link";
  std::error_code ec;
  std::string target = fs::read_symlink(link, ec).string();
  unlink(link.c_str());
  for (int n : generation_numbers(root)) {                                          // another generation may share the directory
    if (fs::read_symlink(profiles_dir(root) + "/system-" + std::to_string(n) + "-link", ec).string() == target) return;
  }
  if (!target.empty()) force_remove(store_dir(root) + "/" + base_of(target));
}

// one word for a record line: no white space
std::string token(std::string s) {
  for (auto &c : s) if (isspace((unsigned char)c)) c = '_';
  return s;
}

std::vector<GenSet> without(std::vector<GenSet> sets, const std::string &digest) {
  sets.erase(std::remove_if(sets.begin(), sets.end(), [&](const GenSet &s) { return s.digest == digest; }), sets.end());
  return sets;
}

// Move the file system from the files of generation ``from`` (may be empty) to those of ``to``, and make ``to`` current.
void activate(PackageOptions &o, const Generation *from, const Generation &to) {
  std::string store = store_dir(o.root);
  for (auto &b : to.paths()) {
    struct stat st;
    if (stat((store + "/" + b).c_str(), &st) != 0) throw Error("store path missing: " + b + " (unpack its set again)");
  }
  std::set<std::string> have, want;
  if (from) for (auto &b : from->paths()) have.insert(b);
  for (auto &b : to.paths()) want.insert(b);

  // what the target generation installs, to know which files of the leaving packages must go
  std::set<std::string> keep_dests;
  for (auto &b : want) for (auto &e : package_entries(store, b)) if (e.kind != 'd' && e.kind != 'o') keep_dests.insert(e.dest);

  Records cur = read_records(o.root);
  std::map<std::string, std::string> owners;
  std::vector<Record> kept_files;
  for (auto &r : cur.files) {
    if (want.count(r.base) && have.count(r.base)) {
      owners[r.dest] = r.base;
      kept_files.push_back(r);
    }
  }
  std::vector<std::string> arriving;
  for (auto &b : want) if (!have.count(b)) arriving.push_back(b);
  if (!o.allow_boot && has_boot_files(store, arriving))
    throw Error("a package installs below boot/, which changes the boot chain; this client does not manage boot entries (use the installer, or --allow-boot)");

  // leaving packages: remove what they installed and the target does not
  std::vector<std::string> removed;
  for (auto &b : have) {
    if (want.count(b)) continue;
    for (auto &e : package_entries(store, b)) {
      if (e.kind == 'd' || e.kind == 'o' || keep_dests.count(e.dest)) continue;
      std::string p = o.root + "/" + e.dest;
      struct stat st;
      if (lstat(p.c_str(), &st) == 0 && !S_ISDIR(st.st_mode) && unlink(p.c_str()) != 0) throw Error(p + ": " + errno_text());
      removed.push_back(e.dest);
    }
  }
  Placed placed;
  std::vector<Record> fresh;
  try {
    fresh = lay_out(store, arriving, o.root, false, &owners, &placed);
  } catch (...) {
    for (auto &r : placed.files) unlink((o.root + "/" + r.dest).c_str());
    for (auto &l : placed.links) unlink((o.root + "/" + l).c_str());
    throw;
  }
  std::vector<Record> all = kept_files;
  all.insert(all.end(), fresh.begin(), fresh.end());
  std::vector<std::string> digests;
  for (auto &s : to.sets) digests.push_back(s.digest);
  std::string first = to.sets.empty() ? std::string() : to.sets[0].digest;
  std::vector<std::string> more(digests.begin() + (digests.empty() ? 0 : 1), digests.end());
  write_records(o.root, first, to.paths(), all, more);
  set_current(o.root, to.number);
  if (o.log) o.log("generation " + std::to_string(to.number) + " is current: " + std::to_string(arriving.size()) + " packages arrived, " +
                   std::to_string(removed.size()) + " files left");
}

Generation current_or_empty(PackageOptions &o, bool *present) {
  int n = current_generation(o.root);
  *present = n != 0;
  if (n) return read_generation(o.root, n);
  Generation g;
  g.profile = o.profile;
  return g;
}

}  // namespace

std::vector<std::string> Generation::paths() const {
  std::set<std::string> s;
  for (auto &gs : sets) s.insert(gs.bases.begin(), gs.bases.end());
  return std::vector<std::string>(s.begin(), s.end());
}

std::vector<int> generation_numbers(const std::string &root) {
  std::vector<int> out;
  std::error_code ec;
  for (fs::directory_iterator it(profiles_dir(root), ec), end; !ec && it != end; it.increment(ec)) {
    std::string n = it->path().filename().string();
    if (n.size() > 12 && n.rfind("system-", 0) == 0 && n.compare(n.size() - 5, 5, "-link") == 0) {
      std::string d = n.substr(7, n.size() - 12);
      if (!d.empty() && d.find_first_not_of("0123456789") == std::string::npos) out.push_back(std::stoi(d));
    }
  }
  std::sort(out.begin(), out.end());
  return out;
}

int current_generation(const std::string &root) {
  std::error_code ec;
  fs::path l = fs::read_symlink(profiles_dir(root) + "/system", ec);
  if (ec) return 0;
  std::string n = l.string();
  if (n.size() > 12 && n.rfind("system-", 0) == 0 && n.compare(n.size() - 5, 5, "-link") == 0) {
    std::string d = n.substr(7, n.size() - 12);
    if (!d.empty() && d.find_first_not_of("0123456789") == std::string::npos) return std::stoi(d);
  }
  return 0;
}

Generation read_generation(const std::string &root, int number) {
  Generation g;
  g.number = number;
  std::error_code ec;
  fs::path l = fs::read_symlink(profiles_dir(root) + "/system-" + std::to_string(number) + "-link", ec);
  if (ec) throw Error("no generation " + std::to_string(number));
  g.target = l.string();
  std::string dir = root + "/" + kStore + "/" + base_of(g.target) + "/nix-support";
  g.profile = lines(read_text(dir + "/profile")).at(0);
  std::vector<std::string> all;
  for (auto &p : lines(read_text(dir + "/paths"))) all.push_back(base_of(p));
  std::ifstream sf(dir + "/sets");
  if (sf) {
    std::stringstream ss;
    ss << sf.rdbuf();
    for (auto &line : lines(ss.str())) {
      std::stringstream ls(line);
      GenSet s;
      ls >> s.digest;
      for (std::string b; ls >> b;) s.bases.push_back(b);
      g.sets.push_back(s);
    }
    std::ifstream nf(dir + "/set-names");
    if (nf) {
      std::stringstream ns;
      ns << nf.rdbuf();
      for (auto &line : lines(ns.str())) {
        std::stringstream ls(line);
        std::string d, n, v;
        ls >> d >> n >> v;
        for (auto &s : g.sets)
          if (s.digest == d) { s.name = n; s.version = v == "-" ? "" : v; }
      }
    }
  } else {
    GenSet s;
    s.digest = lines(read_text(dir + "/set-digest")).at(0);
    s.bases = all;
    g.sets.push_back(s);
  }
  return g;
}

int make_generation(const std::string &root, const std::string &profile, const std::vector<GenSet> &sets) {
  if (sets.empty()) throw Error("a generation needs at least one set");
  std::string name = gen_name(sets, profile), store = store_dir(root), prof = profiles_dir(root);
  std::string gdir = store + "/" + name;
  struct stat st;
  if (stat(gdir.c_str(), &st) != 0) {
    std::string tmp = store + "/.dist-" + std::to_string(getpid()) + "-" + name;
    std::error_code ec;
    fs::create_directories(tmp + "/nix-support", ec);
    if (ec) throw Error(tmp + ": " + ec.message());
    std::set<std::string> all;
    std::string sl, nl;
    for (auto &s : sets) {
      if (!s.name.empty()) nl += s.digest + " " + token(s.name) + " " + token(s.version.empty() ? "-" : s.version) + "\n";
      all.insert(s.bases.begin(), s.bases.end());
      sl += s.digest;
      for (auto &b : s.bases) sl += " " + b;
      sl += "\n";
    }
    std::string pl;
    for (auto &b : all) pl += "/nix/store/" + b + "\n";
    write_file(tmp + "/nix-support/set-digest", sets[0].digest + "\n", 0444);
    write_file(tmp + "/nix-support/profile", profile + "\n", 0444);
    write_file(tmp + "/nix-support/paths", pl, 0444);
    write_file(tmp + "/nix-support/sets", sl, 0444);
    write_file(tmp + "/nix-support/set-names", nl, 0444);
    make_tree_readonly(tmp);
    if (rename(tmp.c_str(), gdir.c_str()) != 0) {
      int e = errno;
      force_remove(tmp);
      throw Error(gdir + ": " + std::strerror(e));
    }
  }
  fs::create_directories(prof);
  std::string want = "/nix/store/" + name;
  int number = 0, highest = 0;
  for (int n : generation_numbers(root)) {
    highest = std::max(highest, n);
    std::error_code ec;
    if (fs::read_symlink(prof + "/system-" + std::to_string(n) + "-link", ec).string() == want) number = n;
  }
  if (!number) {
    number = highest + 1;
    if (symlink(want.c_str(), (prof + "/system-" + std::to_string(number) + "-link").c_str()) != 0) throw Error(prof + ": " + errno_text());
  }
  return number;
}

void set_current(const std::string &root, int number) {
  std::string cur = profiles_dir(root) + "/system", tmp = cur + ".new-" + std::to_string(getpid());
  unlink(tmp.c_str());
  if (symlink(("system-" + std::to_string(number) + "-link").c_str(), tmp.c_str()) != 0) throw Error(tmp + ": " + errno_text());
  if (rename(tmp.c_str(), cur.c_str()) != 0) throw Error(cur + ": " + errno_text());
}

namespace {
std::vector<std::string> set_bases(Sources &src, const std::string &set_digest) {
  Json set = src.manifest("sets", set_digest);
  std::vector<std::string> out;
  for (const auto &d : set.at("paths").a) out.push_back(base_of(src.manifest("paths", d.s).at("storePath").s));
  std::sort(out.begin(), out.end());
  return out;
}
}  // namespace

int install_set(PackageOptions &o, const std::string &set_digest, Sources &sources) {
  Json set = sources.manifest("sets", set_digest);
  std::string status = set_signature_status(set, set_digest, o.keys, o.allow_unsigned_dev);
  if (status == "unverified") throw Error("the set manifest carries no valid signature from a trusted key");
  const Keys *path_keys = status == "unsigned-dev" ? nullptr : &o.keys;
  bool present;
  Generation cur = current_or_empty(o, &present);
  for (auto &s : cur.sets) if (s.digest == set_digest) throw Error("set " + set_digest + " is already part of generation " + std::to_string(cur.number));
  UnpackResult r = unpack(set_digest, sources, store_dir(o.root), path_keys, o.log);
  if (o.log) o.log("set " + r.set_name + ": " + std::to_string(r.paths) + " unpacked, " + std::to_string(r.skipped) + " already present, signature " + status);
  std::vector<GenSet> sets = cur.sets;
  sets.push_back({set_digest, set_bases(sources, set_digest), token(set.at("name").s), token(set.at("version").s)});
  std::vector<int> before = generation_numbers(o.root);
  int n = make_generation(o.root, present ? cur.profile : o.profile, sets);
  try {
    activate(o, present ? &cur : nullptr, read_generation(o.root, n));
  } catch (...) {
    drop_generation(o.root, n, before);
    throw;
  }
  return n;
}

int remove_set(PackageOptions &o, const std::string &set_digest) {
  bool present;
  Generation cur = current_or_empty(o, &present);
  if (!present) throw Error("nothing is installed");
  bool found = false;
  for (auto &s : cur.sets) found = found || s.digest == set_digest;
  if (!found) throw Error("set " + set_digest + " is not part of generation " + std::to_string(cur.number));
  if (cur.sets.size() == 1) throw Error("it is the only set of the system; a system without a set is not a generation");
  if (cur.sets[0].digest == set_digest) throw Error("it is the first set of the system, which the boot entry names; replace the system with the installer");
  // the packages another remaining set also brought stay
  std::vector<GenSet> left = without(cur.sets, set_digest);
  std::vector<int> before = generation_numbers(o.root);
  int n = make_generation(o.root, cur.profile, left);
  try {
    activate(o, &cur, read_generation(o.root, n));
  } catch (...) {
    drop_generation(o.root, n, before);
    throw;
  }
  return n;
}

int upgrade_set(PackageOptions &o, const std::string &old_digest, const std::string &new_digest, Sources &sources) {
  bool present;
  Generation cur = current_or_empty(o, &present);
  if (!present) throw Error("nothing is installed");
  bool found = false;
  for (auto &s : cur.sets) found = found || s.digest == old_digest;
  if (!found) throw Error("set " + old_digest + " is not part of generation " + std::to_string(cur.number));
  if (cur.sets[0].digest == old_digest) throw Error("it is the first set of the system, which the boot entry names; upgrade the system with the installer");
  for (auto &s : cur.sets) if (s.digest == new_digest) throw Error("set " + new_digest + " is already part of the system");
  Json set = sources.manifest("sets", new_digest);
  std::string status = set_signature_status(set, new_digest, o.keys, o.allow_unsigned_dev);
  if (status == "unverified") throw Error("the set manifest carries no valid signature from a trusted key");
  const Keys *path_keys = status == "unsigned-dev" ? nullptr : &o.keys;
  UnpackResult r = unpack(new_digest, sources, store_dir(o.root), path_keys, o.log);
  if (o.log) o.log("set " + r.set_name + ": " + std::to_string(r.paths) + " unpacked, " + std::to_string(r.skipped) + " already present, signature " + status);
  std::vector<GenSet> sets = without(cur.sets, old_digest);
  sets.push_back({new_digest, set_bases(sources, new_digest), token(set.at("name").s), token(set.at("version").s)});
  std::vector<int> before = generation_numbers(o.root);
  int n = make_generation(o.root, cur.profile, sets);
  try {
    activate(o, &cur, read_generation(o.root, n));
  } catch (...) {
    drop_generation(o.root, n, before);
    throw;
  }
  return n;
}

int rollback(PackageOptions &o, int to) {
  int cur_n = current_generation(o.root);
  if (!cur_n) throw Error("nothing is installed");
  if (to == 0) {
    for (int n : generation_numbers(o.root)) if (n < cur_n) to = n;
    if (!to) throw Error("there is no earlier generation");
  }
  if (to == cur_n) throw Error("generation " + std::to_string(to) + " is already current");
  Generation cur = read_generation(o.root, cur_n), next = read_generation(o.root, to);
  activate(o, &cur, next);
  return to;
}

GcResult collect_garbage(PackageOptions &o, int keep) {
  GcResult res;
  std::vector<int> nums = generation_numbers(o.root);
  int cur = current_generation(o.root);
  std::set<int> kept;
  if (cur) kept.insert(cur);
  for (auto it = nums.rbegin(); it != nums.rend() && (int)kept.size() < std::max(keep, 1); ++it) kept.insert(*it);
  if (kept.empty()) throw Error("there is no generation; refusing to treat the whole store as garbage");
  std::set<std::string> needed, gen_dirs;
  for (int n : nums) {
    if (!kept.count(n)) {
      std::string link = profiles_dir(o.root) + "/system-" + std::to_string(n) + "-link";
      unlink(link.c_str());
      res.generations_removed++;
      continue;
    }
    Generation g = read_generation(o.root, n);
    gen_dirs.insert(base_of(g.target));
    for (auto &b : g.paths()) needed.insert(b);
  }
  std::string store = store_dir(o.root);
  std::error_code ec;
  for (fs::directory_iterator it(store, ec), end; !ec && it != end; it.increment(ec)) {
    std::string n = it->path().filename().string();
    if (n.rfind(".", 0) == 0 || needed.count(n) || gen_dirs.count(n)) continue;
    force_remove(it->path().string());
    res.paths_removed++;
  }
  if (o.log) o.log("removed " + std::to_string(res.generations_removed) + " generations and " + std::to_string(res.paths_removed) + " store paths");
  return res;
}

}  // namespace dnix
