// SPDX-License-Identifier: BSD-2-Clause
// Shared zero-dependency POSIX helpers for Daemonarchy C++17+ programs:
// atomic file replacement, subprocess execution with pipe poll/timeout/pgroup
// cleanup, and POSIX shell quoting.
#pragma once

#include <sys/types.h>

#include <string>
#include <string_view>
#include <vector>

namespace dposix {

struct WriteOptions {
  mode_t mode = 0644;
  bool fsync_file = true;
  bool fsync_dir = false;
  // Prefix temporary files with '.' so directory scans skipping dotfiles
  // (e.g., pending queues) never observe half-written staging files.
  bool dot_prefix = true;
};

// Atomically replaces `path` with `data` using a unique O_CLOEXEC temporary
// file in the same directory, full EINTR/short-write loop, fchmod(opt.mode),
// optional file/directory fsync, and rename(2). Unlinks the temporary file on
// any error. Returns true on success; on failure populates *err when non-null.
bool write_file_atomic(const std::string& path,
                       std::string_view data,
                       const WriteOptions& opt = {},
                       std::string* err = nullptr);

enum class StreamMode {
  Capture,  // Capture child stream into ProcessResult::out or ::err
  Discard,  // Redirect child stream to /dev/null
  Inherit,  // Keep parent's descriptor unchanged
};

struct ProcessOptions {
  // Standard input source (in precedence order):
  //   1. stdin_data != nullptr: fed via a non-blocking pipe in the poll loop
  //   2. stdin_fd >= 0: duplicated onto fd 0 (not closed by run_process)
  //   3. inherit_stdin == true: inherit parent's fd 0
  //   4. otherwise: /dev/null
  const std::string* stdin_data = nullptr;
  int stdin_fd = -1;
  bool inherit_stdin = false;

  StreamMode stdout_mode = StreamMode::Capture;
  StreamMode stderr_mode = StreamMode::Capture;
  // When true, child stderr is duplicated onto child stdout (either the
  // captured stdout pipe or the discarded/inherited stdout descriptor).
  bool merge_stderr = false;

  // Optional working directory for the child (chdir before execvp).
  std::string cwd;

  // Wall-clock timeout in milliseconds; <= 0 waits indefinitely.
  int timeout_ms = 0;

  // Place child in its own process group (setpgid(0, 0)) and signal the entire
  // group (-pid) with SIGKILL on timeout. Set false for interactive children
  // that share the controlling terminal.
  bool new_pgroup = true;
};

struct ProcessResult {
  // WEXITSTATUS if exited, 128 + WTERMSIG if signaled, -1 on spawn error.
  int exit_code = -1;
  bool exited = false;
  bool signaled = false;
  int term_signal = 0;
  bool timed_out = false;
  bool spawn_failed = false;
  std::string spawn_error;
  std::string out;
  std::string err;
};

// Runs `argv` directly via fork/execvp without invoking a shell.
// Thread-safe with respect to descriptor inheritance (O_CLOEXEC pipes).
ProcessResult run_process(const std::vector<std::string>& argv,
                          const ProcessOptions& opt = {});

// Starts `argv` with stdin on /dev/null and stdout connected to `*read_fd`
// (O_CLOEXEC; caller closes `*read_fd`). Returns child pid, or -1 on error.
pid_t spawn_stdout_pipe(const std::vector<std::string>& argv, int* read_fd);

// Waits for `pid` (EINTR-safe) and returns WEXITSTATUS, 128 + WTERMSIG, or -1.
int reap_process(pid_t pid);

// POSIX shell quoting of one word (equivalent to Python shlex.quote).
std::string shell_quote(std::string_view s);

}  // namespace dposix
