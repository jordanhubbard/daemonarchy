#include "e2e.h"

#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;
using dnix::Json;

namespace e2e {

// ---------------------------------------------------------------- small helpers

static Json jstr(const std::string &s) { Json j; j.type = Json::String; j.s = s; return j; }
static Json jint(int64_t i) { Json j; j.type = Json::Int; j.i = i; return j; }
static Json jbool(bool b) { Json j; j.type = Json::Bool; j.b = b; return j; }
static Json jarr() { Json j; j.type = Json::Array; return j; }
static Json jobj() { Json j; j.type = Json::Object; return j; }

std::string replace_all(std::string s, const std::string &from, const std::string &to) {
  if (from.empty()) return s;
  for (size_t p = 0; (p = s.find(from, p)) != std::string::npos; p += to.size()) s.replace(p, from.size(), to);
  return s;
}

std::string py_repr(const std::string &s) {
  std::string o = "'";
  for (char c : s) {
    if (c == '\\') o += "\\\\";
    else if (c == '\'') o += "\\'";
    else if (c == '\n') o += "\\n";
    else if (c == '\t') o += "\\t";
    else if (c == '\r') o += "\\r";
    else o += c;
  }
  return o + "'";
}

static std::string strip(const std::string &s) {
  size_t b = s.find_first_not_of(" \t\r\n"), e = s.find_last_not_of(" \t\r\n");
  return b == std::string::npos ? "" : s.substr(b, e - b + 1);
}

static std::string slurp(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw std::runtime_error("cannot read " + path);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

static void spit(const std::string &path, const std::string &data) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) throw std::runtime_error("cannot write " + path);
  f << data;
}

static std::string absp(const std::string &p) { return fs::absolute(p).lexically_normal().string(); }

static std::string join(const std::vector<std::string> &v, const std::string &sep) {
  std::string o;
  for (size_t i = 0; i < v.size(); i++) o += (i ? sep : "") + v[i];
  return o;
}

static void err(const std::string &s) { fflush(stdout); fprintf(stderr, "%s\n", s.c_str()); fflush(stderr); }
static void out(const std::string &s) { printf("%s\n", s.c_str()); fflush(stdout); }

struct Exit { int code; };    // sys.exit(message)
[[noreturn]] static void die(const std::string &msg) { err(msg); throw Exit{1}; }

// ---------------------------------------------------------------- processes

enum Stderr { Inherit, Merge, Null };
struct Res { int rc = 0; std::string out; };

static pid_t spawn(const std::vector<std::string> &argv, int out_fd, int err_fd, int in_fd = -1) {
  fflush(nullptr);
  pid_t pid = fork();
  if (pid < 0) throw std::runtime_error("fork failed");
  if (pid == 0) {
    if (in_fd >= 0) dup2(in_fd, 0);
    if (out_fd >= 0) dup2(out_fd, 1);
    if (err_fd >= 0) dup2(err_fd, 2);
    std::vector<char *> av;
    for (auto &s : argv) av.push_back(const_cast<char *>(s.c_str()));
    av.push_back(nullptr);
    execvp(av[0], av.data());
    fprintf(stderr, "%s: %s\n", argv[0].c_str(), strerror(errno));
    _exit(127);
  }
  return pid;
}

static int status_code(int st) { return WIFEXITED(st) ? WEXITSTATUS(st) : -WTERMSIG(st); }

// Run and wait; stdout captured when cap is set; stdin fed from `input` when given.
static Res run_proc(const std::vector<std::string> &argv, bool cap, Stderr se = Inherit, const std::string *input = nullptr) {
  int po[2] = {-1, -1}, pi[2] = {-1, -1};
  if (cap && pipe(po)) throw std::runtime_error("pipe failed");
  if (input && pipe(pi)) throw std::runtime_error("pipe failed");
  int nullfd = se == Null ? open("/dev/null", O_WRONLY) : -1;
  int errfd = se == Merge ? po[1] : se == Null ? nullfd : -1;
  pid_t pid = spawn(argv, cap ? po[1] : -1, errfd, input ? pi[0] : -1);
  if (cap) close(po[1]);
  if (input) {
    close(pi[0]);
    size_t off = 0;
    while (off < input->size()) {
      ssize_t w = write(pi[1], input->data() + off, input->size() - off);
      if (w <= 0) break;
      off += w;
    }
    close(pi[1]);
  }
  if (nullfd >= 0) close(nullfd);
  Res r;
  if (cap) {
    char buf[4096];
    ssize_t n;
    while ((n = read(po[0], buf, sizeof buf)) > 0) r.out.append(buf, n);
    close(po[0]);
  }
  int st = 0;
  waitpid(pid, &st, 0);
  r.rc = status_code(st);
  return r;
}

// run(): "+ argv" on stderr, then check=True.
static Res run_checked(const std::vector<std::string> &argv, bool cap = false) {
  err("+ " + join(argv, " "));
  Res r = run_proc(argv, cap);
  if (r.rc) throw std::runtime_error("Command '" + join(argv, " ") + "' returned non-zero exit status " + std::to_string(r.rc));
  return r;
}

// sh(): stdout and stderr merged, raises with the output on failure.
static std::string sh(const std::vector<std::string> &argv, bool check = true) {
  err("+ " + join(argv, " "));
  Res r = run_proc(argv, true, Merge);
  if (check && r.rc) throw std::runtime_error(join(argv, " ") + ": " + strip(r.out));
  return r.out;
}

// ---------------------------------------------------------------- options

static Opt O(const char *n, const char *def = "") { Opt o; o.name = n; o.def = def; return o; }
static Opt R(const char *n) { Opt o; o.name = n; o.required = true; return o; }
static Opt F(const char *n) { Opt o; o.name = n; o.flag = true; return o; }
static Opt I(const char *n, const char *def) { Opt o; o.name = n; o.def = def; o.integer = true; return o; }
static Opt C(Opt o, std::vector<std::string> c) { o.choices = std::move(c); return o; }
static Opt L(const char *n) { Opt o; o.name = n; o.repeat = true; return o; }

const std::vector<Opt> &verb_options(const std::string &verb) {
  static struct utsname u;
  static bool got = (uname(&u), true);
  (void)got;
  static const std::vector<std::string> arches = {"amd64", "aarch64"};
  static const std::map<std::string, std::vector<Opt>> table = {
      {"mkset", {O("src", "/"), R("out"), L("extra-store"), O("monorepo")}},
      {"sign", {R("dist"), O("store"), R("out"), O("manifest", "base"), O("arch", u.machine)}},
      {"install", {R("dist"), R("image"), I("size-gib", "12"), O("pool", "e2epool"), O("hostname", "e2e-test"), O("altroot", "/mnt/e2e"),
                   C(R("arch"), arches), I("ram-mib", "4096"), C(O("source", "none"), {"none", "set", "git"}),
                   O("git-url", "https://github.com/jordanhubbard/daemonarchy.git"), F("real"), F("check"), F("tamper"), F("keep"),
                   R("engine"), F("host-loader"), O("firstboot-script"), O("farmd"), O("job", "e2e-install"), I("cancel-after-steps", "0")}},
      {"migrate-test", {R("dist"), R("image"), O("pool", "e2epool"), O("altroot", "/mnt/e2e"), C(R("arch"), arches), R("engine")}},
      {"boot", {R("image"), C(R("arch"), arches), O("hostname", "e2e-test"), R("log"), I("timeout", "300"), O("expect"), O("qemu"),
                R("fw-code"), R("fw-vars"), O("accel"), O("cpu", "max"), I("mem", "2048")}},
  };
  static const std::vector<Opt> none;
  auto it = table.find(verb);
  return it == table.end() ? none : it->second;
}

Args parse_args(const std::vector<std::string> &argv) {
  Args a;
  if (argv.empty()) throw UsageError("the following arguments are required: verb");
  a.verb = argv[0];
  const auto &opts = verb_options(a.verb);
  if (opts.empty()) throw UsageError("argument verb: invalid choice: " + py_repr(a.verb) + " (choose from 'mkset', 'sign', 'install', 'migrate-test', 'boot')");
  for (auto &o : opts) if (!o.flag && !o.repeat) a.v[o.name] = o.def;
  std::set<std::string> seen;
  for (size_t i = 1; i < argv.size(); i++) {
    std::string t = argv[i], val;
    bool inline_val = false;
    if (t.rfind("--", 0) != 0) throw UsageError("unrecognized arguments: " + t);
    size_t eq = t.find('=');
    if (eq != std::string::npos) { val = t.substr(eq + 1); t = t.substr(0, eq); inline_val = true; }
    std::string name = t.substr(2);
    auto it = std::find_if(opts.begin(), opts.end(), [&](const Opt &o) { return o.name == name; });
    if (it == opts.end()) throw UsageError("unrecognized arguments: " + argv[i]);
    seen.insert(name);
    if (it->flag) { a.flags.insert(name); continue; }
    if (!inline_val) {
      if (i + 1 >= argv.size() || argv[i + 1].rfind("--", 0) == 0) throw UsageError("argument --" + name + ": expected one argument");
      val = argv[++i];
    }
    if (it->integer) {
      char *end = nullptr;
      strtol(val.c_str(), &end, 10);
      if (val.empty() || *end) throw UsageError("argument --" + name + ": invalid int value: " + py_repr(val));
    }
    if (!it->choices.empty() && std::find(it->choices.begin(), it->choices.end(), val) == it->choices.end())
      throw UsageError("argument --" + name + ": invalid choice: " + py_repr(val));
    if (it->repeat) a.list[name].push_back(val); else a.v[name] = val;
  }
  std::string missing;
  for (auto &o : opts) if (o.required && !seen.count(o.name)) missing += (missing.empty() ? "" : ", ") + std::string("--") + o.name;
  if (!missing.empty()) throw UsageError("the following arguments are required: " + missing);
  return a;
}

// ---------------------------------------------------------------- pure parts

std::string host_arch(const std::string &m) {
  if (m == "x86_64" || m == "amd64") return "amd64";
  if (m == "aarch64" || m == "arm64") return "aarch64";
  return "";
}

std::vector<std::string> boot_argv(const Args &a, const std::string &log) {
  const std::string drive = "file=" + a.s("image") + ",if=virtio,format=raw";
  std::vector<std::string> v;
  if (a.s("arch") == "amd64") {
    v = {a.has("qemu") ? a.s("qemu") : "qemu-system-x86_64", "-machine", "q35", "-m", a.s("mem"), "-smp", "2", "-display", "none", "-monitor", "none",
         "-serial", "file:" + log, "-drive", "if=pflash,format=raw,readonly=on,file=" + a.s("fw-code"),
         "-drive", "if=pflash,format=raw,file=" + a.s("fw-vars"), "-drive", drive, "-netdev", "user,id=n0", "-device", "virtio-net-pci,netdev=n0"};
  } else {
    v = {a.has("qemu") ? a.s("qemu") : "qemu-system-aarch64", "-machine", "virt,gic-version=3", "-cpu", a.s("cpu"), "-m", a.s("mem"), "-smp", "2",
         "-display", "none", "-monitor", "none", "-serial", "file:" + log, "-drive", "if=pflash,format=raw,readonly=on,file=" + a.s("fw-code"),
         "-drive", "if=pflash,format=raw,file=" + a.s("fw-vars"), "-drive", drive, "-netdev", "user,id=n0", "-device", "virtio-net-pci,netdev=n0"};
  }
  if (a.has("accel")) { v.push_back("-accel"); v.push_back(a.s("accel")); }
  return v;
}

static std::string re_escape(const std::string &s) {
  std::string o;
  for (char c : s) {
    if (!(isalnum((unsigned char)c) || c == '_')) o += '\\';
    o += c;
  }
  return o;
}

std::string banner_pattern(const std::string &arch, const std::string &hostname) {
  return "FreeBSD/" + std::string(arch == "aarch64" ? "arm64" : arch) + " \\(" + re_escape(hostname) + "\\) \\(ttyu0\\)";
}

bool banner_ok(const std::string &text, const Args &a) {
  std::regex banner(banner_pattern(a.s("arch"), a.s("hostname")));
  if (!std::regex_search(text, banner) || text.find("login:") == std::string::npos) return false;
  return !a.has("expect") || std::regex_search(text, std::regex(a.s("expect")));
}

std::vector<std::string> extra_packages(const std::vector<std::string> &dirs) {
  std::vector<std::string> o;
  for (auto &d : dirs) {
    std::vector<std::string> names;
    for (auto &e : fs::directory_iterator(d)) names.push_back(e.path().filename().string());
    std::sort(names.begin(), names.end());
    for (auto &n : names) {
      fs::path p = fs::path(d) / n;
      if (fs::is_regular_file(p / "nix-support" / "install-manifest")) o.push_back(absp(p.string()));
    }
  }
  return o;
}

std::vector<std::pair<std::string, int>> expected_files(const std::vector<std::string> &packages) {
  std::vector<std::pair<std::string, int>> rows;
  for (auto &p : packages) {
    std::istringstream in(slurp(p + "/nix-support/install-manifest"));
    std::string line;
    while (std::getline(in, line)) {
      std::istringstream ls(line);
      std::vector<std::string> t;
      for (std::string w; ls >> w;) t.push_back(w);
      if (t.size() == 4 && t[0] == "f") rows.push_back({t[3], (int)strtol(t[2].c_str(), nullptr, 8)});
    }
  }
  std::sort(rows.begin(), rows.end());
  return rows;
}

Json install_config(const Args &a, const std::string &key, const std::string &mdigest, const std::string &hash, const std::string &sdigest) {
  Json c = jobj(), crash = jobj();
  crash.set("install_failures", jbool(true));
  c.set("disk", Json());
  c.set("profile", jstr(""));
  c.set("manifest", jstr(mdigest));
  c.set("confirm_erase", Json());
  c.set("hostname", jstr(a.s("hostname")));
  c.set("timezone", jstr("UTC"));
  c.set("pool", jstr(a.s("pool")));
  c.set("esp_mib", jint(512));
  c.set("swap_mib", jint(0));
  c.set("root_password_hash", jstr(hash));
  Json src = jarr(), keys = jarr();
  src.a.push_back(jstr(absp(a.s("dist"))));
  keys.a.push_back(jstr(key));
  c.set("sources", src);
  c.set("trusted_keys", keys);
  c.set("crash_reporting", crash);
  if (a.s("source") == "set") { c.set("source", jstr("set")); c.set("source_set", jstr(sdigest)); }
  else if (a.s("source") == "git") { c.set("source", jstr("git")); c.set("source_git", jstr(a.s("git-url"))); }
  return c;
}

// ---------------------------------------------------------------- pool helpers

static void import_pool(const Args &a) {
  sh({"zpool", "import", "-f", "-N", "-R", a.s("altroot"), a.s("pool")});
  sh({"zfs", "mount", a.s("pool") + "/ROOT/default"});
}

static std::vector<std::string> words(const std::string &s) {
  std::vector<std::string> v;
  std::istringstream is(s);
  for (std::string w; is >> w;) v.push_back(w);
  return v;
}

static void export_pool(const Args &a) {
  auto ds = words(sh({"zfs", "list", "-H", "-o", "name", "-r", a.s("pool")}));
  std::reverse(ds.begin(), ds.end());
  for (auto &d : ds) sh({"zfs", "unmount", d}, false);
  sh({"zpool", "export", a.s("pool")});
}

// Run body between import and export of the pool.
template <class F> static int with_pool(const Args &a, F body) {
  import_pool(a);
  int rc;
  try { rc = body(); } catch (...) { try { export_pool(a); } catch (...) {} throw; }
  export_pool(a);
  return rc;
}

static int place_host_loader(const Args &a) {
  static const char *files[] = {"boot/lua", "boot/defaults", "boot/device.hints"};
  return with_pool(a, [&] {
    for (const char *rel : files) {
      fs::path src = fs::path("/") / rel, dst = fs::path(a.s("altroot")) / rel;
      if (!fs::exists(src)) { err("host loader: " + src.string() + " is missing on this host"); return 1; }
      if (fs::is_directory(src)) fs::copy(src, dst, fs::copy_options::recursive | fs::copy_options::overwrite_existing | fs::copy_options::copy_symlinks);
      else fs::copy_file(src, dst, fs::copy_options::overwrite_existing);
    }
    out("HOST LOADER (test only): copied boot/lua, boot/defaults, boot/device.hints from this host into the test image; this is not the product loader");
    return 0;
  });
}

static int place_firstboot(const Args &a) {
  return with_pool(a, [&] {
    std::string dest = a.s("altroot") + "/etc/rc.d/e2e_firstboot";
    fs::copy_file(a.s("firstboot-script"), dest, fs::copy_options::overwrite_existing);
    chmod(dest.c_str(), 0555);
    fs::create_directories(a.s("altroot") + "/etc/rc.conf.d");
    spit(a.s("altroot") + "/etc/rc.conf.d/e2e_firstboot", "e2e_firstboot_enable=\"YES\"\n");
    out("first-boot script placed: " + dest);
    return 0;
  });
}

static std::vector<std::string> git_clean(const std::string &altroot) {
  std::string src = altroot + "/usr/src";
  if (!fs::is_directory(src + "/.git")) { out("MISSING usr/src/.git"); return {"no .git in the installed tree"}; }
  Res st = run_proc({"git", "-c", "safe.directory=*", "-C", src, "status", "--porcelain", "--untracked-files=all"}, true, Merge);
  std::string ex = slurp(src + "/.git/info/exclude");
  bool block = ex.find("BEGIN daemonarchy compat links") != std::string::npos;
  out("git status --porcelain: " + py_repr(st.out) + " (rc " + std::to_string(st.rc) + "); exclude block " + (block ? "present" : "MISSING"));
  std::vector<std::string> bad;
  if (st.rc || !strip(st.out).empty()) bad.push_back("git status not clean");
  if (!block) bad.push_back("exclude block missing");
  return bad;
}

static std::vector<std::string> check_extra(const Args &a) {
  std::string path = a.s("dist") + "/../extra-files.json";
  if (!fs::exists(path)) return {};
  Json rows = Json::parse(slurp(path));
  std::vector<std::string> problems;
  int seen = 0;
  for (auto &r : rows.a) {
    const std::string &dest = r.a.at(0).s;
    int mode = (int)r.a.at(1).i;
    std::string p = a.s("altroot") + "/" + dest;
    struct stat sb;
    if (!fs::is_regular_file(p) || stat(p.c_str(), &sb) || (int)(sb.st_mode & 07777) != mode) {
      char m[16];
      snprintf(m, sizeof m, "%04o", mode);
      problems.push_back(dest + " (want " + m + ")");
    } else seen++;
  }
  out("bazel-built files: " + std::to_string(seen) + " of " + std::to_string(rows.a.size()) + " present with their modes");
  std::string dnix = a.s("altroot") + "/usr/bin/dnix_cli";
  struct utsname u;
  uname(&u);
  if (fs::is_regular_file(dnix) && host_arch(u.machine) == a.s("arch")) {
    sh({"zfs", "mount", a.s("pool") + "/nix"}, false);
    Res r = run_proc({dnix, "check", "--root", a.s("altroot")}, true, Merge);
    out("installed dnix check: " + strip(r.out));
    if (r.rc) problems.push_back("dnix check");
  }
  return problems;
}

static int check_install(const Args &a) {
  std::vector<std::string> problems;
  import_pool(a);
  try {
    const bool src = a.s("source") != "none";
    if (src) sh({"zfs", "mount", a.s("pool") + "/monorepo"});
    out(sh({"zfs", "list", "-o", "name,mountpoint,canmount,mounted", "-r", a.s("pool")}));
    std::vector<std::string> want;
    if (src) {
      want = {"usr/src/build/fetch/taxonomy-map.tsv", (a.s("source") == "set" && !a.f("real")) ? "usr/src/README" : "usr/src/README.md"};
      for (const char *link : {"usr/ports/security/opendoas", "usr/src/usr.bin/apply"}) {
        std::string p = a.s("altroot") + "/" + link;
        bool isl = fs::is_symlink(p);
        out(std::string(link) + " -> " + (isl ? fs::read_symlink(p).string() : "MISSING"));
        if (!isl) problems.push_back(link);
      }
      long n = 0;
      std::error_code ec;
      for (fs::recursive_directory_iterator it(a.s("altroot") + "/usr/ports", ec), end; !ec && it != end; it.increment(ec)) {
        if (it->is_symlink() ? fs::is_directory(it->path(), ec) : it->is_directory(ec)) continue;
        n++;
      }
      out("links under usr/ports: " + std::to_string(n));
      for (auto &p : git_clean(a.s("altroot"))) problems.push_back(p);
    }
    for (auto &p : check_extra(a)) problems.push_back(p);
    want.push_back("var/db/daemonarchy/distribution.json");
    for (auto &rel : want) {
      bool ok = fs::is_regular_file(a.s("altroot") + "/" + rel);
      out(std::string(ok ? "present" : "MISSING") + " " + rel);
      if (!ok) problems.push_back(rel);
    }
    auto names = words(sh({"zfs", "list", "-H", "-o", "name", "-r", a.s("pool")}));
    bool has = std::find(names.begin(), names.end(), a.s("pool") + "/monorepo") != names.end();
    if (has != src) problems.push_back(std::string("monorepo dataset presence is ") + (has ? "True" : "False"));
  } catch (...) { try { export_pool(a); } catch (...) {} throw; }
  export_pool(a);
  if (!problems.empty()) { err("CHECK FAILED: " + join(problems, ", ")); return 1; }
  out("CHECK OK");
  return 0;
}

// ---------------------------------------------------------------- install

static std::string unusable_hash() {
  unsigned char b[32];
  FILE *f = fopen("/dev/urandom", "rb");
  if (!f || fread(b, 1, sizeof b, f) != sizeof b) throw std::runtime_error("no random bytes");
  fclose(f);
  std::string hex;
  char t[3];
  for (unsigned char c : b) { snprintf(t, sizeof t, "%02x", c); hex += t; }
  Res r = run_proc({"openssl", "passwd", "-6", "-stdin"}, true, Inherit, &hex);
  if (r.rc) throw std::runtime_error("openssl passwd failed");
  return strip(r.out);
}

static long count_steps(const std::string &events) {
  std::ifstream f(events);
  long n = 0;
  for (std::string l; std::getline(f, l);) if (l.rfind("@@step ", 0) == 0) n++;
  return n;
}

static std::vector<std::string> job_client(const Args &a, const std::vector<std::string> &args) {
  std::vector<std::string> v = {absp(a.s("engine")), "job", "install", "--job", a.s("job"), "--endpoint", a.s("farmd"), "--"};
  v.insert(v.end(), args.begin(), args.end());
  return v;
}

static int install_as_job(const Args &a, const std::string &work, std::vector<std::string> args) {
  std::string events = work + "/events.log";
  args.push_back("--state");
  args.push_back(work + "/state.json");
  for (const std::string &stale : {events, work + "/state.json"}) {
    std::error_code ec;
    fs::remove(stale, ec);
  }
  if (a.n("cancel-after-steps")) {
    pid_t p = spawn(job_client(a, args), -1, -1);
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1800);
    int st = 0;
    bool done = false;
    auto poll = [&] {
      if (!done && waitpid(p, &st, WNOHANG) == p) done = true;
      return done;
    };
    while (!poll() && count_steps(events) < a.n("cancel-after-steps") && std::chrono::steady_clock::now() < deadline)
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
    if (!poll()) {
      err("cancelling the job after " + std::to_string(count_steps(events)) + " steps (Ctrl-C to the client)");
      kill(p, SIGINT);
      waitpid(p, &st, 0);
      int rc = status_code(st);
      err("the cancelled attempt exited with status " + std::to_string(rc) + " (want 3)");
      if (rc != 3) return 1;
    } else {
      err("the job ended (status " + std::to_string(status_code(st)) + ") before the cancel point: nothing was cancelled");
      return 1;
    }
    err("continuing the same job (resume)");
  }
  return run_proc(job_client(a, args), false).rc;
}

static int cmd_install(const Args &a) {
  if (geteuid() != 0) die("install needs root (mdconfig, gpart, zpool)");
  const std::string d = a.s("dist");
  std::string key = strip(slurp(d + "/../public-key")), mdigest = strip(slurp(d + "/../manifest-digest"));
  std::string sdigest;
  if (a.s("source") == "set") sdigest = strip(slurp(d + "/../source-set-digest"));
  Json cfg = install_config(a, key, mdigest, unusable_hash(), sdigest);
  std::string mpath = absp(d) + "/manifests/" + mdigest + ".json";
  std::string original = slurp(mpath);
  if (a.f("tamper"))
    spit(mpath, replace_all(original, "\"title\":\"Daemonarchy Base\"", "\"title\":\"Daemonarchy Evil\""));
  std::string image = absp(a.s("image"));
  spit(image, "");
  if (truncate(image.c_str(), (off_t)a.n("size-gib") << 30)) throw std::runtime_error("truncate " + image + " failed");
  std::string md;
  try { md = strip(run_checked({"mdconfig", "-a", "-t", "vnode", "-f", image}, true).out); }
  catch (...) { spit(mpath, original); throw; }
  int status = 1;
  auto finish = [&] {
    spit(mpath, original);
    if (status && a.f("keep")) out("kept: " + image + " is attached as " + md + "; the target is mounted under " + a.s("altroot"));
    else {
      if (status) run_proc({"zpool", "export", "-f", a.s("pool")}, false, Null);
      run_checked({"mdconfig", "-d", "-u", replace_all(md, "md", "")});
    }
  };
  try {
    cfg.set("disk", jstr(md));
    cfg.set("confirm_erase", jstr(md));
    std::string work = fs::path(image).parent_path().string() + "/e2e-work";
    fs::create_directories(work);
    spit(work + "/config.json", cfg.canonical());
    Json disks = jobj(), list = jarr(), disk = jobj();
    disk.set("name", jstr(md));
    disk.set("size", jint((int64_t)a.n("size-gib") << 30));
    list.a.push_back(disk);
    disks.set("disks", list);
    spit(work + "/disks.json", disks.canonical());
    fs::create_directories(a.s("altroot"));
    std::vector<std::string> args = {"--config", work + "/config.json", "--disks", work + "/disks.json", "--arch", a.s("arch"), "--ram-mib",
                                     a.s("ram-mib"), "--altroot", a.s("altroot"), "--events", work + "/events.log"};
    if (a.f("keep")) args.push_back("--keep-on-failure");
    if (a.has("farmd")) status = install_as_job(a, work, args);
    else {
      std::vector<std::string> v = {absp(a.s("engine")), "install"};
      v.insert(v.end(), args.begin(), args.end());
      status = run_proc(v, false).rc;
    }
    if (status == 0 && a.f("check")) status = check_install(a);
    if (status == 0 && a.f("host-loader")) status = place_host_loader(a);
    if (status == 0 && a.has("firstboot-script")) status = place_firstboot(a);
  } catch (...) { try { finish(); } catch (...) {} throw; }
  finish();
  out("install exit status " + std::to_string(status) + "; image " + image);
  return status;
}

// ---------------------------------------------------------------- migrate-test

static int cmd_migrate(const Args &a) {
  if (geteuid() != 0) die("migrate-test needs root");
  std::string key = strip(slurp(a.s("dist") + "/../public-key")), sdigest = strip(slurp(a.s("dist") + "/../source-set-digest"));
  std::string md = strip(sh({"mdconfig", "-a", "-t", "vnode", "-f", absp(a.s("image"))}));
  int status = 1;
  auto detach = [&] {
    try { export_pool(a); } catch (std::exception &e) { err(std::string("export: ") + e.what()); }
    sh({"mdconfig", "-d", "-u", replace_all(md, "md", "")}, false);
  };
  try {
    import_pool(a);
    const std::string pool = a.s("pool"), root = a.s("altroot");
    auto make = [&](const std::string &ds, std::vector<std::string> opts) {
      if (run_proc({"zfs", "list", ds}, false, Null).rc) {
        std::vector<std::string> v = {"zfs", "create", "-u"};
        v.insert(v.end(), opts.begin(), opts.end());
        v.push_back(ds);
        sh(v);
      }
    };
    make(pool + "/usr", {"-o", "mountpoint=none", "-o", "canmount=off"});
    struct Tree { const char *name; std::vector<std::pair<const char *, const char *>> files; };
    for (const Tree &t : {Tree{"src", {{"Makefile", "all:\n"}, {"sys/kern.c", "int main;\n"}, {"LOCAL-NOTES", "my own work\n"}}},
                          Tree{"ports", {{"INDEX", "idx\n"}, {"www/chromium/Makefile", "port\n"}}}}) {
      std::string ds = pool + "/usr/" + t.name;
      make(ds, {"-o", std::string("mountpoint=/usr/") + t.name});
      sh({"zfs", "mount", ds}, false);
      for (auto &[rel, data] : t.files) {
        fs::path p = fs::path(root) / "usr" / t.name / rel;
        fs::create_directories(p.parent_path());
        spit(p.string(), data);
      }
    }
    std::string work = fs::path(absp(a.s("image"))).parent_path().string() + "/e2e-work";
    fs::create_directories(work);
    std::string cfgp = work + "/migrate.json";
    Json c = jobj(), src = jarr(), keys = jarr();
    src.a.push_back(jstr(absp(a.s("dist"))));
    keys.a.push_back(jstr(key));
    c.set("pool", jstr(pool));
    c.set("source", jstr("set"));
    c.set("source_set", jstr(sdigest));
    c.set("sources", src);
    c.set("trusted_keys", keys);
    spit(cfgp, c.canonical());
    std::vector<std::string> base = {absp(a.s("engine")), "migrate-source", "--config", cfgp, "--root", root, "--arch", a.s("arch"), "--events", work + "/migrate-events.log"};
    out("---- dry run");
    auto dry = base;
    dry.push_back("--dry-run");
    if (run_proc(dry, false).rc) throw std::runtime_error("the dry run failed");
    out("---- migration");
    int rc = run_proc(base, false).rc;
    if (rc) { detach(); return rc; }
    out("---- after");
    out(sh({"zfs", "list", "-o", "name,mountpoint,canmount,mounted,readonly", "-r", pool}));
    out(sh({"zfs", "list", "-t", "snapshot", "-H", "-o", "name", "-r", pool}));
    std::vector<std::string> problems;
    const std::vector<std::pair<const char *, const char *>> checks = {{"usr/old/src/LOCAL-NOTES", "my own work\n"}, {"usr/old/src/sys/kern.c", "int main;\n"},
                                                                       {"usr/old/ports/www/chromium/Makefile", "port\n"}, {"usr/src/README", "end-to-end test monorepo\n"}};
    for (auto &[rel, want] : checks) {
      std::string got;
      try { got = slurp(root + "/" + rel); } catch (std::exception &e) { got = std::string("MISSING ") + e.what(); }
      out(std::string(got == want ? "ok      " : "BAD     ") + rel);
      if (got != want) problems.push_back(rel);
    }
    if (fs::exists(root + "/usr/src/LOCAL-NOTES")) problems.push_back("old content visible in the new /usr/src");
    if (strip(sh({"zfs", "get", "-H", "-o", "value", "readonly", pool + "/usr-src.pre-mono"})) != "on") problems.push_back("old src not read-only");
    if (!fs::is_symlink(root + "/usr/ports/security/opendoas") || fs::read_symlink(root + "/usr/ports/security/opendoas") != "/usr/src/pkgs/security/opendoas")
      problems.push_back("compat link");
    if (!fs::is_symlink(root + "/usr/src/usr.bin/apply")) problems.push_back("in-tree compat link");
    for (auto &p : git_clean(root)) problems.push_back(p);
    out(problems.empty() ? "MIGRATION CHECK OK" : "MIGRATION CHECK FAILED: [" + join(problems, ", ") + "]");
    status = problems.empty() ? 0 : 1;
  } catch (...) { detach(); throw; }
  detach();
  return status;
}

// ---------------------------------------------------------------- boot

static int cmd_boot(const Args &a) {
  std::string log = absp(a.s("log"));
  std::error_code ec;
  fs::remove(log, ec);
  auto argv = boot_argv(a, log);
  err("+ " + join(argv, " "));
  pid_t p = spawn(argv, -1, -1);
  bool ok = false, exited = false;
  std::string text;
  auto end = std::chrono::steady_clock::now() + std::chrono::seconds(a.n("timeout"));
  auto alive = [&] {
    int st;
    if (!exited && waitpid(p, &st, WNOHANG) == p) exited = true;
    return !exited;
  };
  while (std::chrono::steady_clock::now() < end && alive()) {
    std::this_thread::sleep_for(std::chrono::seconds(2));
    std::ifstream f(log, std::ios::binary);
    if (!f) continue;
    std::stringstream ss;
    ss << f.rdbuf();
    text = ss.str();
    if (banner_ok(text, a)) { ok = true; break; }
  }
  if (alive()) {
    kill(p, SIGTERM);       // the QEMU this function started, by its pid
    bool gone = false;
    for (int i = 0; i < 100 && !gone; i++) {
      int st;
      if (waitpid(p, &st, WNOHANG) == p) gone = true; else std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    if (!gone) { kill(p, SIGKILL); int st; waitpid(p, &st, 0); }
  }
  out("---- serial log tail ----\n" + (text.size() > 1500 ? text.substr(text.size() - 1500) : text) + "\n---- end ----");
  if (a.has("expect")) {
    std::string lines;
    std::istringstream is(text);
    for (std::string l; std::getline(is, l);) if (l.rfind("E2E", 0) == 0) lines += (lines.empty() ? "" : "\n") + l;
    out("---- first-boot lines ----\n" + lines + "\n---- end ----");
    if (ok && std::regex_search(text, std::regex("E2E: FAIL|failures=[1-9]"))) ok = false;
  }
  out(std::string("BOOT ") + (ok ? "OK: login banner for " + a.s("hostname") + " seen" : "FAILED: banner not seen within " + a.s("timeout") + "s"));
  return ok ? 0 : 1;
}

// ---------------------------------------------------------------- mkset, sign: the Python builder helper

static std::string find_helper(const std::string &hint) {
  const std::string rel = "pkgs/sysutils/daemonarchy-install/daemonarchy_install/e2e_sets.py";
  if (const char *e = getenv("INSTALLER_E2E_SETS")) return e;
  for (fs::path s : {fs::current_path(), fs::path(hint)}) {     // the checkout first: the helper needs build/ and profiles/ beside it
    for (;; s = s.parent_path()) {
      for (const char *base : {"", "installer-e2e.runfiles/_main/", "installer-e2e.runfiles/"})
        if (fs::exists(s / base / rel)) return (s / base / rel).string();
      if (s == s.parent_path()) break;
    }
  }
  die("e2e_sets.py not found (set INSTALLER_E2E_SETS, or run from the repository)");
}

static std::vector<std::string> g_raw;
void set_raw_args(const std::vector<std::string> &v) { g_raw = v; }

int run_verb(const Args &a, const std::string &hint) {
  try {
    if (a.verb == "mkset" || a.verb == "sign") {
      std::vector<std::string> v = {"python3", "-I", find_helper(hint)};
      v.insert(v.end(), g_raw.begin(), g_raw.end());
      return run_proc(v, false).rc;
    }
    if (a.verb == "install") return cmd_install(a);
    if (a.verb == "migrate-test") return cmd_migrate(a);
    if (a.verb == "boot") return cmd_boot(a);
  } catch (const Exit &e) { return e.code; }
  catch (const std::exception &e) { err(std::string("installer-e2e: ") + e.what()); return 1; }
  return 2;
}

}  // namespace e2e
