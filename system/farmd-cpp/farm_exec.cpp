// SPDX-License-Identifier: BSD-2-Clause
#include "farm_exec.hpp"

#include "system/common/posix.hpp"

namespace farmd {

ExecResult exec_capture(const std::vector<std::string>& argv, const std::string* in, int timeout_s, int stdin_fd) {
  dposix::ProcessOptions opt;
  opt.stdin_data = in;
  opt.stdin_fd = stdin_fd;
  opt.stdout_mode = dposix::StreamMode::Capture;
  opt.stderr_mode = dposix::StreamMode::Capture;
  opt.timeout_ms = timeout_s > 0 ? timeout_s * 1000 : 0;
  opt.new_pgroup = true;

  dposix::ProcessResult pr = dposix::run_process(argv, opt);
  ExecResult r;
  r.rc = pr.exit_code;
  r.out = std::move(pr.out);
  r.err = pr.spawn_failed ? std::move(pr.spawn_error) : std::move(pr.err);
  r.timed_out = pr.timed_out;
  return r;
}

pid_t spawn_stdout_pipe(const std::vector<std::string>& argv, int* read_fd) {
  return dposix::spawn_stdout_pipe(argv, read_fd);
}

int reap(pid_t pid) {
  return dposix::reap_process(pid);
}

std::string sh_quote(const std::string& s) {
  return dposix::shell_quote(s);
}

}  // namespace farmd
