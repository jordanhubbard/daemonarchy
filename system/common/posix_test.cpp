// SPDX-License-Identifier: BSD-2-Clause
#include "system/common/posix.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::string read_all(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::ostringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

std::vector<std::string> list_entries(const std::string& dir) {
  std::vector<std::string> out;
  if (DIR* d = opendir(dir.c_str())) {
    while (dirent* e = readdir(d)) {
      std::string n = e->d_name;
      if (n != "." && n != "..") out.push_back(n);
    }
    closedir(d);
  }
  return out;
}

std::string make_tmpdir() {
  char tmpl[] = "/tmp/dposix_test_XXXXXX";
  char* p = mkdtemp(tmpl);
  assert(p != nullptr);
  return p;
}

void test_atomic_write_basic_and_mode(const std::string& dir) {
  std::string target = dir + "/hello.txt";
  std::string err;
  dposix::WriteOptions opt;
  opt.mode = 0600;
  opt.fsync_file = true;
  opt.fsync_dir = true;
  assert(dposix::write_file_atomic(target, "first\n", opt, &err));
  assert(err.empty());
  assert(read_all(target) == "first\n");

  struct stat st {};
  assert(stat(target.c_str(), &st) == 0);
  assert((st.st_mode & 0777) == 0600);

  // Overwrite with larger payload and different mode (0644, bypassing umask).
  std::string big(256 * 1024, 'Z');
  opt.mode = 0644;
  assert(dposix::write_file_atomic(target, big, opt, &err));
  assert(read_all(target) == big);
  assert(stat(target.c_str(), &st) == 0);
  assert((st.st_mode & 0777) == 0644);

  // Zero leftover temporary files.
  auto entries = list_entries(dir);
  assert(entries.size() == 1 && entries[0] == "hello.txt");
}

void test_atomic_write_failure_cleans_temp(const std::string& dir) {
  // Renaming a regular file over an existing directory fails with EISDIR;
  // write_file_atomic must unlink its temporary file and report the error.
  std::string subdir = dir + "/as_dir";
  assert(mkdir(subdir.c_str(), 0755) == 0);

  std::string err;
  assert(!dposix::write_file_atomic(subdir, "payload", {}, &err));
  assert(!err.empty());

  // No stray temp files in `dir`.
  auto entries = list_entries(dir);
  for (const auto& name : entries) {
    assert(name.find(".tmp.") == std::string::npos);
  }
  rmdir(subdir.c_str());

  // Non-existent parent directory fails cleanly.
  err.clear();
  assert(!dposix::write_file_atomic(dir + "/missing/file", "x", {}, &err));
  assert(!err.empty());
}

void test_run_process_capture_and_merge() {
  // Separate stdout and stderr.
  auto r = dposix::run_process(
      {"/bin/sh", "-c", "printf out_text; printf err_text >&2; exit 7"});
  assert(!r.spawn_failed);
  assert(r.exited);
  assert(!r.signaled);
  assert(r.exit_code == 7);
  assert(r.out == "out_text");
  assert(r.err == "err_text");

  // Merged stderr into stdout.
  dposix::ProcessOptions merged;
  merged.merge_stderr = true;
  auto rm = dposix::run_process(
      {"/bin/sh", "-c", "printf A; printf B >&2"}, merged);
  assert(rm.exited && rm.exit_code == 0);
  assert(rm.out.find('A') != std::string::npos);
  assert(rm.out.find('B') != std::string::npos);
  assert(rm.err.empty());
}

void test_run_process_large_stdin_stdout_no_deadlock() {
  // 512 KiB exceeds typical 16-64 KiB pipe buffers; synchronous stdin write
  // before draining stdout would deadlock here.
  std::string payload(512 * 1024, 'A');
  for (size_t i = 0; i < payload.size(); i += 97) payload[i] = 'B';

  dposix::ProcessOptions opt;
  opt.stdin_data = &payload;
  opt.timeout_ms = 10000;
  auto r = dposix::run_process({"/bin/cat"}, opt);
  assert(!r.spawn_failed && !r.timed_out);
  assert(r.exited && r.exit_code == 0);
  assert(r.out == payload);
}

void test_run_process_timeout_kills_process_group(const std::string& dir) {
  // Spawn a grandchild sleep that holds stdout open and writes its pid to a
  // file; verify timeout kills BOTH the shell and the grandchild process group.
  std::string pidfile = dir + "/grandchild.pid";
  dposix::ProcessOptions opt;
  opt.timeout_ms = 250;
  opt.new_pgroup = true;
  std::string script =
      "sleep 30 & echo $! > " + dposix::shell_quote(pidfile) + "; wait";
  auto r = dposix::run_process({"/bin/sh", "-c", script}, opt);
  assert(r.timed_out);
  assert(r.signaled || r.exit_code == 137);

  // Give the kernel a brief moment to reap the killed grandchild, then verify
  // kill(gc_pid, 0) fails with ESRCH.
  std::string pid_str = read_all(pidfile);
  if (!pid_str.empty()) {
    pid_t gc = static_cast<pid_t>(std::atoi(pid_str.c_str()));
    assert(gc > 1);
    bool gone = false;
    for (int i = 0; i < 40; ++i) {
      if (kill(gc, 0) != 0 && errno == ESRCH) {
        gone = true;
        break;
      }
      usleep(25000);
    }
    assert(gone);
  }
  unlink(pidfile.c_str());
}

void test_run_process_discard_timeout() {
  // Timeout when stdout and stderr are discarded (no pipes polled).
  dposix::ProcessOptions opt;
  opt.stdout_mode = dposix::StreamMode::Discard;
  opt.stderr_mode = dposix::StreamMode::Discard;
  opt.timeout_ms = 150;
  auto r = dposix::run_process({"/bin/sleep", "10"}, opt);
  assert(r.timed_out);
  assert(r.out.empty() && r.err.empty());
}

void test_run_process_cwd(const std::string& dir) {
  dposix::ProcessOptions opt;
  opt.cwd = dir;
  auto r = dposix::run_process({"/bin/pwd"}, opt);
  assert(r.exited && r.exit_code == 0);
  // /tmp may be a symlink (/private/tmp on macOS), so check basename suffix.
  size_t slash = dir.rfind('/');
  std::string base = dir.substr(slash + 1);
  assert(r.out.find(base) != std::string::npos);
}

void test_spawn_stdout_pipe_and_reap() {
  int fd = -1;
  pid_t pid = dposix::spawn_stdout_pipe({"/bin/sh", "-c", "printf hi_pipe; exit 3"}, &fd);
  assert(pid > 0 && fd >= 0);
  assert((fcntl(fd, F_GETFD) & FD_CLOEXEC) != 0);
  std::string got;
  char buf[64];
  ssize_t n;
  while ((n = read(fd, buf, sizeof buf)) > 0) got.append(buf, static_cast<size_t>(n));
  close(fd);
  assert(got == "hi_pipe");
  assert(dposix::reap_process(pid) == 3);
}

void test_shell_quote() {
  assert(dposix::shell_quote("") == "''");
  assert(dposix::shell_quote("plain/path-1.0_a@b:c") == "plain/path-1.0_a@b:c");
  assert(dposix::shell_quote("hello world") == "'hello world'");
  assert(dposix::shell_quote("it's") == "'it'\"'\"'s'");
}

}  // namespace

int main() {
  std::string dir = make_tmpdir();
  test_atomic_write_basic_and_mode(dir);
  test_atomic_write_failure_cleans_temp(dir);
  test_run_process_capture_and_merge();
  test_run_process_large_stdin_stdout_no_deadlock();
  test_run_process_timeout_kills_process_group(dir);
  test_run_process_discard_timeout();
  test_run_process_cwd(dir);
  test_spawn_stdout_pipe_and_reap();
  test_shell_quote();
  // Clean temp directory.
  unlink((dir + "/hello.txt").c_str());
  rmdir(dir.c_str());
  std::puts("posix_test: all tests passed");
  return 0;
}
