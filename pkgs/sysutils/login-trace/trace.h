// login-trace: records how long a login takes to reach a usable desktop (docs/login-trace.md).
// Only milestone names and times are stored: no command lines, paths, names or credentials.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace logintrace {

constexpr int kKeepLines = 200;
constexpr int kUserUid = 1000;

struct Proc {
  int pid = 0, ppid = 0, uid = 0;
  std::string comm, args;
};

// ps -axwwo pid,ppid,uid,comm,args (header and junk lines skipped).
std::vector<Proc> parse_ps(const std::string &text);

class Recorder {
 public:
  explicit Recorder(int sddm_uid) : sddm_uid_(sddm_uid) {}
  void mark(const std::string &name, int64_t t_us);  // first sighting wins
  void observe(const std::vector<Proc> &rows, int64_t t_us, bool wayland_socket = false, bool monitor_ready = false);
  bool done() const;
  bool has(const std::string &name) const;
  int64_t at(const std::string &name) const;  // 0 when absent
  // One JSON object (schema daemonarchy/login-trace@1) without a trailing newline.
  std::string record(int64_t boot_us, bool complete) const;

 private:
  int sddm_uid_;
  std::vector<std::pair<std::string, int64_t>> events_;  // in first-seen order
};

// Appends one record to PATH, keeping the last kKeepLines lines.
void write_record(const std::string &record, const std::string &path);

}  // namespace logintrace
