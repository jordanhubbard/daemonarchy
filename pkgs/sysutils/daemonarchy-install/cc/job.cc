#include "job.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "pkgs/sysutils/daemonarchy-trace/trace.h"
#include "system/farmd-cpp/client.hpp"

namespace dinst {

bool valid_job_key(const std::string &k) {
  if (k.empty() || k.size() > 64) return false;
  for (unsigned char c : k) if (!(isalnum(c) || c == '.' || c == '_' || c == '-')) return false;
  return true;
}

static bool live(const Attempt &a) { return a.state == "queued" || a.state == "running"; }

static int status_of(const Attached &a, const std::string &job, FILE *out, FILE *err) {
  switch (a.outcome) {
    case Attached::Finished:
      if (a.exit_code == 0) return 0;
      if (a.exit_code == 3) {   // the engine's own cancellation (SIGTERM reached it) is not a failure
        fprintf(err, "job %s cancelled; run the same command again to continue it, or add --rollback to undo it\n", job.c_str());
        return 3;
      }
      // a task farmd stopped (memory, disk or output limit, a lost worker) has no exit status of the engine's: say why, never just "failed"
      fprintf(err, "job %s FAILED: %s\n", job.c_str(), a.message.empty() ? ("the install exited with status " + std::to_string(a.exit_code)).c_str() : a.message.c_str());
      return a.exit_code > 0 ? a.exit_code : 1;
    case Attached::Cancelled:
      fprintf(err, "job %s cancelled; run the same command again to continue it, or add --rollback to undo it\n", job.c_str());
      return 3;
    case Attached::Detached:
      fprintf(out, "job %s keeps running; attach again with: daemonarchy-install attach --job %s\n", job.c_str(), job.c_str());
      return 7;
    case Attached::Error:
      break;
  }
  fprintf(err, "job %s: %s\n", job.c_str(), a.message.c_str());
  return 1;
}

int run_job(JobBackend &b, const JobSpec &s, FILE *out, FILE *err) {
  if (!valid_job_key(s.job)) { fputs("job: --job must be 1 to 64 characters of A-Z a-z 0-9 . _ -\n", err); return 64; }
  std::vector<Attempt> at;
  try {
    at = b.attempts(s.job);
  } catch (const std::exception &e) {
    fprintf(err, "job: farmd is not reachable: %s\n", e.what());
    return 1;
  }
  std::sort(at.begin(), at.end(), [](const Attempt &x, const Attempt &y) { return x.n < y.n; });
  const Attempt *last = at.empty() ? nullptr : &at.back();
  try {
    if (last && live(*last)) {   // the job is already running (a detached or interrupted client): join it, never run two
      fprintf(out, "job %s is %s as %s: attaching\n", s.job.c_str(), last->state.c_str(), last->id.c_str());
      return status_of(b.attach(last->id), s.job, out, err);
    }
    if (last && last->state == "succeeded" && !s.rollback) {
      fprintf(out, "job %s is already done (%s)\n", s.job.c_str(), last->id.c_str());
      return 0;
    }
    std::vector<std::string> args{s.verb};
    for (auto &a : s.args) if (a != "--resume" && a != "--rollback") args.push_back(a);
    if (s.rollback) args.push_back("--rollback");
    else if (last) args.push_back("--resume");                // an earlier attempt was cancelled or failed: its journal is continued
    int n = last ? last->n + 1 : 1;
    std::string id = b.submit(s.kind, args, s.job, n);
    fprintf(out, "job %s attempt %d submitted as %s\n", s.job.c_str(), n, id.c_str());
    dtrace::Trace tr = dtrace::Trace::from_env();   // the live session's trace, when it keeps one (DAEMONARCHY_TRACE_FILE): the job key and attempt are fixed labels
    tr.event("job_submit", {dtrace::Field::s("job", s.job), dtrace::Field::i("attempt", n)});
    int rc = status_of(b.attach(id), s.job, out, err);
    tr.event("job_end", {dtrace::Field::s("job", s.job), dtrace::Field::i("attempt", n), dtrace::Field::i("status", rc)});
    return rc;
  } catch (const std::exception &e) {
    fprintf(err, "job %s: %s\n", s.job.c_str(), e.what());
    return 1;
  }
}

int attach_job(JobBackend &b, const std::string &job, FILE *out, FILE *err) {
  if (!valid_job_key(job)) { fputs("attach: --job must be 1 to 64 characters of A-Z a-z 0-9 . _ -\n", err); return 64; }
  try {
    auto at = b.attempts(job);
    if (at.empty()) { fprintf(err, "attach: no job named %s\n", job.c_str()); return 5; }
    std::sort(at.begin(), at.end(), [](const Attempt &x, const Attempt &y) { return x.n < y.n; });
    return status_of(b.attach(at.back().id), job, out, err);
  } catch (const std::exception &e) {
    fprintf(err, "attach: %s\n", e.what());
    return 1;
  }
}

// ------------------------------------------------------------------ farmd

namespace {
class FarmdBackend : public JobBackend {
 public:
  FarmdBackend(const std::string &ep, const std::string &tok) : c_(ep, tok) {}
  std::vector<Attempt> attempts(const std::string &job) override {
    farmd::Reply r = c_.list("", "job:" + job, 200);
    if (r.unreachable()) throw std::runtime_error(r.transport_error);
    if (!r.ok()) throw std::runtime_error("farmd answered " + std::to_string(r.status));
    std::vector<Attempt> out;
    for (auto &t : r.body.get("tasks").arr()) {
      Attempt a;
      a.id = t.get("id").str();
      a.state = t.get("state").str();
      if (t.get("exit_code").is_int()) a.exit_code = (int)t.get("exit_code").as_int();
      std::string n = t.get("labels").get("attempt").is_string() ? t.get("labels").get("attempt").str() : "";
      a.n = n.empty() ? 0 : atoi(n.c_str());
      out.push_back(a);
    }
    return out;
  }
  std::string submit(const std::string &kind, const std::vector<std::string> &args, const std::string &job, int attempt) override {
    farmd::Json spec = farmd::Json::object();
    spec["kind"] = kind;
    farmd::Json a = farmd::Json::array();
    for (auto &x : args) a.arr().push_back(farmd::Json(x));
    spec["args"] = a;
    farmd::Json labels = farmd::Json::object();
    labels["job"] = job;
    labels["attempt"] = std::to_string(attempt);
    labels["owner"] = "daemonarchy-install";
    spec["labels"] = labels;
    farmd::Reply r = c_.submit(spec, job + "-" + std::to_string(attempt));
    if (r.unreachable()) throw std::runtime_error(r.transport_error);
    if (!r.ok()) throw std::runtime_error("farmd refused the job (" + std::to_string(r.status) + "): " + r.body.get("message").str());
    return r.body.get("id").str();
  }
  Attached attach(const std::string &id) override {
    farmd::AttachResult r = farmd::attach_task(c_, id);
    Attached out;
    switch (r.outcome) {
      case farmd::AttachResult::Finished:
        out.outcome = Attached::Finished;
        out.exit_code = r.task.get("exit_code").is_int() ? (int)r.task.get("exit_code").as_int() : (r.task.get("state").str() == "succeeded" ? 0 : 1);
        if (out.exit_code != 0) {
          std::string why = r.task.get("error").is_string() ? r.task.get("error").str() : "";
          std::string state = r.task.get("state").str();
          out.message = (why.empty() ? "the task ended " + state : "farmd: " + why) + " (state " + state + ", exit status " + std::to_string(out.exit_code) + ")";
        }
        break;
      case farmd::AttachResult::Cancelled: out.outcome = Attached::Cancelled; break;
      case farmd::AttachResult::Detached: out.outcome = Attached::Detached; break;
      default:
        out.outcome = Attached::Error;
        out.message = r.reply.unreachable() ? r.reply.transport_error : "farmd answered " + std::to_string(r.reply.status);
    }
    return out;
  }
 private:
  farmd::FarmClient c_;
};

std::string slurp_token(const std::string &path) {
  std::ifstream f(path);
  std::string t;
  std::getline(f, t);
  return t;
}

struct Common {
  std::string endpoint, token_file, job;
};
}  // namespace

std::unique_ptr<JobBackend> farmd_backend(const std::string &endpoint, const std::string &token) { return std::make_unique<FarmdBackend>(endpoint, token); }

std::string default_job_endpoint() { return farmd::default_local_endpoint(); }
std::string default_job_token_file() {
  const char *e = getenv("FARMD_TOKEN_FILE");
  return e ? e : "";
}
static std::function<std::unique_ptr<JobBackend>()> g_override;
void set_backend_override(std::function<std::unique_ptr<JobBackend>()> f) { g_override = std::move(f); }
std::unique_ptr<JobBackend> open_backend(const std::string &endpoint, const std::string &token_file) {
  if (g_override) return g_override();
  return farmd_backend(endpoint, token_file.empty() ? "" : slurp_token(token_file));
}

int job_main(const std::vector<std::string> &args, FILE *out, FILE *err) {
  JobSpec s;
  Common c{default_job_endpoint(), default_job_token_file(), ""};
  size_t i = 0;
  if (args.empty() || args[0].rfind("--", 0) == 0) { fputs("usage: daemonarchy-install job VERB --job KEY [--endpoint URL] [--token-file F] [--rollback] [--] ARGS...\n", err); return 64; }
  s.verb = args[i++];
  for (; i < args.size(); i++) {
    const std::string &f = args[i];
    auto val = [&](std::string &dst) { if (i + 1 >= args.size()) return false; dst = args[++i]; return true; };
    if (f == "--") { for (i++; i < args.size(); i++) s.args.push_back(args[i]); break; }
    else if (f == "--job") { if (!val(c.job)) { fputs("job: --job needs a value\n", err); return 64; } }
    else if (f == "--endpoint") { if (!val(c.endpoint)) { fputs("job: --endpoint needs a value\n", err); return 64; } }
    else if (f == "--token-file") { if (!val(c.token_file)) { fputs("job: --token-file needs a value\n", err); return 64; } }
    else if (f == "--kind") { if (!val(s.kind)) { fputs("job: --kind needs a value\n", err); return 64; } }
    else if (f == "--rollback") s.rollback = true;
    else s.args.push_back(f);
  }
  s.job = c.job;
  auto b = open_backend(c.endpoint, c.token_file);
  return run_job(*b, s, out, err);
}

int attach_main(const std::vector<std::string> &args, FILE *out, FILE *err) {
  Common c{default_job_endpoint(), default_job_token_file(), ""};
  for (size_t i = 0; i < args.size(); i++) {
    const std::string &f = args[i];
    if ((f == "--job" || f == "--endpoint" || f == "--token-file") && i + 1 < args.size()) {
      std::string &dst = f == "--job" ? c.job : f == "--endpoint" ? c.endpoint : c.token_file;
      dst = args[++i];
    } else { fprintf(err, "attach: unknown argument %s\n", f.c_str()); return 64; }
  }
  auto b = open_backend(c.endpoint, c.token_file);
  return attach_job(*b, c.job, out, err);
}

}  // namespace dinst
