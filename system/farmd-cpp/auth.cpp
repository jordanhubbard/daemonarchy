// SPDX-License-Identifier: BSD-2-Clause
#include "auth.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <fstream>
#include <sstream>
#include <stdexcept>

#include "sha256.hpp"

namespace farmd {
namespace {
std::string random_token() {
  unsigned char b[32];
  FILE* f = fopen("/dev/urandom", "rb");
  if (!f || fread(b, 1, sizeof b, f) != sizeof b) throw std::runtime_error("no entropy");
  fclose(f);
  static const char* tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  std::string s;
  for (unsigned char c : b) s.push_back(tbl[c & 63]);
  return s;
}
bool write_private(const std::string& path, const std::string& data, bool excl) {
  int fd = open(path.c_str(), O_WRONLY | O_CREAT | (excl ? O_EXCL : O_TRUNC), 0600);
  if (fd < 0) return false;
  bool ok = write(fd, data.data(), data.size()) == static_cast<ssize_t>(data.size());
  close(fd);
  return ok;
}
}  // namespace

Auth::Auth(std::string tokens_file, std::string shared_file) : tokens_file_(std::move(tokens_file)), shared_file_(std::move(shared_file)) {}

bool Auth::secret_file_ok(const std::string& path) {
  struct stat st;
  return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode) && !(st.st_mode & 077) && st.st_uid == geteuid();
}

void Auth::check_files() {
  if (!tokens_file_.empty() && !secret_file_ok(tokens_file_)) throw std::runtime_error(tokens_file_ + " must be a regular file with mode 0600");
  if (!shared_file_.empty() && !secret_file_ok(shared_file_)) throw std::runtime_error(shared_file_ + " must be a regular file with mode 0600");
  if (!tokens_file_.empty()) load();
}

bool Auth::load() {
  struct stat st;
  if (stat(tokens_file_.c_str(), &st) != 0 || !secret_file_ok(tokens_file_)) return false;  // fail closed if the file becomes unsafe
  long long mt = static_cast<long long>(st.st_mtime) * 1000000000LL + 0, sz = st.st_size;
#ifdef __linux__
  mt += st.st_mtim.tv_nsec;
#endif
  std::lock_guard<std::mutex> g(mu_);
  if (mt == mtime_ && sz == size_) return true;
  std::ifstream f(tokens_file_);
  std::stringstream ss;
  ss << f.rdbuf();
  Json j;
  std::string err;
  if (!Json::parse(ss.str(), &j, &err)) return false;
  std::vector<Rec> recs;
  for (const auto& r : j.get("tokens").arr()) {
    Rec rec;
    rec.name = r.get("name").str(); rec.sha256 = r.get("sha256").str();
    if (rec.sha256.size() != 64) return false;
    for (const auto& s : r.get("scopes").arr()) {
      if (s.str() != "read" && s.str() != "submit" && s.str() != "admin") return false;
      rec.scopes.push_back(s.str());
    }
    for (const auto& k : r.get("kinds").arr()) rec.kinds.push_back(k.str());
    if (rec.kinds.empty()) rec.kinds.push_back("*");
    recs.push_back(rec);
  }
  recs_ = recs; mtime_ = mt; size_ = sz;
  return true;
}

std::optional<Client> Auth::authenticate(const std::string& header) {
  if (open()) return Client{};
  if (header.rfind("Bearer ", 0) != 0 || header.size() > 300) { ++failures_; return std::nullopt; }
  std::string tok = header.substr(7);
  while (!tok.empty() && isspace(static_cast<unsigned char>(tok.back()))) tok.pop_back();
  if (!shared_file_.empty() && secret_file_ok(shared_file_)) {
    std::ifstream f(shared_file_);
    std::string s;
    std::getline(f, s);
    if (ct_equal(s, tok)) { Client c; c.name = "admin"; return c; }
  }
  if (tokens_file_.empty() || !load()) { ++failures_; return std::nullopt; }
  std::string d = sha256_hex(tok);
  std::lock_guard<std::mutex> g(mu_);
  const Rec* found = nullptr;
  for (const auto& r : recs_) if (ct_equal(r.sha256, d)) found = &r;  // no early exit: constant work per request
  if (!found) { ++failures_; return std::nullopt; }
  Client c;
  c.name = found->name;
  c.scopes = std::set<std::string>(found->scopes.begin(), found->scopes.end());
  c.kinds = std::set<std::string>(found->kinds.begin(), found->kinds.end());
  return c;
}

std::string Auth::create_token(const std::string& path, const std::string& name, const std::vector<std::string>& scopes,
                               const std::vector<std::string>& kinds) {
  for (const auto& s : scopes) if (s != "read" && s != "submit" && s != "admin") throw std::runtime_error("bad scope " + s);
  Json data = Json::object();
  data["tokens"] = Json::array();
  struct stat st;
  if (stat(path.c_str(), &st) == 0) {
    if (!secret_file_ok(path)) throw std::runtime_error(path + " must be a regular file with mode 0600");
    std::ifstream f(path);
    std::stringstream ss;
    ss << f.rdbuf();
    std::string err;
    if (!Json::parse(ss.str(), &data, &err)) throw std::runtime_error("bad tokens file");
    for (const auto& r : data.get("tokens").arr()) if (r.get("name").str() == name) throw std::runtime_error("token name exists");
  }
  std::string tok = random_token();
  Json rec = Json::object();
  rec["name"] = name; rec["sha256"] = sha256_hex(tok);
  Json sc = Json::array(), ks = Json::array();
  for (const auto& s : scopes) sc.push(s);
  for (const auto& k : kinds) ks.push(k);
  rec["scopes"] = sc; rec["kinds"] = ks;
  data["tokens"].push(rec);
  std::string tmp = path + ".new";
  if (!write_private(tmp, data.dump(), false) || rename(tmp.c_str(), path.c_str()) != 0) throw std::runtime_error("cannot write " + path);
  return tok;
}

std::string Auth::create_shared_token(const std::string& path) {
  std::string tok = random_token();
  if (!write_private(path, tok + "\n", false)) throw std::runtime_error("cannot write " + path);
  chmod(path.c_str(), 0600);
  return tok;
}

}  // namespace farmd
