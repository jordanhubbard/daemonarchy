// SPDX-License-Identifier: BSD-2-Clause
#include "update.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#ifdef __FreeBSD__
#include <sys/types.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#endif
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <sstream>
#include <thread>

#include "farm.hpp"
#include "http.hpp"
#include "sha256.hpp"
#include "version.hpp"

namespace farmd {
namespace {

constexpr size_t kMaxBundle = 64u << 20;
constexpr int kMaxMembers = 100;

double now_s() { return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(); }

bool read_file(const std::string& p, std::string* out, size_t max = kMaxBundle) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  *out = ss.str();
  return out->size() <= max;
}

void write_file_atomic(const std::string& path, const std::string& data, mode_t mode = 0644) {
  std::string tmp = path + ".tmp";
  int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, mode);
  if (fd < 0) throw UpdateError("cannot write " + path);
  size_t off = 0;
  while (off < data.size()) {
    ssize_t n = write(fd, data.data() + off, data.size() - off);
    if (n <= 0) { close(fd); throw UpdateError("short write to " + path); }
    off += static_cast<size_t>(n);
  }
  fsync(fd);
  close(fd);
  if (rename(tmp.c_str(), path.c_str()) != 0) throw UpdateError("cannot rename " + tmp);
}

void rm_rf(const std::string& path) {
  struct stat st;
  if (lstat(path.c_str(), &st) != 0) return;
  if (S_ISDIR(st.st_mode)) {
    std::string cmd;
    // Own directory tree only (releases/staging under install_root): remove entries by readdir.
    DIR* d = opendir(path.c_str());
    if (d) {
      while (struct dirent* e = readdir(d)) {
        std::string n = e->d_name;
        if (n == "." || n == "..") continue;
        rm_rf(path + "/" + n);
      }
      closedir(d);
    }
    rmdir(path.c_str());
  } else {
    unlink(path.c_str());
  }
}

void mkdirs(const std::string& p) {
  std::string cur;
  for (size_t i = 0; i < p.size(); i++) {
    cur += p[i];
    if ((p[i] == '/' && i > 0) || i + 1 == p.size()) mkdir(cur.c_str(), 0755);
  }
}

}  // namespace

namespace {
std::string first_line(const std::string& path) {
  std::ifstream f(path);
  std::string v;
  if (f && std::getline(f, v)) { while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back(); }
  return v;
}

std::string exe_dir() {
  std::string p;
#ifdef __linux__
  char b[4096];
  ssize_t n = readlink("/proc/self/exe", b, sizeof b - 1);
  if (n > 0) p.assign(b, static_cast<size_t>(n));
#elif defined(__FreeBSD__)
  char b[4096];
  size_t len = sizeof b;
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1};
  if (sysctl(mib, 4, b, &len, nullptr, 0) == 0 && len > 1) p.assign(b, len - 1);
#endif
  size_t s = p.rfind('/');
  return s == std::string::npos ? "" : p.substr(0, s);
}
}  // namespace

std::string running_version(const std::string& install_root) {
  if (!install_root.empty()) { std::string v = first_line(install_root + "/current/VERSION"); if (!v.empty()) return v; }
  std::string d = exe_dir();
  if (!d.empty()) { std::string v = first_line(d + "/VERSION"); if (!v.empty()) return v; }
  return kVersion;
}

std::string base64_encode(const std::string& in) {
  static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  size_t i = 0;
  while (i + 2 < in.size()) {
    unsigned v = (static_cast<unsigned char>(in[i]) << 16) | (static_cast<unsigned char>(in[i + 1]) << 8) | static_cast<unsigned char>(in[i + 2]);
    out += T[v >> 18]; out += T[(v >> 12) & 63]; out += T[(v >> 6) & 63]; out += T[v & 63];
    i += 3;
  }
  if (i + 1 == in.size()) { unsigned v = static_cast<unsigned char>(in[i]) << 16; out += T[v >> 18]; out += T[(v >> 12) & 63]; out += "=="; }
  else if (i + 2 == in.size()) { unsigned v = (static_cast<unsigned char>(in[i]) << 16) | (static_cast<unsigned char>(in[i + 1]) << 8); out += T[v >> 18]; out += T[(v >> 12) & 63]; out += T[(v >> 6) & 63]; out += '='; }
  return out;
}
namespace {
bool unb64(const std::string& in, std::string* out) {
  static int8_t M[256];
  static bool init = false;
  if (!init) { memset(M, -1, sizeof M); const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; for (int i = 0; i < 64; i++) M[static_cast<unsigned char>(T[i])] = static_cast<int8_t>(i); init = true; }
  out->clear();
  unsigned v = 0; int bits = 0;
  for (unsigned char c : in) {
    if (c == '=' || c == '\n' || c == '\r' || c == ' ') continue;
    if (M[c] < 0) return false;
    v = (v << 6) | static_cast<unsigned>(M[c]); bits += 6;
    if (bits >= 8) { bits -= 8; *out += static_cast<char>((v >> bits) & 0xff); }
  }
  return true;
}

// Run argv with stdin from file STDIN_PATH (or /dev/null), env scrubbed to PATH; returns exit status or -1 on timeout/failure.
int run_child(const std::vector<std::string>& argv, const std::string& stdin_path, int timeout_s, const std::string& cwd = "") {
  pid_t pid = fork();
  if (pid < 0) return -1;
  if (pid == 0) {
    int in = open(stdin_path.empty() ? "/dev/null" : stdin_path.c_str(), O_RDONLY);
    int nul = open("/dev/null", O_WRONLY);
    dup2(in, 0); dup2(nul, 1); dup2(nul, 2);
    setsid();
    if (!cwd.empty() && chdir(cwd.c_str()) != 0) _exit(126);
    std::vector<char*> av;
    for (const auto& a : argv) av.push_back(const_cast<char*>(a.c_str()));
    av.push_back(nullptr);
    const char* path = getenv("PATH");
    std::string penv = std::string("PATH=") + (path ? path : "/usr/bin:/bin:/usr/sbin:/sbin:/usr/local/bin");
    char* envp[] = {const_cast<char*>(penv.c_str()), nullptr};
    execve(argv[0].c_str(), av.data(), envp);   // absolute paths first
    if (argv[0].find('/') == std::string::npos) {
      std::string p = path ? path : "/usr/bin:/bin:/usr/sbin:/sbin:/usr/local/bin";
      size_t s = 0;
      while (s <= p.size()) {
        size_t e = p.find(':', s);
        if (e == std::string::npos) e = p.size();
        std::string cand = p.substr(s, e - s) + "/" + argv[0];
        execve(cand.c_str(), av.data(), envp);
        s = e + 1;
      }
    }
    _exit(127);
  }
  for (int i = 0; i < timeout_s * 20; i++) {
    int st;
    if (waitpid(pid, &st, WNOHANG) == pid) return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  kill(-pid, SIGKILL);
  int st;
  waitpid(pid, &st, 0);
  return -1;
}

std::string join(const std::vector<std::string>& v) {
  std::string s;
  for (size_t i = 0; i < v.size(); i++) s += (i ? "," : "") + v[i];
  return s;
}
std::vector<std::string> split(const std::string& s) {
  std::vector<std::string> out;
  std::stringstream ss(s);
  std::string t;
  while (std::getline(ss, t, ',')) if (!t.empty()) out.push_back(t);
  return out;
}

void switch_current(const std::string& root, const std::string& version) {
  std::string tmp = root + "/.current.new";
  unlink(tmp.c_str());
  if (symlink(("releases/" + version).c_str(), tmp.c_str()) != 0) throw UpdateError("cannot create the new current link");
  if (rename(tmp.c_str(), (root + "/current").c_str()) != 0) throw UpdateError("cannot switch current");
}

}  // namespace

std::vector<int> parse_version(const std::string& v) {
  std::vector<int> out;
  std::stringstream ss(v);
  std::string t;
  if (v.empty() || v.size() > 32) throw UpdateError("bad version '" + v + "'");
  while (std::getline(ss, t, '.')) {
    if (t.empty() || t.size() > 6 || t.find_first_not_of("0123456789") != std::string::npos) throw UpdateError("bad version '" + v + "'");
    out.push_back(atoi(t.c_str()));
  }
  return out;
}
bool version_newer(const std::string& a, const std::string& b) { return parse_version(a) > parse_version(b); }

std::vector<std::pair<std::string, std::string>> load_pins(const std::string& path) {
  std::vector<std::pair<std::string, std::string>> out;
  std::ifstream f(path);
  std::string line;
  while (std::getline(f, line)) {
    size_t h = line.find('#');
    if (h != std::string::npos) line = line.substr(0, h);
    std::stringstream ss(line);
    std::string digest, ver, extra;
    if ((ss >> digest >> ver) && !(ss >> extra) && digest.size() == 64) {
      for (auto& c : digest) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
      out.emplace_back(ver, digest);
    }
  }
  return out;
}

std::string verify_bundle(const std::string& bundle, const std::string& version, const std::string& sig, const UpdateConfig& cfg) {
  if (cfg.allowed_signers.empty() && cfg.pinned_digests.empty()) return "unverified";
  if (!cfg.allowed_signers.empty()) {
    if (sig.empty() || access(sig.c_str(), R_OK) != 0) throw UpdateError("signature missing");
    int rc = run_child({"ssh-keygen", "-Y", "verify", "-f", cfg.allowed_signers, "-I", cfg.identity, "-n", kUpdateNamespace, "-s", sig}, bundle, 60);
    if (rc != 0) throw UpdateError("signature verification failed");
  }
  if (!cfg.pinned_digests.empty()) {
    bool ok = false;
    std::string d = sha256_file_hex(bundle, &ok);
    if (!ok) throw UpdateError("cannot read the bundle");
    bool pinned = false;
    for (const auto& p : load_pins(cfg.pinned_digests)) if (p.first == version && ct_equal(p.second, d)) pinned = true;
    if (!pinned) throw UpdateError("digest is not pinned for version " + version);
  }
  return "verified";
}

void write_bundle(const std::string& out, const std::vector<BundleFile>& files) {
  std::string tar;
  for (const auto& f : files) {
    if (f.name.empty() || f.name.size() > 99 || f.name.find('/') != std::string::npos || f.name == "." || f.name == "..") throw UpdateError("bad bundle member name");
    char h[512];
    memset(h, 0, sizeof h);
    memcpy(h, f.name.data(), f.name.size());
    snprintf(h + 100, 8, "%07o", f.exec ? 0755 : 0644);
    snprintf(h + 108, 8, "%07o", 0); snprintf(h + 116, 8, "%07o", 0);
    snprintf(h + 124, 12, "%011llo", static_cast<unsigned long long>(f.data.size()));
    snprintf(h + 136, 12, "%011o", 0);
    memset(h + 148, ' ', 8);
    h[156] = '0';
    memcpy(h + 257, "ustar", 5); h[262] = '\0'; memcpy(h + 263, "00", 2);
    unsigned sum = 0;
    for (char c : h) sum += static_cast<unsigned char>(c);
    snprintf(h + 148, 8, "%06o", sum); h[154] = '\0'; h[155] = ' ';
    tar.append(h, 512);
    tar += f.data;
    tar.append((512 - f.data.size() % 512) % 512, '\0');
  }
  tar.append(1024, '\0');
  write_file_atomic(out, tar);
}

void extract_tar(const std::string& tar_path, const std::string& dest) {
  std::string tar;
  if (!read_file(tar_path, &tar)) throw UpdateError("bundle unreadable or too large");
  mkdirs(dest);
  size_t pos = 0;
  int members = 0;
  size_t total = 0;
  while (pos + 512 <= tar.size()) {
    const char* h = tar.data() + pos;
    bool zero = true;
    for (int i = 0; i < 512; i++) if (h[i]) { zero = false; break; }
    if (zero) break;
    if (++members > kMaxMembers) throw UpdateError("too many members");
    unsigned sum = 0, want = 0;
    for (int i = 0; i < 512; i++) sum += (i >= 148 && i < 156) ? ' ' : static_cast<unsigned char>(h[i]);
    want = static_cast<unsigned>(strtoul(std::string(h + 148, 8).c_str(), nullptr, 8));
    if (sum != want) throw UpdateError("bad tar header checksum");
    std::string name(h, strnlen(h, 100));
    std::string prefix(h + 345, strnlen(h + 345, 155));
    if (!prefix.empty()) name = prefix + "/" + name;
    char type = h[156] ? h[156] : '0';
    size_t size = static_cast<size_t>(strtoull(std::string(h + 124, 12).c_str(), nullptr, 8));
    pos += 512;
    if (type != '0' && type != '5') throw UpdateError("unsafe member type in bundle");
    if (name.empty() || name[0] == '/' || name.find("..") != std::string::npos) throw UpdateError("unsafe member name '" + name + "'");
    while (!name.empty() && name.back() == '/') name.pop_back();
    if (name.find('/') != std::string::npos) throw UpdateError("bundle members must be at the top level");
    if (type == '5') continue;
    if (size > kMaxBundle || pos + size > tar.size()) throw UpdateError("bad member size");
    total += size;
    if (total > 4 * kMaxBundle) throw UpdateError("bundle too large");
    bool exec = (strtoul(std::string(h + 100, 8).c_str(), nullptr, 8) & 0100) != 0;
    std::string path = dest + "/" + name;
    int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, exec ? 0755 : 0644);
    if (fd < 0) throw UpdateError("cannot create " + name);
    size_t off = 0;
    while (off < size) {
      ssize_t n = write(fd, tar.data() + pos + off, size - off);
      if (n <= 0) { close(fd); throw UpdateError("short write"); }
      off += static_cast<size_t>(n);
    }
    close(fd);
    chmod(path.c_str(), exec ? 0755 : 0644);
    pos += (size + 511) / 512 * 512;
  }
}

void selftest_tree(const std::string& tree) {
  std::string tmp = tree + ".selftest";
  rm_rf(tmp);
  mkdirs(tmp);
  int rc = run_child({tree + "/farmd", "selftest", "--state-dir", tmp}, "", 60);
  rm_rf(tmp);
  if (rc != 0) throw UpdateError("self-test of the new version failed (exit " + std::to_string(rc) + ")");
}

UpdateState read_state(const std::string& root) {
  UpdateState st;
  std::ifstream f(root + "/update-state");
  std::string line;
  while (std::getline(f, line)) {
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string k = line.substr(0, eq), v = line.substr(eq + 1);
    if (k == "pending") st.pending = v; else if (k == "previous") st.previous = v; else if (k == "rolled_back") st.rolled_back = v;
    else if (k == "attempts") st.attempts = atoi(v.c_str()); else if (k == "failed") st.failed = split(v);
  }
  return st;
}

void write_state(const std::string& root, const UpdateState& st) {
  std::string t = "pending=" + st.pending + "\nprevious=" + st.previous + "\nattempts=" + std::to_string(st.attempts) + "\nfailed=" + join(st.failed) + "\nrolled_back=" + st.rolled_back + "\n";
  write_file_atomic(root + "/update-state", t);
}

std::string install_release(const UpdateConfig& cfg, const std::string& bundle, const std::string& version) {
  parse_version(version);
  const std::string& root = cfg.install_root;
  std::string rel = root + "/releases", tmp = rel + "/" + version + ".new", fin = rel + "/" + version;
  mkdirs(rel);
  rm_rf(tmp);
  try {
    extract_tar(bundle, tmp);
    std::string inner;
    if (!read_file(tmp + "/VERSION", &inner, 64)) throw UpdateError("bundle has no VERSION");
    while (!inner.empty() && isspace(static_cast<unsigned char>(inner.back()))) inner.pop_back();
    if (inner != version) throw UpdateError("bundle VERSION " + inner + " does not match announced " + version);
    if (access((tmp + "/farmd").c_str(), X_OK) != 0) throw UpdateError("bundle has no farmd");
    selftest_tree(tmp);
  } catch (...) {
    rm_rf(tmp);
    throw;
  }
  rm_rf(fin);
  if (rename(tmp.c_str(), fin.c_str()) != 0) throw UpdateError("cannot place the release");
  std::string prev;
  char buf[256];
  ssize_t n = readlink((root + "/current").c_str(), buf, sizeof buf - 1);
  if (n > 0) { buf[n] = 0; prev = buf; size_t s = prev.rfind('/'); if (s != std::string::npos) prev = prev.substr(s + 1); }
  UpdateState st = read_state(root);
  st.pending = version; st.previous = prev; st.attempts = 0; st.rolled_back.clear();
  write_state(root, st);
  switch_current(root, version);
  // prune old releases, never the new or the previous
  std::vector<std::string> names;
  if (DIR* d = opendir(rel.c_str())) {
    while (struct dirent* e = readdir(d)) {
      std::string nm = e->d_name;
      if (nm == "." || nm == ".." || (nm.size() > 4 && nm.compare(nm.size() - 4, 4, ".new") == 0)) continue;
      try { parse_version(nm); names.push_back(nm); } catch (const UpdateError&) {}
    }
    closedir(d);
  }
  std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) { return parse_version(a) > parse_version(b); });
  for (size_t i = static_cast<size_t>(std::max(cfg.keep, 2)); i < names.size(); i++) if (names[i] != version && names[i] != prev) rm_rf(rel + "/" + names[i]);
  return prev;
}

void mark_healthy(const std::string& root) {
  UpdateState st = read_state(root);
  if (st.pending.empty()) return;
  st.pending.clear(); st.attempts = 0;
  write_state(root, st);
}

Json Updater::state() {
  std::lock_guard<std::mutex> g(mu_);
  Json o = Json::object();
  o["enabled"] = enabled();
  o["pull"] = !cfg_.url.empty();
  o["push"] = enabled();
  o["verification"] = !cfg_.allowed_signers.empty() ? "signature" : !cfg_.pinned_digests.empty() ? "digest" : "none";
  o["version"] = version_;
  o["pending"] = pending_version_.empty() ? Json() : Json(pending_version_);
  o["last"] = last_;
  if (enabled()) {
    UpdateState st = read_state(cfg_.install_root);
    Json f = Json::array();
    for (const auto& v : st.failed) f.push(v);
    o["failed_versions"] = f;
    if (!st.rolled_back.empty()) o["rolled_back"] = st.rolled_back;
  }
  return o;
}

std::string Updater::fetch(const std::string& name, const std::string& dest) {
  if (cfg_.url.empty()) throw UpdateError("update.url is not set");
  std::string data;
  if (cfg_.url[0] == '/') {
    if (name.find('/') != std::string::npos) throw UpdateError("bad name");
    if (!read_file(cfg_.url + "/" + name, &data)) throw UpdateError("cannot read " + name + " from the update directory");
  } else if (cfg_.url.rfind("http://", 0) == 0) {
    Response r; std::string err;
    std::string base = cfg_.url;
    while (!base.empty() && base.back() == '/') base.pop_back();
    size_t slash = base.find('/', 7);
    std::string ep = slash == std::string::npos ? base : base.substr(0, slash), prefix = slash == std::string::npos ? "" : base.substr(slash);
    if (!http_request(ep, "GET", prefix + "/" + name, {}, "", &r, &err, 60) || r.status != 200) throw UpdateError("fetch of " + name + " failed");
    if (r.body.size() > kMaxBundle) throw UpdateError("bundle too large");
    data = r.body;
  } else {
    throw UpdateError("update.url must be an http:// URL or a local directory (https needs TLS support, not built in)");
  }
  write_file_atomic(dest, data);
  return dest;
}

Json Updater::check_now() {
  std::lock_guard<std::mutex> g(mu_);
  Json res = Json::object();
  res["checked"] = now_s();
  try {
    if (!enabled() || cfg_.url.empty()) throw UpdateError("disabled: update.install_root and update.url are not both set");
    std::string stage = cfg_.install_root + "/staging";
    rm_rf(stage);
    mkdirs(stage);
    fetch("latest.json", stage + "/latest.json");
    std::string text;
    read_file(stage + "/latest.json", &text, 4096);
    Json info;
    std::string perr;
    if (!Json::parse(text, &info, &perr)) throw UpdateError("latest.json is not JSON");
    std::string ver = info.get("version").str();
    if (!version_newer(ver, version_)) { res["result"] = "up to date"; res["latest"] = ver; last_ = res; return res; }
    UpdateState st = read_state(cfg_.install_root);
    if (std::find(st.failed.begin(), st.failed.end(), ver) != st.failed.end()) { res["result"] = "version previously failed"; res["latest"] = ver; last_ = res; return res; }
    std::string name = "farmd-" + ver + ".tar", bundle = stage + "/" + name, sig;
    fetch(name, bundle);
    if (!cfg_.allowed_signers.empty()) { sig = bundle + ".sig"; fetch(name + ".sig", sig); }
    std::string how = verify_bundle(bundle, ver, sig, cfg_);
    pending_version_ = ver; pending_bundle_ = bundle;
    res["result"] = how; res["latest"] = ver;
    return maybe_install_locked(res);
  } catch (const std::exception& e) {
    pending_version_.clear(); pending_bundle_.clear(); pending_now_ = false;
    res["result"] = "error"; res["error"] = std::string(e.what()).substr(0, 200);
    last_ = res;
    return res;
  }
}

Json Updater::push(const std::string& data, const std::string& version, const std::string& sig_b64, bool now) {
  std::lock_guard<std::mutex> g(mu_);
  Json res = Json::object();
  res["checked"] = now_s();
  try {
    if (!enabled()) throw UpdateError("updates are not enabled (update.install_root is not set)");
    if (!version_newer(version, version_)) throw UpdateError("not newer than " + version_);
    if (data.empty() || data.size() > kMaxBundle) throw UpdateError("bundle size is out of range");
    std::string stage = cfg_.install_root + "/staging";
    rm_rf(stage);
    mkdirs(stage);
    std::string bundle = stage + "/farmd-" + version + ".tar", sig;
    write_file_atomic(bundle, data);
    if (!cfg_.allowed_signers.empty()) {
      std::string raw;
      if (sig_b64.empty() || !unb64(sig_b64, &raw)) throw UpdateError("signature missing");
      sig = bundle + ".sig";
      write_file_atomic(sig, raw);
    }
    std::string how = verify_bundle(bundle, version, sig, cfg_);
    if (now && !farm_->keeps_tasks()) throw UpdateError("apply now needs shutdown_tasks=keep: a restart would stop the running tasks");
    pending_version_ = version; pending_bundle_ = bundle; pending_now_ = now;
    res["result"] = how; res["latest"] = version;
    return maybe_install_locked(res);
  } catch (const std::exception& e) {
    pending_version_.clear(); pending_bundle_.clear();
    res["result"] = "error"; res["error"] = std::string(e.what()).substr(0, 200);
    last_ = res;
    return res;
  }
}

Json Updater::maybe_install_locked(Json res) {
  if (pending_version_.empty()) return last_;
  Json st = farm_->status();
  bool running = st.get("running").as_int() > 0;
  if (running && !pending_now_) {
    if (cfg_.drain) farm_->drain(true);
    res["result"] = cfg_.drain ? "draining" : "waiting for idle";
    last_ = res;
    return res;
  }
  std::string ver = pending_version_;
  try {
    install_release(cfg_, pending_bundle_, ver);
  } catch (const std::exception& e) {
    UpdateState s = read_state(cfg_.install_root);
    if (std::find(s.failed.begin(), s.failed.end(), ver) == s.failed.end()) s.failed.push_back(ver);
    write_state(cfg_.install_root, s);
    pending_version_.clear(); pending_bundle_.clear(); pending_now_ = false;
    farm_->drain(false);
    res["result"] = "install failed"; res["error"] = std::string(e.what()).substr(0, 200);
    last_ = res;
    return res;
  }
  pending_version_.clear(); pending_bundle_.clear();
  ++installs_;
  if (running) ++installs_now_;
  pending_now_ = false;
  farm_->drain(true);   // nothing new starts between the switch and the restart
  res["result"] = running ? "installed; restarting (tasks keep running)" : "installed; restarting";
  last_ = res;
  restart_ = true;
  return res;
}

void Updater::tick() {
  if (!enabled()) return;
  double t = now_s();
  if (started_ == 0) started_ = t;
  if (!healthy_marked_ && t - started_ >= 5) { mark_healthy(cfg_.install_root); healthy_marked_ = true; }
  {
    std::lock_guard<std::mutex> g(mu_);
    if (!pending_version_.empty()) { maybe_install_locked(Json::object()); return; }
  }
  if (!cfg_.url.empty() && cfg_.interval > 0 && t >= next_check_) {
    next_check_ = t + cfg_.interval;
    check_now();
  }
}

}  // namespace farmd
