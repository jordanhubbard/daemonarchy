#include "apply.h"
#include "preflight.h"

#include <csignal>
#include <fcntl.h>
#include <sys/stat.h>
#include <filesystem>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <dirent.h>
#include <cstring>
#include <ctime>
#include <fstream>
#include <random>
#include <sstream>

#include "first_boot_step.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/dist.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/generation.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/hash.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/layout.h"
#include "pkgs/sysutils/daemonarchy-trace/trace.h"
#include "system/platform-boot/platform_boot.h"

namespace dinst {
namespace {

const char *STORE = "nix/store", *PROFILES = "nix/var/nix/profiles", *SETS = "nix/var/daemonarchy/sets";

std::string join(const std::string &a, const std::string &b) { return a.empty() ? b : (a.back() == '/' ? a + b : a + "/" + b); }

bool exists(const std::string &p) { struct stat st; return lstat(p.c_str(), &st) == 0; }
bool is_dir(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }
bool is_file(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode); }
bool is_link(const std::string &p) { struct stat st; return lstat(p.c_str(), &st) == 0 && S_ISLNK(st.st_mode); }

void make_dirs(const std::string &path) {
  if (path.empty() || is_dir(path)) return;
  size_t slash = path.rfind('/');
  if (slash != std::string::npos && slash > 0) make_dirs(path.substr(0, slash));
  if (mkdir(path.c_str(), 0777) != 0 && errno != EEXIST) throw StepError("cannot create " + path + ": " + strerror(errno));
}
std::string dirname_of(const std::string &p) { size_t s = p.rfind('/'); return s == std::string::npos ? "." : (s == 0 ? "/" : p.substr(0, s)); }
std::string basename_of(const std::string &p) { size_t s = p.rfind('/'); return s == std::string::npos ? p : p.substr(s + 1); }

std::string read_file(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw StepError("cannot read " + path);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

void atomic_write(const std::string &path, const std::string &data, mode_t mode = 0644) {
  make_dirs(dirname_of(path));
  std::string tmp = path + ".new-" + std::to_string(getpid());
  int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) throw StepError("cannot write " + tmp + ": " + strerror(errno));
  size_t off = 0;
  while (off < data.size()) {
    ssize_t n = write(fd, data.data() + off, data.size() - off);
    if (n < 0) { if (errno == EINTR) continue; close(fd); unlink(tmp.c_str()); throw StepError("write " + tmp + ": " + strerror(errno)); }
    off += (size_t)n;
  }
  fchmod(fd, mode);
  close(fd);
  if (rename(tmp.c_str(), path.c_str()) != 0) { unlink(tmp.c_str()); throw StepError("cannot rename " + tmp + ": " + strerror(errno)); }
}

void copy_file(const std::string &from, const std::string &to) {
  std::string data = read_file(from);
  std::ofstream o(to, std::ios::binary | std::ios::trunc);
  if (!o) throw StepError("cannot write " + to);
  o << data;
}

std::vector<std::string> list_dir(const std::string &d) {
  std::vector<std::string> out;
  if (DIR *p = opendir(d.c_str())) {
    while (dirent *e = readdir(p)) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) out.push_back(e->d_name);
    closedir(p);
  }
  std::sort(out.begin(), out.end());
  return out;
}

const std::string &S(const Json &p, const char *k) { return p.at(k).s; }
std::string opt_s(const Json &p, const char *k) { const Json *v = p.find(k); return v && v->is(Json::String) ? v->s : ""; }
std::vector<std::string> strs(const Json &p, const char *k) {
  std::vector<std::string> out;
  if (const Json *v = p.find(k)) for (auto &x : v->a) out.push_back(x.s);
  return out;
}
std::string set_dir(const std::string &target, const std::string &digest) { return join(join(target, SETS), digest); }

}  // namespace

std::vector<std::string> expand_sources(const std::vector<std::string> &specs) {
  std::vector<std::string> out;
  for (auto &s : specs) {
    if (s != "discover") { out.push_back(s); continue; }
    // peer discovery is a program of its own (//build/tools:daemonarchy-peer-discover): one base URL per line; none when it is absent
    FILE *p = popen("daemonarchy-peer-discover daemonarchy 2>/dev/null", "r");
    if (!p) continue;
    char line[1024];
    while (fgets(line, sizeof line, p)) {
      std::string u = line;
      while (!u.empty() && (u.back() == '\n' || u.back() == '\r')) u.pop_back();
      if (!u.empty()) out.push_back(u);
    }
    pclose(p);
  }
  if (out.empty()) throw StepError("no source for the set: the configuration lists none and discovery found no peer");
  return out;
}

namespace {

std::string status_for(Context &ctx) { auto it = ctx.facts.find("signature"); return it == ctx.facts.end() ? "" : it->second; }

// ------------------------------------------------------------------ handlers

std::string pi_payload(Context &ctx, std::string &product);

void h_preflight(Context &ctx, const Json &p) {
  if (ctx.machine != S(p, "arch")) throw StepError("this machine is " + ctx.machine + " but the plan is for " + S(p, "arch"));
  if (!exists(join(ctx.dev_root, S(p, "disk")))) throw StepError("the disk " + S(p, "disk") + " is not present");
  if (ctx.dev_root != "/dev") return;   // a test root or an image: the firmware of this host says nothing about it
  // Firmware rules before any partition is written: Secure Boot state, and the Apple radio firmware a MacBookPro16,1 needs.
  // TODO(verified-boot): no component verifies a signed Secure Boot payload on the 1.7 medium yet (the 1.6.x one was maintenance.py), so there is no
  // payload directory and the callback reports "not verified"; with Secure Boot enforcing, the install is refused until that component exists.
  PreflightResult r = hardware_preflight("", "", [](const std::string &) { return false; });
  for (auto &n : r.notes) ctx.say(n);
  if (!r.errors.empty()) throw StepError(r.errors[0]);
  std::string product;
  if (!pi_payload(ctx, product).empty()) ctx.say("Raspberry Pi firmware for " + product + " admitted from the medium");   // refuse a wrong board before any write
}

// The Raspberry Pi first-stage firmware the medium carries (platform-boot payload). The Pi's own boot ROM starts nothing from an EFI partition that
// lacks it (config.txt, RPI_EFI.fd, the device tree), so an installed disk without it never boots. Returns "" when this machine is not a Pi or the
// payload is absent; throws when the payload is for another board.
std::string pi_payload(Context &ctx, std::string &product) {
  if (ctx.machine != "aarch64") return "";
  hwprobe::Inputs in = hwprobe::collect_live();
  auto it = in.smbios.find("system.product");
  product = it == in.smbios.end() ? "" : it->second;
  if (!platform_boot::product_board(product)) return "";
  std::string bundle = join(ctx.medium_root, platform_boot::RELATIVE);
  if (!is_dir(bundle)) {
    ctx.tell("WARNING: this is a " + product + " but the installer medium carries no Raspberry Pi firmware; the installed disk will not boot on its own. Use the Raspberry Pi image of this release.");
    return "";
  }
  try {
    platform_boot::load(bundle, platform_boot::ABI, false, product);
  } catch (const platform_boot::Error &e) {
    throw StepError(e.what());
  }
  return bundle;
}

void h_capacity(Context &ctx, const Json &p) { capacity_check(join(ctx.dev_root, S(p, "disk")), p.at("size").i); }

void h_fetch(Context &ctx, const Json &p) {
  std::vector<std::string> keytexts = strs(p, "trusted_keys");
  bool allow = p.at("allow_unsigned_dev").b;
  try {
    dnix::Sources sources(expand_sources(strs(p, "sources")));
    dnix::Keys keys = dnix::Keys::parse(keytexts);
    Json sm = sources.manifest("sets", S(p, "set"));
    std::string status = dnix::set_signature_status(sm, S(p, "set"), keys, allow);
    if (status == "unverified") throw StepError("the set manifest carries no valid signature from a trusted key");
    Json manifests = jobj();
    int64_t total = 0;
    for (auto &d : sm.at("paths").a) {
      if (cancel_requested()) throw StepError("cancelled");
      Json m = sources.manifest("paths", d.s);
      dnix::check_path_manifest(m, status == "unsigned-dev" ? nullptr : &keys);   // the signature of every path, before any chunk is fetched
      total += m.at("narSize").i;
      manifests.set(d.s, m);
    }
    Json plan = jobj();
    plan.set("schema", jstr("daemonarchy/install-plan@1"));
    plan.set("packages", jint((int64_t)manifests.o.size()));
    plan.set("archives", jint((int64_t)manifests.o.size()));
    plan.set("download_bytes", jint(total));
    plan.set("installed_bytes", jint(total));
    ctx.event("@@plan " + plan.canonical());
    std::string out = set_dir(S(p, "target"), S(p, "set"));
    atomic_write(join(out, "set.json"), sm.canonical());
    atomic_write(join(out, "paths.json"), manifests.canonical());
    ctx.facts["signature"] = status;
    ctx.say("set " + sm.at("name").s + ": " + std::to_string(manifests.o.size()) + " paths, signature " + status);
    if (const Json *lic = sm.find("license"); lic && lic->is(Json::Object))
      if (const Json *w = lic->find("withheld"); w && w->is(Json::Array) && !w->a.empty()) {
        Json ev = jobj();
        ev.set("schema", jstr("daemonarchy/install-withheld@1"));
        std::vector<std::string> names;
        for (auto &e : w->a) if (e.is(Json::Object) && e.find("name") && e.at("name").is(Json::String)) names.push_back(e.at("name").s);
        ev.set("packages", jarr(names));
        ctx.event("@@withheld " + ev.canonical());
        ctx.say(std::to_string(names.size()) + " package(s) are not on this medium (licence: no redistribution); the user has to fetch them from their own source");
      }
  } catch (const StepError &) {
    throw;
  } catch (const dnix::Error &e) {
    throw StepError(e.what());
  }
}

Json read_paths(const std::string &target, const std::string &digest) { return Json::parse(read_file(join(set_dir(target, digest), "paths.json"))); }

std::vector<std::string> paths_of(const std::string &target, const std::string &digest) {
  std::vector<std::string> out;
  for (auto &kv : read_paths(target, digest).o) out.push_back(basename_of(kv.second.at("storePath").s));
  std::sort(out.begin(), out.end());
  return out;
}

void h_unpack(Context &ctx, const Json &p) {
  const std::string &target = S(p, "target");
  std::string store = join(target, STORE);
  for (auto &l : list_dir(store)) if (l.rfind(".dist-", 0) == 0) dnix::force_remove(join(store, l));   // a half-written path of an interrupted install
  try {
    dnix::Sources sources(expand_sources(strs(p, "sources")));
    std::vector<std::string> kt = ctx.config ? ctx.config->trusted_keys : std::vector<std::string>{};
    dnix::Keys keys = dnix::Keys::parse(kt);
    std::map<std::string, int64_t> sizes;
    int64_t total = 0, done = 0;
    for (auto &kv : read_paths(target, S(p, "set")).o) {
      sizes[basename_of(kv.second.at("storePath").s)] = kv.second.at("narSize").i;
      total += kv.second.at("narSize").i;
    }
    auto log = [&](const std::string &text) {
      if (cancel_requested()) throw StepError("cancelled");   // between paths: a half-written path is removed by the next run
      ctx.say(text);
      std::istringstream w(text);
      std::string a, b;
      w >> a >> b;
      if ((a == "unpack" || a == "skip") && sizes.count(b)) {   // a path finished: a measured counter
        done += sizes[b];
        Json e = jobj();
        e.set("schema", jstr("daemonarchy/installer-progress@1"));
        e.set("phase", jstr("install"));
        e.set("label", jstr("Unpacking"));
        e.set("current", jint(done));
        e.set("total", jint(total));
        e.set("unit", jstr("B"));
        ctx.event("@@progress " + e.canonical());
      }
    };
    dnix::UnpackResult r = dnix::unpack(S(p, "set"), sources, store, status_for(ctx) == "unsigned-dev" ? nullptr : &keys, log);
    ctx.tell("    " + std::to_string(r.paths) + " packages unpacked and checked, " + std::to_string(r.skipped) + " already present");
  } catch (const StepError &) {
    throw;
  } catch (const dnix::Error &e) {
    throw StepError(e.what());
  }
}

void h_layout(Context &ctx, const Json &p) {
  (void)ctx;
  const std::string &target = S(p, "target");
  try {
    std::vector<std::string> bases = paths_of(target, S(p, "set"));
    auto records = dnix::lay_out(join(target, STORE), bases, target, false);
    dnix::write_records(target, S(p, "set"), bases, records);
  } catch (const dnix::Error &e) {
    throw StepError(e.what());
  }
}

void h_generation(Context &ctx, const Json &p) {
  const std::string &target = S(p, "target");
  try {
    dnix::GenSet gs;
    gs.digest = S(p, "set");
    gs.bases = paths_of(target, gs.digest);
    Json sm = Json::parse(read_file(join(set_dir(target, gs.digest), "set.json")));
    gs.name = sm.at("name").s;
    gs.version = sm.at("version").s;
    int number = dnix::make_generation(target, S(p, "profile"), {gs});
    if (number != p.at("generation").i)
      throw StepError("this install expected generation " + std::to_string(p.at("generation").i) + " but the target has generation " + std::to_string(number));
    dnix::set_current(target, number);
    ctx.facts["generation"] = std::to_string(number);
  } catch (const dnix::Error &e) {
    throw StepError(e.what());
  }
}

const char *KERNEL_MODULES[] = {"opensolaris.ko", "zfs.ko"};

void h_boot_entry(Context &ctx, const Json &p) {
  const std::string &esp = S(p, "esp"), &target = S(p, "target");
  BootEntry entry;
  try { entry = parse_boot_entry(S(p, "entry")); } catch (const EntryError &e) { throw StepError(e.what()); }
  std::string kdir = join(join(target, "boot"), "kernel"), kernel = join(kdir, "kernel");
  const Json *kr = p.find("kernel_required");
  if (!is_file(kernel)) {
    if (!kr || !kr->is(Json::Bool) || kr->b) throw StepError("the set has no kernel (boot/kernel/kernel); a system without one cannot boot");
    ctx.say("no kernel in the set; entry written without one (test set)");
  }
  std::string gdir = dirname_of(join(esp, entry.kernel));
  make_dirs(gdir);
  std::vector<std::string> modules;
  if (is_file(kernel)) {
    copy_file(kernel, join(esp, entry.kernel));
    for (const char *m : KERNEL_MODULES)
      if (is_file(join(kdir, m))) {
        copy_file(join(kdir, m), join(gdir, m));
        modules.push_back(join(gdir, m).substr(esp.size() + (esp.back() == '/' ? 0 : 1)));
      }
  }
  entry.modules = modules;
  try { entry.check(); } catch (const EntryError &e) { throw StepError(e.what()); }
  atomic_write(join(esp, S(p, "entry_path")), entry.render());
  atomic_write(join(esp, S(p, "default_file")), S(p, "default") + "\n");
}

void h_interim_loader(Context &ctx, const Json &p) {
  const std::string &src = S(p, "source");
  if (src.rfind("medium:", 0) != 0) throw StepError("unknown loader source '" + src + "'");
  std::string rel = src.substr(7);
  while (!rel.empty() && rel[0] == '/') rel.erase(0, 1);
  std::string path = join(ctx.medium_root, rel);
  if (!is_file(path)) throw StepError("the installer medium has no " + src.substr(7) + " to install as the loader");
  make_dirs(dirname_of(S(p, "dest")));
  copy_file(path, S(p, "dest"));
  ctx.say("loader installed on the ESP: " + S(p, "dest"));
  // On a Raspberry Pi the same ESP also gets the first-stage firmware (platform-boot), read back after the copy.
  static const std::string tail = "/boot/efi/EFI/BOOT/BOOTAA64.EFI";
  const std::string &dest = S(p, "dest");
  if (ctx.dev_root == "/dev" && dest.size() > tail.size() && dest.compare(dest.size() - tail.size(), tail.size(), tail) == 0) {
    std::string product, bundle = pi_payload(ctx, product);
    if (!bundle.empty()) {
      try {
        platform_boot::install(bundle, dest.substr(0, dest.size() - tail.size()), platform_boot::ABI, false, product);
      } catch (const platform_boot::Error &e) {
        throw StepError(std::string("Raspberry Pi firmware: ") + e.what());
      }
      ctx.tell("Raspberry Pi firmware installed on the EFI partition for " + product);
    }
  }
}

void h_config(Context &ctx, const Json &p) {
  const InstallConfig &cfg = *ctx.config;
  const std::string &t = S(p, "target");
  std::string rc = "hostname=\"" + S(p, "hostname") + "\"\nzfs_enable=\"YES\"\n";
  if (cfg.network.mode == "dhcp") rc += "ifconfig_DEFAULT=\"SYNCDHCP\"\n";
  else if (cfg.network.mode == "wifi") {}   // the write-wifi step adds the radio's lines
  else rc += "ifconfig_" + cfg.network.interface + "=\"inet " + cfg.network.address + "\"\ndefaultrouter=\"" + cfg.network.gateway + "\"\n";
  atomic_write(join(t, "etc/rc.conf.local"), "# Written by the Daemonarchy installer.\n" + rc);
  atomic_write(join(t, "boot/loader.conf.local"),
               "# Written by the Daemonarchy installer. INTERIM: read by the 1.6 loader.\nzfs_load=\"YES\"\nvfs.root.mountfrom=\"zfs:" + cfg.pool + "/ROOT/" +
                   cfg.boot_environment + "\"\n");
  std::string fstab = "# Device\tMountpoint\tFStype\tOptions\tDump\tPass#\n/dev/gpt/" + S(p, "esp") + "\t/boot/efi\tmsdosfs\trw,noatime\t2\t2\n";
  if (!S(p, "swap").empty()) fstab += "/dev/gpt/" + S(p, "swap") + "\tnone\tswap\tsw\t0\t0\n";
  atomic_write(join(t, "etc/fstab"), fstab);
  if (!cfg.network.dns.empty()) {
    std::string r;
    for (auto &d : cfg.network.dns) r += "nameserver " + d + "\n";
    atomic_write(join(t, "etc/resolv.conf"), r);
  }
  std::string zone = join(join(t, "usr/share/zoneinfo"), S(p, "timezone"));
  if (is_file(zone)) {
    unlink(join(t, "etc/localtime").c_str());
    make_dirs(join(t, "etc"));
    copy_file(zone, join(t, "etc/localtime"));
  } else {
    ctx.say("zone " + S(p, "timezone") + " is not in the set; /etc/localtime left unset");
  }
  if (const Json *rec = p.find("record")) if (rec->is(Json::Object) && !rec->o.empty())   // which distribution is installed
    atomic_write(join(t, "var/db/daemonarchy/distribution.json"), rec->canonical() + "\n");
  if (!cfg.trusted_keys.empty()) {
    std::string k;
    for (size_t i = 0; i < cfg.trusted_keys.size(); i++) k += (i ? " " : "") + cfg.trusted_keys[i];
    atomic_write(join(t, "etc/nix/nix.conf"), "trusted-public-keys = " + k + "\n");
  }
}

void h_crash(Context &ctx, const Json &p) {
  (void)ctx;
  std::string d = join(S(p, "target"), "var/db/daemonarchy");
  Json s = jobj();
  s.set("format", jstr("daemonarchy-crash-reporting/1"));
  s.set("install_failures", jbool(p.at("install_failures").b));
  s.set("platform_success", jbool(p.at("platform_success").b));
  atomic_write(join(d, "crash-reporting.json"), s.canonical() + "\n", 0644);
  std::string q = join(d, "crash-queue");
  make_dirs(q);
  chmod(q.c_str(), 0700);   // CRASH-001: reports wait here until the user reviews them; nothing is filed
}

std::pair<int, int> uid_gid(const std::string &target, const std::string &name) {
  std::istringstream in([&] { try { return read_file(join(target, "etc/master.passwd")); } catch (const StepError &) { return std::string(); } }());
  std::string line;
  while (std::getline(in, line)) {
    std::vector<std::string> f;
    std::stringstream ss(line);
    std::string x;
    while (std::getline(ss, x, ':')) f.push_back(x);
    if (f.size() > 3 && f[0] == name) return {atoi(f[2].c_str()), atoi(f[3].c_str())};
  }
  throw StepError("account " + name + " was not created");
}

void h_accounts(Context &ctx, const Json &p) {
  const InstallConfig &cfg = *ctx.config;
  const std::string &t = S(p, "target");
  // pw(8) updates the databases with `pwd_mkdb -u`, which needs them to exist: build them from master.passwd first
  ctx.run({"pwd_mkdb", "-d", t + "/etc", "-p", t + "/etc/master.passwd"});
  if (!cfg.root_password_hash.empty()) ctx.run({"pw", "-R", t, "usermod", "root", "-H", "0"}, &cfg.root_password_hash);
  for (auto &a : cfg.accounts) {
    std::string groups;
    for (size_t i = 0; i < a.groups.size(); i++) groups += (i ? "," : "") + a.groups[i];
    std::vector<std::string> argv{"pw", "-R", t, "useradd", "-n", a.name, "-m", "-s", a.shell, "-G", groups};
    if (a.uid) { argv.push_back("-u"); argv.push_back(std::to_string(a.uid)); }
    if (!a.full_name.empty()) { argv.push_back("-c"); argv.push_back(a.full_name); }
    if (!a.password_hash.empty()) {
      argv.push_back("-H"); argv.push_back("0");
      ctx.run(argv, &a.password_hash);
    } else {
      argv.push_back("-h"); argv.push_back("-");
      ctx.run(argv);
    }
    if (!a.ssh_keys.empty()) {
      auto ug = uid_gid(t, a.name);
      std::string ssh = join(join(join(t, "home"), a.name), ".ssh");
      make_dirs(ssh);
      chmod(ssh.c_str(), 0700);
      std::string keys;
      for (auto &k : a.ssh_keys) keys += k + "\n";
      atomic_write(join(ssh, "authorized_keys"), keys, 0600);
      for (const std::string &path : {ssh, join(ssh, "authorized_keys")})
        if (chown(path.c_str(), (uid_t)ug.first, (gid_t)ug.second) != 0) throw StepError("chown " + path + ": " + strerror(errno));
    }
  }
}

void h_verify(Context &ctx, const Json &p) {
  (void)ctx;
  const std::string &t = S(p, "target");
  std::vector<std::string> problems = dnix::verify_records(t, join(t, STORE));
  if (!is_link(join(join(t, PROFILES), "system"))) problems.push_back("no system profile");
  std::string esp = join(join(t, "boot"), "efi");
  try {
    std::string name = read_file(join(esp, DEFAULT_FILE));
    while (!name.empty() && isspace((unsigned char)name.back())) name.pop_back();
    while (!name.empty() && isspace((unsigned char)name[0])) name.erase(0, 1);
    BootEntry entry = parse_boot_entry(read_file(join(join(esp, ENTRY_DIR), name)));
    if (entry.set_digest != S(p, "set")) problems.push_back("the boot entry names another set");
    std::vector<std::string> files{entry.kernel};
    files.insert(files.end(), entry.modules.begin(), entry.modules.end());
    for (auto &f : files) if (!is_file(join(esp, f))) problems.push_back("boot entry file missing on the ESP: " + f);
  } catch (const std::exception &e) {
    problems.push_back(std::string("boot entry: ") + e.what());
  }
  if (!problems.empty()) {
    std::string m;
    for (size_t i = 0; i < problems.size() && i < 10; i++) m += (i ? "; " : "") + problems[i];
    if (problems.size() > 10) m += " (and " + std::to_string(problems.size() - 10) + " more)";
    throw StepError(m);
  }
}

void h_migration_report(Context &ctx, const Json &p) {
  std::string d = join(S(p, "target"), "var/db/daemonarchy/migration");
  atomic_write(join(d, "source-report.txt"), S(p, "text"));
  atomic_write(join(d, "source-report.json"), p.at("survey").pretty() + "\n");
  ctx.say("survey written to " + d);
}

void h_verify_migration(Context &, const Json &p) {
  std::string t = S(p, "target"), problems;
  if (!is_file(join(join(t, "opt/daemonarchy"), S(p, "map")))) problems += "the monorepo at /opt/daemonarchy has no " + S(p, "map");
  if (!is_file(join(t, "usr/src/.daemonarchy-view"))) problems += "/usr/src is not a view of the monorepo (no .daemonarchy-view)";
  if (!is_file(join(t, "usr/ports/.daemonarchy-view"))) problems += "/usr/ports is not a view of the monorepo (no .daemonarchy-view)";
  for (auto &old : p.at("kept").a) {
    std::string rel = old.s.substr(old.s.find_first_not_of('/'));
    std::string dir = join(t, rel);
    struct stat st;
    bool ok = stat(dir.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
    if (ok) { std::error_code ec; ok = !std::filesystem::is_empty(dir, ec) && !ec; }
    if (!ok) problems += (problems.empty() ? "" : "; ") + std::string("the kept tree ") + old.s + " is missing or empty";
  }
  if (!problems.empty()) throw StepError(problems);
}

}  // namespace

void run_action(Context &ctx, const std::string &name, const Json &p) {
  if (name == "preflight") h_preflight(ctx, p);
  else if (name == "capacity-check") h_capacity(ctx, p);
  else if (name == "fetch-set") h_fetch(ctx, p);
  else if (name == "unpack-set") h_unpack(ctx, p);
  else if (name == "layout-files") h_layout(ctx, p);
  else if (name == "create-generation") h_generation(ctx, p);
  else if (name == "write-boot-entry") h_boot_entry(ctx, p);
  else if (name == "install-interim-loader") h_interim_loader(ctx, p);
  else if (name == "write-config") h_config(ctx, p);
  else if (name == "write-crash-settings") h_crash(ctx, p);
  else if (name == "write-first-boot") h_first_boot(ctx, p);
  else if (name == "write-wifi") h_wifi(ctx, p);
  else if (name == "export-debug-grant") h_debug_export(ctx, p);
  else if (name == "create-accounts") h_accounts(ctx, p);
  else if (name == "verify-install") h_verify(ctx, p);
  else if (name == "write-migration-report") h_migration_report(ctx, p);
  else if (name == "verify-migration") h_verify_migration(ctx, p);
  else throw StepError("no handler for action " + name);
}

// ------------------------------------------------------------------ context, capacity, exec

std::string machine_arch() {
#if defined(__x86_64__) || defined(__amd64__)
  return "amd64";
#else
  return "aarch64";
#endif
}

Context::Context() : machine(machine_arch()) {
  exec = [](const std::vector<std::string> &argv, const std::string *input) { default_exec_output(argv, input); };
}
void Context::run(const std::vector<std::string> &argv, const std::string *input) const { exec(argv, input); }
void Context::event(const std::string &line) const {
  if (!events) return;
  fputs(line.c_str(), events);
  fputc('\n', events);
  fflush(events);
}

std::string default_exec_output(const std::vector<std::string> &argv, const std::string *input) {
  int in[2] = {-1, -1}, out[2];
  if (pipe(out) != 0) throw StepError(std::string("pipe: ") + strerror(errno));
  if (input && pipe(in) != 0) throw StepError(std::string("pipe: ") + strerror(errno));
  pid_t pid = fork();
  if (pid < 0) throw StepError(std::string("fork: ") + strerror(errno));
  if (pid == 0) {
    if (input) dup2(in[0], 0); else { int n = open("/dev/null", O_RDONLY); dup2(n, 0); }
    dup2(out[1], 1);
    dup2(out[1], 2);
    for (int fd : {in[0], in[1], out[0], out[1]}) if (fd > 2) close(fd);
    std::vector<char *> a;
    for (auto &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    dprintf(2, "%s: %s\n", a[0], strerror(errno));
    _exit(127);
  }
  close(out[1]);
  if (input) {
    close(in[0]);
    size_t off = 0;
    while (off < input->size()) {
      ssize_t n = write(in[1], input->data() + off, input->size() - off);
      if (n < 0) { if (errno == EINTR) continue; break; }
      off += (size_t)n;
    }
    close(in[1]);
  }
  std::string text;
  char b[4096];
  ssize_t n;
  while ((n = read(out[0], b, sizeof b)) != 0) {
    if (n < 0) { if (errno == EINTR) continue; break; }
    text.append(b, (size_t)n);
  }
  close(out[0]);
  int st = 0;
  waitpid(pid, &st, 0);
  int rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
  if (rc) {
    std::string tail = text.size() > 400 ? text.substr(text.size() - 400) : text;
    while (!tail.empty() && isspace((unsigned char)tail.back())) tail.pop_back();
    while (!tail.empty() && isspace((unsigned char)tail[0])) tail.erase(0, 1);
    std::string head;
    for (size_t i = 0; i < argv.size() && i < 3; i++) head += (i ? " " : "") + argv[i];
    throw StepError(head + " exited " + std::to_string(rc) + ": " + tail);
  }
  return text;
}

void capacity_check(const std::string &path, int64_t size) {
  const int POINTS = 16;
  int64_t mib = size / MIB;
  if (mib < 2) throw StepError("cannot use a disk of " + std::to_string(size) + " bytes");
  std::vector<int64_t> offs;
  for (int i = 0; i < POINTS; i++) offs.push_back((mib - 1) * i / (POINTS - 1));
  std::random_device rd;
  std::mt19937_64 rng(((uint64_t)rd() << 32) ^ rd() ^ (uint64_t)time(nullptr));
  std::vector<std::string> marks;
  for (int i = 0; i < POINTS; i++) {
    std::string m = "daemonarchy capacity check " + std::to_string(offs[i]) + " " + std::to_string(i) + "\n";
    m.resize((size_t)MIB);
    for (size_t k = m.find('\n') + 1; k + 8 <= m.size(); k += 8) { uint64_t r = rng(); memcpy(&m[k], &r, 8); }
    marks.push_back(m);
  }
  int fd = open(path.c_str(), O_RDWR);
  if (fd < 0) throw StepError(std::string(strerror(errno)) + ": '" + path + "'");
  struct Closer { int fd; ~Closer() { close(fd); } } closer{fd};
  for (int i = 0; i < POINTS; i++)
    if (pwrite(fd, marks[i].data(), (size_t)MIB, (off_t)(offs[i] * MIB)) != (ssize_t)MIB)
      throw StepError("a write at " + std::to_string(offs[i] / 1024) + " GiB was short");
  fsync(fd);
  std::string buf((size_t)MIB, '\0');
  for (int i = 0; i < POINTS; i++)
    if (pread(fd, &buf[0], (size_t)MIB, (off_t)(offs[i] * MIB)) != (ssize_t)MIB || buf != marks[i])
      throw StepError(basename_of(path) + " reports " + std::to_string(size / 1000000000) + " GB, but data written " + std::to_string(offs[i] / 1024) +
                      " GiB into it did not read back; it is probably counterfeit or failing");
}

std::string plan_digest(const Plan &plan) {
  std::string j = plan_json(plan);
  return dnix::hex(dnix::sha256(j.data(), j.size()));
}

// ------------------------------------------------------------------ runner

namespace {
volatile sig_atomic_t g_cancel = 0;
void on_cancel_signal(int) { g_cancel = 1; }
}  // namespace

void request_cancel() { g_cancel = 1; }
bool cancel_requested() { return g_cancel != 0; }
void reset_cancel() { g_cancel = 0; }
void install_cancel_handlers() {
  struct sigaction sa;
  memset(&sa, 0, sizeof sa);
  sa.sa_handler = on_cancel_signal;
  sigemptyset(&sa.sa_mask);
  sigaction(SIGTERM, &sa, nullptr);
  sigaction(SIGINT, &sa, nullptr);
}

void Runner::save(const std::string &digest, const std::vector<std::string> &done, const std::string &current) const {
  if (ctx_.state_path.empty()) return;
  Json j = jobj();
  j.set("plan", jstr(digest));
  j.set("done", jarr(done));
  if (!current.empty()) j.set("current", jstr(current));
  atomic_write(ctx_.state_path, j.canonical());
}

Runner::Journal Runner::load(const std::string &digest) const {
  Journal out;
  try {
    Json st = Json::parse(read_file(ctx_.state_path));
    if (st.at("plan").s != digest) return {};
    for (auto &x : st.at("done").a) out.done.push_back(x.s);
    if (const Json *c = st.find("current")) if (c->is(Json::String)) out.current = c->s;
    return out;
  } catch (const std::exception &) {
    return {};
  }
}

std::vector<std::string> Runner::undo_steps(const Plan &plan, const std::vector<std::string> &ids) const {
  std::vector<std::string> errors;
  std::map<std::string, const Step *> by_id;
  for (auto &s : plan.steps) by_id[s.id] = &s;
  for (auto it = ids.rbegin(); it != ids.rend(); ++it) {
    auto f = by_id.find(*it);
    if (f == by_id.end()) continue;
    auto &undo = f->second->undo;
    for (auto u = undo.rbegin(); u != undo.rend(); ++u) {
      try {
        ctx_.run(*u);
      } catch (const std::exception &e) {   // keep undoing: one command that fails must not leave the rest in place
        std::string head;
        for (size_t i = 0; i < u->size() && i < 3; i++) head += (i ? " " : "") + (*u)[i];
        errors.push_back(head + ": " + e.what());
      }
    }
  }
  return errors;
}

namespace {
// The installation trace (daemonarchy-trace): phases and steps by their fixed ids, with durations; the sampler runs beside the install on the real
// medium. $DAEMONARCHY_TRACE_FILE names the file, else it is the journal's name with .trace.jsonl; no journal and no variable: no trace.
// A resumed run appends. Diagnostics: the small status files on the target, once its file systems are mounted (phase install on).
struct RunTrace {
  dtrace::Trace tr;
  dtrace::Diagnostics diag;
  int sampler = 0, status = 1;   // the exit status the trace records; set to 0 or 3 where the run ends
  RunTrace(const Context &c, bool resume) {
    const char *e = getenv("DAEMONARCHY_TRACE_FILE");
    std::string path = e && *e ? e : c.state_path.empty() ? "" : c.state_path + ".trace.jsonl";
    if (path.empty() || !tr.open(path, resume)) return;
    const char *off = getenv("DAEMONARCHY_TRACE_SAMPLER");
    if (c.dev_root == "/dev" && !(off && std::string(off) == "0")) sampler = dtrace::start_sampler_child(path, tr.start_us());
  }
  ~RunTrace() { tr.finish(status); dtrace::stop_child(sampler); }
  void phase(const Step &s, const std::string &name) {
    tr.phase(name);
    if (name == "start" || name == "disk") return;
    if (diag.ready()) { diag.phase(name); return; }
    if (const Json *t = s.params.find("target")) if (t->is(Json::String)) diag.begin(t->s);
  }
};
}  // namespace

int Runner::run(const Plan &plan, bool resume) {
  RunTrace rt(ctx_, resume);
  std::string digest = plan_digest(plan);
  Journal j = resume && !ctx_.state_path.empty() ? load(digest) : Journal{};
  std::vector<std::string> done = j.done;
  if (!j.current.empty() && std::find(done.begin(), done.end(), j.current) == done.end()) {
    // the step that was running when the install was cancelled or killed may be half done: undo it, then run it again
    ctx_.say("undoing the interrupted step " + j.current);
    undo_steps(plan, {j.current});
  }
  std::string phase, stage;
  static const std::vector<std::pair<std::string, std::string>> PHASES = {
      {"start", "Checking the machine and the installation set"},
      {"disk", "Partitioning the disk, creating the ZFS pool and file systems"},
      {"install", "Installing the packages"},
      {"loader", "Boot setup: loader on the ESP, boot entry, UEFI boot order"},
      {"config", "Configuring the system"},
      {"user", "Creating the accounts"},
      {"finish", "Verifying the installed system"}};
  auto phase_label = [&](const std::string &ph) {
    size_t n = 0;
    for (auto &st : plan.steps) { (void)st; }
    for (size_t i = 0; i < PHASES.size(); i++) if (PHASES[i].first == ph) { n = i + 1; return "[" + std::to_string(n) + "/" + std::to_string(PHASES.size()) + "] " + PHASES[i].second; }
    return "[-] " + ph;
  };
  emit("@@target disk " + plan.disk);
  emit("@@target pool " + plan.summary.at("pool").s);
  for (auto &step : plan.steps) {
    if (std::find(done.begin(), done.end(), step.id) != done.end()) continue;
    if (cancel_requested()) { rt.status = 3; emit("@@cancelled " + step.id); throw InstallCancelled(step.id); }
    if (step.phase != phase) {
      if (!phase.empty()) ctx_.tell("    done");
      phase = step.phase; emit("@@phase " + phase); ctx_.tell(phase_label(phase)); rt.phase(step, phase);
    }
    if (step.stage != stage) { stage = step.stage; emit("@@step " + stage + " " + std::to_string((long long)time(nullptr))); }
    ctx_.say(step.title);
    save(digest, done, step.id);
    rt.tr.begin(step.id);
    try {
      if (step.kind == "exec") ctx_.run(step.argv);
      else run_action(ctx_, step.name, step.params);
    } catch (const std::exception &e) {   // a failed step of any kind ends the install; the cause is reported as it is
      rt.tr.end(step.id, 1);
      if (cancel_requested()) { rt.status = 3; emit("@@cancelled " + step.id); throw InstallCancelled(step.id); }   // the journal keeps the step as current
      rt.diag.result("failed", 1);
      emit("@@failed " + step.id);
      ctx_.tell("    FAILED in the step \"" + step.title + "\": " + e.what());
      throw fail(plan, done, step, e.what());
    }
    rt.tr.end(step.id, 0);
    if (step.id == "verify") rt.diag.result("complete", 0);   // before the pool is exported: the target is still mounted
    done.push_back(step.id);
    save(digest, done);
  }
  rt.status = 0;
  if (!phase.empty()) ctx_.tell("    done");
  if (!ctx_.state_path.empty()) unlink(ctx_.state_path.c_str());
  return (int)done.size();
}

int Runner::rollback(const Plan &plan) {
  Journal j = ctx_.state_path.empty() ? Journal{} : load(plan_digest(plan));
  std::vector<std::string> ids = j.done;
  if (!j.current.empty() && std::find(ids.begin(), ids.end(), j.current) == ids.end()) ids.push_back(j.current);
  std::vector<std::string> errors = undo_steps(plan, ids);
  if (!ctx_.state_path.empty()) unlink(ctx_.state_path.c_str());
  emit("@@rolledback " + std::to_string(ids.size()));
  if (!errors.empty()) throw InstallFailed("rollback", "an undo command failed", false, errors);
  return (int)ids.size();
}

InstallFailed Runner::fail(const Plan &plan, const std::vector<std::string> &done, const Step &step, const std::string &error) const {
  std::string reason = error.empty() ? "error" : error;
  if (ctx_.keep_on_failure) return InstallFailed(step.id, reason, false);
  std::vector<std::string> errors = undo_steps(plan, done);
  if (!ctx_.state_path.empty()) unlink(ctx_.state_path.c_str());
  return InstallFailed(step.id, reason, errors.empty(), errors);
}

}  // namespace dinst
