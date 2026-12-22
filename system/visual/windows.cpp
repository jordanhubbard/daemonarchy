// SPDX-License-Identifier: BSD-2-Clause
#include "windows.hpp"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <regex>

namespace davisual {
namespace windows {

const std::vector<std::string> VERBS = {"open", "close", "resize", "select", "list", "title"};

static double now_s() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

std::string clean_title(const std::string& text) {
  std::u32string keep;
  for (char32_t c : utf32(text)) {
    if (c < 0x20 || c == 0x7f || (c >= 0x80 && c < 0xA0)) continue;
    if (c < 0x80 && std::strchr("#'\"\\`$;", static_cast<char>(c))) continue;
    keep += c;
  }
  size_t a = 0, b = keep.size();
  while (a < b && (keep[a] == U' ' || keep[a] == U'\t')) ++a;
  while (b > a && (keep[b - 1] == U' ' || keep[b - 1] == U'\t')) --b;
  keep = keep.substr(a, b - a);
  if (keep.size() > static_cast<size_t>(TITLE)) keep.resize(TITLE);
  return keep.empty() ? "window" : utf8(keep);
}

static bool bounded(const Json& v, int lo, int hi) { return v.is_int() && v.as_int() >= lo && v.as_int() <= hi; }

Window::Window(int w, std::string t, int c, int r) : wid(w), title(std::move(t)), cols(c), rows(r), since(now_s()) {}

// ---- inline ----
void InlineBackend::close(Window& w) { order.erase(std::remove(order.begin(), order.end(), w.wid), order.end()); }
void InlineBackend::select(Window& w) { close(w); order.push_back(w.wid); }
void InlineBackend::observe(const std::vector<Window*>& ws, std::map<int, std::pair<int, int>>* sizes, std::map<int, std::vector<std::string>>*) {
  for (auto* w : ws) (*sizes)[w->wid] = {w->cols, w->rows};
}
void InlineBackend::compose(Canvas& canvas, const std::vector<const Window*>& windows) const {
  std::map<int, const Window*> by_id;
  for (auto* w : windows) by_id[w->wid] = w;
  for (size_t rank = 0; rank < order.size(); ++rank) {
    auto it = by_id.find(order[rank]);
    if (it == by_id.end()) continue;
    const Window& w = *it->second;
    int cols = std::min(w.cols, std::max(1, canvas.width - 2)), rows = std::min(w.rows, std::max(1, canvas.height - 3));
    int x = std::min(2 + 3 * static_cast<int>(rank), std::max(0, canvas.width - cols - 2));
    int y = std::min(1 + static_cast<int>(rank), std::max(0, canvas.height - rows - 3));
    bool front = rank + 1 == order.size();
    Style frame = front ? Style(CYAN, std::nullopt, true) : Style(DIM);
    canvas.fill(x, y, cols + 2, rows + 2, " ", Style());
    std::string bar;
    for (int i = 0; i < cols; ++i) bar += "─";
    canvas.put(x, y, "┌" + bar + "┐", frame);
    for (int row = 0; row < rows; ++row) {
      canvas.put(x, y + 1 + row, "│", frame);
      canvas.put(x + cols + 1, y + 1 + row, "│", frame);
    }
    canvas.put(x, y + rows + 1, "└" + bar + "┘", frame);
    std::u32string t = utf32(" " + w.title + " ");
    if (static_cast<int>(t.size()) > cols - 2) t.resize(std::max(0, cols - 2));
    canvas.put(x + 2, y, t, Style(front ? WHITE : GRAY, std::nullopt, true));
    for (size_t ry = 0; ry < w.frame.size() && static_cast<int>(ry) < rows; ++ry)
      for (auto& run : w.frame[ry])
        if (run.x < cols) canvas.put(x + 1 + run.x, y + 1 + static_cast<int>(ry), run.text, run.style, cols - run.x);
  }
}

// ---- tmux ----
static std::string shell_quote(const std::string& s) {
  if (!s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isalnum(c) || std::strchr("@%+=:,./-_", c); })) return s;
  std::string out = "'";
  for (char c : s) out += c == '\'' ? std::string("'\"'\"'") : std::string(1, c);
  return out + "'";
}

TmuxBackend::TmuxBackend(std::string tmux, std::string socket_name, std::string session, std::string viewer)
    : tmux_(std::move(tmux)), socket_(std::move(socket_name)), session_(std::move(session)), viewer_(std::move(viewer)) {}
TmuxBackend::~TmuxBackend() { shutdown(); }

std::pair<int, std::string> TmuxBackend::run(const std::vector<std::string>& args, int timeout_s) {
  std::vector<std::string> argv = {tmux_};
  if (!socket_.empty()) { argv.push_back("-L"); argv.push_back(socket_); }
  argv.insert(argv.end(), args.begin(), args.end());
  int p[2];
  if (pipe(p) != 0) return {1, ""};
  pid_t pid = fork();
  if (pid < 0) { ::close(p[0]); ::close(p[1]); return {1, ""}; }
  if (pid == 0) {
    int dn = ::open("/dev/null", O_RDWR);
    if (dn >= 0) { dup2(dn, 0); dup2(dn, 2); }
    dup2(p[1], 1);
    ::close(p[0]); ::close(p[1]);
    std::vector<char*> a;
    for (auto& s : argv) a.push_back(const_cast<char*>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  ::close(p[1]);
  std::string out;
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeout_s);
  bool timed_out = false;
  for (;;) {
    auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
    if (left <= 0) { timed_out = true; break; }
    struct pollfd pf = {p[0], POLLIN, 0};
    int r = ::poll(&pf, 1, static_cast<int>(left));
    if (r < 0 && errno == EINTR) continue;
    if (r <= 0) { timed_out = true; break; }
    char buf[4096];
    ssize_t n = ::read(p[0], buf, sizeof buf);
    if (n <= 0) break;
    out.append(buf, static_cast<size_t>(n));
  }
  ::close(p[0]);
  if (timed_out) kill(pid, SIGKILL);
  int st = 0;
  waitpid(pid, &st, 0);
  if (timed_out || !WIFEXITED(st)) return {1, ""};
  while (!out.empty() && std::isspace(static_cast<unsigned char>(out.back()))) out.pop_back();
  size_t b = 0;
  while (b < out.size() && std::isspace(static_cast<unsigned char>(out[b]))) ++b;
  return {WEXITSTATUS(st), out.substr(b)};
}

std::vector<std::string> TmuxBackend::target() const {
  return session_.empty() ? std::vector<std::string>{} : std::vector<std::string>{"-t", session_ + ":"};
}
bool TmuxBackend::available() {
  if (socket_.empty() && !std::getenv("TMUX")) return false;
  return run({"display-message", "-p", "#{session_id}"}).first == 0;
}

static bool tmux_id(const std::string& s) { return std::regex_match(s, std::regex("^@\\d{1,9}$")); }

std::string TmuxBackend::open(Window& w) {
  if (dir_.empty()) {
    const char* base = std::getenv("TMPDIR");
    std::string t = std::string(base && *base ? base : "/tmp") + "/daemonarchy-windows.XXXXXX";
    std::vector<char> buf(t.begin(), t.end());
    buf.push_back(0);
    if (!mkdtemp(buf.data())) return "tmux-refused";
    dir_ = buf.data();
    chmod(dir_.c_str(), 0700);
  }
  std::string path = dir_ + "/w" + std::to_string(w.wid) + ".sock";
  int listener = socket(AF_UNIX, SOCK_STREAM, 0);
  struct sockaddr_un addr;
  std::memset(&addr, 0, sizeof addr);
  addr.sun_family = AF_UNIX;
  if (path.size() >= sizeof addr.sun_path) { ::close(listener); return "tmux-refused"; }
  std::strcpy(addr.sun_path, path.c_str());
  if (bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0 || listen(listener, 1) != 0) { ::close(listener); return "tmux-refused"; }
  std::string command = shell_quote(viewer_) + " " + shell_quote(path) + " " + std::to_string(w.wid);
  std::vector<std::string> args = {"new-window", "-d", "-P", "-F", "#{window_id}"};
  for (auto& t : target()) args.push_back(t);
  args.push_back("-n"); args.push_back(w.title); args.push_back(command);
  auto r = run(args);
  if (r.first != 0 || !tmux_id(r.second)) { ::close(listener); return "tmux-refused"; }
  w.handle = r.second;
  created.insert(r.second);
  struct pollfd pf = {listener, POLLIN, 0};
  int ready = ::poll(&pf, 1, 4000);
  int conn = ready > 0 ? accept(listener, nullptr, nullptr) : -1;
  if (conn < 0) { close(w); ::close(listener); return "viewer-did-not-start"; }
  w.conn = conn;
  fcntl(conn, F_SETFL, fcntl(conn, F_GETFL) | O_NONBLOCK);
  ::close(listener);
  resize(w);
  return "";
}
void TmuxBackend::resize(Window& w) {
  if (!owned(w)) return;
  run({"set-window-option", "-t", w.handle, "window-size", "manual"});
  run({"resize-window", "-t", w.handle, "-x", std::to_string(w.cols), "-y", std::to_string(w.rows)});
}
void TmuxBackend::select(Window& w) { if (owned(w)) run({"select-window", "-t", w.handle}); }
void TmuxBackend::retitle(Window& w) { if (owned(w)) run({"rename-window", "-t", w.handle, w.title}); }
void TmuxBackend::close(Window& w) {
  if (owned(w)) { run({"kill-window", "-t", w.handle}); created.erase(w.handle); }
  if (w.conn >= 0) { ::close(w.conn); w.conn = -1; }
}

std::vector<Json> TmuxBackend::read(Window& w) {
  std::vector<Json> messages;
  if (w.conn < 0) return messages;
  struct pollfd pf = {w.conn, POLLIN, 0};
  if (::poll(&pf, 1, 0) > 0) {
    char buf[65536];
    ssize_t n = recv(w.conn, buf, sizeof buf, 0);
    if (n == 0) w.gone = true;
    else if (n > 0) w.inbox.append(buf, static_cast<size_t>(n));
    else if (errno != EAGAIN && errno != EINTR) w.gone = true;
  }
  if (w.inbox.size() > (1u << 16)) w.inbox.erase(0, w.inbox.size() - (1u << 16));
  size_t nl;
  while ((nl = w.inbox.find('\n')) != std::string::npos) {
    std::string line = w.inbox.substr(0, nl);
    w.inbox.erase(0, nl + 1);
    Json v;
    std::string err;
    if (Json::parse(line, &v, &err) && v.is_object()) messages.push_back(v);
  }
  return messages;
}

void TmuxBackend::observe(const std::vector<Window*>& ws, std::map<int, std::pair<int, int>>* sizes, std::map<int, std::vector<std::string>>* actions) {
  std::vector<std::string> args = {"list-windows"};
  for (auto& t : target()) args.push_back(t);
  args.push_back("-F"); args.push_back("#{window_id} #{window_width} #{window_height}");
  auto r = run(args);
  if (r.first == 0) {
    std::map<std::string, std::pair<int, int>> live;
    size_t pos = 0;
    while (pos <= r.second.size()) {
      size_t nl = r.second.find('\n', pos);
      std::string line = r.second.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
      std::vector<std::string> parts;
      size_t a = 0;
      while (a < line.size()) {
        while (a < line.size() && std::isspace(static_cast<unsigned char>(line[a]))) ++a;
        size_t b = a;
        while (b < line.size() && !std::isspace(static_cast<unsigned char>(line[b]))) ++b;
        if (b > a) parts.push_back(line.substr(a, b - a));
        a = b;
      }
      auto digits = [](const std::string& s) { return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); }); };
      if (parts.size() == 3 && tmux_id(parts[0]) && digits(parts[1]) && digits(parts[2])) live[parts[0]] = {std::atoi(parts[1].c_str()), std::atoi(parts[2].c_str())};
      if (nl == std::string::npos) break;
      pos = nl + 1;
    }
    for (auto* w : ws) { auto it = live.find(w->handle); if (it != live.end()) (*sizes)[w->wid] = it->second; }
  }
  for (auto* w : ws)
    for (auto& m : read(*w)) {
      if (m.get("e").str() == "actions" && m.get("a").is_array()) {
        int n = 0;
        for (auto& a : m.get("a").arr()) if (n++ < 16) (*actions)[w->wid].push_back(a.is_string() ? a.as_string() : a.dump());
      } else if (m.get("e").str() == "size" && bounded(m.get("c"), 1, 1000) && bounded(m.get("r"), 1, 1000)) {
        (*sizes)[w->wid] = {static_cast<int>(m.get("c").as_int()), static_cast<int>(m.get("r").as_int())};
      }
    }
}

void TmuxBackend::send_frame(Window& w) {
  if (w.conn < 0 || !w.has_frame) return;
  Json rows = Json::array();
  for (auto& row : w.frame) {
    Json r = Json::array();
    for (auto& run : row) {
      Json e = Json::array();
      e.push(run.x); e.push(run.text);
      Json st = Json::array();
      for (auto& c : {run.style.fg, run.style.bg}) {
        if (c) { Json col = Json::array(); col.push(c->r); col.push(c->g); col.push(c->b); st.push(col); } else st.push(Json());
      }
      st.push(run.style.bold);
      e.push(st);
      r.push(e);
    }
    rows.push(r);
  }
  Json msg = Json::object();
  msg["rows"] = rows;
  msg["title"] = w.title;
  std::string data = msg.dump() + "\n";
  int flags = fcntl(w.conn, F_GETFL);
  fcntl(w.conn, F_SETFL, flags & ~O_NONBLOCK);
  struct timeval tv = {0, 500000};
  setsockopt(w.conn, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
  size_t off = 0;
  bool ok = true;
  while (off < data.size()) {
    ssize_t n = send(w.conn, data.data() + off, data.size() - off, 0);
    if (n < 0) { if (errno == EINTR) continue; ok = false; break; }
    off += static_cast<size_t>(n);
  }
  fcntl(w.conn, F_SETFL, flags | O_NONBLOCK);
  if (!ok) w.gone = true;
}

std::string TmuxBackend::spawn(const std::string& title, const std::vector<std::string>& argv, const std::map<std::string, std::string>& env) {
  std::vector<std::string> args = {"new-window", "-P", "-F", "#{window_id}"};
  for (auto& kv : env)
    if (std::regex_match(kv.first, std::regex("^[A-Z][A-Z0-9_]*$"))) { args.push_back("-e"); args.push_back(kv.first + "=" + kv.second); }
  for (auto& t : target()) args.push_back(t);
  args.push_back("-n"); args.push_back(clean_title(title));
  std::string cmd;
  for (size_t i = 0; i < argv.size(); ++i) cmd += (i ? " " : "") + shell_quote(argv[i]);
  args.push_back(cmd);
  auto r = run(args);
  if (r.first == 0 && tmux_id(r.second)) { created.insert(r.second); return r.second; }
  return "";
}

void TmuxBackend::shutdown() {
  if (dir_.empty()) return;
  std::string cmd = "rm -f " + shell_quote(dir_) + "/* && rmdir " + shell_quote(dir_) + " 2>/dev/null";
  if (std::system(cmd.c_str()) != 0) {}
  dir_.clear();
}

std::unique_ptr<Backend> choose_backend(const Capabilities& caps, const Env& env, const std::string& tmux, const std::string& viewer) {
  if (caps.plain) return std::make_unique<NoWindows>();
  auto it = env.find("TMUX");
  if (it != env.end() && !it->second.empty()) {
    auto backend = std::make_unique<TmuxBackend>(tmux, "", "", viewer);
    if (backend->available()) return backend;
  }
  return std::make_unique<InlineBackend>();
}

// ---- the manager ----
WindowManager::WindowManager(Backend* b, bool a, int m) : backend(b), allowed(a), max_windows(std::max(MAX_WINDOWS_MIN, std::min(MAX_WINDOWS_MAX, m))) {}
WindowManager::~WindowManager() = default;

static Json obj() { return Json::object(); }

void WindowManager::refuse(const Json& ref, const std::string& op, const std::string& reason) {
  Json e = obj();
  e["e"] = "refused"; e["op"] = op; e["ref"] = ref; e["reason"] = reason;
  events.push_back(e);
}

void WindowManager::handle(const Json& ops) {
  if (!ops.is_array()) return;
  int index = 0;
  for (auto& op : ops.arr()) {
    Json ref = op.is_object() && op.get("ref").is_int() ? op.get("ref") : Json();
    if (index++ >= OPS_PER_TICK) { ++dropped; refuse(ref, "rate", "rate"); continue; }
    if (!op.is_object() || std::find(VERBS.begin(), VERBS.end(), op.get("op").str("\x01")) == VERBS.end()) { refuse(Json(), "unknown", "bad-request"); continue; }
    std::string verb = op.get("op").as_string();
    if (!allowed) { refuse(ref, verb, "no-window-capability"); continue; }
    if (verb == "open") do_open(op, ref);
    else if (verb == "close") do_close(op, ref);
    else if (verb == "resize") do_resize(op, ref);
    else if (verb == "select") do_select(op, ref);
    else if (verb == "title") do_title(op, ref);
    else do_list(op, ref);
  }
}

const Window* WindowManager::owned(const Json& op) const {
  const Json& w = op.get("w");
  if (!w.is_int()) return nullptr;
  auto it = windows.find(static_cast<int>(w.as_int()));
  return it == windows.end() ? nullptr : it->second.get();
}

void WindowManager::do_open(const Json& op, const Json& ref) {
  if (static_cast<int>(windows.size()) >= max_windows) return refuse(ref, "open", "limit");
  if (!bounded(op.get("cols"), COLS_MIN, COLS_MAX) || !bounded(op.get("rows"), ROWS_MIN, ROWS_MAX)) return refuse(ref, "open", "size");
  int cols = static_cast<int>(op.get("cols").as_int()), rows = static_cast<int>(op.get("rows").as_int());
  auto window = std::make_unique<Window>(next_id, clean_title(op.has("title") ? (op.get("title").is_string() ? op.get("title").as_string() : op.get("title").dump()) : "window"), cols, rows);
  std::string reason = backend->open(*window);
  if (!reason.empty()) return refuse(ref, "open", reason);
  Json e = obj();
  e["e"] = "opened"; e["ref"] = ref; e["w"] = window->wid; e["cols"] = cols; e["rows"] = rows;
  ++next_id;
  int wid = window->wid;
  windows[wid] = std::move(window);
  events.push_back(e);
}
void WindowManager::do_close(const Json& op, const Json& ref) {
  const Window* w = owned(op);
  if (!w) return refuse(ref, "close", "not-yours");
  drop(w->wid, "extension");
}
void WindowManager::do_resize(const Json& op, const Json& ref) {
  const Window* cw = owned(op);
  if (!cw) return refuse(ref, "resize", "not-yours");
  if (!bounded(op.get("cols"), COLS_MIN, COLS_MAX) || !bounded(op.get("rows"), ROWS_MIN, ROWS_MAX)) return refuse(ref, "resize", "size");
  Window& w = *windows[cw->wid];
  w.cols = static_cast<int>(op.get("cols").as_int());
  w.rows = static_cast<int>(op.get("rows").as_int());
  w.settled = false;
  w.since = now_s();
  backend->resize(w);
  Json e = obj();
  e["e"] = "resize"; e["w"] = w.wid; e["cols"] = w.cols; e["rows"] = w.rows;
  events.push_back(e);
}
void WindowManager::do_select(const Json& op, const Json& ref) {
  const Json& wj = op.get("w");
  if (wj.is_int() && wj.as_int() == 0) {
    selected = 0;
    Json e = obj(); e["e"] = "selected"; e["w"] = 0; events.push_back(e);
    return;
  }
  const Window* cw = owned(op);
  if (!cw) return refuse(ref, "select", "not-yours");
  selected = cw->wid;
  backend->select(*windows[cw->wid]);
  Json e = obj(); e["e"] = "selected"; e["w"] = cw->wid; events.push_back(e);
}
void WindowManager::do_title(const Json& op, const Json& ref) {
  const Json& wj = op.get("w");
  std::string title = clean_title(op.get("title").is_string() ? op.get("title").as_string() : op.has("title") ? op.get("title").dump() : "");
  if (wj.is_int() && wj.as_int() == 0) { primary_title = title; return; }
  const Window* cw = owned(op);
  if (!cw) return refuse(ref, "title", "not-yours");
  Window& w = *windows[cw->wid];
  w.title = title;
  backend->retitle(w);
}
void WindowManager::do_list(const Json&, const Json& ref) {
  Json listing = Json::array();
  auto add = [&](int w, const std::string& t, int c, int r) {
    Json e = obj(); e["w"] = w; e["title"] = t; e["cols"] = c; e["rows"] = r; e["selected"] = selected == w; listing.push(e);
  };
  add(0, primary_title, primary_cols, primary_rows);
  for (auto& kv : windows) add(kv.second->wid, kv.second->title, kv.second->cols, kv.second->rows);
  Json e = obj(); e["e"] = "list"; e["ref"] = ref; e["windows"] = listing;
  events.push_back(e);
}

void WindowManager::drop(int wid, const std::string& by) {
  auto it = windows.find(wid);
  if (it == windows.end()) return;
  std::unique_ptr<Window> w = std::move(it->second);
  windows.erase(it);
  backend->close(*w);
  if (selected == wid) selected = 0;
  Json e = obj(); e["e"] = "closed"; e["w"] = wid; e["by"] = by;
  events.push_back(e);
}

std::map<int, std::vector<std::string>> WindowManager::poll() {
  std::map<int, std::vector<std::string>> actions;
  if (windows.empty()) return actions;
  std::vector<Window*> list;
  for (auto& kv : windows) list.push_back(kv.second.get());
  std::map<int, std::pair<int, int>> sizes;
  backend->observe(list, &sizes, &actions);
  bool tmux = backend->name() == "tmux";
  for (int wid : [&] { std::vector<int> ids; for (auto& kv : windows) ids.push_back(kv.first); return ids; }()) {
    Window& w = *windows[wid];
    auto o = sizes.find(wid);
    bool have = o != sizes.end();
    if (w.gone || (!have && tmux)) drop(wid, "user");
    else if (have && tmux) {
      if (o->second.first == w.cols && o->second.second == w.rows) w.settled = true;
      else if (w.settled || now_s() - w.since > SETTLE_SECONDS) {
        // The user (or tmux) changed the size, or tmux would not honour the request: report what is real.
        w.cols = o->second.first; w.rows = o->second.second; w.settled = true;
        Json e = obj(); e["e"] = "resize"; e["w"] = wid; e["cols"] = w.cols; e["rows"] = w.rows; events.push_back(e);
      }
    }
  }
  return actions;
}

void WindowManager::set_frames(const std::map<int, FrameRows>& frames) {
  for (auto& kv : frames) {
    auto it = windows.find(kv.first);
    if (it == windows.end()) continue;
    it->second->frame = kv.second;
    it->second->has_frame = true;
    backend->send_frame(*it->second);
  }
}
std::map<int, std::pair<int, int>> WindowManager::sizes() const {
  std::map<int, std::pair<int, int>> s;
  for (auto& kv : windows) s[kv.first] = {kv.second->cols, kv.second->rows};
  return s;
}
void WindowManager::close_all() {
  std::vector<int> ids;
  for (auto& kv : windows) ids.push_back(kv.first);
  for (int id : ids) drop(id, "host");
  backend->shutdown();
}

}  // namespace windows
}  // namespace davisual
