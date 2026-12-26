// SPDX-License-Identifier: BSD-2-Clause
// installer-e2e mkset and sign: the set-making half of the harness (was daemonarchy_install/e2e_sets.py and mkset.py).
//
//   mkset --src / --out DIR [--extra-store DIR]... [--monorepo DIR]   packages made from this machine, laid over the extra store, signed
//   sign  --dist DIR --out DIR [--store DIR] [--manifest base] [--arch A]   sign a set Bazel built
//
// The signing key is a throwaway generated for the run; only the public half is written. Builder-side, the sets are made with the C++ distribution tools
// (//build/tools:distlib: packer, chunk store, manifest-to-set, catalog) and signed with dnix's Ed25519.
#include <dirent.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

#include "build/tools/distlib.h"
#include "build/tools/distindex.h"
#include "build/tools/manifest.h"
#include "build/tools/mkdist.h"
#include "e2e.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/dist.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/ed25519.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/hash.h"

namespace fs = std::filesystem;
using dnix::Json;

namespace e2e {
namespace {

const char *kKeyName = "e2e-throwaway-1";
const char *kAbiTag = "e2e";
const char *kMaster = "etc/master.passwd";   // the account database file of the build host

Json jstr(const std::string &s) { Json j; j.type = Json::String; j.s = s; return j; }
Json jint(int64_t i) { Json j; j.type = Json::Int; j.i = i; return j; }
Json jarr() { Json j; j.type = Json::Array; return j; }
Json jobj() { Json j; j.type = Json::Object; return j; }

std::string read_all(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw std::runtime_error("cannot read " + path);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}
void write_all(const std::string &path, const std::string &data) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) throw std::runtime_error("cannot write " + path);
  f << data;
  if (!f) throw std::runtime_error("cannot write " + path);
}

std::string b64(const uint8_t *p, size_t n) {
  static const char *t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string o;
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = p[i] << 16 | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
    o += t[v >> 18 & 63];
    o += t[v >> 12 & 63];
    o += i + 1 < n ? t[v >> 6 & 63] : '=';
    o += i + 2 < n ? t[v & 63] : '=';
  }
  return o;
}

std::vector<std::string> split(const std::string &s, char c) {
  std::vector<std::string> o;
  size_t p = 0;
  for (;;) { size_t q = s.find(c, p); o.push_back(s.substr(p, q == std::string::npos ? q : q - p)); if (q == std::string::npos) break; p = q + 1; }
  return o;
}

bool all_digits(const std::string &s) { return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return isdigit(c); }); }
bool system_id(const std::vector<std::string> &f) { return f.size() > 2 && ((all_digits(f[2]) && std::stol(f[2]) < 1000) || f[2] == "65534"); }

// The accounts of the build host as an etc/master.passwd with locked passwords, made from the world-readable etc/passwd: the host's password database is
// never read, so no password hash of it goes into a test set.
std::string master_from_passwd(const std::string &passwd) {
  std::string out;
  std::istringstream in(passwd);
  for (std::string line; std::getline(in, line);) {
    auto f = split(line, ':');
    if (f.size() == 7 && system_id(f)) out += f[0] + ":*:" + f[2] + ":" + f[3] + "::0:0:" + f[4] + ":" + f[5] + ":" + f[6] + "\n";
  }
  return out;
}
std::string filter_group(const std::string &text) {
  std::string out;
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) {
    bool nl = !in.eof();   // a last line without a newline keeps none
    if (system_id(split(line, ':'))) out += line + (nl ? "\n" : "");
  }
  return out;
}

bool excluded(const std::string &rel, const std::vector<std::string> &patterns) {
  for (const auto &p : patterns)
    if (fnmatch(p.c_str(), rel.c_str(), 0) == 0 || fnmatch(p.c_str(), (rel + "/").c_str(), 0) == 0) return true;
  return false;
}

std::string octal4(unsigned m) { char b[16]; snprintf(b, sizeof b, "%04o", m); return b; }

// Entries below `src`, in the order Python's os.walk gave: a directory's subdirectories, then its files, then each subdirectory in turn.
struct Entry { std::string rel; struct stat st; };
void walk_dir(const std::string &src, const std::string &rel, const std::vector<std::string> &exclude, std::vector<Entry> *out) {
  std::vector<std::string> names;
  if (DIR *d = opendir((src + "/" + rel).c_str())) {
    while (struct dirent *e = readdir(d)) { std::string n = e->d_name; if (n != "." && n != "..") names.push_back(n); }
    closedir(d);
  }
  std::sort(names.begin(), names.end());
  std::vector<std::string> keep;
  std::vector<Entry> files;
  for (const auto &n : names) {
    std::string r = rel + "/" + n;
    struct stat st;
    if (lstat((src + "/" + r).c_str(), &st) != 0) continue;
    if (excluded(r, exclude)) continue;
    if (S_ISDIR(st.st_mode)) { keep.push_back(r); out->push_back({r, st}); }
    else if (S_ISLNK(st.st_mode) && [&] { struct stat ts; return stat((src + "/" + r).c_str(), &ts) == 0 && S_ISDIR(ts.st_mode); }())
      out->push_back({r, st});   // os.walk lists a link to a directory with the directories but does not enter it
    else files.push_back({r, st});
  }
  for (auto &f : files) out->push_back(f);
  for (const auto &d : keep) walk_dir(src, d, exclude, out);
}

}  // namespace

std::string sign_message(const std::string &set_digest) { return "daemonarchy-dist-set/1 " + set_digest; }

// One package of the host tree under `out`: files copied with store modes, an install-manifest that restores the real modes, links and directories.
std::string make_package(const std::string &src, const PackageSpec &spec, const std::string &out) {
  fs::create_directories(out);
  std::string tmp = out + "/.mkset-" + spec.name + "-" + std::to_string(getpid());
  fs::create_directories(tmp + "/nix-support");
  std::vector<std::string> manifest;
  std::string hashed;   // the concatenated raw digests, hashed at the end
  std::map<std::pair<dev_t, ino_t>, std::string> seen;
  auto digest_into = [&](const std::string &data) { auto d = dnix::sha256(data.data(), data.size()); hashed.append(reinterpret_cast<const char *>(d.data()), d.size()); };
  std::vector<Entry> entries;
  for (const auto &inc : spec.include) {
    struct stat st;
    if (lstat((src + "/" + inc).c_str(), &st) != 0) continue;
    entries.push_back({inc, st});
    if (S_ISDIR(st.st_mode)) walk_dir(src, inc, spec.exclude, &entries);
  }
  for (const auto &e : entries) {
    std::string full = src + "/" + e.rel;
    unsigned mode = e.st.st_mode & 07777;
    if (spec.overrides.count(e.rel)) continue;
    if (S_ISDIR(e.st.st_mode)) manifest.push_back("d " + octal4(mode) + " " + e.rel);
    else if (S_ISLNK(e.st.st_mode)) manifest.push_back("s " + e.rel + " " + fs::read_symlink(full).string());
    else if (S_ISREG(e.st.st_mode)) {
      auto key = std::make_pair(e.st.st_dev, e.st.st_ino);
      if (e.st.st_nlink > 1 && seen.count(key)) { manifest.push_back("h " + e.rel + " " + seen[key]); continue; }
      seen[key] = e.rel;
      std::string data;
      try { data = read_all(full); } catch (const std::exception &) { throw std::runtime_error("cannot read " + e.rel); }
      std::string dst = tmp + "/" + e.rel;
      fs::create_directories(fs::path(dst).parent_path());
      write_all(dst, data);
      unsigned store_mode = (mode & 0111) ? 0555 : 0444;
      chmod(dst.c_str(), store_mode);
      manifest.push_back("f " + octal4(store_mode) + " " + octal4(mode) + " " + e.rel);
      digest_into(data);
    }   // sockets, devices and fifos are not part of a package
  }
  for (const auto &kv : spec.overrides) {
    std::string dst = tmp + "/" + kv.first;
    fs::create_directories(fs::path(dst).parent_path());
    write_all(dst, kv.second);
    chmod(dst.c_str(), 0444);
    auto m = spec.override_modes.find(kv.first);
    manifest.push_back("f 0444 " + octal4(m == spec.override_modes.end() ? 0644 : m->second) + " " + kv.first);
    digest_into(kv.second);
  }
  for (const auto &d : spec.dirs) manifest.push_back("d " + octal4(d.second) + " " + d.first);
  std::sort(manifest.begin(), manifest.end(), [](const std::string &a, const std::string &b) {
    bool da = a[0] == 'd', db = b[0] == 'd';
    return da != db ? da : a < b;
  });
  std::string text;
  for (const auto &l : manifest) text += l + "\n";
  hashed += text;
  write_all(tmp + "/nix-support/install-manifest", text);
  auto h = dnix::sha256(hashed.data(), hashed.size());
  std::string base = dnix::nix32(h.data(), 20) + "-" + spec.name + "-" + spec.version;
  std::string final_path = out + "/" + base;
  if (fs::exists(final_path)) throw std::runtime_error(final_path + " exists");
  for (auto &p : fs::recursive_directory_iterator(tmp)) if (p.is_directory() && !p.is_symlink()) chmod(p.path().c_str(), 0755);
  fs::rename(tmp, final_path);
  return final_path;
}

std::vector<PackageSpec> host_specs(const std::string &src) {
  std::vector<std::string> etc_excl = {"etc/ssh/ssh_host_*", "etc/rc.conf", "etc/rc.conf.local", "etc/fstab", "etc/hostid", "etc/machine-id", "etc/localtime",
                                       "etc/resolv.conf", "etc/passwd", "etc/pwd.db", "etc/spwd.db", "etc/master.passwd", "etc/group", "etc/nix*",
                                       "etc/ssl/private*", "etc/hosts.equiv"};
  std::vector<std::pair<std::string, unsigned>> skeleton = {{"dev", 0755}, {"tmp", 01777}, {"mnt", 0755}, {"proc", 0755}, {"home", 0755}, {"media", 0755}, {"nix", 0755},
      {"var", 0755}, {"var/db", 0755}, {"var/empty", 0555}, {"var/log", 0755}, {"var/run", 0755}, {"var/tmp", 01777}, {"var/mail", 0755}, {"var/spool", 0755},
      {"var/cron", 0755}, {"var/cron/tabs", 0700}, {"var/at", 0755}, {"var/crash", 0755}, {"var/cache", 0755}, {"var/audit", 0700}, {"var/heimdal", 0700}};
  PackageSpec kernel, boot, base;
  kernel.name = "kernel"; kernel.include = {"boot/kernel"}; kernel.exclude = {"boot/kernel/*.symbols", "boot/kernel/*.debug"};
  boot.name = "boot-files"; boot.include = {"boot"};
  boot.exclude = {"boot/kernel*", "boot/modules*", "boot/efi*", "boot/zfs*", "boot/*.old", "boot/loader.conf.local", "boot/entropy"};
  base.name = "base";
  base.include = {"bin", "sbin", "lib", "libexec", "rescue", "root", "etc", "usr/bin", "usr/sbin", "usr/lib", "usr/libexec", "usr/share"};
  base.exclude = etc_excl;
  for (const char *x : {"usr/share/man*", "usr/share/doc*", "usr/share/examples*", "usr/share/info*", "usr/share/i18n*", "usr/lib/debug*", "usr/lib/*.a",
                        "root/.ssh*", "root/.history", "root/.cache*", "root/*"})
    base.exclude.push_back(x);
  base.overrides[kMaster] = master_from_passwd(read_all(src + "/etc/passwd"));
  base.overrides["etc/group"] = filter_group(read_all(src + "/etc/group"));
  base.override_modes[kMaster] = 0600;
  base.dirs = skeleton;
  return {kernel, boot, base};
}

namespace {

std::string find_root(const std::string &hint) {
  if (const char *e = getenv("INSTALLER_E2E_ROOT")) return e;
  for (fs::path s : {fs::current_path(), fs::path(hint)}) {   // the checkout: profiles/ and build/fetch beside the harness
    for (;; s = s.parent_path()) {
      for (const char *base : {"", "installer-e2e.runfiles/_main/", "installer-e2e.runfiles/"})
        if (fs::exists(s / base / "profiles" / "base.manifest.json")) return (s / base).string();
      if (s == s.parent_path()) break;
    }
  }
  throw std::runtime_error("the repository (profiles/base.manifest.json) not found: run from the checkout or set INSTALLER_E2E_ROOT");
}

std::string host_arch_of_machine(const std::string &m) {
  std::string a = host_arch(m);
  if (a.empty()) throw std::runtime_error("unknown machine " + m);
  return a;
}

struct Signer {
  uint8_t seed[32], pub[32];
  Signer() {
    std::ifstream r("/dev/urandom", std::ios::binary);
    r.read(reinterpret_cast<char *>(seed), 32);
    if (!r) throw std::runtime_error("no random numbers");
    uint8_t sig[64];
    dnix::ed25519_sign(seed, nullptr, 0, pub, sig);
  }
  std::string sig(const std::string &msg) const {
    uint8_t p[32], s[64];
    dnix::ed25519_sign(seed, reinterpret_cast<const uint8_t *>(msg.data()), msg.size(), p, s);
    return std::string(kKeyName) + ":" + b64(s, 64);
  }
  std::string public_key() const { return std::string(kKeyName) + ":" + b64(pub, 32) + "\n"; }
};

Json one_sig(const std::string &s) { Json a = jarr(); a.a.push_back(jstr(s)); return a; }

// Sign every path of the set and the set itself (what a release step would do with a real key).
void sign_set(const std::string &dist_dir, const std::string &digest, const Signer &key) {
  std::string sm_path = dist_dir + "/sets/" + digest + ".json";
  Json sm = Json::parse(read_all(sm_path));
  for (const auto &d : sm.at("paths").a) {
    std::string mp = dist_dir + "/paths/" + d.s + ".json";
    Json m = Json::parse(read_all(mp));
    std::vector<std::string> refs;
    for (const auto &r : m.at("references").a) refs.push_back(r.s);
    m.set("signatures", one_sig(key.sig(dnix::fingerprint(m.at("storePath").s, m.at("narHash").s, m.at("narSize").i, refs))));
    write_all(mp, bt::canonical(m));
  }
  sm.set("signatures", one_sig(key.sig(sign_message(digest))));
  write_all(sm_path, bt::canonical(sm));
}

// "N paths, N bytes, N chunks" of a set, from its manifests.
std::string stat_set(const std::string &dist_dir, const std::string &digest, size_t *paths_out = nullptr) {
  Json sm = Json::parse(read_all(dist_dir + "/sets/" + digest + ".json"));
  long long bytes = 0;
  std::set<std::string> chunks;
  for (const auto &d : sm.at("paths").a) {
    Json m = Json::parse(read_all(dist_dir + "/paths/" + d.s + ".json"));
    bytes += m.at("narSize").i;
    if (const Json *cl = m.find("chunks")) for (const auto &c : cl->a) chunks.insert(c.a.at(0).s);
  }
  if (paths_out) *paths_out = sm.at("paths").a.size();
  return std::to_string(sm.at("paths").a.size()) + " paths, " + std::to_string(bytes) + " bytes, " + std::to_string(chunks.size()) + " chunks";
}

void write_catalog(const std::string &dist_dir, const std::string &root, const std::string &entry) {
  bt::Finder finder;
  finder.dirs = {root + "/profiles"};
  write_all(dist_dir + "/catalog.json", bt::catalog_json({entry}, finder).pretty(2, true));
}

int run_git(const std::string &dir, const std::vector<std::string> &args) {
  std::string cmd = "git -C '" + dir + "'";
  for (const auto &a : args) cmd += " '" + a + "'";
  return system(cmd.c_str());
}

}  // namespace

int cmd_mkset(const Args &a, const std::string &hint) {
  std::string root = find_root(hint);
  std::string out = fs::absolute(a.s("out")).lexically_normal().string();
  std::string store_dir = out + "/store", dist_dir = out + "/dist";
  fs::remove_all(out);
  fs::create_directories(out);
  std::string src = a.s("src");
  auto t0 = std::chrono::steady_clock::now();
  fs::create_directories(store_dir);
  std::vector<std::string> paths;
  for (const auto &s : host_specs(src)) paths.push_back(make_package(src, s, store_dir));
  auto extra = extra_packages(a.list.count("extra-store") ? a.list.at("extra-store") : std::vector<std::string>());
  std::string names;
  for (const auto &p : paths) names += (names.empty() ? "" : ", ") + fs::path(p).filename().string();
  fprintf(stderr, "packages: %s (%.0fs)\n", names.c_str(), std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
  struct utsname u;
  uname(&u);
  std::string arch = host_arch_of_machine(u.machine);
  std::string rel = u.release;
  std::string abi = "freebsd-" + rel.substr(0, rel.find('-')) + "-" + kAbiTag;
  auto tail = [](const std::string &p) { std::string n = fs::path(p).filename().string(); return n.substr(n.find('-') + 1); };
  std::map<std::string, std::string> refs;   // store path -> ref
  for (const auto &p : paths) refs[p] = "bazel://e2e/" + tail(p);
  for (const auto &p : extra) refs[p] = "bazel://extra/" + tail(p);   // packages built by Bazel (dist_set's store)
  std::vector<std::string> world;
  Json packages = jobj();
  for (const auto &kv : refs) {
    world.push_back(kv.second);
    Json e = jobj();
    e.set("store", jstr(kv.first));
    e.set("requires", jarr());
    packages.set(kv.second, e);
  }
  std::sort(world.begin(), world.end());
  Json index = jobj(), w = jarr();
  for (const auto &x : world) w.a.push_back(jstr(x));
  index.set("format", jstr(bt::kIndexFormat));
  index.set("world", w);
  index.set("packages", packages);
  bt::Finder finder;
  finder.dirs = {root + "/profiles"};
  bt::SetResult res = bt::make_set(finder, "base", arch, index, dist_dir, abi, nullptr, true, 3, "/nix/store", false);
  fprintf(stderr, "mkdist: set %s manifest %s packages %ld missing %zu\n", res.set.c_str(), res.manifest.c_str(), res.packages, res.missing.size());
  Signer key;
  sign_set(dist_dir, res.set, key);
  // a small monorepo as its own signed set: the real taxonomy map (the installer generates the compatibility links from it) and a README
  std::string tree = out + "/monotree", srcdir = tree + "/usr/src";
  if (a.has("monorepo")) {   // the real repository (checkout and .git) as the source set: a real-size set instead of the two small files
    fs::create_directories(tree + "/usr");
    fs::copy(a.s("monorepo"), srcdir, fs::copy_options::recursive | fs::copy_options::copy_symlinks);
  } else {
    fs::create_directories(srcdir + "/build/fetch");
    fs::copy_file(root + "/build/fetch/taxonomy-map.tsv", srcdir + "/build/fetch/taxonomy-map.tsv");
    write_all(srcdir + "/README", "end-to-end test monorepo\n");
    // the set carries a real .git with README and the map committed, so the installed tree is a checkout and `git status` can be checked
    setenv("GIT_AUTHOR_NAME", "e2e", 1); setenv("GIT_AUTHOR_EMAIL", "e2e@example.invalid", 1);
    setenv("GIT_COMMITTER_NAME", "e2e", 1); setenv("GIT_COMMITTER_EMAIL", "e2e@example.invalid", 1);
    setenv("GIT_CONFIG_GLOBAL", "/dev/null", 1); setenv("GIT_CONFIG_SYSTEM", "/dev/null", 1);
    for (const auto &g : std::vector<std::vector<std::string>>{{"init", "-q"}, {"add", "-A"}, {"commit", "-q", "-m", "e2e monorepo"}})
      if (run_git(srcdir, g) != 0) throw std::runtime_error("git " + g[0] + " failed");
  }
  PackageSpec mono;
  mono.name = "monorepo-src";
  mono.include = {"usr"};
  std::string mono_path = make_package(tree, mono, store_dir);
  bt::ChunkStore cs(dist_dir, 3);
  bt::PackStats ps;
  std::string sdigest = bt::pack(cs, {mono_path}, "monorepo-src", "1.7.0-test", "/nix/store", abi, "source", bt::ChunkParams(), &ps, nullptr);
  sign_set(dist_dir, sdigest, key);
  // the choice list; the manifest itself is already at dist/manifests/<digest>.json. Nothing signs the manifest: the signed set that names its digest is what makes it trusted.
  write_catalog(dist_dir, root, "base:" + arch + ":" + res.set + ":" + res.manifest);
  write_all(out + "/public-key", key.public_key());
  fs::remove_all(store_dir);
  std::cout << "set " << res.set << ": " << stat_set(dist_dir, res.set) << "\n";
  Json rows = jarr();   // what the Bazel-built packages must put on the target (checked by install --check)
  for (const auto &r : expected_files(extra)) { Json p = jarr(); p.a.push_back(jstr(r.first)); p.a.push_back(jint(r.second)); rows.a.push_back(p); }
  write_all(out + "/extra-files.json", rows.canonical());
  write_all(out + "/set-digest", res.set + "\n");
  write_all(out + "/manifest-digest", res.manifest + "\n");
  write_all(out + "/source-set-digest", sdigest + "\n");
  return 0;
}

int cmd_sign(const Args &a, const std::string &hint) {
  std::string root = find_root(hint);
  std::string out = fs::absolute(a.s("out")).lexically_normal().string(), dist_dir = out + "/dist";
  fs::remove_all(out);
  fs::create_directories(out);
  fs::copy(a.s("dist"), dist_dir, fs::copy_options::recursive | fs::copy_options::copy_symlinks);
  for (auto &p : fs::recursive_directory_iterator(dist_dir))   // Bazel outputs are read-only
    if (!p.is_symlink()) chmod(p.path().c_str(), p.is_directory() ? 0755 : 0644);
  chmod(dist_dir.c_str(), 0755);
  std::vector<std::pair<std::string, Json>> sets;
  for (auto &p : fs::directory_iterator(dist_dir + "/sets")) {
    std::string n = p.path().filename().string();
    Json sm = Json::parse(read_all(p.path().string()));
    const Json *m = sm.find("manifest");
    const Json *name = m ? m->find("name") : nullptr;
    if (name && name->s == a.s("manifest")) sets.push_back({n.substr(0, n.size() - 5), sm});
  }
  if (sets.size() != 1) throw std::runtime_error("expected one set made from the " + a.s("manifest") + " manifest in " + a.s("dist") + ", found " + std::to_string(sets.size()));
  const std::string digest = sets[0].first;
  std::string mdigest = sets[0].second.at("manifest").at("digest").s;
  Signer key;
  sign_set(dist_dir, digest, key);
  std::string arch = host_arch(a.s("arch"));
  if (arch.empty()) arch = a.s("arch");
  write_catalog(dist_dir, root, a.s("manifest") + ":" + arch + ":" + digest + ":" + mdigest);
  write_all(out + "/public-key", key.public_key());
  std::vector<std::pair<std::string, int>> rows;
  if (a.has("store")) rows = expected_files(extra_packages({a.s("store")}));
  Json jr = jarr();
  for (const auto &r : rows) { Json p = jarr(); p.a.push_back(jstr(r.first)); p.a.push_back(jint(r.second)); jr.a.push_back(p); }
  write_all(out + "/extra-files.json", jr.canonical());
  write_all(out + "/set-digest", digest + "\n");
  write_all(out + "/manifest-digest", mdigest + "\n");
  std::cout << "set " << digest << " (" << sets[0].second.at("name").s << "): " << stat_set(dist_dir, digest) << "; " << rows.size() << " files to check\n";
  return 0;
}

}  // namespace e2e
