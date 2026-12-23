// Installs as farmd jobs (operator directive 2026-12-22). `daemonarchy-install job VERB --job KEY ...` submits the verb to the local farmd as a task of
// the kind dinst-install, then attaches: the log streams to the terminal, Ctrl-C cancels the job and waits, the detach key leaves it running.
// The job KEY names one logical install; every submission is an attempt of it (label attempt=N, request_id KEY-N), because farmd replays a finished task
// that has the same request_id. A cancelled or failed attempt is continued by the next one with --resume (the engine's journal is keyed by the plan),
// `--rollback` undoes it. All the decisions are in run_job() over a JobBackend, so they are tested without a farmd.
#pragma once
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace dinst {

struct Attempt {
  std::string id, state;      // farmd task id and state: queued, running, succeeded, failed, cancelled
  int exit_code = -1;
  int n = 0;                  // the attempt number (label attempt)
};

struct Attached {
  enum Outcome { Finished, Cancelled, Detached, Error } outcome = Error;
  int exit_code = -1;         // of the task, for Finished
  std::string message;
};

class JobBackend {
 public:
  virtual ~JobBackend() = default;
  virtual std::vector<Attempt> attempts(const std::string &job) = 0;                    // oldest first; throws std::runtime_error when farmd is unreachable
  virtual std::string submit(const std::string &kind, const std::vector<std::string> &args, const std::string &job, int attempt) = 0;   // the task id
  virtual Attached attach(const std::string &id) = 0;
};

struct JobSpec {
  std::string kind = "dinst-install";
  std::string verb;                      // install, migrate-source, compat-links
  std::string job;                       // [A-Za-z0-9._-]{1,64}
  std::vector<std::string> args;         // after the verb
  bool rollback = false;                 // undo the job's journal instead of continuing it
};

// Exit status: 0 done (or already done), 3 cancelled (continue with the same job), 7 detached, 1 failed or unreachable, the engine's own status otherwise (2 refused).
int run_job(JobBackend &b, const JobSpec &s, FILE *out, FILE *err);
// attach to the newest attempt of a job without submitting anything.
int attach_job(JobBackend &b, const std::string &job, FILE *out, FILE *err);
bool valid_job_key(const std::string &k);

// `daemonarchy-install job ...` and `daemonarchy-install attach ...`.
int job_main(const std::vector<std::string> &args, FILE *out, FILE *err);
int attach_main(const std::vector<std::string> &args, FILE *out, FILE *err);

// The real backend over farmd's HTTP API (client.hpp); endpoint "http://host:port" or "unix:/path", token may be empty.
std::unique_ptr<JobBackend> farmd_backend(const std::string &endpoint, const std::string &token);
// The endpoint ($FARMD_ENDPOINT, else this host's farmd socket, else loopback) and token file ($FARMD_TOKEN_FILE) when none is given.
std::string default_job_endpoint();
std::string default_job_token_file();
// The backend a command uses: farmd_backend(endpoint, token read from token_file), or what set_backend_override gave (tests).
std::unique_ptr<JobBackend> open_backend(const std::string &endpoint, const std::string &token_file);
void set_backend_override(std::function<std::unique_ptr<JobBackend>()> f);

}  // namespace dinst
