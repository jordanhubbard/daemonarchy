// The decisions of `daemonarchy-install job`: submit, join a live job, continue a cancelled one, roll back, already done, exit statuses. A fake backend, no farmd.
#include "job.h"

#include <cstdio>
#include <algorithm>
#include <functional>

using namespace dinst;

static int failures = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)

struct Fake : JobBackend {
  std::vector<Attempt> have;
  std::vector<std::vector<std::string>> submitted;
  std::vector<int> attempt_numbers;
  std::vector<std::string> attached;
  Attached result;
  bool unreachable = false;
  std::vector<Attempt> attempts(const std::string &) override {
    if (unreachable) throw std::runtime_error("connection refused");
    return have;
  }
  std::string submit(const std::string &, const std::vector<std::string> &args, const std::string &, int n) override {
    submitted.push_back(args);
    attempt_numbers.push_back(n);
    return "task-" + std::to_string(n);
  }
  Attached attach(const std::string &id) override { attached.push_back(id); return result; }
};

static FILE *sink() { return tmpfile(); }

int main() {
  JobSpec s;
  s.verb = "install";
  s.job = "j1";
  s.args = {"--config", "/etc/x.json", "--state", "/var/db/j1.json"};
  FILE *o = sink(), *e = sink();
  {   // a new job: one submission, the arguments after the verb, no --resume; a clean finish is 0
    Fake f;
    f.result = {Attached::Finished, 0, ""};
    CHECK(run_job(f, s, o, e) == 0);
    CHECK(f.submitted.size() == 1 && f.attempt_numbers[0] == 1);
    CHECK(f.submitted[0] == std::vector<std::string>({"install", "--config", "/etc/x.json", "--state", "/var/db/j1.json"}));
    CHECK(f.attached == std::vector<std::string>({"task-1"}));
  }
  {   // Ctrl-C: farmd settled the cancellation; status 3 means continue it with the same command
    Fake f;
    f.result = {Attached::Cancelled, -1, ""};
    CHECK(run_job(f, s, o, e) == 3);
  }
  {   // the engine ended with its own cancel status (SIGTERM reached it first): also 3, not a failure
    Fake f;
    f.result = {Attached::Finished, 3, ""};
    CHECK(run_job(f, s, o, e) == 3);
    f.result = {Attached::Finished, 2, ""};
    CHECK(run_job(f, s, o, e) == 2);   // a refusal keeps its status
    f.result = {Attached::Finished, 1, ""};
    CHECK(run_job(f, s, o, e) == 1);
  }
  {   // detach: the job keeps running, status 7
    Fake f;
    f.result = {Attached::Detached, -1, ""};
    CHECK(run_job(f, s, o, e) == 7);
  }
  {   // the same command again after a cancelled attempt: attempt 2 with --resume, never a second copy of the same request
    Fake f;
    f.have = {{"task-1", "cancelled", -1, 1}};
    f.result = {Attached::Finished, 0, ""};
    CHECK(run_job(f, s, o, e) == 0);
    CHECK(f.attempt_numbers == std::vector<int>({2}));
    CHECK(f.submitted[0].back() == "--resume" && f.submitted[0][0] == "install");
  }
  {   // a failed attempt is continued the same way; attempts are ordered by number, not by list order
    Fake f;
    f.have = {{"task-3", "failed", 1, 3}, {"task-1", "cancelled", -1, 1}, {"task-2", "failed", 1, 2}};
    f.result = {Attached::Finished, 0, ""};
    CHECK(run_job(f, s, o, e) == 0 && f.attempt_numbers == std::vector<int>({4}));
  }
  {   // the job is live (a detached client, or two shells): join it, submit nothing
    Fake f;
    f.have = {{"task-1", "running", -1, 1}};
    f.result = {Attached::Finished, 0, ""};
    CHECK(run_job(f, s, o, e) == 0 && f.submitted.empty() && f.attached == std::vector<std::string>({"task-1"}));
    f.have = {{"task-1", "queued", -1, 1}};
    f.attached.clear();
    CHECK(run_job(f, s, o, e) == 0 && f.submitted.empty() && f.attached.size() == 1);
  }
  {   // already done: nothing runs
    Fake f;
    f.have = {{"task-1", "succeeded", 0, 1}};
    CHECK(run_job(f, s, o, e) == 0 && f.submitted.empty() && f.attached.empty());
  }
  {   // rollback: --rollback and no --resume, even when an earlier attempt succeeded; the caller's own --resume is dropped
    Fake f;
    f.have = {{"task-1", "cancelled", -1, 1}};
    f.result = {Attached::Finished, 0, ""};
    JobSpec r = s;
    r.rollback = true;
    r.args.push_back("--resume");
    CHECK(run_job(f, r, o, e) == 0);
    CHECK(f.submitted[0].back() == "--rollback" && std::count(f.submitted[0].begin(), f.submitted[0].end(), std::string("--resume")) == 0);
    f.have = {{"task-1", "succeeded", 0, 1}};
    f.submitted.clear();
    CHECK(run_job(f, r, o, e) == 0 && f.submitted.size() == 1);
  }
  {   // farmd unreachable is a hard error: no local fallback
    Fake f;
    f.unreachable = true;
    CHECK(run_job(f, s, o, e) == 1 && f.submitted.empty());
    CHECK(attach_job(f, "j1", o, e) == 1);
  }
  {   // attach: the newest attempt; an unknown job is 5
    Fake f;
    CHECK(attach_job(f, "j1", o, e) == 5);
    f.have = {{"task-1", "failed", 1, 1}, {"task-2", "running", -1, 2}};
    f.result = {Attached::Detached, -1, ""};
    CHECK(attach_job(f, "j1", o, e) == 7 && f.attached == std::vector<std::string>({"task-2"}));
  }
  {   // job keys
    CHECK(valid_job_key("a.b_c-1") && !valid_job_key("") && !valid_job_key("a b") && !valid_job_key("../x") && !valid_job_key(std::string(65, 'a')));
    Fake f;
    JobSpec bad = s;
    bad.job = "a/b";
    CHECK(run_job(f, bad, o, e) == 64 && f.submitted.empty());
  }
  fclose(o);
  fclose(e);
  fprintf(stderr, "job_test: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
