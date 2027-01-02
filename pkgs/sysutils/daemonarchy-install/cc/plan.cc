#include "plan.h"
#include "rescue_plan.h"

#include "first_boot_step.h"

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <regex>
#include <map>
#include <set>
#include <sstream>

namespace dinst {
namespace {

std::string fmt(const char *f, ...) __attribute__((format(printf, 1, 2)));
std::string fmt(const char *f, ...) {
  char b[2048];
  va_list ap;
  va_start(ap, f);
  vsnprintf(b, sizeof b, f, ap);
  va_end(ap);
  return b;
}
bool re(const std::string &s, const char *pat) { return std::regex_match(s, std::regex(pat)); }
void cneed(bool cond, const std::string &msg) { if (!cond) throw CatalogError(msg); }
std::string join(const std::vector<std::string> &v, const std::string &sep) {
  std::string o;
  for (size_t i = 0; i < v.size(); i++) o += (i ? sep : "") + v[i];
  return o;
}
std::string head(const std::string &s, size_t n) { return s.substr(0, n); }

}  // namespace

// ---------------------------------------------------------------- catalog

std::vector<Profile> parse_catalog(const Json &data) {
  const Json *f = data.find("format");
  cneed(data.is(Json::Object) && f && f->is(Json::String) && f->s == "daemonarchy-profiles/1", "catalog: expected format daemonarchy-profiles/1");
  std::vector<Profile> out;
  std::set<std::string> seen;
  const char *DIGEST = "[0-9a-f]{64}";
  if (const Json *ps = data.find("profiles")) {
    for (auto &p : ps->a) {
      cneed(p.is(Json::Object), "catalog: each profile must be an object");
      auto str = [&](const char *k, const std::string &def = "") { const Json *v = p.find(k); return v && v->is(Json::String) ? v->s : (v ? std::string("\x01") : def); };
      std::string id = str("id");
      cneed(re(id, "[a-z0-9][a-z0-9._-]*"), "catalog: bad profile id '" + id + "'");
      cneed(!seen.count(id), "catalog: duplicate profile " + id);
      seen.insert(id);
      std::string arch = str("arch");
      cneed(std::find(arches().begin(), arches().end(), arch) != arches().end(), "catalog: " + id + ": arch must be one of amd64, aarch64");
      std::string set = str("set");
      cneed(re(set, DIGEST), "catalog: " + id + ": set must be a SHA-256 hex digest");
      const Json *g = p.find("min_disk_gib"), *r = p.find("min_ram_mib");
      int64_t gib = g && g->is(Json::Int) ? g->i : 16, ram = r && r->is(Json::Int) ? r->i : 2048;
      cneed((!g || g->is(Json::Int)) && (!r || r->is(Json::Int)) && gib > 0 && ram > 0, "catalog: " + id + ": bad minimums");
      std::string man = str("manifest");
      cneed(man.empty() || re(man, DIGEST), "catalog: " + id + ": manifest must be a SHA-256 hex digest");
      std::string ss = str("source_set");
      cneed(ss.empty() || re(ss, DIGEST), "catalog: " + id + ": source_set must be a SHA-256 hex digest");
      const Json *d = p.find("default");
      cneed(!d || d->is(Json::Bool), "catalog: " + id + ": default must be true or false");
      Profile pr;
      pr.id = id;
      pr.title = p.find("title") ? str("title") : id;
      pr.arch = arch;
      pr.set_digest = set;
      pr.abi = str("abi");
      pr.min_disk = gib * GIB;
      pr.min_ram = ram * MIB;
      const Json *de = p.find("desktop");
      pr.desktop = de && ((de->is(Json::Bool) && de->b) || (de->is(Json::Int) && de->i));
      pr.description = str("description");
      pr.manifest = man;
      pr.is_default = d && d->b;
      pr.source_set = ss;
      out.push_back(pr);
    }
  }
  for (auto &a : arches()) {
    std::vector<std::string> d;
    for (auto &p : out) if (p.is_default && p.arch == a) d.push_back(p.id);
    cneed(d.size() <= 1, "catalog: two default profiles for " + a + ": " + join(d, " and "));
  }
  return out;
}

const Profile &select_profile(const std::vector<Profile> &profiles, const std::string &id, const std::string &arch) {
  for (auto &p : profiles) {
    if (p.id != id) continue;
    cneed(p.arch == arch, "profile " + id + " is for " + p.arch + ", this machine is " + arch);
    return p;
  }
  std::vector<std::string> ids;
  for (auto &p : profiles) if (p.arch == arch) ids.push_back(p.id);
  std::sort(ids.begin(), ids.end());
  throw CatalogError("no profile '" + id + "'; available for " + arch + ": " + (ids.empty() ? "none" : join(ids, ", ")));
}

// ---------------------------------------------------------------- layout

std::string part_dev(const std::string &disk, int index) { return "/dev/" + disk + "p" + std::to_string(index); }

static std::vector<PartitionSpec> partitions(int64_t esp_mib, int64_t swap_mib) {
  std::vector<PartitionSpec> p{{1, "efi", ESP_LABEL, esp_mib * MIB}};
  if (swap_mib) p.push_back({2, "freebsd-swap", SWAP_LABEL, swap_mib * MIB});
  p.push_back({3, "freebsd-zfs", ZFS_LABEL, 0});
  return p;
}

static std::vector<Dataset> datasets(const std::string &be, bool source) {
  std::vector<Dataset> out{
      {"ROOT", "none", "off", {}, false},
      {"ROOT/" + be, "/", "noauto", {}, true},
      {"nix", "/nix", "on", {}, false},
      {"home", "/home", "on", {}, false},
      {"tmp", "/tmp", "on", {"setuid=off"}, false},
      {"var", "/var", "off", {}, false},
      {"var/log", "/var/log", "on", {"exec=off", "setuid=off"}, false},
      {"var/tmp", "/var/tmp", "on", {"setuid=off"}, false},
  };
  if (source) {
    out.push_back({SOURCE_PARENT, "/opt", "off", {}, false});               // like usr: the parent only holds the mountpoint
    out.push_back({SOURCE_DATASET, SOURCE_MOUNT, "on", {"setuid=off"}, false});
  }
  return out;
}

Layout plan_layout(const InstallConfig &c, const Disk &disk, int64_t min_disk) {
  if (disk.name != c.disk) throw LayoutError("the configuration names " + c.disk + " but the disk given is " + disk.name);
  if (disk.is_install_medium) throw LayoutError(disk.name + " is the medium the installer started from; choose another disk");
  if (disk.in_use()) {
    std::vector<std::string> m;
    for (auto &p : disk.partitions) if (!p.mountpoint.empty()) m.push_back(p.mountpoint);
    throw LayoutError(disk.name + " has mounted partitions (" + join(m, ", ") + "); unmount them or choose another disk");
  }
  if (c.confirm_erase != disk.name)
    throw LayoutError("a whole-disk install erases " + disk.name + ": set confirm_erase to \"" + disk.name + "\" to agree");
  int64_t esp = c.esp_mib * MIB, swap = c.swap_mib * MIB;
  if (disk.size < min_disk)
    throw LayoutError(fmt("%s is %.1f GiB; the profile needs at least %.0f GiB", disk.name.c_str(), (double)disk.size / GIB, (double)min_disk / GIB));
  int64_t left = disk.size - esp - swap - 2 * MIB;
  if (left < ZFS_FLOOR)
    throw LayoutError(fmt("%s leaves %.1f GiB for the pool after a %lld MiB ESP and %lld MiB swap; at least %.0f GiB is needed", disk.name.c_str(),
                          (double)std::max<int64_t>(left, 0) / GIB, (long long)c.esp_mib, (long long)c.swap_mib, (double)ZFS_FLOOR / GIB));
  Layout l;
  if (swap > disk.size / 4) l.warnings.push_back("swap is more than a quarter of the disk");
  if (disk.removable) l.warnings.push_back(disk.name + " is removable: the system will not boot if it is unplugged");
  l.disk = disk.name;
  l.partitions = partitions(c.esp_mib, c.swap_mib);
  l.pool = c.pool;
  l.datasets = datasets(c.boot_environment, c.source != "none");
  return l;
}

// ---------------------------------------------------------------- boot entries

void BootEntry::check() const {
  if (!re(profile, "[a-z0-9][a-z0-9._-]*")) throw EntryError("bad profile name '" + profile + "'");
  if (generation < 1) throw EntryError("generation must be a positive integer");
  for (const std::string *v : {&title, &set_digest, &kernel, &root, &dtb})
    if (v->find_first_of("\n\r") != std::string::npos || v->find('\0') != std::string::npos) throw EntryError("a field contains a line break or NUL");
  if (!re(set_digest, "[0-9a-f]{64}")) throw EntryError("set must be a SHA-256 hex digest");
  std::vector<std::string> paths{kernel};
  paths.insert(paths.end(), modules.begin(), modules.end());
  if (!dtb.empty()) paths.push_back(dtb);
  for (auto &p : paths) {
    bool dots = false;
    size_t s = 0;
    for (;;) {
      size_t e = p.find('/', s);
      if (p.substr(s, e == std::string::npos ? e : e - s) == "..") dots = true;
      if (e == std::string::npos) break;
      s = e + 1;
    }
    if (!re(p, "[A-Za-z0-9._/+-]+") || p[0] == '/' || dots) throw EntryError("path '" + p + "' must be relative to the ESP, without ..");
  }
  if (!re(root, "[A-Za-z][A-Za-z0-9_.:-]*(/[A-Za-z0-9_.:-]+)+")) throw EntryError("root must be a ZFS dataset such as zroot/ROOT/default");
  for (auto &kv : env)
    if (!re(kv.first, "[A-Za-z_][A-Za-z0-9_.]*") || kv.second.find_first_of("\n") != std::string::npos) throw EntryError("bad environment entry '" + kv.first + "'");
}
std::string BootEntry::name() const { return profile + "-" + std::to_string(generation) + ".conf"; }
std::string BootEntry::path() const { return std::string(ENTRY_DIR) + "/" + name(); }
std::string BootEntry::render() const {
  std::vector<std::pair<std::string, std::string>> e = env;
  bool has = false;
  for (auto &kv : e) if (kv.first == "vfs.root.mountfrom") has = true;
  if (!has) e.emplace_back("vfs.root.mountfrom", "zfs:" + root);
  std::sort(e.begin(), e.end());
  std::string o = std::string("# ") + ENTRY_FORMAT + "\nformat " + ENTRY_FORMAT + "\ntitle " + title + "\nprofile " + profile + "\ngeneration " +
                  std::to_string(generation) + "\nset " + set_digest + "\nkernel " + kernel + "\nroot " + root + "\n";
  for (auto &m : modules) o += "module " + m + "\n";
  if (!dtb.empty()) o += "dtb " + dtb + "\n";
  for (auto &kv : e) o += "env " + kv.first + "=" + kv.second + "\n";
  if (interim) o += "interim yes\n";
  return o;
}

BootEntry parse_boot_entry(const std::string &text) {
  static const std::set<std::string> single{"format", "title", "profile", "generation", "set", "kernel", "root", "dtb", "interim"};
  BootEntry e;
  std::map<std::string, std::string> g;
  std::istringstream in(text);
  std::string raw;
  while (std::getline(in, raw)) {
    size_t a = raw.find_first_not_of(" \t\r"), b = raw.find_last_not_of(" \t\r");
    if (a == std::string::npos) continue;
    std::string line = raw.substr(a, b - a + 1);
    if (line[0] == '#') continue;
    size_t sp = line.find(' ');
    std::string key = line.substr(0, sp), value = sp == std::string::npos ? "" : line.substr(sp + 1);
    if (key == "module") e.modules.push_back(value);
    else if (key == "env") {
      size_t eq = value.find('=');
      if (eq == std::string::npos) throw EntryError("env line without =: '" + line + "'");
      e.env.emplace_back(value.substr(0, eq), value.substr(eq + 1));
    } else if (single.count(key)) {
      if (g.count(key)) throw EntryError(key + " given twice");
      g[key] = value;
    } else {
      throw EntryError("unknown key '" + key + "'");
    }
  }
  if (g["format"] != ENTRY_FORMAT) throw EntryError(std::string("not a ") + ENTRY_FORMAT + " file");
  for (const char *k : {"title", "profile", "generation", "set", "kernel", "root"})
    if (!g.count(k)) throw EntryError(std::string("missing ") + k);
  e.root = g["root"];
  for (auto it = e.env.begin(); it != e.env.end();)
    it = (it->first == "vfs.root.mountfrom" && it->second == "zfs:" + e.root) ? e.env.erase(it) : it + 1;
  e.profile = g["profile"];
  e.generation = atoi(g["generation"].c_str());
  e.title = g["title"];
  e.set_digest = g["set"];
  e.kernel = g["kernel"];
  e.dtb = g.count("dtb") ? g["dtb"] : "";
  e.interim = g.count("interim") && g["interim"] == "yes";
  e.check();
  return e;
}

// ---------------------------------------------------------------- the plan

namespace {

const char *LOADER_NAMES(const std::string &arch) { return arch == "amd64" ? "EFI/BOOT/BOOTX64.EFI" : "EFI/BOOT/BOOTAA64.EFI"; }
const char *INTERIM_LOADER_SOURCE = "medium:/boot/loader.efi";

std::vector<std::string> check_set(const InstallConfig &config, const Profile &profile, const SetInfo &si, const std::string &arch, int64_t ram) {
  if (ram < profile.min_ram) throw PlanError(fmt("%lld MiB of memory; the profile needs %lld MiB", (long long)(ram >> 20), (long long)(profile.min_ram >> 20)));
  if (si.digest != profile.set_digest)
    throw PlanError("the set " + head(si.digest, 12) + " is not the one the catalog names for " + profile.id + " (" + head(profile.set_digest, 12) + ")");
  if (si.arch != arch) throw PlanError("the set is for " + si.arch + ", this machine is " + arch);
  if (!profile.abi.empty() && !si.abi.empty() && profile.abi != si.abi) throw PlanError("the set's ABI " + si.abi + " is not the profile's " + profile.abi);
  if (!profile.manifest.empty() && si.manifest != profile.manifest)
    throw PlanError("the set was not made from the manifest the catalog names for " + profile.id + " (" + head(profile.manifest, 12) + "): the set says " +
                    (si.manifest.empty() ? "none" : head(si.manifest, 12)));
  std::vector<std::string> notes;
  if (si.name.size() >= 8 && si.name.compare(si.name.size() - 8, 8, "-partial") == 0)
    notes.push_back("the set " + si.name + " is PARTIAL (a development set that lacks packages of its manifest)");
  if (!si.withheld.empty()) {
    std::string l;
    for (size_t i = 0; i < si.withheld.size(); i++) l += (i ? ", " : "") + si.withheld[i];
    notes.push_back(std::to_string(si.withheld.size()) + " package(s) are NOT on this medium because their licence does not allow redistribution (" + l +
                    "): fetch them from your own source after the install, for example with pkg install");
  }
  if (si.signature == "verified") return notes;
  if (si.signature == "unsigned-dev" && config.allow_unsigned_dev) {
    notes.push_back("DEVELOPMENT INSTALL: the set is not signed; it is accepted only because allow_unsigned_dev is set");
    return notes;
  }
  throw PlanError("the set's signature was not verified (" + si.signature + "); install only a set signed by a trusted key" +
                  (!config.allow_unsigned_dev ? "; allow_unsigned_dev permits an unsigned development set" : ""));
}

std::vector<std::string> zfs_create(const std::string &pool, const Dataset &ds) {
  std::vector<std::string> a{"zfs", "create", "-u", "-o", "mountpoint=" + ds.mountpoint, "-o", "canmount=" + ds.canmount};
  for (auto &o : ds.options) { a.push_back("-o"); a.push_back(o); }
  a.push_back(pool + "/" + ds.name);
  return a;
}

std::string slug(std::string n) {
  for (auto &c : n) c = c == '/' ? '-' : (char)std::tolower((unsigned char)c);
  return n;
}

Json fetch_params(const std::string &set, const InstallConfig &c, const std::string &target) {
  Json p = jobj();
  p.set("set", jstr(set));
  p.set("sources", jarr(c.sources));
  p.set("trusted_keys", jarr(c.trusted_keys));
  p.set("allow_unsigned_dev", jbool(c.allow_unsigned_dev));
  p.set("target", jstr(target));
  return p;
}

}  // namespace

void source_steps(const InstallConfig &config, const std::string &pool, const std::string &altroot, const SetInfo *source_info, const Adder &add) {
  (void)pool;
  auto action = [](Step &s, const std::string &name, Json params) { s.kind = "action"; s.name = name; s.params = std::move(params); };
  std::string base = altroot;
  while (!base.empty() && base.back() == '/') base.pop_back();
  std::string mount = base + SOURCE_MOUNT;
  if (config.source == "set") {
    const SetInfo &si = *source_info;
    action(add("fetch-source", "Fetch the manifests of the source set " + head(si.name, 40) + " and verify its signatures", "fetch", "fetch"), "fetch-set",
           fetch_params(si.digest, config, altroot));
    Json p = jobj();
    p.set("set", jstr(si.digest)); p.set("sources", jarr(config.sources)); p.set("target", jstr(altroot)); p.set("paths", jint(si.paths));
    action(add("unpack-source", "Download and unpack the source set (" + std::to_string(si.paths) + " paths)", "install", "packages"), "unpack-set", p);
    Json q = jobj();
    q.set("set", jstr(si.digest)); q.set("target", jstr(altroot));
    action(add("layout-source", "Lay the monorepo out in /opt/daemonarchy", "install", "packages"), "layout-files", q);
  } else {
    add("clone-source", "Clone the monorepo into /opt/daemonarchy (NOT signature-checked: it is only as trusted as " + config.source_git + ")", "install", "packages")
        .argv = {"git", "clone", "--depth", "1", "--", config.source_git, mount};
  }
  // /usr/src and /usr/ports are views of the monorepo, made by its own tool from the tree just installed: links into SOURCE_MOUNT, plus shim
  // Makefiles that exist only in the views. Nothing is copied, and the monorepo carries no compatibility files.
  add("source-views", "Build /usr/src and /usr/ports as views of /opt/daemonarchy (symlinks and shim Makefiles; nothing is copied)", "install", "packages")
      .argv = {"sh", mount + "/tools/mkviews/mkviews.sh", "--root", mount, "--as", SOURCE_MOUNT, "--src", base + USR_SRC, "--ports", base + USR_PORTS};
}

namespace {

struct PlanInputs {
  Profile profile;
  Layout layout;
  std::vector<std::string> warnings;
};

PlanInputs validate_plan_inputs(const InstallConfig &config, const Disk &disk, const std::vector<Profile> &profiles,
                                const SetInfo &set_info, const std::string &arch, int64_t ram_bytes,
                                const SetInfo *source_info) {
  if (std::find(arches().begin(), arches().end(), arch) == arches().end())
    throw PlanError("unsupported architecture '" + arch + "'; 1.7 supports amd64 and aarch64");
  PlanInputs in;
  try {
    in.profile = select_profile(profiles, config.profile, arch);
    in.warnings = check_set(config, in.profile, set_info, arch, ram_bytes);
    in.layout = plan_layout(config, disk, in.profile.min_disk);
  } catch (const CatalogError &e) {
    throw PlanError(e.what());
  } catch (const LayoutError &e) {
    throw PlanError(e.what());
  }
  int64_t pool_room = disk.size - config.esp_mib * MIB - config.swap_mib * MIB;
  if (config.source == "set") {
    if (!source_info) throw PlanError("source set requested but no source set was resolved (set source_set, or the profile's source_set)");
    if (source_info->signature != "verified" && !(source_info->signature == "unsigned-dev" && config.allow_unsigned_dev))
      throw PlanError("the source set's signature was not verified (" + source_info->signature + "); install only a source set signed by a trusted key");
    if (source_info->signature == "unsigned-dev")
      in.warnings.push_back("DEVELOPMENT INSTALL: the source set is not signed; it is accepted only because allow_unsigned_dev is set");
  } else if (config.source == "git") {
    in.warnings.push_back("the monorepo is cloned from " + config.source_git + ": git content is NOT signature-checked");
  }
  int64_t extra = (config.source == "set" && source_info) ? source_info->nar_bytes : 0;
  int64_t need = (set_info.nar_bytes + extra) * 2 + 4 * GIB;
  if (pool_room < need)
    throw PlanError(fmt("the set unpacks to %.1f GiB; with working space the pool needs %.1f GiB and %s leaves %.1f GiB",
                        (double)set_info.nar_bytes / GIB, (double)need / GIB, disk.name.c_str(), (double)pool_room / GIB));
  in.warnings.insert(in.warnings.end(), in.layout.warnings.begin(), in.layout.warnings.end());
  return in;
}

void set_action(Step &s, const std::string &name, Json params) {
  s.kind = "action";
  s.name = name;
  s.params = std::move(params);
}

void add_disk_and_pool_steps(const InstallConfig &config, const Disk &disk, const Profile &profile, const Layout &layout,
                             const SetInfo &set_info, const std::string &arch, const std::string &altroot,
                             const std::string &esp_mount, const std::string &root_ds, const Adder &add) {
  const std::string &d = disk.name, &pool = config.pool;
  {
    Json p = jobj();
    p.set("arch", jstr(arch)); p.set("disk", jstr(d)); p.set("profile", jstr(profile.id)); p.set("set", jstr(set_info.digest));
    set_action(add("preflight", "Check the machine, the disk and the set", "start", "partition"), "preflight", p);
  }
  {
    Json p = jobj();
    p.set("disk", jstr(d)); p.set("size", jint(disk.size));
    Step &s = add("capacity", "Check that the disk really has its stated size", "disk", "partition");
    set_action(s, "capacity-check", p);
    s.destructive = true;
  }
  {
    Step &s = add("gpart-destroy", "Erase the partition table of " + d, "disk", "partition");
    s.argv = {"sh", "-c", "if gpart show \"$1\" >/dev/null 2>&1; then gpart destroy -F \"$1\"; fi", "gpart-destroy", d};
    s.destructive = true;
  }
  {
    Step &s = add("gpart-create", "Create a GPT on " + d, "disk", "partition");
    s.argv = {"gpart", "create", "-s", "gpt", d};
    s.undo = {{"gpart", "destroy", "-F", d}};
  }
  for (auto &p : layout.partitions) {
    Step &s = add("gpart-add-" + std::to_string(p.index), "Add partition " + std::to_string(p.index) + " (" + p.type + ")", "disk", "partition");
    s.argv = {"gpart", "add", "-i", std::to_string(p.index), "-t", p.type, "-a", "1m", "-l", p.label};
    if (p.size) { s.argv.push_back("-s"); s.argv.push_back(std::to_string(p.size >> 20) + "m"); }
    s.argv.push_back(d);
  }
  add("esp-format", "Format the EFI system partition", "disk", "partition").argv = {"newfs_msdos", "-F", "32", "-c", "1", "-L", "DAEMONARCHY", part_dev(d, 1)};
  {
    Step &s = add("pool", "Create the ZFS pool " + pool, "disk", "pool");
    s.argv = {"zpool", "create", "-f", "-o", "altroot=" + altroot, "-o", "autoexpand=on", "-o", "ashift=12", "-O", "compression=" + config.compression,
              "-O", "atime=off", "-O", "mountpoint=none", "-O", "canmount=off", pool, part_dev(d, 3)};
    s.undo = {{"zpool", "destroy", "-f", pool}};
  }
  for (auto &ds : layout.datasets) add("zfs-" + slug(ds.name), "Create " + pool + "/" + ds.name, "disk", "pool").argv = zfs_create(pool, ds);
  add("bootfs", "Make " + root_ds + " the boot environment", "disk", "pool").argv = {"zpool", "set", "bootfs=" + root_ds, pool};
  {
    Step &s = add("mount-root", "Mount the boot environment", "disk", "pool");
    s.argv = {"zfs", "mount", root_ds};
    s.undo = {{"zfs", "unmount", "-f", root_ds}};
  }
  for (auto &ds : layout.datasets) {
    if (ds.canmount != "on") continue;
    std::string full = pool + "/" + ds.name;
    Step &s = add("mount-" + slug(ds.name), "Mount " + full, "disk", "pool");
    s.argv = {"zfs", "mount", full};
    s.undo = {{"zfs", "unmount", "-f", full}};
  }
  add("esp-mountpoint", "Make the ESP mount point", "disk", "pool").argv = {"mkdir", "-p", esp_mount};
  {
    Step &s = add("esp-mount", "Mount the EFI system partition", "disk", "pool");
    s.argv = {"mount", "-t", "msdosfs", part_dev(d, 1), esp_mount};
    s.undo = {{"umount", esp_mount}};
  }
}

void add_package_and_boot_steps(const InstallConfig &config, const Profile &profile, const SetInfo &set_info,
                                const std::string &arch, const std::string &altroot, const std::string &esp_mount,
                                const std::string &root_ds, const SetInfo *source_info, const Adder &add) {
  set_action(add("fetch-set", "Fetch the manifests of " + set_info.name + " " + set_info.version + " and verify its signatures", "fetch", "fetch"),
             "fetch-set", fetch_params(set_info.digest, config, altroot));
  {
    Json p = jobj();
    p.set("set", jstr(set_info.digest)); p.set("sources", jarr(config.sources)); p.set("target", jstr(altroot)); p.set("paths", jint(set_info.paths));
    set_action(add("unpack-set", "Download and unpack " + std::to_string(set_info.paths) + " packages into /nix/store", "install", "packages"), "unpack-set", p);
  }
  {
    Json p = jobj();
    p.set("set", jstr(set_info.digest)); p.set("target", jstr(altroot));
    set_action(add("layout-files", "Lay the packages out in the file system", "install", "packages"), "layout-files", p);
  }
  {
    Json p = jobj();
    p.set("set", jstr(set_info.digest)); p.set("target", jstr(altroot)); p.set("profile", jstr(profile.id)); p.set("generation", jint(1));
    set_action(add("generation", "Create the system profile and generation 1", "install", "packages"), "create-generation", p);
  }
  if (config.source != "none") source_steps(config, config.pool, altroot, source_info, add);
  BootEntry entry;
  entry.profile = profile.id;
  entry.generation = 1;
  entry.title = profile.title + " (generation 1)";
  entry.set_digest = set_info.digest;
  entry.kernel = "nix/gen-1/kernel";
  entry.root = root_ds;
  entry.interim = true;
  entry.check();
  {
    Json p = jobj();
    p.set("esp", jstr(esp_mount)); p.set("entry_path", jstr(entry.path())); p.set("entry", jstr(entry.render())); p.set("default_file", jstr(DEFAULT_FILE));
    p.set("default", jstr(entry.name())); p.set("target", jstr(altroot)); p.set("kernel_required", jbool(true));
    set_action(add("boot-entry", "Write the boot entry for generation 1 (format provisional until BOOT-001 P0)", "loader", "loader"), "write-boot-entry", p);
  }
  {
    Json p = jobj();
    p.set("source", jstr(INTERIM_LOADER_SOURCE)); p.set("dest", jstr(esp_mount + "/" + LOADER_NAMES(arch))); p.set("bootfs", jstr(root_ds));
    set_action(add("interim-loader", "Install the loader on the ESP (EFI/BOOT, the removable-media path the firmware falls back to)", "loader", "loader"),
               "install-interim-loader", p);
  }
  // The fallback path alone is not a boot setup: a firmware that already has a boot order (another operating system's boot manager) uses
  // the fallback only when every entry of that order fails. The NVRAM entry is created now, active and first in BootOrder, from the mounted ESP.
  add("uefi-boot-entry", "Create the UEFI boot entry and put it first in the boot order", "loader", "loader").argv =
      {"efibootmgr", "-c", "-a", "-L", "Daemonarchy", "-l", esp_mount + "/" + LOADER_NAMES(arch)};
}

void add_config_and_finish_steps(const InstallConfig &config, const Profile &profile, const SetInfo &set_info,
                                 const std::string &altroot, const std::string &esp_mount, const Adder &add) {
  {
    Json rec = jobj();
    rec.set("format", jstr("daemonarchy-distribution/1")); rec.set("profile", jstr(profile.id)); rec.set("set", jstr(set_info.digest));
    rec.set("manifest", jstr(set_info.manifest)); rec.set("name", jstr(set_info.name)); rec.set("version", jstr(set_info.version));
    Json p = jobj();
    p.set("target", jstr(altroot)); p.set("hostname", jstr(config.hostname)); p.set("timezone", jstr(config.timezone)); p.set("locale", jstr(config.locale));
    p.set("network", jstr(config.network.mode)); p.set("interface", jstr(config.network.interface));
    p.set("swap", jstr(config.swap_mib ? SWAP_LABEL : "")); p.set("esp", jstr(ESP_LABEL)); p.set("pool", jstr(config.pool)); p.set("record", rec);
    set_action(add("configure", "Configure the system", "config", "config"), "write-config", p);
  }
  set_action(add("first-boot", "Leave the first-boot answers (keyboard, locale, ssh) for the running system", "config", "config"), "write-first-boot",
             first_boot_params(config, altroot));
  {
    Json p = jobj();
    p.set("target", jstr(altroot)); p.set("install_failures", jbool(config.crash_reporting.install_failures));
    p.set("platform_success", jbool(config.crash_reporting.platform_success));
    set_action(add("crash-settings", "Record the crash-report choices (CRASH-001; nothing is filed)", "config", "config"), "write-crash-settings", p);
  }
  set_action(add("wifi", "Write the installed system's Wi-Fi configuration if the live session joined a network", "config", "config"), "write-wifi",
             wifi_params(config, altroot));      // decided when it runs: no saved profile and no wifi answers, nothing to write
  {
    Json p = jobj();
    p.set("target", jstr(altroot));
    set_action(add("debug-grant", "Keep a retained remote-debug grant and host key on the installed system", "config", "config"), "export-debug-grant", p);
  }
  {
    std::vector<std::string> names;
    for (auto &a : config.accounts) names.push_back(a.name);
    Json p = jobj();
    p.set("target", jstr(altroot)); p.set("accounts", jarr(names)); p.set("root_password", jbool(!config.root_password_hash.empty()));
    set_action(add("accounts", "Create the accounts", "user", "account"), "create-accounts", p);
  }
  rescue_steps(config, altroot, add);   // slice H: the recovery console
  {
    Json p = jobj();
    p.set("target", jstr(altroot)); p.set("set", jstr(set_info.digest));
    set_action(add("verify", "Verify the installed system", "finish", "finish"), "verify-install", p);
  }
  add("esp-unmount", "Unmount the EFI system partition", "finish", "finish").argv = {"umount", esp_mount};
  add("pool-export", "Export the pool", "finish", "finish").argv = {"zpool", "export", config.pool};
}

Json build_plan_summary(const InstallConfig &config, const Disk &disk, const Profile &profile, const SetInfo &set_info,
                        const std::string &arch, const SetInfo *source_info, const std::vector<Step> &steps) {
  std::vector<std::string> destructive;
  for (auto &s : steps) if (s.destructive) destructive.push_back(s.id);
  Json sum = jobj();
  sum.set("disk", jstr(disk.name)); sum.set("arch", jstr(arch)); sum.set("profile", jstr(profile.id)); sum.set("set", jstr(set_info.digest));
  sum.set("set_signature", jstr(set_info.signature)); sum.set("packages", jint(set_info.paths)); sum.set("unpacked_bytes", jint(set_info.nar_bytes));
  sum.set("pool", jstr(config.pool)); sum.set("boot_environment", jstr(config.boot_environment));
  sum.set("destructive", jarr(destructive)); sum.set("steps", jint((int64_t)steps.size()));
  sum.set("boot", jstr("loader on the ESP (EFI/BOOT) and a UEFI boot entry first in the boot order; boot entry file written for the BOOT-001 loader"));
  sum.set("source", jstr(config.source == "none" ? "none" : config.source == "set" ? "monorepo from set " + head(source_info ? source_info->digest : "", 12)
                                                                                    : "monorepo cloned from " + config.source_git));
  return sum;
}

}  // namespace

Plan build_plan(const InstallConfig &config, const Disk &disk, const std::vector<Profile> &profiles, const SetInfo &set_info, const std::string &arch,
                int64_t ram_bytes, const std::string &altroot, const SetInfo *source_info) {
  PlanInputs in = validate_plan_inputs(config, disk, profiles, set_info, arch, ram_bytes, source_info);
  const std::string esp_mount = altroot + "/boot/efi";
  const std::string root_ds = config.pool + "/ROOT/" + config.boot_environment;
  Plan plan;
  Adder add = [&](const std::string &id, const std::string &title, const std::string &phase, const std::string &stage) -> Step & {
    plan.steps.emplace_back();
    Step &s = plan.steps.back();
    s.id = id; s.title = title; s.phase = phase; s.stage = stage;
    return s;
  };
  add_disk_and_pool_steps(config, disk, in.profile, in.layout, set_info, arch, altroot, esp_mount, root_ds, add);
  add_package_and_boot_steps(config, in.profile, set_info, arch, altroot, esp_mount, root_ds, source_info, add);
  add_config_and_finish_steps(config, in.profile, set_info, altroot, esp_mount, add);
  plan.arch = arch;
  plan.profile = in.profile;
  plan.disk = disk.name;
  plan.warnings = std::move(in.warnings);
  plan.summary = build_plan_summary(config, disk, in.profile, set_info, arch, source_info, plan.steps);
  return plan;
}

// ---------------------------------------------------------------- output

Json plan_json_value(const Plan &p) {
  Json o = jobj();
  o.set("arch", jstr(p.arch));
  o.set("profile", jstr(p.profile.id));
  o.set("disk", jstr(p.disk));
  o.set("warnings", jarr(p.warnings));
  o.set("summary", p.summary);
  Json steps; steps.type = Json::Array;
  for (auto &s : p.steps) {
    Json x = jobj();
    x.set("id", jstr(s.id)); x.set("title", jstr(s.title)); x.set("phase", jstr(s.phase)); x.set("stage", jstr(s.stage)); x.set("kind", jstr(s.kind));
    x.set("argv", jarr(s.argv)); x.set("name", jstr(s.name)); x.set("params", s.params); x.set("destructive", jbool(s.destructive));
    Json u; u.type = Json::Array;
    for (auto &v : s.undo) u.a.push_back(jarr(v));
    x.set("undo", u);
    steps.a.push_back(x);
  }
  o.set("steps", steps);
  return o;
}

std::string plan_json(const Plan &p) { return plan_json_value(p).pretty() + "\n"; }

namespace {
// Python's shlex.quote
std::string shq(const std::string &s) {
  if (s.empty()) return "''";
  bool safe = true;
  for (unsigned char c : s) if (!(std::isalnum(c) || strchr("@%+=:,./-_", c))) safe = false;
  if (safe) return s;
  std::string o = "'";
  for (char c : s) o += c == '\'' ? std::string("'\"'\"'") : std::string(1, c);
  return o + "'";
}
std::string pyval(const Json &j) {
  switch (j.type) {
    case Json::Bool: return j.b ? "True" : "False";
    case Json::Int: return std::to_string(j.i);
    case Json::String: return j.s;
    default: return "";
  }
}
}  // namespace

std::string plan_text(const Plan &p) {
  const Json &sm = p.summary;
  std::string o = "Install plan (dry run: nothing has been changed)\n\n";
  o += "  profile      " + p.profile.title + " (" + p.profile.id + ")\n";
  o += "  architecture " + p.arch + "\n";
  o += "  disk         " + p.disk + " (will be erased)\n";
  o += "  set          " + head(sm.at("set").s, 16) + " (" + sm.at("set_signature").s + ")\n";
  o += fmt("  packages     %lld, %.1f GiB unpacked\n", (long long)sm.at("packages").i, (double)sm.at("unpacked_bytes").i / (double)(1 << 30));
  o += "  boot         " + sm.at("boot").s + "\n\n";
  for (auto &w : p.warnings) o += "WARNING: " + w + "\n";
  if (!p.warnings.empty()) o += "\n";
  std::string phase;
  int n = 0;
  for (auto &s : p.steps) {
    n++;
    if (s.phase != phase) { phase = s.phase; o += "[" + phase + "]\n"; }
    std::string what;
    if (s.kind == "exec") {
      for (size_t i = 0; i < s.argv.size(); i++) what += (i ? " " : "") + shq(s.argv[i]);
    } else {
      what = s.name + " ";
      bool first = true;
      for (auto &kv : s.params.o) {
        if (kv.first == "entry" || kv.second.is(Json::Array) || kv.second.is(Json::Object)) continue;
        what += (first ? "" : ", ") + kv.first + "=" + pyval(kv.second);
        first = false;
      }
    }
    o += fmt("  %s %2d. %s\n", s.destructive ? "!" : " ", n, s.title.c_str());
    o += "         " + what + "\n";
  }
  o += "\n! marks a step that erases or changes something that exists now.\n";
  return o;
}

}  // namespace dinst
