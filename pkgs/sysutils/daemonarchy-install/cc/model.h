// The installer's data (INSTALL-001, C++): disks, sets, profiles, steps and plans. The behaviour is that of daemonarchy_install (Python)
// and the plan it prints is byte-for-byte the same.
#pragma once
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "pkgs/sysutils/daemonarchy-pkg/dnix/json.h"

namespace dinst {

using dnix::Json;

constexpr int64_t MIB = 1LL << 20, GIB = 1LL << 30;
inline const std::vector<std::string> &arches() {
  static const std::vector<std::string> a{"amd64", "aarch64"};
  return a;
}

// One error type per module, as in Python, so the front end can tell a refusal from a bug.
struct ConfigError : std::runtime_error { using std::runtime_error::runtime_error; };
struct CatalogError : std::runtime_error { using std::runtime_error::runtime_error; };
struct LayoutError : std::runtime_error { using std::runtime_error::runtime_error; };
struct PlanError : std::runtime_error { using std::runtime_error::runtime_error; };
struct EntryError : std::runtime_error { using std::runtime_error::runtime_error; };

struct Partition {
  std::string name;
  int64_t size = 0;
  std::string kind, mountpoint;
};

struct Disk {
  std::string name;
  int64_t size = 0;
  std::string model;
  bool removable = false, is_install_medium = false;
  std::vector<Partition> partitions;
  bool in_use() const {
    for (auto &p : partitions) if (!p.mountpoint.empty()) return true;
    return false;
  }
};

struct SetInfo {
  std::string digest, name, version;
  int64_t paths = 0, nar_bytes = 0;
  std::string arch, abi, signature = "unverified", manifest;
  std::vector<std::string> withheld;   // packages the set leaves out because their licence forbids redistribution (the set's license.withheld)
};

struct Profile {
  std::string id, title, arch, set_digest, abi;
  int64_t min_disk = 16 * GIB, min_ram = 2048 * MIB;
  bool desktop = false;
  std::string description, manifest;
  bool is_default = false;
  std::string source_set;
};

struct Step {
  std::string id, title, phase, stage, kind = "exec";
  std::vector<std::string> argv;
  std::string name;
  Json params;                                   // an object
  bool destructive = false;
  std::vector<std::vector<std::string>> undo;
  Step() { params.type = Json::Object; }
};

struct Plan {
  std::string arch;
  Profile profile;
  std::string disk;
  std::vector<Step> steps;
  std::vector<std::string> warnings;
  Json summary;
  Plan() { summary.type = Json::Object; }
};

// small builders for Json
inline Json jstr(const std::string &s) { Json j; j.type = Json::String; j.s = s; return j; }
inline Json jint(int64_t v) { Json j; j.type = Json::Int; j.i = v; return j; }
inline Json jbool(bool v) { Json j; j.type = Json::Bool; j.b = v; return j; }
inline Json jarr(const std::vector<std::string> &v) {
  Json j; j.type = Json::Array;
  for (auto &s : v) j.a.push_back(jstr(s));
  return j;
}
inline Json jobj() { Json j; j.type = Json::Object; return j; }

}  // namespace dinst
