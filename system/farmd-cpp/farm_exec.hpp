// SPDX-License-Identifier: BSD-2-Clause
// Running a local command and capturing its output: what the farm drivers (fanout, farm, scrape) need to reach ssh and git.
#pragma once
#include <sys/types.h>

#include <string>
#include <vector>

namespace farmd {

struct ExecResult {
  int rc = -1;               // exit status; 128+N when killed by signal N; 127 when the program could not be started
  std::string out, err;
  bool timed_out = false;    // killed because timeout_s passed (rc is then 137)
};

// Runs argv without a shell. Standard input is `*in` when given, else the descriptor stdin_fd (not closed here), else /dev/null.
// timeout_s 0 waits for ever. Safe to call from several threads at once (no descriptor leaks into another thread's child).
ExecResult exec_capture(const std::vector<std::string>& argv, const std::string* in = nullptr, int timeout_s = 0, int stdin_fd = -1);

// Starts argv with its standard output on a pipe: *read_fd is the read end (the caller closes it), the result is the pid (-1 on failure).
pid_t spawn_stdout_pipe(const std::vector<std::string>& argv, int* read_fd);

// Waits for a process started by spawn_stdout_pipe; its exit status as in ExecResult::rc.
int reap(pid_t pid);

// POSIX shell quoting of one word (what Python's shlex.quote produced).
std::string sh_quote(const std::string& s);

}  // namespace farmd
