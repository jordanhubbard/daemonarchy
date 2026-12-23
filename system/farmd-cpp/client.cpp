// SPDX-License-Identifier: BSD-2-Clause
#include "client.hpp"

#include <poll.h>
#include <signal.h>
#include <termios.h>
#include <unistd.h>
#include <chrono>
#include <cstdio>

#include <cstdlib>

namespace farmd {

int Reply::retry_after() const {
  auto it = headers.find("retry-after");
  return it == headers.end() ? 0 : atoi(it->second.c_str());
}

Reply FarmClient::call(const std::string& method, const std::string& path, const std::string& body, const std::map<std::string, std::string>& hdrs) const {
  Reply r;
  std::map<std::string, std::string> h = hdrs;
  if (!token_.empty()) h["Authorization"] = "Bearer " + token_;
  if (!body.empty()) h["Content-Type"] = "application/json";
  Response resp;
  std::string err;
  if (!http_request(ep_, method, path, h, body, &resp, &err, timeout_)) {
    r.transport_error = err.empty() ? "connection failed" : err;
    return r;
  }
  r.status = resp.status;
  r.raw = resp.body;
  for (const auto& kv : resp.headers) {
    std::string k = kv.first;
    for (auto& c : k) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    r.headers[k] = kv.second;
  }
  std::string perr;
  Json j;
  if (Json::parse(resp.body, &j, &perr)) r.body = j;
  return r;
}

Reply FarmClient::submit(const Json& spec, const std::string& key) const {
  std::map<std::string, std::string> h;
  if (!key.empty()) h["Idempotency-Key"] = key;
  return call("POST", "/v1/tasks", spec.dump(), h);
}

Reply FarmClient::list(const std::string& state, const std::string& label, int limit) const {
  std::string p = "/v1/tasks?limit=" + std::to_string(limit);
  if (!state.empty()) p += "&state=" + url_encode(state);
  if (!label.empty()) p += "&label=" + url_encode(label);
  return call("GET", p);
}

Reply FarmClient::logs(const std::string& id, long long offset) const {
  return call("GET", "/v1/tasks/" + id + "/logs?offset=" + std::to_string(offset));
}

bool is_terminal_state(const std::string& s) { return s == "succeeded" || s == "failed" || s == "cancelled"; }

// ---- attach ----
namespace {
volatile sig_atomic_t g_attach_sig = 0;   // SIGINT/SIGTERM: cancel and wait; SIGHUP: detach
void on_attach_sig(int s) { if (g_attach_sig != SIGINT && g_attach_sig != SIGTERM) g_attach_sig = s; }

struct TtyGuard {
  bool active = false;
  struct termios saved;
  explicit TtyGuard(bool want) {
    if (want && isatty(0) && tcgetattr(0, &saved) == 0) {
      struct termios raw = saved;
      raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);   // ISIG stays on: Ctrl-C is still SIGINT
      raw.c_cc[VMIN] = 0; raw.c_cc[VTIME] = 0;
      active = tcsetattr(0, TCSANOW, &raw) == 0;
    }
  }
  ~TtyGuard() { if (active) tcsetattr(0, TCSANOW, &saved); }
};

void emit_log(const FarmClient& c, const std::string& id, long long* off, const AttachOptions& o) {
  for (int i = 0; i < 64; i++) {
    Reply l = c.logs(id, *off);
    if (!l.ok() || l.raw.empty()) return;
    *off += static_cast<long long>(l.raw.size());
    if (o.on_log) o.on_log(l.raw);
    else { fwrite(l.raw.data(), 1, l.raw.size(), stdout); fflush(stdout); }
  }
}
}  // namespace

AttachResult attach_task(const FarmClient& c, const std::string& id, const AttachOptions& o) {
  AttachResult res;
  g_attach_sig = 0;
  struct sigaction sa, oint, oterm, ohup;
  sa.sa_handler = on_attach_sig; sigemptyset(&sa.sa_mask); sa.sa_flags = 0;
  if (o.handle_signals) { sigaction(SIGINT, &sa, &oint); sigaction(SIGTERM, &sa, &oterm); sigaction(SIGHUP, &sa, &ohup); }
  struct Restore {
    bool on; struct sigaction *a, *b, *h;
    ~Restore() { if (on) { sigaction(SIGINT, a, nullptr); sigaction(SIGTERM, b, nullptr); sigaction(SIGHUP, h, nullptr); } }
  } restore{o.handle_signals, &oint, &oterm, &ohup};
  TtyGuard tty(o.detach_key != 0);
  res.tty = tty.active;
  long long off = 0;
  int bad = 0;
  double cancel_deadline = 0;
  auto now = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
  for (;;) {
    if (!res.cancelling && g_attach_sig == SIGHUP) { res.outcome = AttachResult::Detached; return res; }
    if (!res.cancelling && (g_attach_sig == SIGINT || g_attach_sig == SIGTERM)) {
      Reply cr = c.cancel(id);                      // immediately; a 409 means it already finished
      if (cr.unreachable()) { res.reply = cr; return res; }
      res.cancelling = true;
      if (o.on_cancel) o.on_cancel();
      cancel_deadline = now() + o.cancel_timeout;
    }
    if (tty.active && !res.cancelling) {
      char buf[32];
      ssize_t n = read(0, buf, sizeof buf);
      for (ssize_t i = 0; i < n; i++)
        if (static_cast<unsigned char>(buf[i]) == o.detach_key) { res.outcome = AttachResult::Detached; return res; }
    }
    Reply r = c.get(id);
    if (!r.ok()) {
      if (r.unreachable() && ++bad < 15) { usleep(200 * 1000); continue; }   // a restarting farmd is not the end of the job
      res.reply = r;
      return res;
    }
    bad = 0;
    emit_log(c, id, &off, o);
    std::string st = r.body.get("state").str();
    if (is_terminal_state(st)) {
      emit_log(c, id, &off, o);
      res.task = r.body;
      res.outcome = st == "cancelled" && res.cancelling ? AttachResult::Cancelled : AttachResult::Finished;
      return res;
    }
    if (res.cancelling && now() > cancel_deadline) { res.task = r.body; return res; }   // Error with cancelling set: not settled in time
    struct pollfd p; p.fd = 0; p.events = POLLIN; p.revents = 0;
    if (tty.active && !res.cancelling) poll(&p, 1, o.poll_ms); else if (res.cancelling) usleep(100 * 1000); else usleep(o.poll_ms * 1000);
  }
}


}  // namespace farmd
