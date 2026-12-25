// SPDX-License-Identifier: BSD-2-Clause
#pragma once
#include <dirent.h>
#include <limits.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <fstream>
#include <functional>
#include <sstream>
#include <thread>

#include "config.hpp"
#include "farm.hpp"
#include "testing.hpp"

namespace tu {
using namespace farmd;

inline std::string mkdtemp_dir() {
  const char* base = getenv("TEST_TMPDIR");
  std::string t = std::string(base ? base : "/tmp") + "/farmdXXXXXX";
  std::vector<char> b(t.begin(), t.end());
  b.push_back(0);
  if (!mkdtemp(b.data())) return "";
  char rp[PATH_MAX];
  if (realpath(b.data(), rp)) return std::string(rp);
  return std::string(b.data());
}

inline void rmrf(const std::string& p) {
  struct stat st;
  if (lstat(p.c_str(), &st) != 0) return;
  if (S_ISDIR(st.st_mode)) {
    DIR* d = opendir(p.c_str());
    std::vector<std::string> n;
    if (d) { while (auto* e = readdir(d)) if (std::string(e->d_name) != "." && std::string(e->d_name) != "..") n.push_back(e->d_name); closedir(d); }
    for (auto& x : n) rmrf(p + "/" + x);
    rmdir(p.c_str());
  } else unlink(p.c_str());
}

struct TmpDir {
  std::string path = mkdtemp_dir();
  ~TmpDir() { rmrf(path); }
};

inline Json kinds_json() {
  Json k = Json::object();
  k["echo"] = Json(Json::Obj{{"argv", Json(Json::Arr{Json("/bin/echo")})}});
  k["sleep"] = Json(Json::Obj{{"argv", Json(Json::Arr{Json("/bin/sleep")})}, {"arg_pattern", Json("[0-9.]+")}, {"max_args", Json(1)}});
  k["sh"] = Json(Json::Obj{{"argv", Json(Json::Arr{Json("/bin/sh"), Json("-c")})}, {"max_args", Json(1)}});
  return k;
}

inline Config make_cfg(const std::string& state, const Json& over = Json::object()) {
  Json j = Json::object();
  j["state_dir"] = state; j["listen"] = "127.0.0.1:0"; j["kinds"] = kinds_json(); j["start_settle"] = 0; j["tick"] = 0.05;
  j["kill_grace"] = 0.5; j["limit_check"] = 0.1; j["max_running"] = 4; j["node"] = "test"; j["shutdown_tasks"] = "stop";
  for (const auto& kv : over.obj()) j[kv.first] = kv.second;
  Config c;
  std::string err;
  if (!Config::from_json(j, {}, &c, &err)) throw std::runtime_error("config: " + err);
  return c;
}

struct UtilVar {
  std::shared_ptr<double> v = std::make_shared<double>(0.0);
  Farm::UtilFn fn() { auto p = v; return [p] { Util u; u.cpu = *p; u.max = *p; return u; }; }
  void set(double x) { *v = x; }
};

template <typename F> bool wait_for(F f, double secs = 20) {
  auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(static_cast<long>(secs * 1000));
  while (std::chrono::steady_clock::now() < end) { if (f()) return true; usleep(20000); }
  return false;
}

inline Json J(const std::string& s) { Json j; std::string e; Json::parse(s, &j, &e); return j; }

// Run `f`; return the ApiError it throws (status 0 if none).
template <typename F> ApiError expect_error(F f) {
  try { f(); } catch (const ApiError& e) { return e; }
  return ApiError{0, "", ""};
}

inline std::string slurp(const std::string& p) { std::ifstream f(p); std::stringstream s; s << f.rdbuf(); return s.str(); }

}  // namespace tu
