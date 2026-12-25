// SPDX-License-Identifier: BSD-2-Clause
#include "farm_exec.hpp"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cctype>
#include <cerrno>
#include <chrono>

namespace farmd {
namespace {

// Close-on-exec from the start: a child forked by another thread must not inherit this pipe (it would hold its write end open).
bool make_pipe(int fds[2]) {
#if defined(__linux__) || defined(__FreeBSD__)
  return pipe2(fds, O_CLOEXEC) == 0;
#else
  if (pipe(fds) != 0) return false;
  fcntl(fds[0], F_SETFD, FD_CLOEXEC);
  fcntl(fds[1], F_SETFD, FD_CLOEXEC);
  return true;
#endif
}

std::vector<char*> c_argv(const std::vector<std::string>& av) {
  std::vector<char*> v;
  for (const auto& a : av) v.push_back(const_cast<char*>(a.c_str()));
  v.push_back(nullptr);
  return v;
}

int status_code(int st) { return WIFEXITED(st) ? WEXITSTATUS(st) : WIFSIGNALED(st) ? 128 + WTERMSIG(st) : -1; }

void ignore_sigpipe() { static bool done = (signal(SIGPIPE, SIG_IGN), true); (void)done; }

}  // namespace

ExecResult exec_capture(const std::vector<std::string>& argv, const std::string* in, int timeout_s, int stdin_fd) {
  ignore_sigpipe();
  ExecResult r;
  if (argv.empty()) { r.err = "no command"; return r; }
  int ip[2] = {-1, -1}, op[2], ep[2];
  if (!make_pipe(op)) { r.err = "pipe failed"; return r; }
  if (!make_pipe(ep)) { close(op[0]); close(op[1]); r.err = "pipe failed"; return r; }
  if (in && !make_pipe(ip)) { close(op[0]); close(op[1]); close(ep[0]); close(ep[1]); r.err = "pipe failed"; return r; }
  std::vector<char*> av = c_argv(argv);
  pid_t pid = fork();
  if (pid < 0) { r.err = "fork failed"; return r; }
  if (pid == 0) {
    if (in) dup2(ip[0], 0);
    else if (stdin_fd >= 0) dup2(stdin_fd, 0);
    else { int nul = open("/dev/null", O_RDONLY); if (nul >= 0) dup2(nul, 0); }
    dup2(op[1], 1);
    dup2(ep[1], 2);
    execvp(av[0], av.data());
    _exit(127);
  }
  close(op[1]); close(ep[1]);
  if (in) { close(ip[0]); fcntl(ip[1], F_SETFL, fcntl(ip[1], F_GETFL) | O_NONBLOCK); }
  size_t sent = 0;
  int wfd = in ? ip[1] : -1;
  if (in && in->empty()) { close(wfd); wfd = -1; }
  int ofd = op[0], efd = ep[0];
  auto start = std::chrono::steady_clock::now();
  char buf[65536];
  while (ofd >= 0 || efd >= 0 || wfd >= 0) {
    struct pollfd p[3];
    int n = 0, io = -1, ie = -1, iw = -1;
    if (ofd >= 0) { p[n] = {ofd, POLLIN, 0}; io = n++; }
    if (efd >= 0) { p[n] = {efd, POLLIN, 0}; ie = n++; }
    if (wfd >= 0) { p[n] = {wfd, POLLOUT, 0}; iw = n++; }
    int wait_ms = 1000;
    if (timeout_s > 0) {
      auto left = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::seconds(timeout_s) - (std::chrono::steady_clock::now() - start)).count();
      if (left <= 0) { r.timed_out = true; kill(pid, SIGKILL); break; }
      if (left < wait_ms) wait_ms = static_cast<int>(left);
    }
    int pr = poll(p, n, wait_ms);
    if (pr < 0 && errno != EINTR) break;
    if (pr <= 0) continue;
    auto drain = [&](int idx, int* fd, std::string* dst) {
      if (idx < 0 || !(p[idx].revents & (POLLIN | POLLHUP | POLLERR))) return;
      ssize_t k = read(*fd, buf, sizeof buf);
      if (k > 0) dst->append(buf, static_cast<size_t>(k));
      else if (k == 0 || (errno != EINTR && errno != EAGAIN)) { close(*fd); *fd = -1; }
    };
    drain(io, &ofd, &r.out);
    drain(ie, &efd, &r.err);
    if (iw >= 0 && (p[iw].revents & (POLLOUT | POLLERR | POLLHUP))) {
      ssize_t k = write(wfd, in->data() + sent, in->size() - sent);
      if (k > 0) sent += static_cast<size_t>(k);
      else if (k < 0 && errno != EINTR && errno != EAGAIN) { close(wfd); wfd = -1; }   // the command stopped reading: its exit status says why
      if (wfd >= 0 && sent >= in->size()) { close(wfd); wfd = -1; }
    }
  }
  for (int fd : {ofd, efd, wfd}) if (fd >= 0) close(fd);
  int st = 0;
  while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
  r.rc = status_code(st);
  return r;
}

pid_t spawn_stdout_pipe(const std::vector<std::string>& argv, int* read_fd) {
  ignore_sigpipe();
  int p[2];
  if (argv.empty() || !make_pipe(p)) return -1;
  std::vector<char*> av = c_argv(argv);
  pid_t pid = fork();
  if (pid < 0) { close(p[0]); close(p[1]); return -1; }
  if (pid == 0) {
    int nul = open("/dev/null", O_RDONLY);
    if (nul >= 0) dup2(nul, 0);
    dup2(p[1], 1);
    execvp(av[0], av.data());
    _exit(127);
  }
  close(p[1]);
  *read_fd = p[0];
  return pid;
}

int reap(pid_t pid) {
  int st = 0;
  while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
  return status_code(st);
}

std::string sh_quote(const std::string& s) {
  if (s.empty()) return "''";
  bool safe = true;
  for (unsigned char c : s) if (!(isalnum(c) || std::string("@%+=:,./-_").find(static_cast<char>(c)) != std::string::npos)) { safe = false; break; }
  if (safe) return s;
  std::string o = "'";
  for (char c : s) { if (c == '\'') o += "'\"'\"'"; else o += c; }
  return o + "'";
}

}  // namespace farmd
