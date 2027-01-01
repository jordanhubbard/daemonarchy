// SPDX-License-Identifier: BSD-2-Clause
#include "system/common/posix.hpp"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>

namespace dposix {
namespace {

using Clock = std::chrono::steady_clock;

std::atomic<uint64_t> g_tmp_seq{0};

struct UniqueFd {
  int fd = -1;
  UniqueFd() = default;
  explicit UniqueFd(int f) : fd(f) {}
  ~UniqueFd() { reset(); }
  UniqueFd(const UniqueFd&) = delete;
  UniqueFd& operator=(const UniqueFd&) = delete;
  UniqueFd(UniqueFd&& o) noexcept : fd(o.fd) { o.fd = -1; }
  UniqueFd& operator=(UniqueFd&& o) noexcept {
    if (this != &o) {
      reset();
      fd = o.fd;
      o.fd = -1;
    }
    return *this;
  }
  void reset(int next = -1) {
    if (fd >= 0) close(fd);
    fd = next;
  }
  int release() {
    int f = fd;
    fd = -1;
    return f;
  }
};

std::string errno_msg(const char* op, const std::string& target, int e) {
  std::string out(op);
  if (!target.empty()) {
    out += " ";
    out += target;
  }
  out += ": ";
  out += std::strerror(e);
  return out;
}

void ignore_sigpipe() {
  static const bool done = (signal(SIGPIPE, SIG_IGN), true);
  (void)done;
}

bool make_cloexec_pipe(int fds[2]) {
#if defined(__linux__) || defined(__FreeBSD__)
  return pipe2(fds, O_CLOEXEC) == 0;
#else
  if (pipe(fds) != 0) return false;
  if (fcntl(fds[0], F_SETFD, FD_CLOEXEC) != 0 ||
      fcntl(fds[1], F_SETFD, FD_CLOEXEC) != 0) {
    int e = errno;
    close(fds[0]);
    close(fds[1]);
    errno = e;
    return false;
  }
  return true;
#endif
}

std::vector<char*> make_c_argv(const std::vector<std::string>& av) {
  std::vector<char*> v;
  v.reserve(av.size() + 1);
  for (const auto& a : av) v.push_back(const_cast<char*>(a.c_str()));
  v.push_back(nullptr);
  return v;
}

void dup_inheritable(int src, int dst) {
  if (src == dst) {
    int flags = fcntl(dst, F_GETFD);
    if (flags >= 0 && (flags & FD_CLOEXEC)) {
      fcntl(dst, F_SETFD, flags & ~FD_CLOEXEC);
    }
    return;
  }
  while (dup2(src, dst) < 0 && errno == EINTR) {}
}

void decode_wait_status(int st, ProcessResult* r) {
  if (WIFEXITED(st)) {
    r->exited = true;
    r->exit_code = WEXITSTATUS(st);
  } else if (WIFSIGNALED(st)) {
    r->signaled = true;
    r->term_signal = WTERMSIG(st);
    r->exit_code = 128 + r->term_signal;
  } else {
    r->exit_code = -1;
  }
}

void kill_child(pid_t pid, bool new_pgroup) {
  if (new_pgroup) kill(-pid, SIGKILL);
  kill(pid, SIGKILL);
}

void wait_child(pid_t pid,
                bool has_deadline,
                Clock::time_point deadline,
                bool new_pgroup,
                ProcessResult* r) {
  int st = 0;
  if (!has_deadline || r->timed_out) {
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    decode_wait_status(st, r);
    return;
  }

  for (;;) {
    pid_t wr = waitpid(pid, &st, WNOHANG);
    if (wr == pid) {
      decode_wait_status(st, r);
      return;
    }
    if (wr < 0) {
      if (errno == EINTR) continue;
      r->exit_code = -1;
      return;
    }
    auto now = Clock::now();
    if (now >= deadline) {
      r->timed_out = true;
      kill_child(pid, new_pgroup);
      while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
      decode_wait_status(st, r);
      return;
    }
    auto left_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now)
            .count();
    int sleep_ms = left_ms > 10 ? 10 : (left_ms > 0 ? static_cast<int>(left_ms) : 1);
    poll(nullptr, 0, sleep_ms);
  }
}

}  // namespace

bool write_file_atomic(const std::string& path,
                       std::string_view data,
                       const WriteOptions& opt,
                       std::string* err) {
  if (path.empty()) {
    if (err) *err = "write_file_atomic: empty path";
    return false;
  }

  size_t slash = path.rfind('/');
  std::string dir =
      slash == std::string::npos ? "." : (slash == 0 ? "/" : path.substr(0, slash));
  std::string base = slash == std::string::npos ? path : path.substr(slash + 1);
  if (base.empty()) {
    if (err) *err = "write_file_atomic: path ends with '/'";
    return false;
  }

  std::string prefix = (slash == std::string::npos ? std::string() : path.substr(0, slash + 1));
  if (opt.dot_prefix) prefix += '.';
  prefix += base;
  prefix += ".tmp.";
  prefix += std::to_string(static_cast<long>(getpid()));
  prefix += '.';

  std::string tmp;
  int fd = -1;
  for (int attempt = 0; attempt < 32; ++attempt) {
    uint64_t seq = g_tmp_seq.fetch_add(1, std::memory_order_relaxed);
    tmp = prefix + std::to_string(seq);
    fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd >= 0) break;
    if (errno != EEXIST) {
      if (err) *err = errno_msg("open", tmp, errno);
      return false;
    }
  }
  if (fd < 0) {
    if (err) *err = errno_msg("open", tmp, EEXIST);
    return false;
  }

  auto fail = [&](const char* op, const std::string& target, int e) {
    if (fd >= 0) close(fd);
    unlink(tmp.c_str());
    if (err) *err = errno_msg(op, target, e);
    return false;
  };

  size_t off = 0;
  while (off < data.size()) {
    ssize_t n = write(fd, data.data() + off, data.size() - off);
    if (n < 0) {
      if (errno == EINTR) continue;
      return fail("write", path, errno);
    }
    if (n == 0) return fail("write", path, EIO);
    off += static_cast<size_t>(n);
  }

  if (fchmod(fd, opt.mode) != 0) {
    return fail("fchmod", tmp, errno);
  }

  if (opt.fsync_file) {
    while (fsync(fd) != 0) {
      if (errno == EINTR) continue;
      return fail("fsync", tmp, errno);
    }
  }

  int close_rc = close(fd);
  fd = -1;
  if (close_rc != 0) {
    return fail("close", tmp, errno);
  }

  if (rename(tmp.c_str(), path.c_str()) != 0) {
    return fail("rename", path, errno);
  }

  if (opt.fsync_dir) {
    int dfd = open(dir.c_str(), O_RDONLY | O_CLOEXEC);
    if (dfd >= 0) {
      while (fsync(dfd) != 0 && errno == EINTR) {}
      close(dfd);
    }
  }

  return true;
}

ProcessResult run_process(const std::vector<std::string>& argv,
                          const ProcessOptions& opt) {
  ignore_sigpipe();
  ProcessResult r;
  if (argv.empty()) {
    r.spawn_failed = true;
    r.spawn_error = "no command";
    return r;
  }

  const bool capture_out = (opt.stdout_mode == StreamMode::Capture);
  const bool capture_err =
      (!opt.merge_stderr && opt.stderr_mode == StreamMode::Capture);
  const bool has_stdin_data = (opt.stdin_data != nullptr);

  UniqueFd in_r, in_w, out_r, out_w, err_r, err_w;
  if (has_stdin_data) {
    int fds[2];
    if (!make_cloexec_pipe(fds)) {
      r.spawn_failed = true;
      r.spawn_error = errno_msg("pipe", "", errno);
      return r;
    }
    in_r.reset(fds[0]);
    in_w.reset(fds[1]);
  }
  if (capture_out) {
    int fds[2];
    if (!make_cloexec_pipe(fds)) {
      r.spawn_failed = true;
      r.spawn_error = errno_msg("pipe", "", errno);
      return r;
    }
    out_r.reset(fds[0]);
    out_w.reset(fds[1]);
  }
  if (capture_err) {
    int fds[2];
    if (!make_cloexec_pipe(fds)) {
      r.spawn_failed = true;
      r.spawn_error = errno_msg("pipe", "", errno);
      return r;
    }
    err_r.reset(fds[0]);
    err_w.reset(fds[1]);
  }

  std::vector<char*> c_av = make_c_argv(argv);
  const bool need_devnull =
      (!has_stdin_data && opt.stdin_fd < 0 && !opt.inherit_stdin) ||
      (opt.stdout_mode == StreamMode::Discard) ||
      (!opt.merge_stderr && opt.stderr_mode == StreamMode::Discard);

  std::fflush(nullptr);
  pid_t pid = fork();
  if (pid < 0) {
    r.spawn_failed = true;
    r.spawn_error = errno_msg("fork", "", errno);
    return r;
  }

  if (pid == 0) {
    if (opt.new_pgroup) setpgid(0, 0);
    if (!opt.cwd.empty() && chdir(opt.cwd.c_str()) != 0) _exit(127);

    int nul = -1;
    if (need_devnull) nul = open("/dev/null", O_RDWR | O_CLOEXEC);

    // stdin (fd 0)
    if (has_stdin_data) {
      dup_inheritable(in_r.fd, STDIN_FILENO);
    } else if (opt.stdin_fd >= 0) {
      dup_inheritable(opt.stdin_fd, STDIN_FILENO);
    } else if (!opt.inherit_stdin && nul >= 0) {
      dup_inheritable(nul, STDIN_FILENO);
    }

    // stdout (fd 1)
    if (capture_out) {
      dup_inheritable(out_w.fd, STDOUT_FILENO);
    } else if (opt.stdout_mode == StreamMode::Discard && nul >= 0) {
      dup_inheritable(nul, STDOUT_FILENO);
    }

    // stderr (fd 2)
    if (opt.merge_stderr) {
      dup_inheritable(STDOUT_FILENO, STDERR_FILENO);
    } else if (capture_err) {
      dup_inheritable(err_w.fd, STDERR_FILENO);
    } else if (opt.stderr_mode == StreamMode::Discard && nul >= 0) {
      dup_inheritable(nul, STDERR_FILENO);
    }

    if (nul > STDERR_FILENO) close(nul);
    // All pipe descriptors have O_CLOEXEC, so execvp closes them cleanly.
    execvp(c_av[0], c_av.data());
    _exit(127);
  }

  if (opt.new_pgroup) setpgid(pid, pid);

  // Close child ends of pipes.
  in_r.reset();
  out_w.reset();
  err_w.reset();

  size_t sent = 0;
  if (has_stdin_data) {
    if (opt.stdin_data->empty()) {
      in_w.reset();
    } else {
      int flags = fcntl(in_w.fd, F_GETFL);
      if (flags >= 0) fcntl(in_w.fd, F_SETFL, flags | O_NONBLOCK);
    }
  }

  const bool has_deadline = (opt.timeout_ms > 0);
  const auto deadline =
      has_deadline ? Clock::now() + std::chrono::milliseconds(opt.timeout_ms)
                   : Clock::time_point{};

  char buf[65536];
  while (out_r.fd >= 0 || err_r.fd >= 0 || in_w.fd >= 0) {
    struct pollfd p[3];
    int n = 0;
    int io = -1, ie = -1, iw = -1;
    if (out_r.fd >= 0) {
      p[n] = {out_r.fd, POLLIN, 0};
      io = n++;
    }
    if (err_r.fd >= 0) {
      p[n] = {err_r.fd, POLLIN, 0};
      ie = n++;
    }
    if (in_w.fd >= 0) {
      p[n] = {in_w.fd, POLLOUT, 0};
      iw = n++;
    }

    int wait_ms = -1;
    if (has_deadline) {
      auto now = Clock::now();
      if (now >= deadline) {
        r.timed_out = true;
        kill_child(pid, opt.new_pgroup);
        break;
      }
      auto left =
          std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now)
              .count();
      wait_ms = left > 1000 ? 1000 : static_cast<int>(left);
      if (wait_ms <= 0) wait_ms = 1;
    }

    int pr = poll(p, static_cast<nfds_t>(n), wait_ms);
    if (pr < 0) {
      if (errno == EINTR) continue;
      break;
    }
    if (pr == 0) continue;

    auto drain = [&](int idx, UniqueFd* ufd, std::string* dst) {
      if (idx < 0 || !(p[idx].revents & (POLLIN | POLLHUP | POLLERR))) return;
      ssize_t k = read(ufd->fd, buf, sizeof buf);
      if (k > 0) {
        dst->append(buf, static_cast<size_t>(k));
      } else if (k == 0 || (errno != EINTR && errno != EAGAIN)) {
        ufd->reset();
      }
    };

    drain(io, &out_r, &r.out);
    drain(ie, &err_r, &r.err);

    if (iw >= 0 && (p[iw].revents & (POLLOUT | POLLERR | POLLHUP))) {
      size_t chunk = std::min<size_t>(opt.stdin_data->size() - sent, sizeof buf);
      ssize_t k = write(in_w.fd, opt.stdin_data->data() + sent, chunk);
      if (k > 0) {
        sent += static_cast<size_t>(k);
        if (sent >= opt.stdin_data->size()) in_w.reset();
      } else if (k < 0 && errno != EINTR && errno != EAGAIN) {
        // Child stopped reading stdin; exit status tells why.
        in_w.reset();
      }
    }
  }

  out_r.reset();
  err_r.reset();
  in_w.reset();

  wait_child(pid, has_deadline, deadline, opt.new_pgroup, &r);
  return r;
}

pid_t spawn_stdout_pipe(const std::vector<std::string>& argv, int* read_fd) {
  ignore_sigpipe();
  if (argv.empty() || !read_fd) return -1;
  int p[2];
  if (!make_cloexec_pipe(p)) return -1;
  std::vector<char*> c_av = make_c_argv(argv);
  std::fflush(nullptr);
  pid_t pid = fork();
  if (pid < 0) {
    close(p[0]);
    close(p[1]);
    return -1;
  }
  if (pid == 0) {
    int nul = open("/dev/null", O_RDONLY | O_CLOEXEC);
    if (nul >= 0) {
      dup_inheritable(nul, STDIN_FILENO);
      if (nul > STDERR_FILENO) close(nul);
    }
    dup_inheritable(p[1], STDOUT_FILENO);
    execvp(c_av[0], c_av.data());
    _exit(127);
  }
  close(p[1]);
  *read_fd = p[0];
  return pid;
}

int reap_process(pid_t pid) {
  int st = 0;
  while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
  ProcessResult r;
  decode_wait_status(st, &r);
  return r.exit_code;
}

std::string shell_quote(std::string_view s) {
  if (s.empty()) return "''";
  bool safe = true;
  for (unsigned char c : s) {
    if (!(std::isalnum(c) || c == '@' || c == '%' || c == '+' || c == '=' ||
          c == ':' || c == ',' || c == '.' || c == '/' || c == '-' ||
          c == '_')) {
      safe = false;
      break;
    }
  }
  if (safe) return std::string(s);
  std::string out;
  out.reserve(s.size() + 2);
  out += '\'';
  for (char c : s) {
    if (c == '\'') {
      out += "'\"'\"'";
    } else {
      out += c;
    }
  }
  out += '\'';
  return out;
}

}  // namespace dposix
