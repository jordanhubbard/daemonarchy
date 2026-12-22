#include "repo.h"

#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace dnix {

namespace fs = std::filesystem;

namespace {
std::string slurp(const std::string &p, bool *ok) {
  std::ifstream f(p, std::ios::binary);
  *ok = (bool)f;
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

std::vector<std::string> strings(const Json &o, const char *key) {
  std::vector<std::string> out;
  const Json *v = o.find(key);
  if (!v) return out;
  if (!v->is(Json::Array)) throw Error(std::string(key) + " is not a list");
  for (auto &x : v->a) {
    if (!x.is(Json::String)) throw Error(std::string(key) + " holds a non-string");
    out.push_back(x.s);
  }
  return out;
}

// the keys of "trusted-public-keys = a b c" lines of a nix.conf
std::vector<std::string> nix_conf_keys(const std::string &text) {
  std::vector<std::string> out;
  std::stringstream ss(text);
  for (std::string line; std::getline(ss, line);) {
    size_t hash = line.find('#');
    if (hash != std::string::npos) line.resize(hash);
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string k = line.substr(0, eq);
    while (!k.empty() && isspace((unsigned char)k.back())) k.pop_back();
    while (!k.empty() && isspace((unsigned char)k.front())) k.erase(k.begin());
    if (k != "trusted-public-keys") continue;
    std::stringstream vs(line.substr(eq + 1));
    for (std::string w; vs >> w;) out.push_back(w);
  }
  return out;
}
}  // namespace

RepoConfig RepoConfig::load(const std::string &root, const std::string &path, bool strict) {
  RepoConfig c;
  std::string file = path.empty() ? root + "/" + kReposPath : path;
  struct stat st;
  if (stat(file.c_str(), &st) != 0) {
    if (errno != ENOENT) throw Error(file + ": " + std::strerror(errno));
    bool ok = false;
    std::string nc = slurp(root + "/etc/nix/nix.conf", &ok);
    if (ok) c.keys = nix_conf_keys(nc);
    return c;
  }
  if (strict) {
    if (st.st_uid != 0 || (st.st_mode & (S_IWGRP | S_IWOTH))) throw Error(file + ": must be owned by root and not writable by others");
    fs::path dir = fs::path(file).parent_path();
    struct stat ds;
    if (stat(dir.c_str(), &ds) == 0 && (ds.st_uid != 0 || (ds.st_mode & (S_IWGRP | S_IWOTH))))
      throw Error(dir.string() + ": must be owned by root and not writable by others");
  }
  bool ok = false;
  std::string text = slurp(file, &ok);
  if (!ok) throw Error(file + ": cannot read");
  Json j;
  try {
    j = Json::parse(text);
  } catch (const Error &e) {
    throw Error(file + ": " + e.what());
  }
  const Json *f = j.find("format");
  if (!j.is(Json::Object) || !f || !f->is(Json::String) || f->s != kReposFormat) throw Error(file + ": not a " + kReposFormat + " file");
  for (auto &s : strings(j, "sources")) {
    if (s == "discover") { c.notes.push_back("source 'discover' (peer discovery) is not read by this client"); continue; }
    if (s.empty() || !(s[0] == '/' || s.rfind("http://", 0) == 0 || s.rfind("https://", 0) == 0))
      throw Error(file + ": source '" + s + "' is not a directory or an http(s) URL");
    c.sources.push_back(s);
  }
  c.keys = strings(j, "keys");
  if (const Json *d = j.find("allow_unsigned_dev")) {
    if (!d->is(Json::Bool)) throw Error(file + ": allow_unsigned_dev is not true or false");
    c.allow_unsigned_dev = d->b;
  }
  if (const Json *ca = j.find("cafile")) {
    if (!ca->is(Json::String)) throw Error(file + ": cafile is not a string");
    c.cafile = ca->s;
  }
  return c;
}

std::string RepoConfig::text() const {
  Json j;
  j.type = Json::Object;
  auto list = [](const std::vector<std::string> &v) {
    Json a;
    a.type = Json::Array;
    for (auto &s : v) { Json x; x.type = Json::String; x.s = s; a.a.push_back(x); }
    return a;
  };
  Json f; f.type = Json::String; f.s = kReposFormat;
  j.set("format", f);
  j.set("sources", list(sources));
  j.set("keys", list(keys));
  Json d; d.type = Json::Bool; d.b = allow_unsigned_dev;
  j.set("allow_unsigned_dev", d);
  Json ca; ca.type = Json::String; ca.s = cafile;
  j.set("cafile", ca);
  return j.canonical() + "\n";
}

void RepoConfig::write(const std::string &root) const {
  std::string file = root + "/" + kReposPath;
  std::error_code ec;
  fs::create_directories(fs::path(file).parent_path(), ec);
  if (ec) throw Error(file + ": " + ec.message());
  std::string tmp = file + ".new-" + std::to_string(getpid());
  {
    int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) throw Error(tmp + ": " + std::strerror(errno));
    std::string t = text();
    size_t off = 0;
    while (off < t.size()) {
      ssize_t w = ::write(fd, t.data() + off, t.size() - off);
      if (w < 0) { if (errno == EINTR) continue; int e = errno; close(fd); unlink(tmp.c_str()); throw Error(tmp + ": " + std::strerror(e)); }
      off += (size_t)w;
    }
    fsync(fd);
    close(fd);
  }
  if (rename(tmp.c_str(), file.c_str()) != 0) { int e = errno; unlink(tmp.c_str()); throw Error(file + ": " + std::strerror(e)); }
}

}  // namespace dnix
