// SPDX-License-Identifier: BSD-2-Clause
#include "fleet_ops.hpp"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace farmd {

namespace {

bool read_file(const std::string& path, std::string* out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::stringstream s;
  s << f.rdbuf();
  *out = s.str();
  return true;
}

bool is_file(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode); }


std::string replace_all(std::string s, const std::string& from, const std::string& to) {
  for (size_t p = 0; (p = s.find(from, p)) != std::string::npos; p += to.size()) s.replace(p, from.size(), to);
  return s;
}

double mono() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

std::string tail(const std::string& s, size_t n) { return s.size() > n ? s.substr(s.size() - n) : s; }

std::string trim(std::string s) {
  while (!s.empty() && isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
  size_t i = 0;
  while (i < s.size() && isspace(static_cast<unsigned char>(s[i]))) i++;
  return s.substr(i);
}

// Stops with a message when a remote step failed.
bool must(const Proc& p, const std::string& what, std::string* err) {
  if (p.code == 0) return true;
  std::string e = tail(trim(p.err), 400);
  *err += what + " failed (exit " + std::to_string(p.code) + ")" + (e.empty() ? "" : ": " + e) + "\n";
  return false;
}

}  // namespace

Proc run_argv(const std::vector<std::string>& av, const std::string& input, int timeout_s) {
  Proc r;
  if (av.empty()) return r;
  int in[2], out[2], er[2];
  if (pipe(in) != 0) return r;
  if (pipe(out) != 0) { close(in[0]); close(in[1]); return r; }
  if (pipe(er) != 0) { close(in[0]); close(in[1]); close(out[0]); close(out[1]); return r; }
  std::vector<char*> argv;
  for (const auto& a : av) argv.push_back(const_cast<char*>(a.c_str()));
  argv.push_back(nullptr);
  pid_t pid = fork();
  if (pid < 0) { for (int fd : {in[0], in[1], out[0], out[1], er[0], er[1]}) close(fd); return r; }
  if (pid == 0) {
    dup2(in[0], 0); dup2(out[1], 1); dup2(er[1], 2);
    for (int fd : {in[0], in[1], out[0], out[1], er[0], er[1]}) close(fd);
    execvp(argv[0], argv.data());
    _exit(127);
  }
  r.started = true;
  close(in[0]); close(out[1]); close(er[1]);
  struct sigaction ign, old;
  memset(&ign, 0, sizeof ign);
  ign.sa_handler = SIG_IGN;
  sigaction(SIGPIPE, &ign, &old);
  int wfd = in[1], ofd = out[0], efd = er[0];
  size_t off = 0;
  if (input.empty()) { close(wfd); wfd = -1; }
  double end = timeout_s > 0 ? mono() + timeout_s : 0;
  bool killed = false;
  while (ofd >= 0 || efd >= 0 || wfd >= 0) {
    struct pollfd p[3];
    int n = 0;
    int wi = -1, oi = -1, ei = -1;
    if (wfd >= 0) { wi = n; p[n++] = {wfd, POLLOUT, 0}; }
    if (ofd >= 0) { oi = n; p[n++] = {ofd, POLLIN, 0}; }
    if (efd >= 0) { ei = n; p[n++] = {efd, POLLIN, 0}; }
    int wait_ms = 500;
    if (end > 0) {
      double left = end - mono();
      if (left <= 0) { kill(pid, SIGKILL); killed = true; break; }
      if (left * 1000 < wait_ms) wait_ms = static_cast<int>(left * 1000) + 1;
    }
    if (poll(p, n, wait_ms) < 0 && errno != EINTR) break;
    char buf[8192];
    if (wi >= 0 && (p[wi].revents & (POLLOUT | POLLERR | POLLHUP))) {
      ssize_t w = write(wfd, input.data() + off, std::min<size_t>(input.size() - off, sizeof buf));
      if (w > 0) off += static_cast<size_t>(w);
      if (w < 0 || off >= input.size()) { close(wfd); wfd = -1; }
    }
    if (oi >= 0 && (p[oi].revents & (POLLIN | POLLHUP | POLLERR))) {
      ssize_t k = read(ofd, buf, sizeof buf);
      if (k > 0) r.out.append(buf, static_cast<size_t>(k)); else { close(ofd); ofd = -1; }
    }
    if (ei >= 0 && (p[ei].revents & (POLLIN | POLLHUP | POLLERR))) {
      ssize_t k = read(efd, buf, sizeof buf);
      if (k > 0) r.err.append(buf, static_cast<size_t>(k)); else { close(efd); efd = -1; }
    }
  }
  for (int fd : {wfd, ofd, efd}) if (fd >= 0) close(fd);
  int st = 0;
  waitpid(pid, &st, 0);
  sigaction(SIGPIPE, &old, nullptr);
  r.code = killed ? 124 : WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
  return r;
}

Proc ssh_run(const std::vector<std::string>& prefix, const std::string& script, const std::string& input, int timeout_s) {
  std::vector<std::string> av = prefix;
  av.push_back(script);
  return run_argv(av, input, timeout_s);
}

std::string make_tar(const std::vector<std::pair<std::string, std::string>>& members) {
  std::string tar;
  auto octal = [](char* dst, size_t width, unsigned long long v) {
    char b[32];
    snprintf(b, sizeof b, "%0*llo", static_cast<int>(width - 1), v);
    memcpy(dst, b, width - 1);
    dst[width - 1] = 0;
  };
  for (const auto& m : members) {
    char h[512];
    memset(h, 0, sizeof h);
    memcpy(h, m.first.c_str(), std::min<size_t>(m.first.size(), 99));
    octal(h + 100, 8, 0755);
    octal(h + 108, 8, 0);
    octal(h + 116, 8, 0);
    octal(h + 124, 12, m.second.size());
    octal(h + 136, 12, 0);
    memset(h + 148, ' ', 8);
    h[156] = '0';
    memcpy(h + 257, "ustar", 5);
    memcpy(h + 263, "00", 2);
    unsigned sum = 0;
    for (char c : h) sum += static_cast<unsigned char>(c);
    snprintf(h + 148, 8, "%06o", sum);
    h[155] = ' ';
    tar.append(h, sizeof h);
    tar += m.second;
    tar.append((512 - m.second.size() % 512) % 512, '\0');
  }
  tar.append(1024, '\0');
  return tar;
}

std::string find_etc_dir(const std::string& explicit_dir) {
  auto ok = [](const std::string& d) { return is_file(d + "/farmd-run"); };
  if (!explicit_dir.empty()) return ok(explicit_dir) ? explicit_dir : "";
  if (const char* e = getenv("FARMD_ETC")) if (*e && ok(e)) return e;
  std::vector<std::string> starts;
  char cwd[4096];
  if (getcwd(cwd, sizeof cwd)) starts.push_back(cwd);
  char exe[4096];
  ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
  if (n > 0) { exe[n] = 0; starts.push_back(exe); }
  for (std::string d : starts) {
    for (int i = 0; i < 12 && !d.empty(); i++) {
      if (ok(d + "/system/farmd-cpp/etc")) return d + "/system/farmd-cpp/etc";
      size_t sl = d.rfind('/');
      if (sl == std::string::npos || sl == 0) break;
      d = d.substr(0, sl);
    }
  }
  for (const char* d : {"/usr/local/share/farmd/etc", "/usr/share/farmd/etc"}) if (ok(d)) return d;
  return "";
}

// The remote commands. The shell text is run by the worker's sh; farmctl only ever passes it as ONE ssh argument.
const char* const kInstallFiles = "mkdir -p ~/farmd/bin ~/farmd/etc ~/farmd/state && tar xf - -C ~/farmd/bin && chmod 755 ~/farmd/bin/*";
const char* const kInstallConfig = "sed \"s|@HOME@|$HOME|g\" > ~/farmd/etc/farmd.json.new && mv ~/farmd/etc/farmd.json.new ~/farmd/etc/farmd.json";
// Root on the worker: `sudo -n` where the host has it, else `doas -n` (a stock FreeBSD EC2 image ships neither; see docs/fleet-runners.md).
// `priv` runs its arguments as root and fails when neither is configured for passwordless use.
const char* const kPriv =
    "if sudo -n true >/dev/null 2>&1; then priv() { sudo -n \"$@\"; }; "
    "elif doas -n true >/dev/null 2>&1; then priv() { doas -n \"$@\"; }; "
    "else priv() { return 1; }; fi\n";
const char* const kRcActive =
    "if sudo -n true >/dev/null 2>&1 || doas -n true >/dev/null 2>&1; then :; else exit 1; fi; "
    "test -x /usr/local/etc/rc.d/farmd && [ \"$(sysrc -n farmd_enable 2>/dev/null)\" = YES ]";
const char* const kRcRestart =
    "if sudo -n true >/dev/null 2>&1; then sudo -n service farmd restart; else doas -n service farmd restart; fi </dev/null >/dev/null 2>&1; "
    "sleep 2; $HOME/farmd/bin/farmctl status";
const char* const kStopOld =
    "f=$HOME/farmd/farmd.pid; if [ -f $f ]; then p=$(cat $f); kill $p 2>/dev/null || true; "
    "for i in 1 2 3 4 5 6 7 8 9 10; do kill -0 $p 2>/dev/null || break; sleep 1; done; fi\n";
// The streams are detached: a daemon that inherits the ssh session's output keeps the session open for ever.
const char* const kDaemonStart =
    "cd $HOME/farmd && daemon -r -R 5 -P $f -o $HOME/farmd/farmd.log $HOME/farmd/bin/farmd supervise --config $HOME/farmd/etc/farmd.json -- "
    "$HOME/farmd/bin/farmd-run $HOME/farmd $HOME/farmd/etc/farmd.json </dev/null >/dev/null 2>&1\nsleep 2; $HOME/farmd/bin/farmctl status";

namespace {

// Where the rc.d service is installed (fleet rc-install), refresh through it; otherwise use the hand-started daemon(8).
Proc restart_worker(const std::vector<std::string>& ssh) {
  if (ssh_run(ssh, kRcActive).code == 0) return ssh_run(ssh, kRcRestart);
  return ssh_run(ssh, std::string(kStopOld) + kDaemonStart);
}

}  // namespace

int fleet_deploy(const DeployOptions& o, const std::vector<std::string>& ssh, std::string* out, std::string* err) {
  std::string etc = find_etc_dir(o.etc_dir);
  if (etc.empty()) { *err += "farmd etc directory not found (system/farmd-cpp/etc): give --etc DIR or set FARMD_ETC\n"; return 1; }
  for (const char* n : {"farmd", "farmctl"})
    if (!is_file(o.bindir + "/" + n)) { *err += o.bindir + " has no " + n + "\n"; return 1; }
  std::vector<std::pair<std::string, std::string>> members;
  std::vector<std::string> names = {"farmd", "farmctl"};
  if (is_file(o.bindir + "/VERSION")) names.push_back("VERSION");   // a VERSION beside the binaries makes farmd report the release it is
  for (const auto& n : names) {
    std::string body;
    if (!read_file(o.bindir + "/" + n, &body)) { *err += "cannot read " + o.bindir + "/" + n + "\n"; return 1; }
    members.push_back({n, body});
  }
  std::string run, cfg;
  if (!read_file(etc + "/farmd-run", &run)) { *err += "cannot read " + etc + "/farmd-run\n"; return 1; }
  members.push_back({"farmd-run", run});
  if (!read_file(etc + "/farmd.worker.json", &cfg)) { *err += "cannot read " + etc + "/farmd.worker.json\n"; return 1; }
  cfg = replace_all(replace_all(cfg, "@NODE@", o.node), "@MAXRUN@", std::to_string(o.maxrun));
  if (!must(ssh_run(ssh, kInstallFiles, make_tar(members)), "installing the binaries", err)) return 1;
  if (!must(ssh_run(ssh, kInstallConfig, cfg), "installing the config", err)) return 1;
  if (o.install_only) { *out += "installed (not started)\n"; return 0; }
  Proc r = restart_worker(ssh);
  *out += r.out;
  return r.code;
}

Json tune_patch(const TuneOptions& o, long long ncpu) {
  Json patch = Json::object();
  if (o.per_cpu != 0) patch["max_running"] = std::max<long long>(1, static_cast<long long>(static_cast<double>(ncpu) * o.per_cpu));
  if (o.max_running != 0) patch["max_running"] = o.max_running;
  if (o.max_mem_mib != 0) patch["limits.mem_bytes"] = o.max_mem_mib * 1048576LL;
  if (!o.metrics.empty()) {
    Json a = Json::array();
    std::stringstream ss(o.metrics);
    std::string m;
    while (std::getline(ss, m, ',')) a.push(Json(m));
    patch["metrics"] = a;
  }
  if (o.have_start_settle) patch["start_settle"] = o.start_settle;
  if (o.have_backlog_ratio) patch["backlog_ratio"] = o.backlog_ratio;
  if (!o.mesh_src_dir.empty()) patch["mesh.src_dir"] = o.mesh_src_dir;
  return patch;
}

void apply_patch(Json* config, const Json& patch) {
  if (!config->is_object()) *config = Json::object();
  for (const auto& kv : patch.obj()) {
    std::vector<std::string> parts;
    std::stringstream ss(kv.first);
    std::string p;
    while (std::getline(ss, p, '.')) parts.push_back(p);
    if (parts.empty()) continue;
    Json* t = config;
    for (size_t i = 0; i + 1 < parts.size(); i++) {
      Json& next = (*t)[parts[i]];
      if (!next.is_object()) next = Json::object();   // "mesh.src_dir" sets config["mesh"]["src_dir"]
      t = &next;
    }
    (*t)[parts.back()] = kv.second;
  }
}

int fleet_tune(const TuneOptions& o, const std::vector<std::string>& ssh, std::string* out, std::string* err) {
  long long ncpu = 0;
  if (o.per_cpu != 0) {
    Proc r = ssh_run(ssh, "getconf _NPROCESSORS_ONLN 2>/dev/null || getconf NPROCESSORS_ONLN 2>/dev/null || sysctl -n hw.ncpu");
    std::string t = trim(r.out);
    size_t sp = t.find_last_of(" \t\n");
    ncpu = atoll((sp == std::string::npos ? t : t.substr(sp + 1)).c_str());
    if (ncpu <= 0) { *err += "cannot tell how many CPUs " + o.node + " has\n"; return 1; }
  }
  Json patch = tune_patch(o, ncpu);
  if (patch.obj().empty()) { *err += "nothing to change\n"; return 1; }
  // The edit is made here, not on the worker: it needs no interpreter there. The file is replaced atomically.
  Proc cur = ssh_run(ssh, "cat ~/farmd/etc/farmd.json");
  if (!must(cur, "reading the config", err)) return 1;
  Json cfg;
  std::string perr;
  if (!Json::parse(cur.out, &cfg, &perr)) { *err += "the config on " + o.node + " is not JSON: " + perr + "\n"; return 1; }
  apply_patch(&cfg, patch);
  if (!must(ssh_run(ssh, "cat > ~/farmd/etc/farmd.json.new && mv ~/farmd/etc/farmd.json.new ~/farmd/etc/farmd.json", cfg.dump() + "\n"),
            "editing the config", err)) return 1;
  *out += o.node + ": " + patch.dump() + "\n";
  if (o.no_restart) return 0;
  Proc r = restart_worker(ssh);
  *out += r.out;
  return r.code;
}

int fleet_rc_install(const std::string& etc_dir, const std::vector<std::string>& ssh, std::string* out, std::string* err) {
  std::string etc = find_etc_dir(etc_dir), rc;
  if (etc.empty() || !read_file(etc + "/rc.d/farmd", &rc)) { *err += "the rc.d script (system/farmd-cpp/etc/rc.d/farmd) was not found: give --etc DIR\n"; return 1; }
  if (ssh_run(ssh, std::string(kPriv) + "priv true").code != 0) {
    *err += "fleet rc-install: passwordless sudo or doas is not available there\n";
    return 1;
  }
  if (!must(ssh_run(ssh, std::string(kPriv) + "cat > /tmp/farmd.rc.$$ && priv install -m 555 /tmp/farmd.rc.$$ /usr/local/etc/rc.d/farmd && rm -f /tmp/farmd.rc.$$", rc),
            "installing the rc script", err)) return 1;
  static const char* kEnableAndStart =
      "set -e; d=$HOME/farmd; u=$(id -un)\n"
      "if sudo -n true >/dev/null 2>&1; then priv() { sudo -n \"$@\"; }; else priv() { doas -n \"$@\"; }; fi\n"
      "priv sysrc farmd_enable=YES farmd_user=$u farmd_dir=$d farmd_config=$d/etc/farmd.json >/dev/null\n"
      "# stop the hand-started supervisor recorded in its pid file (only that one), then start the service\n"
      "f=$d/farmd.pid; if [ -f $f ]; then p=$(cat $f); kill $p 2>/dev/null || true; for i in 1 2 3 4 5 6 7 8 9 10; do kill -0 $p 2>/dev/null || break; sleep 1; done; rm -f $f; fi\n"
      "priv service farmd start </dev/null >/dev/null 2>&1\n"
      "sleep 2; priv service farmd status; $d/bin/farmctl status";
  Proc r = ssh_run(ssh, kEnableAndStart);
  *out += r.out;
  return r.code;
}

// ---- the fleet page as a systemd user service ----

std::string unit_quote(const std::string& s) {
  std::string r = "\"";
  for (char c : s) {
    if (c == '\\') r += "\\\\";
    else if (c == '"') r += "\\\"";
    else if (c == '%') r += "%%";
    else r += c;
  }
  return r + "\"";
}

std::string unit_render(const std::string& exec_line, const std::string& directory) {
  return "[Unit]\nDescription=farmd fleet web UI (read-only view of the build farm)\nDocumentation=file://" + directory +
         "\nAfter=network-online.target\n\n[Service]\nExecStart=" + exec_line +
         "\nRestart=always\nRestartSec=5\nKillMode=control-group\n\n[Install]\nWantedBy=default.target\n";
}

std::string unit_exec_line(const std::string& farmctl_path, const std::string& registry, const std::string& config, const std::string& listen,
                           const std::string& base, const std::string& name, const std::vector<std::string>& extra) {
  std::string line = farmctl_path + " fleet monitor --registry " + unit_quote(registry) + (config.empty() ? "" : " --farm-config " + unit_quote(config)) +
                     " --listen " + listen + " --supervise" +
                     (base.empty() ? "" : " --tunnel-base " + base) + " --mdns --name " + unit_quote(name);
  for (const auto& a : extra) line += " " + unit_quote(a);
  return line;
}

std::string unit_exec_line_events(const std::string& binary, const std::string& registry, const std::string& listen, const std::string& name, const std::vector<std::string>& extra) {
  std::string line = unit_quote(binary) + " --registry " + unit_quote(registry) + " --listen " + listen + " --mdns --name " + unit_quote(name);
  for (const auto& a : extra) line += " " + unit_quote(a);
  return line;
}

namespace {

Proc systemctl(const std::vector<std::string>& a) {
  std::vector<std::string> av = {"systemctl", "--user"};
  av.insert(av.end(), a.begin(), a.end());
  return run_argv(av);
}

bool on_path(const std::string& prog) {
  const char* p = getenv("PATH");
  std::stringstream ss(p ? p : "/usr/bin:/bin");
  std::string d;
  while (std::getline(ss, d, ':')) if (!d.empty() && access((d + "/" + prog).c_str(), X_OK) == 0) return true;
  return false;
}

void mkdirs(const std::string& path) {
  for (size_t p = 1; (p = path.find('/', p)) != std::string::npos; p++) mkdir(path.substr(0, p).c_str(), 0755);
  mkdir(path.c_str(), 0755);
}

}  // namespace

int fleet_service(const ServiceOptions& o, std::string* out, std::string* err) {
  const char* h = getenv("HOME");
  std::string home = !o.home.empty() ? o.home : h ? h : "";
  const char* x = getenv("XDG_CONFIG_HOME");
  std::string cfgdir = !o.xdg_config_home.empty() ? o.xdg_config_home : (x && *x) ? x : home + "/.config";
  const std::string unit = "farmd-fleet.service", dir = home + "/.local/farmd-fleet", udir = cfgdir + "/systemd/user";
  const std::string who = "fleet service: ";
  if (o.command == "uninstall") {
    systemctl({"disable", "--now", unit});
    unlink((udir + "/" + unit).c_str());
    systemctl({"daemon-reload"});
    unlink((dir + "/bin/farmctl").c_str());
    unlink((dir + "/bin/farmd-fleet").c_str());
    rmdir((dir + "/bin").c_str());
    *out += "removed " + unit + " (the directory " + dir + " and lingering are left as they were)\n";
    return 0;
  }
  if (o.command == "status") {
    Proc r = systemctl({"--no-pager", "status", unit});
    *out += r.out + r.err;
    return 0;
  }
  const bool events = o.command == "install-events";   // the event-subscribing service: farmd-fleet, reading the dynamic registry
  if (o.command != "install" && !events) { *err += who + "usage: install FARMCTL [FARM-CONFIG] [--registry FILE] [--listen HOST:PORT] [--port-base N] [-- FARMCTL-ARGS...] | install-events FARMD-FLEET [REGISTRY] [--listen HOST:PORT] [-- FARMD-FLEET-ARGS...] | uninstall | status\n"; return 2; }
  if (o.farmctl.empty()) { *err += who + (events ? "install-events needs FARMD-FLEET\n" : "install needs FARMCTL\n"); return 2; }
  std::string registry = !o.registry.empty() ? o.registry : (events && !o.config.empty()) ? o.config : home + "/.config/farmctl/fleet.json";   // the dynamic registry; for install the farm config is optional
  if (!is_file(o.farmctl) || access(o.farmctl.c_str(), X_OK) != 0) { *err += who + o.farmctl + " is not an executable\n"; return 1; }
  if (!events && !o.config.empty() && access(o.config.c_str(), R_OK) != 0) { *err += who + "cannot read " + o.config + "\n"; return 1; }
  if ((events || o.config.empty()) && access(registry.c_str(), R_OK) != 0) { *err += who + "no registry at " + registry + " (farmctl fleet join NAME ENDPOINT)" + (events ? "" : " and no FARM-CONFIG") + "\n"; return 1; }
  if (registry[0] != '/') { char cwd[4096]; if (getcwd(cwd, sizeof cwd)) registry = std::string(cwd) + "/" + registry; }
  std::string config = events ? "" : o.config;
  if (!config.empty() && config[0] != '/') { char cwd[4096]; if (getcwd(cwd, sizeof cwd)) config = std::string(cwd) + "/" + config; }
  if (!on_path("systemctl")) { *err += who + "systemd is not available here\n"; return 1; }
  if (systemctl({"show-environment"}).code != 0) { *err += who + "no systemd user manager for this login (XDG_RUNTIME_DIR unset?)\n"; return 1; }
  size_t colon = o.listen.rfind(':');
  std::string port = colon == std::string::npos ? o.listen : o.listen.substr(colon + 1);
  std::string host = colon == std::string::npos ? "" : o.listen.substr(0, colon);
  mkdirs(dir + "/bin");
  mkdirs(udir);
  std::string dst = dir + (events ? "/bin/farmd-fleet" : "/bin/farmctl"), body;
  if (!read_file(o.farmctl, &body)) { *err += who + "cannot read " + o.farmctl + "\n"; return 1; }
  { std::ofstream f(dst + ".new", std::ios::binary | std::ios::trunc); f << body; }
  chmod((dst + ".new").c_str(), 0755);
  if (rename((dst + ".new").c_str(), dst.c_str()) != 0) { *err += who + "cannot install " + dst + "\n"; return 1; }
  char hn[256] = {0};
  gethostname(hn, sizeof hn - 1);
  std::string name = hn;
  name = name.substr(0, name.find('.'));
  { std::ofstream f(udir + "/" + unit, std::ios::trunc); f << unit_render(events ? unit_exec_line_events(dst, registry, o.listen, name, o.extra) : unit_exec_line(dst, registry, config, o.listen, o.port_base, name, o.extra), dir); }
  systemctl({"daemon-reload"});
  systemctl({"enable", unit});
  systemctl({"restart", unit});
  const char* u = getenv("USER");
  std::string user = u ? u : "";
  if (!user.empty() && on_path("loginctl")) {
    Proc l = run_argv({"loginctl", "show-user", user, "-p", "Linger"});
    if (l.out.find("yes") == std::string::npos &&   // a user service stops at logout unless the user lingers
        run_argv({"loginctl", "enable-linger", user}).code != 0)
      *err += "note: could not enable lingering; the service runs while you are logged in. As root: loginctl enable-linger " + user + "\n";
  }
  sleep(3);
  if (systemctl({"is-active", unit}).code != 0) {
    *err += systemctl({"--no-pager", "status", unit}).out;
    *err += who + "the service did not start\n";
    return 1;
  }
  *out += unit + " is active (read-only fleet page).\n";
  bool any = host == "0.0.0.0" || host.empty();
  if (any) *out += "  on this host:  http://127.0.0.1:" + port + "/\n";
  *out += "  on the LAN:    http://" + name + ":" + port + "/   http://" + name + ".local:" + port + "/\n";
  if (any) {
    Proc ips = run_argv({"hostname", "-I"});
    std::stringstream ss(ips.out);
    std::string ip;
    while (ss >> ip) if (ip.find(':') == std::string::npos) *out += "                 http://" + ip + ":" + port + "/\n";
    *err += "  warning: listening on every interface (tailscale, docker and libvirt bridges too); prefer --listen LAN-ADDRESS:" + port +
            " and --mdns-address LAN-ADDRESS\n";
  } else {
    *out += "  listening only on " + host + " (127.0.0.1 and other interfaces are refused)\n";
  }
  *out += "  stop:          systemctl --user stop " + unit + "      (remove: farmctl fleet service uninstall)\n";
  return 0;
}

}  // namespace farmd
