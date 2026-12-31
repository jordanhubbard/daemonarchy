// SPDX-License-Identifier: BSD-2-Clause
// farmd client library: thin typed wrapper over the v1 HTTP API (used by farmctl).
#pragma once
#include <functional>
#include <map>
#include <string>

#include "http.hpp"
#include "json.hpp"

namespace farmd {

// Result of one API call. transport_error is set when no HTTP response was received.
struct Reply {
  int status = 0;
  Json body;                // parsed JSON body (Null when the body is not JSON)
  std::string raw;          // raw body
  std::map<std::string, std::string> headers;
  std::string transport_error;
  bool ok() const { return transport_error.empty() && status >= 200 && status < 300; }
  bool unreachable() const { return !transport_error.empty(); }
  bool back_pressure() const { return status == 429 || status == 503; }
  int retry_after() const;
};

class FarmClient {
 public:
  // endpoint: "http://host:port" or "unix:/path". token: bearer token, may be empty (open farms).
  FarmClient(std::string endpoint, std::string token = "", int timeout_s = 30) : ep_(std::move(endpoint)), token_(std::move(token)), timeout_(timeout_s) {}

  const std::string& endpoint() const { return ep_; }
  const std::string& token() const { return token_; }
  int timeout() const { return timeout_; }

  Reply call(const std::string& method, const std::string& path, const std::string& body = "", const std::map<std::string, std::string>& hdrs = {}) const;

  Reply submit(const Json& spec, const std::string& idempotency_key = "") const;
  Reply get(const std::string& id) const { return call("GET", "/v1/tasks/" + id); }
  Reply list(const std::string& state = "", const std::string& label = "", int limit = 200) const;
  Reply cancel(const std::string& id) const { return call("POST", "/v1/tasks/" + id + "/cancel"); }
  Reply heartbeat(const std::string& id) const { return call("POST", "/v1/tasks/" + id + "/heartbeat"); }   // renew the task's lease
  Reply remove(const std::string& id) const { return call("DELETE", "/v1/tasks/" + id); }
  Reply logs(const std::string& id, long long offset = 0) const;  // body in Reply::raw, total size in X-Farmd-Log-Size
  // The end of the log, at most `max` bytes (farmd returns the first megabyte of a long log, which is not its latest output); *skipped is what precedes it.
  Reply log_tail(const std::string& id, long long max, long long* skipped) const;
  Reply log_all(const std::string& id) const;   // the whole log in Reply::raw, fetched in pages
  // The JSON form of GET /v1/events: events after `after`, waiting up to wait_s for one (after < 0: just the current sequence). The caller's timeout must exceed wait_s.
  Reply events(long long after, int wait_s, const std::string& types = "") const { return call("GET", "/v1/events?after=" + std::to_string(after) + "&wait=" + std::to_string(wait_s) + (types.empty() ? "" : "&types=" + url_encode(types))); }
  // Follows GET /v1/events as Server-Sent Events (after < 0: from now; types: "task.,node.status"). on_event gets each event's type, its `id` (-1 for hello and
  // gap, which carry none) and its JSON data (the whole envelope; hello: its data); it returns false to stop. Returns "" when the stream ended or was stopped, else why it failed
  // (including a status other than 200 as "status N"). The timeout of this client is the longest silence tolerated: farmd sends a ping every 15 s.
  std::string follow_events(long long after, const std::string& types, const std::function<bool(const std::string& type, long long id, const Json& data)>& on_event) const;
  Reply status() const { return call("GET", "/v1/status"); }
  Reply capabilities() const { return call("GET", "/v1/capabilities"); }

 private:
  std::string ep_, token_;
  int timeout_;
};

bool is_terminal_state(const std::string& s);

// ---- attach: stream a job's persisted log like an interactive command (used by farmctl and the make/pkg shims) ----
struct AttachOptions {
  int detach_key = 0x1d;                                 // read from stdin when it is a terminal; 0 disables (Ctrl-] by default)
  double cancel_timeout = 60;                            // seconds to wait for farmd to settle a cancellation
  int poll_ms = 200;
  std::function<void()> on_cancel;                       // called once, when an interrupt sends the cancel request
  std::function<void(const std::string&)> on_log;        // called with each chunk of the log; default: write to stdout
  bool handle_signals = true;                            // SIGINT/SIGTERM cancel and wait, SIGHUP detaches; handlers are restored on return
};
struct AttachResult {
  enum Outcome { Finished, Cancelled, Detached, Error } outcome = Error;
  Json task;                                             // the final task (state, exit_code, ...) for Finished and Cancelled
  bool cancelling = false;                               // an interrupt was received and a cancel request sent
  bool tty = false;
  Reply reply;                                           // the failing reply for Error
};
// Replays the whole persisted log from offset 0, then follows it until the task is terminal. An interrupt sends the cancel at
// once and waits until farmd has settled the task (Cancelled). The detach key or SIGHUP returns Detached with the job untouched.
// An unreachable farmd is retried for about three seconds.
AttachResult attach_task(const FarmClient& c, const std::string& id, const AttachOptions& o = AttachOptions());

// ---- helpers shared by farmctl and the make and pkg shims ----
// Exit codes of a command that runs a job: 0 succeeded, 1 error, 3 back-pressure, 4 unreachable, 5 not found, 6 the job did not
// succeed, 7 detached, 130 cancelled by interrupt.
enum JobExit { kJobOk = 0, kJobError = 1, kJobBackPressure = 3, kJobUnreachable = 4, kJobNotFound = 5, kJobFailed = 6, kJobDetached = 7, kJobInterrupted = 130 };

// FARMD_ENDPOINT, else this host's own socket (/var/run/farmd/farmd.sock or $FARMD_SOCKET) when present, else http://127.0.0.1:7391.
std::string default_local_endpoint();
// "^]", "ctrl-]" or one character; "none" disables. Returns false for anything else.
bool parse_detach_key(const std::string& v, int* out);
// Attach and print the way a command would: the detach and cancel notices and the final line on stderr, prefixed with prog.
// With json the final task is printed on stdout instead. Returns a JobExit.
int attach_job(const FarmClient& c, const std::string& id, const AttachOptions& o, const std::string& prog, bool json = false);
// Submit a job and attach to it. The task id is printed on stderr first. A refusal returns kJobBackPressure/kJobError with the reason printed.
int run_job(const FarmClient& c, const Json& spec, const std::string& key, const AttachOptions& o, const std::string& prog, bool json = false);
// The id of the newest job carrying the label K=V (a still-running one first when prefer_active); "" when there is none.
std::string last_job_id(const FarmClient& c, const std::string& label_kv, bool prefer_active = true);
// Prints a failed reply the way every client does and returns the matching JobExit.
int report_failure(const Reply& r, const std::string& prog, bool json = false);

}  // namespace farmd
