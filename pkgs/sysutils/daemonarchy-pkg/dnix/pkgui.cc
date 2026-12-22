#include "pkgui.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <set>

namespace dnix {

const char *view_name(View v) {
  switch (v) {
    case View::Browse: return "Browse";
    case View::Installed: return "Installed";
    case View::Updates: return "Updates";
    case View::Queue: return "Queue";
    case View::Repositories: return "Repositories";
  }
  return "";
}

Browser::Browser(Catalog catalog, std::vector<Installed> installed, RepoConfig config, std::string root)
    : catalog_(std::move(catalog)), installed_(std::move(installed)), config_(std::move(config)), root_(std::move(root)) {}

std::string Browser::badge(const App &a) const {
  for (auto &i : installed_) if (i.name == a.name) return i.set == a.set ? "installed" : "update";
  return "available";
}

size_t Browser::updates() const {
  size_t n = 0;
  for (auto &a : catalog_.apps) if (badge(a) == "update") n++;
  return n;
}

std::vector<Row> Browser::rows(View view, const std::string &query, size_t limit, size_t *total) const {
  std::vector<const App *> found = search_apps(catalog_, query);
  std::vector<Row> out;
  size_t n = 0;
  for (auto *a : found) {
    std::string b = badge(*a);
    if (view == View::Installed && b == "available") continue;
    if (view == View::Updates && b != "update") continue;
    if (view == View::Queue) {
      bool queued = false;
      for (auto &q : queue_) queued = queued || q.name == a->name;
      if (!queued) continue;
    }
    if (view == View::Repositories) break;
    n++;
    if (out.size() < limit) {
      std::string version = a->version;
      if (b != "available") for (auto &i : installed_) if (i.name == a->name && b == "installed") version = i.version;
      out.push_back({a->name, version, a->comment, b, a->category, a->kind});
    }
  }
  if (total) *total = n;
  return out;
}

std::optional<Detail> Browser::detail(const std::string &name) const {
  const App *a = catalog_.find(name);
  const Installed *inst = nullptr;
  for (auto &i : installed_) if (i.name == name) inst = &i;
  if (!a && !inst) return std::nullopt;
  Detail d;
  d.name = name;
  if (a) {
    d.title = a->title; d.comment = a->comment; d.note = a->note; d.category = a->category; d.kind = a->kind;
    d.version = a->version; d.size = a->size; d.installed_size = a->installed_size; d.requires_ = a->requires_;
  }
  if (inst) d.installed_version = inst->version;
  if (inst) {
    d.actions.push_back("remove");
    if (a && a->set != inst->set) d.actions.insert(d.actions.begin(), "upgrade");
    if (!a) d.unavailable = "the sources no longer offer this application";
  } else {
    d.actions.push_back("install");
  }
  return d;
}

std::vector<std::string> Browser::repository_lines() const {
  std::vector<std::string> out;
  for (auto &s : config_.sources) out.push_back("source " + s);
  for (auto &k : config_.keys) out.push_back("key " + k.substr(0, k.find(':')));
  out.push_back(std::string("unsigned development sets: ") + (config_.allow_unsigned_dev ? "accepted" : "refused"));
  if (config_.sources.empty()) out.push_back("no sources are configured");
  if (!catalog_.digest.empty()) out.push_back("catalog " + catalog_.digest.substr(0, 16) + " (" + catalog_.status + ")");
  return out;
}

void Browser::enqueue(const std::string &action, const std::string &name) {
  for (auto &q : queue_)
    if (q.name == name) { q.action = action; return; }
  queue_.push_back({action, name});
}

void Browser::dequeue(const std::string &name) {
  queue_.erase(std::remove_if(queue_.begin(), queue_.end(), [&](const QueueEntry &q) { return q.name == name; }), queue_.end());
}

std::vector<Plan> Browser::plans() const {
  std::vector<Plan> out;
  for (const char *action : {"install", "upgrade", "remove"}) {
    std::vector<std::string> names;
    for (auto &q : queue_) if (q.action == action) names.push_back(q.name);
    if (names.empty()) continue;
    out.push_back(make_plan(action, names, action == std::string("remove") && catalog_.apps.empty() ? nullptr : &catalog_, root_));
  }
  return out;
}

std::vector<std::string> default_elevate() {
  const char *ask = getenv("SUDO_ASKPASS");
  if (ask && *ask) return {"sudo", "-A", "--"};
  return {"sudo", "-n", "--"};
}

std::vector<std::string> helper_argv(const Plan &plan, const std::string &helper, const std::vector<std::string> &elevate, const std::vector<std::string> &extra) {
  std::vector<std::string> a = elevate;
  a.push_back(helper);
  a.push_back(plan.action);
  a.push_back("--identity");
  a.push_back(plan.identity);
  for (auto &e : extra) a.push_back(e);
  for (auto &n : plan.requested) a.push_back(n);
  return a;
}

// ---- progress

void Progress::begin(int items) {
  *this = Progress();
  state = "running";
  total = items;
}

void Progress::feed(const std::string &line) {
  log.push_back(line);
  if (line.rfind("@@phase ", 0) == 0) { phase = line.substr(8); return; }
  if (line.rfind("@@plan ", 0) == 0) {
    try {
      Json j = Json::parse(line.substr(7));
      if (const Json *a = j.find("archives")) if (a->is(Json::Int) && a->i > total) total = (int)a->i;
    } catch (const Error &) {}
    return;
  }
  if (line.rfind("@@result ", 0) == 0) {
    try {
      Json j = Json::parse(line.substr(9));
      auto str = [&](const char *k) { const Json *v = j.find(k); return v && v->is(Json::String) ? v->s : std::string(); };
      std::string st = str("status");
      state = st == "ok" ? "done" : (st == "refused" ? "refused" : "failed");
      reason = str("reason");
      detail = str("detail");
      identity = str("identity");
      if (const Json *e = j.find("exit")) if (e->is(Json::Int)) exit_code = (int)e->i;
      if (const Json *g = j.find("generation")) if (g->is(Json::Int)) generation = (int)g->i;
    } catch (const Error &) {}
    return;
  }
  for (const char *k : {"install ", "upgrade ", "remove "})
    if (line.rfind(k, 0) == 0) { started++; return; }
}

void Progress::finish_process(int status) {
  if (state == "running") {
    state = "failed";
    reason = "no-result";
    detail = WIFEXITED(status) ? "the helper ended (status " + std::to_string(WEXITSTATUS(status)) + ") without a result"
                               : "the helper was stopped";
    exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
  }
}

double Progress::fraction() const {
  if (state == "done") return 1.0;
  if (total <= 0) return 0.0;
  double f = (double)std::max(0, started - 1) / total;
  return f > 0.99 ? 0.99 : f;
}

std::string Progress::text() const {
  if (state == "idle") return "";
  if (state == "running") return (phase.empty() ? std::string("Working") : phase == "install" ? std::string("Installing") : phase) + " " + std::to_string(std::min(started, total)) + " of " + std::to_string(total);
  if (state == "done") return "Done: generation " + std::to_string(generation) + " is current";
  if (state == "refused") return reason == "plan-changed" ? "The plan changed; review it again" : "Refused: " + (detail.empty() ? reason : detail);
  return "Failed: " + (detail.empty() ? reason : detail);
}

// ---- child process

Child::~Child() {
  terminate();
  if (fd_ >= 0) close(fd_);
}

bool Child::start(const std::vector<std::string> &argv, std::string *error) {
  int p[2];
  if (pipe(p) != 0) { *error = strerror(errno); return false; }
  pid_ = fork();
  if (pid_ < 0) { *error = strerror(errno); close(p[0]); close(p[1]); return false; }
  if (pid_ == 0) {
    setsid();
    dup2(p[1], 1);
    dup2(p[1], 2);
    close(p[0]);
    close(p[1]);
    std::vector<char *> a;
    for (auto &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    dprintf(2, "%s: %s\n", a[0], strerror(errno));
    _exit(127);
  }
  close(p[1]);
  fd_ = p[0];
  fcntl(fd_, F_SETFL, fcntl(fd_, F_GETFL) | O_NONBLOCK);
  fcntl(fd_, F_SETFD, FD_CLOEXEC);
  return true;
}

std::vector<std::string> Child::read_lines() {
  std::vector<std::string> out;
  if (fd_ < 0) return out;
  char b[4096];
  for (;;) {
    ssize_t n = read(fd_, b, sizeof b);
    if (n > 0) { partial_.append(b, (size_t)n); continue; }
    if (n == 0) { close(fd_); fd_ = -1; break; }
    if (errno == EINTR) continue;
    break;   // EAGAIN: nothing more for now
  }
  size_t nl;
  while ((nl = partial_.find('\n')) != std::string::npos) {
    out.push_back(partial_.substr(0, nl));
    partial_.erase(0, nl + 1);
  }
  if (fd_ < 0 && !partial_.empty()) { out.push_back(partial_); partial_.clear(); }
  return out;
}

bool Child::finished(int *status) {
  if (pid_ > 0 && !exited_) {
    int st = 0;
    pid_t r = waitpid(pid_, &st, WNOHANG);
    if (r == pid_) { exited_ = true; status_ = st; }
  }
  if (!exited_ && pid_ > 0) return false;
  if (fd_ >= 0) return false;        // output not drained yet
  if (status) *status = status_;
  return true;
}

void Child::terminate() {
  if (pid_ > 0 && !exited_) {
    kill(-pid_, SIGTERM);
    int st = 0;
    for (int i = 0; i < 50; i++) {
      if (waitpid(pid_, &st, WNOHANG) == pid_) { exited_ = true; status_ = st; return; }
      usleep(20000);
    }
    kill(-pid_, SIGKILL);
    waitpid(pid_, &st, 0);
    exited_ = true;
    status_ = st;
  }
}

// ---- colour (the SDK palette's values)

namespace {
struct Rgb { int r, g, b; };
std::string hexc(Rgb c) {
  char b[8];
  snprintf(b, sizeof b, "#%02x%02x%02x", c.r, c.g, c.b);
  return b;
}
}  // namespace

std::string theme_css() {
  const Rgb background{16, 16, 24}, surface{24, 24, 34}, raised{32, 32, 44}, white{240, 240, 240}, gray{150, 150, 150}, dim{90, 90, 100},
      cyan{0, 230, 255}, green{0, 220, 90}, red{255, 60, 60}, yellow{255, 220, 0}, purple{132, 93, 249}, magenta{230, 50, 140};
  std::string c;
  c += "window, .background { background-color: " + hexc(background) + "; color: " + hexc(white) + "; }\n";
  c += ".sidebar { background-color: " + hexc(surface) + "; }\n";
  c += ".sidebar row { padding: 8px 14px; }\n";
  c += ".sidebar row:selected { background-color: " + hexc(raised) + "; border-left: 3px solid " + hexc(purple) + "; }\n";
  c += ".content, .detail { background-color: " + hexc(background) + "; }\n";
  c += "list row { padding: 6px 10px; }\n";
  c += "list row:selected { background-color: " + hexc(raised) + "; }\n";
  c += ".dim { color: " + hexc(gray) + "; }\n";
  c += ".faint { color: " + hexc(dim) + "; }\n";
  c += ".chip { border-radius: 8px; padding: 1px 8px; background-color: " + hexc(raised) + "; }\n";
  c += ".chip-installed { color: " + hexc(green) + "; }\n";
  c += ".chip-update { color: " + hexc(cyan) + "; }\n";
  c += ".chip-available { color: " + hexc(gray) + "; }\n";
  c += ".chip-install { color: " + hexc(green) + "; }\n";
  c += ".chip-upgrade { color: " + hexc(cyan) + "; }\n";
  c += ".chip-remove { color: " + hexc(red) + "; }\n";
  c += ".chip-unsigned { color: " + hexc(yellow) + "; }\n";
  c += "progressbar progress { background-color: " + hexc(magenta) + "; }\n";
  c += "button.suggested-action { background-color: " + hexc(purple) + "; color: " + hexc(white) + "; }\n";
  c += "button.destructive-action { background-color: " + hexc(red) + "; color: " + hexc(background) + "; }\n";
  return c;
}

std::string chip_text(const std::string &kind) {
  static const struct { const char *k, *t; } names[] = {{"installed", "Installed"}, {"update", "Update"}, {"available", "Available"},
                                                       {"install", "Install"}, {"upgrade", "Upgrade"}, {"remove", "Remove"},
                                                       {"unsigned", "Not signed"}};
  for (auto &n : names) if (kind == n.k) return n.t;
  return kind;
}

}  // namespace dnix
