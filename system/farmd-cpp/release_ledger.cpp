// SPDX-License-Identifier: BSD-2-Clause
#include "release_ledger.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>

namespace farmd {
namespace drv {
namespace release {

namespace {
namespace fs = std::filesystem;
bool ends_with(const std::string& s, const std::string& suf) { return s.size() >= suf.size() && s.compare(s.size() - suf.size(), suf.size(), suf) == 0; }
bool is_dir(const std::string& p) { struct stat st; return !p.empty() && (p.back() == '/' || (stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode))); }
std::string strip_slash(std::string p) { while (p.size() > 1 && p.back() == '/') p.pop_back(); return p; }
std::string iso(double t) {
  time_t tt = static_cast<time_t>(t);
  struct tm tmv;
  gmtime_r(&tt, &tmv);
  char b[40];
  strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &tmv);
  return b;
}
}  // namespace

Ledger::~Ledger() { if (fd_ >= 0) ::close(fd_); }

bool Ledger::open(const std::string& path, std::string* err) {
  std::lock_guard<std::mutex> l(mu_);
  if (fd_ >= 0) { ::close(fd_); fd_ = -1; }
  std::error_code ec;
  fs::path dir = fs::path(path).parent_path();
  if (!dir.empty()) fs::create_directories(dir, ec);
  bool torn = false;
  {   // does the file end in a newline?
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (in && in.tellg() > 0) { in.seekg(-1, std::ios::end); char c = 0; in.get(c); torn = c != '\n'; }
  }
  fd_ = ::open(path.c_str(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644);
  if (fd_ < 0) { if (err) *err = "cannot open the ledger " + path + ": " + strerror(errno); return false; }
  path_ = path;
  if (torn && ::write(fd_, "\n", 1) != 1) { if (err) *err = "cannot write the ledger " + path; return false; }
  return true;
}

bool Ledger::append(const std::string& ev, Json fields) {
  std::lock_guard<std::mutex> l(mu_);
  if (fd_ < 0) return false;
  if (!fields.is_object()) fields = Json::object();
  fields["ev"] = ev;
  fields["t"] = iso(static_cast<double>(std::time(nullptr)));
  std::string line = fields.dump() + "\n";
  const char* p = line.data();
  size_t left = line.size();
  while (left > 0) {   // one write for the line in all but pathological cases; O_APPEND keeps concurrent writers' lines whole
    ssize_t n = ::write(fd_, p, left);
    if (n < 0) { if (errno == EINTR) continue; return false; }
    p += n; left -= static_cast<size_t>(n);
  }
  return true;
}

std::set<std::string> LedgerState::built_for(const std::string& c, const std::string& abi) const {
  auto it = built.find(c);
  if (it == built.end()) return {};
  auto jt = it->second.find(abi);
  return jt == it->second.end() ? std::set<std::string>() : jt->second;
}

bool replay_ledger(const std::string& path, LedgerState* out, std::string* err) {
  std::ifstream in(path, std::ios::binary);
  if (!in) { if (err) *err = "cannot read the ledger " + path; return false; }
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty()) continue;
    Json j;
    std::string perr;
    if (!Json::parse(line, &j, &perr) || !j.is_object()) { out->torn++; continue; }
    out->events++;
    std::string ev = j.get("ev").str();
    if (ev == "run_start") {
      out->runs++;
      out->commit = j.get("commit").str();
      out->command = j.get("command").str();
      out->manifests.clear();
      for (const auto& m : j.get("manifests").arr()) {
        LedgerState::Manifest mm;
        mm.name = m.get("name").str(); mm.gate = m.get("gate").str(); mm.background = m.get("background").as_bool(false);
        out->manifests.push_back(mm);
      }
      for (const auto& c : j.get("caches").arr()) out->caches[out->commit].insert(c.str());
      out->ended = false;
    } else if (ev == "run_end") {
      out->ended = true;
    } else if (ev == "node_built") {
      out->built[j.get("commit").str()][j.get("abi").str()].insert(j.get("label").str());
    } else if (ev == "node_failed" || ev == "node_blocked") {
      auto it = out->built.find(j.get("commit").str());
      if (it != out->built.end()) it->second[j.get("abi").str()].erase(j.get("label").str());
    }
  }
  return true;
}

std::string ledger_path_for(const std::string& arg) {
  if (is_dir(arg)) return strip_slash(arg) + "/release.ledger.jsonl";
  if (ends_with(arg, ".ledger.jsonl")) return arg;
  if (ends_with(arg, ".json")) return arg.substr(0, arg.size() - 5) + ".ledger.jsonl";
  return arg + ".ledger.jsonl";
}

std::string report_path_for(const std::string& arg) {
  if (is_dir(arg)) return strip_slash(arg) + "/release.json";
  if (ends_with(arg, ".ledger.jsonl")) return arg.substr(0, arg.size() - 13) + ".json";
  return arg;
}

}  // namespace release
}  // namespace drv
}  // namespace farmd
