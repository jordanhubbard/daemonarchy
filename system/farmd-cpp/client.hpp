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

  Reply call(const std::string& method, const std::string& path, const std::string& body = "", const std::map<std::string, std::string>& hdrs = {}) const;

  Reply submit(const Json& spec, const std::string& idempotency_key = "") const;
  Reply get(const std::string& id) const { return call("GET", "/v1/tasks/" + id); }
  Reply list(const std::string& state = "", const std::string& label = "", int limit = 200) const;
  Reply cancel(const std::string& id) const { return call("POST", "/v1/tasks/" + id + "/cancel"); }
  Reply remove(const std::string& id) const { return call("DELETE", "/v1/tasks/" + id); }
  Reply logs(const std::string& id, long long offset = 0) const;  // body in Reply::raw, total size in X-Farmd-Log-Size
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

}  // namespace farmd
