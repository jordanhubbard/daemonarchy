#include "rescue.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <set>
#include <sstream>

namespace rescue {

std::string Env::path(const std::string &rel) const {
  std::string r = root;
  while (r.size() > 1 && r.back() == '/') r.pop_back();
  if (r == "/") r.clear();
  return r + "/" + (rel.empty() || rel[0] != '/' ? rel : rel.substr(1));
}

bool exists(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0; }
bool executable(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode) && (st.st_mode & 0111); }
std::string slurp(const std::string &p) { std::ifstream f(p, std::ios::binary); std::stringstream b; b << f.rdbuf(); return b.str(); }
std::string trim(const std::string &s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
void make_dirs(const std::string &p, unsigned mode) {
  std::string cur;
  std::istringstream in(p);
  std::string part;
  while (std::getline(in, part, '/')) {
    if (part.empty()) continue;
    cur += "/" + part;
    if (mkdir(cur.c_str(), mode) != 0 && errno != EEXIST) throw Error("mkdir " + cur + ": " + strerror(errno));
  }
}
void write_atomic(const std::string &p, const std::string &text, unsigned mode) {
  std::string tmp = p + ".tmp";
  int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, mode);
  if (fd < 0) throw Error("write " + p + ": " + strerror(errno));
  size_t off = 0;
  while (off < text.size()) {
    ssize_t n = write(fd, text.data() + off, text.size() - off);
    if (n < 0 && errno == EINTR) continue;
    if (n < 0) { int e = errno; close(fd); unlink(tmp.c_str()); throw Error("write " + p + ": " + strerror(e)); }
    off += (size_t)n;
  }
  fsync(fd);
  close(fd);
  if (rename(tmp.c_str(), p.c_str()) != 0) { int e = errno; unlink(tmp.c_str()); throw Error("rename " + p + ": " + strerror(e)); }
}

int run(const std::vector<std::string> &argv, const std::string &input, std::string *out) {
  int in[2] = {-1, -1}, op[2] = {-1, -1};
  if (pipe(in) != 0 || pipe(op) != 0) return -1;
  pid_t pid = fork();
  if (pid < 0) return -1;
  if (pid == 0) {
    if (!input.empty()) dup2(in[0], 0);
    if (out) dup2(op[1], 1);
    for (int fd : {in[0], in[1], op[0], op[1]}) close(fd);
    std::vector<char *> a;
    for (auto &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  close(in[0]); close(op[1]);
  size_t off = 0;
  while (off < input.size()) {
    ssize_t n = write(in[1], input.data() + off, input.size() - off);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) break;
    off += (size_t)n;
  }
  close(in[1]);
  std::string got;
  char buf[4096];
  ssize_t n;
  while ((n = read(op[0], buf, sizeof buf)) > 0 || (n < 0 && errno == EINTR)) if (n > 0) got.append(buf, (size_t)n);
  close(op[0]);
  int st = 0;
  waitpid(pid, &st, 0);
  if (out) *out = got;
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

// ---------------------------------------------------------------- generations

namespace {
std::vector<std::string> lines_of(const std::string &t) {
  std::vector<std::string> v;
  std::istringstream in(t);
  std::string l;
  while (std::getline(in, l)) v.push_back(l);
  return v;
}
}  // namespace

std::vector<Generation> list_generations(const Env &e) {
  std::string esp = e.path(ESP_REL), dir = esp + "/" + ENTRY_DIR;
  DIR *d = opendir(dir.c_str());
  if (!d) throw Error("no boot entries at " + dir + " (is the EFI system partition mounted at /" + ESP_REL + "?)");
  std::vector<std::string> names;
  while (dirent *de = readdir(d)) {
    std::string n = de->d_name;
    if (n.size() > 5 && n.compare(n.size() - 5, 5, ".conf") == 0) names.push_back(n);
  }
  closedir(d);
  std::string def = trim(slurp(esp + "/" + DEFAULT_FILE));
  std::vector<Generation> out;
  for (auto &n : names) {
    Generation g;
    g.file = n;
    g.is_default = n == def;
    bool format = false;
    for (auto &raw : lines_of(slurp(dir + "/" + n))) {
      std::string l = trim(raw);
      if (l.empty() || l[0] == '#') continue;
      size_t sp = l.find(' ');
      std::string k = l.substr(0, sp), v = sp == std::string::npos ? "" : trim(l.substr(sp + 1));
      if (k == "format") format = v == "daemonarchy-boot-entry/1";
      else if (k == "title") g.title = v;
      else if (k == "profile") g.profile = v;
      else if (k == "generation") g.number = atoi(v.c_str());
      else if (k == "root") g.root = v;
      else if (k == "set") g.set = v;
      else if (k == "kernel") g.kernel = v;
      else if (k == "interim") g.interim = v == "yes";
    }
    if (!format) g.problem = "not a daemonarchy-boot-entry/1 file";
    else if (g.kernel.empty() || g.root.empty() || g.number < 1) g.problem = "incomplete entry";
    else if (g.kernel[0] == '/' || g.kernel.find("..") != std::string::npos) g.problem = "kernel path is not relative to the ESP";
    else if (!exists(esp + "/" + g.kernel)) g.problem = "its kernel is not on the ESP (" + g.kernel + ")";
    g.usable = g.problem.empty();
    out.push_back(g);
  }
  std::sort(out.begin(), out.end(), [](const Generation &a, const Generation &b) { return a.number != b.number ? a.number > b.number : a.file < b.file; });
  return out;
}

void select_generation(const Env &e, const std::string &file) {
  if (file.empty() || file.find('/') != std::string::npos) throw Error("not an entry file name: " + file);
  for (auto &g : list_generations(e)) {
    if (g.file != file) continue;
    if (!g.usable) throw Error("entry " + file + " cannot be booted: " + g.problem);
    write_atomic(e.path(std::string(ESP_REL) + "/" + DEFAULT_FILE), file + "\n");
    return;
  }
  throw Error("no boot entry named " + file);
}

// ---------------------------------------------------------------- boot environments

std::vector<BootEnv> parse_boot_envs(const std::string &text) {
  std::vector<BootEnv> v;
  for (auto &l : lines_of(text)) {
    std::vector<std::string> f;
    std::stringstream ss(l);
    std::string x;
    while (std::getline(ss, x, '\t')) f.push_back(x);
    if (f.size() < 2 || f[0].empty()) continue;
    BootEnv b;
    b.name = f[0];
    b.flags = f[1];
    if (f.size() > 2) b.mountpoint = f[2];
    if (f.size() > 3) b.space = f[3];
    if (f.size() > 4) b.created = f[4];
    v.push_back(b);
  }
  return v;
}

std::string rewrite_mountfrom(const std::string &text, const std::string &dataset) {
  std::string out, want = "vfs.root.mountfrom=\"zfs:" + dataset + "\"";
  bool done = false;
  for (auto &l : lines_of(text)) {
    if (trim(l).rfind("vfs.root.mountfrom", 0) == 0) { if (!done) out += want + "\n"; done = true; }
    else out += l + "\n";
  }
  if (!done) out += want + "\n";
  return out;
}

std::string pool_root_of(const std::string &mf) {
  if (mf.rfind("zfs:", 0) != 0) return "";
  std::string ds = mf.substr(4);
  size_t s = ds.rfind('/');
  return s == std::string::npos ? "" : ds.substr(0, s);
}

// ---------------------------------------------------------------- login and accounts

std::vector<Passwd> parse_master_passwd(const std::string &text) {
  std::vector<Passwd> v;
  for (auto &l : lines_of(text)) {
    if (l.empty() || l[0] == '#') continue;
    std::vector<std::string> f;
    std::stringstream ss(l);
    std::string x;
    while (std::getline(ss, x, ':')) f.push_back(x);
    if (l.back() == ':') f.push_back("");
    if (f.size() < 4) continue;
    Passwd p;
    p.name = f[0]; p.hash = f[1]; p.uid = atoi(f[2].c_str()); p.gid = atoi(f[3].c_str());
    v.push_back(p);
  }
  return v;
}

std::vector<std::string> login_problems(const Env &e) {
  std::vector<std::string> p;
  if (!executable(e.path("usr/bin/login"))) p.push_back("/usr/bin/login is missing or not executable");
  if (!exists(e.path("etc/pam.d/login"))) p.push_back("the PAM service /etc/pam.d/login is missing");
  if (!exists(e.path("etc/master.passwd")) || !exists(e.path("etc/pwd.db"))) p.push_back("the account database (/etc/master.passwd, /etc/pwd.db) is missing");
  else {
    bool root = false;
    for (auto &a : parse_master_passwd(slurp(e.path("etc/master.passwd")))) if (a.name == "root" && a.uid == 0) root = true;
    if (!root) p.push_back("root is not in /etc/master.passwd");
  }
  if (!executable(e.path("bin/sh"))) p.push_back("/bin/sh is missing");
  return p;
}

static std::string force_file(const Env &e) { return e.path("var/db/daemonarchy/rescue/force"); }
bool forced(const Env &e) { return exists(force_file(e)); }
void set_forced(const Env &e, bool on) {
  if (on) { make_dirs(e.path("var/db/daemonarchy/rescue"), 0700); write_atomic(force_file(e), "1\n", 0600); }
  else unlink(force_file(e).c_str());
}

Auth check_root_password(const Env &e, const std::string &plain, const CryptFn &crypt_fn) {
  for (auto &a : parse_master_passwd(slurp(e.path("etc/master.passwd")))) {
    if (a.name != "root") continue;
    if (a.hash.empty()) return Auth::Ok;
    if (a.hash[0] == '*' || a.hash[0] == '!') return Auth::Locked;
    return crypt_fn(plain, a.hash) == a.hash ? Auth::Ok : Auth::Wrong;
  }
  return Auth::Locked;
}

std::vector<std::string> resettable_accounts(const Env &e) {
  std::set<std::string> have;
  for (auto &a : parse_master_passwd(slurp(e.path("etc/master.passwd")))) have.insert(a.name);
  std::vector<std::string> out;
  if (have.count("root")) out.push_back("root");
  for (auto &l : lines_of(slurp(e.path("var/db/daemonarchy/rescue/accounts")))) {
    std::string n = trim(l);
    if (!n.empty() && n != "root" && have.count(n) && std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n);
  }
  return out;
}

// ---------------------------------------------------------------- setup

std::string add_gettytab_entry(const std::string &t) {
  if (t.find(std::string(GETTY_NAME) + "|") != std::string::npos) return t;
  std::string o = t;
  if (!o.empty() && o.back() != '\n') o += "\n";
  o += std::string("\n# The first console and the serial console start the recovery console: it hands over to login(1) when the login works and shows its menu\n") +
       "# when it does not. Autologin as root is safe because the program authenticates every action itself. nc: a serial line without a carrier signal\n"
       "# (a PL011 on a Raspberry Pi or in QEMU never raises DCD) is opened as a local line, or the login shell waits for DCD for ever in open(2).\n" + GETTY_NAME + "|Daemonarchy console:\\\n\t:al=root:lo=" +
       SELF + ":nc:tc=Pc:\n";
  return o;
}

std::string rewrite_ttys(const std::string &t) {
  std::string out;
  bool v0 = false, u0 = false;
  const std::string getty = std::string("\"/usr/libexec/getty ") + GETTY_NAME + "\"";
  for (auto &l : lines_of(t)) {
    if (l.rfind("ttyv0", 0) == 0 && (l.size() == 5 || isspace((unsigned char)l[5]))) { out += "ttyv0\t" + getty + "\txterm\tonifexists\tsecure\n"; v0 = true; }
    else if (l.rfind("ttyu0", 0) == 0 && (l.size() == 5 || isspace((unsigned char)l[5]))) { out += "ttyu0\t" + getty + "\tvt100\tonifconsole\tsecure\n"; u0 = true; }
    else out += l + "\n";
  }
  if (!v0) out += "ttyv0\t" + getty + "\txterm\tonifexists\tsecure\n";
  if (!u0) out += "ttyu0\t" + getty + "\tvt100\tonifconsole\tsecure\n";
  return out;
}

static void own_file(const Env &e, const std::string &rel, const std::string &text) {
  std::string p = e.path(rel);
  struct stat st;
  if (lstat(p.c_str(), &st) == 0 && S_ISLNK(st.st_mode)) unlink(p.c_str());   // a link into the read-only store: this system's copy is its own file
  write_atomic(p, text, 0644);
}

void setup_target(const Env &t, const std::vector<std::string> &accounts) {
  std::string gettytab = slurp(t.path("etc/gettytab")), ttys = slurp(t.path("etc/ttys"));
  if (gettytab.empty()) throw Error("the target has no /etc/gettytab");
  if (ttys.empty()) throw Error("the target has no /etc/ttys");
  if (!executable(t.path("usr/sbin/daemonarchy-rescue"))) throw Error("the target has no /usr/sbin/daemonarchy-rescue: the recovery console would not start");
  own_file(t, "etc/gettytab", add_gettytab_entry(gettytab));
  own_file(t, "etc/ttys", rewrite_ttys(ttys));
  make_dirs(t.path("var/db/daemonarchy/rescue"), 0700);
  std::string acc;
  for (auto &a : accounts) {
    if (a.empty() || a.find_first_of("\n:/ ") != std::string::npos) throw Error("bad account name '" + a + "'");
    acc += a + "\n";
  }
  write_atomic(t.path("var/db/daemonarchy/rescue/accounts"), acc, 0600);
}

}  // namespace rescue
