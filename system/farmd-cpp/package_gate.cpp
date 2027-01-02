// SPDX-License-Identifier: BSD-2-Clause
#include "package_gate.hpp"

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <thread>

namespace farmd {

bool valid_package_name(const std::string& n) {
  if (n.empty() || n.size() > 128 || !isalnum(static_cast<unsigned char>(n[0]))) return false;
  for (char c : n) if (!isalnum(static_cast<unsigned char>(c)) && c != '.' && c != '_' && c != '+' && c != '-') return false;
  return true;
}

PackageConfig default_package_config() {
  PackageConfig c;
#ifdef __FreeBSD__
  std::vector<std::string> priv;
  if (geteuid() != 0) {
    struct stat st;
    priv = {stat("/usr/local/bin/sudo", &st) == 0 ? "/usr/local/bin/sudo" : "/usr/local/bin/doas", "-n"};
  }
  c.check = {"/usr/sbin/pkg", "info", "-e"};
  c.plan = priv;
  c.plan.insert(c.plan.end(), {"/usr/sbin/pkg", "install", "-n"});
  c.install = priv;
  c.install.insert(c.install.end(), {"/usr/sbin/pkg", "install", "-y"});
#endif
  return c;
}

namespace {
std::string words(const std::vector<std::string>& v) {
  std::string o;
  for (const auto& s : v) o += (o.empty() ? "" : " ") + s;
  return o;
}
std::string last_line(const ExecResult& r) {
  std::string t = r.err.empty() ? r.out : r.err;
  while (!t.empty() && (t.back() == '\n' || t.back() == ' ')) t.pop_back();
  size_t at = t.rfind('\n');
  t = at == std::string::npos ? t : t.substr(at + 1);
  return t.substr(0, 300);
}
}  // namespace

struct PackageGate::State {
  struct Set {
    std::vector<std::string> packages;
    bool pending = true, ok = false;
    double until = 0;
    std::string why;
  };
  PackageConfig cfg;
  Hooks h;
  std::mutex mu;        // sets, queue, stop
  std::mutex kick_mu;   // held while kicking, so that the destructor can wait for a kick in progress (never taken under mu)
  std::condition_variable cv;
  std::map<std::string, Set> sets;
  std::deque<std::string> queue;
  bool stop = false;

  std::vector<std::string> missing(const std::vector<std::string>& want) {
    std::vector<std::string> out;
    for (const auto& p : want) {
      std::vector<std::string> argv = cfg.check;
      argv.push_back(p);
      if (h.exec(argv, 120).rc != 0) out.push_back(p);
    }
    return out;
  }

  // "" when every package is installed (installing what was not), else why not.
  std::string satisfy(const std::vector<std::string>& want) {
    if (cfg.check.empty()) return "this worker has no package manager farmd can use; needs: " + words(want);
    std::vector<std::string> need = missing(want);
    if (need.empty()) return "";
    if (cfg.install.empty()) return "missing host packages (installing is off on this worker): " + words(need);
    if (!cfg.plan.empty()) {
      std::vector<std::string> argv = cfg.plan;
      argv.insert(argv.end(), need.begin(), need.end());
      ExecResult r = h.exec(argv, 600);
      if (r.out.find("to be REMOVED") != std::string::npos)
        return "installing " + words(need) + " would remove packages from this worker; not done";
    }
    std::vector<std::string> argv = cfg.install;
    argv.insert(argv.end(), need.begin(), need.end());
    ExecResult r = h.exec(argv, cfg.timeout_s);
    std::vector<std::string> still = missing(need);
    if (still.empty()) return "";
    return "cannot install host packages " + words(still) + " (" + (r.timed_out ? std::string("timed out") : "exit " + std::to_string(r.rc) + ": " + last_line(r)) + ")";
  }

  static void run(std::shared_ptr<State> s) {
    for (;;) {
      std::string key;
      std::vector<std::string> want;
      {
        std::unique_lock<std::mutex> l(s->mu);
        s->cv.wait(l, [&] { return s->stop || !s->queue.empty(); });
        if (s->stop) return;
        key = s->queue.front();
        s->queue.pop_front();
        want = s->sets[key].packages;
      }
      std::string why = s->satisfy(want);
      {
        std::lock_guard<std::mutex> l(s->mu);
        Set& x = s->sets[key];
        x.pending = false;
        x.ok = why.empty();
        x.why = why;
        x.until = s->h.clock() + (x.ok ? s->cfg.ok_ttl : s->cfg.failure_ttl);
      }
      std::lock_guard<std::mutex> k(s->kick_mu);
      if (s->h.kick) s->h.kick();
    }
  }
};

PackageGate::PackageGate(PackageConfig cfg, Hooks h) : s_(std::make_shared<State>()) {
  if (!h.exec) h.exec = [](const std::vector<std::string>& argv, int timeout_s) { return exec_capture(argv, nullptr, timeout_s); };
  if (!h.clock) h.clock = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
  s_->cfg = std::move(cfg);
  s_->h = std::move(h);
  std::thread(State::run, s_).detach();
}

PackageGate::~PackageGate() {
  {
    std::lock_guard<std::mutex> l(s_->mu);
    s_->stop = true;
  }
  s_->cv.notify_all();
  std::lock_guard<std::mutex> k(s_->kick_mu);
  s_->h.kick = nullptr;
}

PackageGate::Out PackageGate::check(const std::vector<std::string>& packages, std::string* why) {
  if (packages.empty()) return Out::Start;
  std::vector<std::string> want = packages;
  std::sort(want.begin(), want.end());
  want.erase(std::unique(want.begin(), want.end()), want.end());
  const std::string key = words(want);
  std::lock_guard<std::mutex> l(s_->mu);
  auto it = s_->sets.find(key);
  if (it != s_->sets.end()) {
    State::Set& x = it->second;
    if (x.pending) return Out::Defer;
    if (s_->h.clock() < x.until) {
      if (x.ok) return Out::Start;
      *why = x.why;
      return Out::Refuse;
    }
  }
  State::Set n;
  n.packages = want;
  s_->sets[key] = n;
  s_->queue.push_back(key);
  s_->cv.notify_all();
  return Out::Defer;
}

}  // namespace farmd
