// SPDX-License-Identifier: BSD-2-Clause
#include "client.hpp"

#include <poll.h>
#include <sys/stat.h>
#include <signal.h>
#include <strings.h>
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

std::string FarmClient::follow_events(long long after, const std::string& types, const std::function<bool(const std::string&, long long, const Json&)>& on_event) const {
  std::map<std::string, std::string> h{{"Accept", "text/event-stream"}};
  if (!token_.empty()) h["Authorization"] = "Bearer " + token_;
  std::string path = "/v1/events?after=" + std::to_string(after) + (types.empty() ? "" : "&types=" + url_encode(types));
  std::string buf;
  bool stopped = false;
  BodySink sink = [&](const char* p, size_t n) {
    buf.append(p, n);
    size_t at;
    while ((at = buf.find("\n\n")) != std::string::npos) {   // one SSE message
      std::string msg = buf.substr(0, at);
      buf.erase(0, at + 2);
      std::string type, data;
      long long id = -1;
      size_t i = 0;
      while (i < msg.size()) {
        size_t j = msg.find('\n', i);
        if (j == std::string::npos) j = msg.size();
        std::string line = msg.substr(i, j - i);
        i = j + 1;
        if (line.empty() || line[0] == ':') continue;   // a comment (the ping)
        size_t c = line.find(':');
        std::string k = line.substr(0, c), v = c == std::string::npos ? "" : line.substr(c + 1);
        if (!v.empty() && v[0] == ' ') v.erase(0, 1);
        if (k == "event") type = v; else if (k == "id") id = atoll(v.c_str()); else if (k == "data") data += v;
      }
      if (type.empty()) continue;
      Json j;
      std::string perr;
      if (!Json::parse(data, &j, &perr)) continue;
      if (!on_event(type, id, j)) { stopped = true; return false; }
    }
    return true;
  };
  Response resp;
  std::string err;
  bool ok = http_request(ep_, "GET", path, h, "", &resp, &err, timeout_, &sink);
  if (stopped) return "";
  if (!ok) return err.empty() ? "connection failed" : err;
  if (resp.status != 200) return "status " + std::to_string(resp.status);
  return "";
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

Reply FarmClient::log_tail(const std::string& id, long long max, long long* skipped) const {
  *skipped = 0;
  Reply probe = logs(id, 1LL << 50);
  if (!probe.ok()) return probe;
  long long size = 0;
  for (const auto& kv : probe.headers) if (strcasecmp(kv.first.c_str(), "x-farmd-log-size") == 0) size = atoll(kv.second.c_str());
  *skipped = size > max ? size - max : 0;
  return logs(id, *skipped);
}

Reply FarmClient::log_all(const std::string& id) const {
  Reply all = logs(id, 0);
  while (all.ok()) {
    Reply more = logs(id, static_cast<long long>(all.raw.size()));
    if (!more.ok()) return more;
    if (more.raw.empty()) break;
    all.raw += more.raw;
  }
  return all;
}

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


std::string default_local_endpoint() {
  if (const char* e = getenv("FARMD_ENDPOINT")) return e;
  const char* sp = getenv("FARMD_SOCKET");
  std::string sock = sp && *sp ? sp : "/var/run/farmd/farmd.sock";
  struct stat st;
  if (stat(sock.c_str(), &st) == 0 && S_ISSOCK(st.st_mode)) return "unix:" + sock;
  return "http://127.0.0.1:7391";
}

bool parse_detach_key(const std::string& v, int* out) {
  if (v == "none" || v.empty()) { *out = 0; return true; }
  std::string t = v;
  if (t.size() > 5 && t.compare(0, 5, "ctrl-") == 0) t = "^" + t.substr(5);
  if (t.size() == 2 && t[0] == '^') { *out = static_cast<unsigned char>(t[1]) & 0x1f; return *out != 0; }
  if (t.size() == 1) { *out = static_cast<unsigned char>(t[0]); return true; }
  return false;
}

int report_failure(const Reply& r, const std::string& prog, bool json) {
  if (r.unreachable()) { fprintf(stderr, "%s: unreachable: %s\n", prog.c_str(), r.transport_error.c_str()); return kJobUnreachable; }
  if (json) printf("%s\n", r.raw.c_str());
  fprintf(stderr, "%s: %d %s: %s\n", prog.c_str(), r.status, r.body.get("error").str("error").c_str(), r.body.get("message").str(r.raw.substr(0, 200)).c_str());
  if (r.back_pressure()) {
    fprintf(stderr, "%s: retry after %ds, utilization %.2f\n", prog.c_str(), r.retry_after(), r.body.get("utilization").as_double());
    return kJobBackPressure;
  }
  return r.status == 404 ? kJobNotFound : kJobError;
}

int attach_job(const FarmClient& c, const std::string& id, const AttachOptions& o, const std::string& prog, bool json) {
  AttachOptions oo = o;
  oo.on_cancel = [&] { fprintf(stderr, "\n%s: cancelling %s ...\n", prog.c_str(), id.c_str()); if (o.on_cancel) o.on_cancel(); };
  AttachResult r = attach_task(c, id, oo);
  if (r.outcome == AttachResult::Detached) {
    fprintf(stderr, "%s%s: detached, %s keeps running (%s attach %s)\n", r.tty ? "\r" : "\n", prog.c_str(), id.c_str(), prog.c_str(), id.c_str());
    return kJobDetached;
  }
  if (r.outcome == AttachResult::Error) {
    if (r.cancelling) {
      fprintf(stderr, "%s: %s is still %s %g s after the cancel request; leaving it\n", prog.c_str(), id.c_str(), r.task.get("state").str().c_str(), o.cancel_timeout);
      return kJobError;
    }
    return report_failure(r.reply, prog, json);
  }
  if (json) printf("%s\n", r.task.dump().c_str());
  else {
    fprintf(stderr, "%s: %s %s", prog.c_str(), r.task.get("id").str().c_str(), r.task.get("state").str().c_str());
    if (r.task.has("exit_code") && !r.task.get("exit_code").is_null()) fprintf(stderr, " (exit %lld)", r.task.get("exit_code").as_int());
    fprintf(stderr, "\n");
  }
  return r.outcome == AttachResult::Cancelled ? kJobInterrupted : (r.task.get("state").str() == "succeeded" ? kJobOk : kJobFailed);
}

int run_job(const FarmClient& c, const Json& spec, const std::string& key, const AttachOptions& o, const std::string& prog, bool json) {
  Reply r = c.submit(spec, key);
  if (!r.ok()) return report_failure(r, prog, json);
  fprintf(stderr, "%s: task %s\n", prog.c_str(), r.body.get("id").str().c_str());
  return attach_job(c, r.body.get("id").str(), o, prog, json);
}

std::string last_job_id(const FarmClient& c, const std::string& label_kv, bool prefer_active) {
  std::string kv = label_kv;
  for (auto& ch : kv) if (ch == '=') { ch = ':'; break; }   // the API filter is K:V
  std::string best_active, best_any;
  for (const char* state : {"running", "queued", ""}) {
    Reply l = c.list(state, kv, 200);
    if (!l.ok()) continue;
    for (const auto& t : l.body.get("tasks").arr()) {
      std::string id = t.get("id").str();
      bool active = !is_terminal_state(t.get("state").str());
      if (active && id > best_active) best_active = id;
      if (id > best_any) best_any = id;   // ids start with the submit time, so a larger id is newer
    }
  }
  return prefer_active && !best_active.empty() ? best_active : best_any;
}

}  // namespace farmd
