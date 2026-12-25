// SPDX-License-Identifier: BSD-2-Clause
// Source shards in C++ (replaces scripts/fleet/srcsync.py): see srcsync.hpp.
#include "srcsync.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include <zlib.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <mutex>
#include <random>
#include <sstream>
#include <thread>

#include "farm_exec.hpp"
#include "http.hpp"
#include "sha256.hpp"

namespace farmd {
namespace srcsync {

const char* const kMtime = "2000-01-01T00:00:00Z";

namespace {

[[noreturn]] void fail(const std::string& m) { throw std::runtime_error(m); }

std::string errno_text() { return strerror(errno); }

std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

std::string tail(const std::string& s, size_t n) { return s.size() > n ? s.substr(s.size() - n) : s; }

bool read_whole(const std::string& path, std::string* out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  *out = ss.str();
  return true;
}

// Replaces the file instead of writing into it: a hard-linked file of a base tree must stay as it is.
bool write_fresh(const std::string& path, const std::string& data);

bool write_whole(const std::string& path, const std::string& data) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  f.write(data.data(), static_cast<std::streamsize>(data.size()));
  return static_cast<bool>(f);
}

bool write_fresh(const std::string& path, const std::string& data) {
  unlink(path.c_str());
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  f.write(data.data(), static_cast<std::streamsize>(data.size()));
  return static_cast<bool>(f);
}

std::string home_dir() {
  const char* h = getenv("HOME");
  return h ? h : "";
}

bool is_sha256_name(const std::string& s) {
  if (s.size() != 64) return false;
  for (char c : s) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  return true;
}

// Runs fn(0..n-1) on up to `jobs` threads; the first exception is rethrown once all have stopped.
void parallel_for(size_t n, int jobs, const std::function<void(size_t)>& fn, const std::function<bool()>& cancelled = nullptr) {
  std::atomic<size_t> next{0};
  std::mutex mu;
  std::string first;
  bool failed = false;
  auto work = [&] {
    for (;;) {
      size_t i = next.fetch_add(1);
      if (i >= n) return;
      { std::lock_guard<std::mutex> l(mu); if (failed) return; }
      if (cancelled && cancelled()) { std::lock_guard<std::mutex> l(mu); if (!failed) { failed = true; first = "cancelled"; } return; }
      try { fn(i); } catch (const std::exception& e) { std::lock_guard<std::mutex> l(mu); if (!failed) { failed = true; first = e.what(); } }
    }
  };
  std::vector<std::thread> ts;
  size_t k = std::min<size_t>(static_cast<size_t>(std::max(1, jobs)), n);
  for (size_t i = 1; i < k; i++) ts.emplace_back(work);
  work();
  for (auto& t : ts) t.join();
  if (failed) fail(first);
}

mode_t current_umask() {
  static const mode_t m = [] { mode_t o = umask(0); umask(o); return o; }();
  return m;
}

}  // namespace

// ---- shards ------------------------------------------------------------------------------------------------------------------------------
std::string shard_of(const std::string& path) {
  std::vector<std::string> parts;
  size_t i = 0;
  while (true) {
    size_t j = path.find('/', i);
    if (j == std::string::npos) { parts.push_back(path.substr(i)); break; }
    parts.push_back(path.substr(i, j - i));
    i = j + 1;
  }
  if (parts[0] == "pkgs" && parts.size() >= 4) return parts[0] + "/" + parts[1] + "/" + parts[2];
  if (parts[0] == "pkgs") return "pkgs/.";
  if (parts.size() == 1) return ".";
  return parts[0];
}

std::string shard_of_package(const std::string& package) { return shard_of(package.empty() ? "BUILD.bazel" : package + "/BUILD.bazel"); }

bool package_of_label(const std::string& label, std::string* package) {
  if (label.rfind("//", 0) != 0) return false;   // "@repo//..." or a relative label: not a package of this tree
  size_t colon = label.find(':');
  *package = label.substr(2, colon == std::string::npos ? std::string::npos : colon - 2);
  return true;
}

void check_manifest(const Json& manifest) {
  long long v = manifest.get("version").as_int(1);
  if (v < 1 || v > kManifestVersion)
    fail("the shard manifest is version " + std::to_string(v) + "; this farmd reads versions 1 to " + std::to_string(kManifestVersion) + " (update farmd on this node first)");
}

namespace {
bool loose_shard(const std::string& s) { return s == "." || s == "pkgs/."; }

std::vector<std::string> split_path(const std::string& path) {
  std::vector<std::string> parts;
  size_t i = 0;
  while (true) {
    size_t j = path.find('/', i);
    if (j == std::string::npos) { parts.push_back(path.substr(i)); break; }
    parts.push_back(path.substr(i, j - i));
    i = j + 1;
  }
  return parts;
}

std::string dirname_of(const std::string& path) {
  size_t slash = path.rfind('/');
  return slash == std::string::npos ? "" : path.substr(0, slash);
}

// The directory a v1 component is: pkgs/<category>/<name> or a top-level directory; "" for the loose shards.
std::string component_dir(const std::string& path) {
  std::string c = shard_of(path);
  return loose_shard(c) ? "" : c;
}
}  // namespace

ShardMap::ShardMap(const std::set<std::string>& shard_paths) {
  for (const auto& p : shard_paths) if (!loose_shard(p)) paths_.insert(p);
}

ShardMap::ShardMap(const Json& manifest) {
  for (const auto& e : manifest.get("shards").arr()) {
    std::string p = e.get("path").str();
    if (!p.empty() && !loose_shard(p)) paths_.insert(p);
  }
}

std::string ShardMap::shard_of_dir(const std::string& dir) const {
  if (dir.empty()) return ".";
  std::vector<std::string> parts = split_path(dir);
  if (parts[0] == "pkgs" && parts.size() < 3) return "pkgs/.";   // pkgs/ and pkgs/<category>/ hold only loose files
  std::string d = dir;
  for (;;) {
    if (paths_.count(d)) return d;
    size_t slash = d.rfind('/');
    if (slash == std::string::npos) break;
    d.resize(slash);
  }
  return srcsync::shard_of(dir + "/x");   // no shard above it in this manifest: the v1 component
}

std::string ShardMap::shard_of(const std::string& path) const { return shard_of_dir(dirname_of(path)); }

std::set<std::string> ShardMap::working_set(const std::set<std::string>& dirs) const {
  std::set<std::string> out = {".", "pkgs/."};
  for (const auto& d : dirs) out.insert(shard_of_dir(d));
  return out;
}

std::set<std::string> plan_shards(const std::vector<std::pair<std::string, long long>>& files, const SplitPlan& plan) {
  std::map<std::string, long long> raw, count;
  std::map<std::string, std::set<std::string>> kids;
  std::set<std::string> comps;
  for (const auto& f : files) {
    std::string c = component_dir(f.first);
    if (c.empty()) continue;   // a loose file
    comps.insert(c);
    std::vector<std::string> parts = split_path(f.first);
    size_t depth = split_path(c).size();
    std::string d;
    for (size_t i = 0; i + 1 < parts.size(); i++) {
      std::string parent = d;
      d += (d.empty() ? "" : "/") + parts[i];
      if (i + 1 < depth) continue;   // above the component
      raw[d] += f.second;
      count[d]++;
      if (i + 1 > depth) kids[parent].insert(d);
    }
  }
  std::set<std::string> roots;
  std::function<void(const std::string&)> rec = [&](const std::string& d) {
    std::vector<std::string> sub;
    if (plan.enabled && raw[d] > plan.max_raw)
      for (const auto& c : kids[d]) if (raw[c] >= plan.min_raw) sub.push_back(c);
    long long rest = count[d];
    for (const auto& c : sub) rest -= count[c];
    if (rest > 0) roots.insert(d);   // a directory whose files are all in its subshards has no shard of its own
    for (const auto& c : sub) rec(c);
  };
  for (const auto& c : comps) rec(c);
  return roots;
}

namespace {
std::string git_out(const std::string& repo, const std::vector<std::string>& args, bool* ok = nullptr, std::string* err = nullptr) {
  std::vector<std::string> av = {"git", "-C", repo};
  av.insert(av.end(), args.begin(), args.end());
  ExecResult r = exec_capture(av);
  if (ok) *ok = r.rc == 0;
  if (err) *err = r.err;
  return r.out;
}
}  // namespace

std::map<std::string, std::vector<std::string>> list_shards(const std::string& repo, const std::string& commit, const SplitPlan& plan,
                                                            std::map<std::string, std::vector<std::string>>* nested) {
  bool ok = false;
  std::string err;
  std::string out = git_out(repo, {"ls-tree", "-r", "-z", "-l", commit}, &ok, &err);
  if (!ok) fail("git ls-tree " + commit + ": " + tail(trim(err), 200));
  std::vector<std::pair<std::string, long long>> files;   // "<mode> <type> <sha> <size>\t<path>"
  size_t i = 0;
  while (i < out.size()) {
    size_t j = out.find('\0', i);
    if (j == std::string::npos) j = out.size();
    if (j > i) {
      std::string rec = out.substr(i, j - i);
      size_t tab = rec.find('\t');
      if (tab != std::string::npos) {
        size_t sp = rec.find_last_of(' ', tab);
        std::string size = trim(rec.substr(sp == std::string::npos ? 0 : sp, tab - (sp == std::string::npos ? 0 : sp)));
        files.push_back({rec.substr(tab + 1), size == "-" ? 0 : atoll(size.c_str())});
      }
    }
    i = j + 1;
  }
  std::set<std::string> roots = plan_shards(files, plan);
  ShardMap map(roots);
  std::map<std::string, std::vector<std::string>> shards;
  for (const auto& f : files) shards[map.shard_of(f.first)].push_back(f.first);
  if (nested) {
    nested->clear();
    for (const auto& r : roots) {   // the nearest root above r owns r's directory: it leaves it out
      std::string d = r;
      for (;;) {
        size_t slash = d.rfind('/');
        if (slash == std::string::npos) break;
        d.resize(slash);
        if (roots.count(d)) { (*nested)[d].push_back(r.substr(d.size() + 1)); break; }
      }
    }
  }
  return shards;
}

// ---- gzip --------------------------------------------------------------------------------------------------------------------------------
namespace {
// A gzip member written the way Python's gzip.compress(data, 6, mtime=0) writes it (header: no flags, mtime 0, XFL 0, OS 255), so a shard has
// the same bytes, hence the same name, as one the Python tool cut. The deflate stream is zlib's at level 6 with the default memLevel.
std::atomic<int> g_gzip_os{255};

class GzipOut {
 public:
  explicit GzipOut(std::string* out) : out_(out) {
    unsigned char hdr[10] = {0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, static_cast<unsigned char>(g_gzip_os.load())};
    out_->append(reinterpret_cast<const char*>(hdr), sizeof hdr);
    memset(&z_, 0, sizeof z_);
    if (deflateInit2(&z_, 6, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) fail("deflateInit2 failed");
  }
  ~GzipOut() { deflateEnd(&z_); }
  void write(const char* p, size_t n) {
    crc_ = crc32(crc_, reinterpret_cast<const Bytef*>(p), static_cast<uInt>(n));
    size_ += n;
    z_.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(p));
    z_.avail_in = static_cast<uInt>(n);
    run(Z_NO_FLUSH);
  }
  void finish() {
    z_.next_in = nullptr;
    z_.avail_in = 0;
    run(Z_FINISH);
    unsigned char t[8];
    for (int i = 0; i < 4; i++) { t[i] = static_cast<unsigned char>(crc_ >> (8 * i)); t[4 + i] = static_cast<unsigned char>(size_ >> (8 * i)); }
    out_->append(reinterpret_cast<const char*>(t), 8);
  }

 private:
  void run(int flush) {
    unsigned char buf[65536];
    do {
      z_.next_out = buf;
      z_.avail_out = sizeof buf;
      int rc = deflate(&z_, flush);
      if (rc == Z_STREAM_ERROR) fail("deflate failed");
      out_->append(reinterpret_cast<char*>(buf), sizeof buf - z_.avail_out);
    } while (z_.avail_out == 0);
  }
  std::string* out_;
  z_stream z_;
  uLong crc_ = crc32(0L, Z_NULL, 0);
  unsigned long long size_ = 0;
};
}  // namespace

void set_gzip_os(int os) { g_gzip_os = os & 0xff; }

std::string gzip_bytes(const std::string& data) {
  std::string out;
  GzipOut g(&out);
  g.write(data.data(), data.size());
  g.finish();
  return out;
}

std::string make_shard(const std::string& repo, const std::string& commit, const std::string& shard, const std::vector<std::string>& files,
                       const std::vector<std::string>& nested) {
  // --literal-pathspecs only for the loose shards (their file names are the pathspecs); the exclusions of a nested shard are pathspec magic
  std::vector<std::string> cmd = {"git", "-C", repo};
  if (loose_shard(shard)) cmd.push_back("--literal-pathspecs");
  for (const char* x : {"archive", "--format=tar"}) cmd.push_back(x);
  cmd.push_back(std::string("--mtime=") + kMtime);
  if (loose_shard(shard)) {
    cmd.push_back(commit + "^{tree}");
    cmd.push_back("--");
    cmd.insert(cmd.end(), files.begin(), files.end());
  } else {
    // The tree-ish is the component, whatever piece of it the shard is: git archive reads .gitattributes (eol conversion, export-ignore) from the tree it archives, so the
    // piece must be cut from the tree that holds the attribute files above it, or its bytes would differ from what the whole component has (and a worker's tree would not
    // be the tree of v1). The piece itself, and what is left out of it, are pathspecs.
    std::string comp = component_dir(shard + "/x"), rel = shard.size() > comp.size() ? shard.substr(comp.size() + 1) : "";
    cmd.push_back("--prefix=" + comp + "/");
    cmd.push_back(commit + ":" + comp);
    if (!rel.empty() || !nested.empty()) {   // pathspec magic: no --literal-pathspecs here
      cmd.push_back("--");
      if (!rel.empty()) cmd.push_back(":(literal)" + rel);
      for (const auto& n : nested) cmd.push_back(":(exclude,literal)" + (rel.empty() ? "" : rel + "/") + n);
    }
  }
  int fd = -1;
  pid_t pid = spawn_stdout_pipe(cmd, &fd);
  if (pid < 0) fail("cannot start git archive");
  std::string out;
  try {
    GzipOut g(&out);
    char buf[65536];
    ssize_t n;
    while ((n = read(fd, buf, sizeof buf)) != 0) {
      if (n < 0) { if (errno == EINTR) continue; fail("reading git archive: " + errno_text()); }
      g.write(buf, static_cast<size_t>(n));
    }
    close(fd);
    fd = -1;
    int rc = reap(pid);
    pid = -1;
    if (rc != 0) fail("git archive " + shard + " failed (exit " + std::to_string(rc) + ")");
    g.finish();
  } catch (...) {
    if (fd >= 0) close(fd);
    if (pid > 0) reap(pid);
    throw;
  }
  return out;
}

// ---- stores --------------------------------------------------------------------------------------------------------------------------------
namespace {
class DirStore : public Store {
 public:
  explicit DirStore(std::string p) : path_(std::move(p)) { if (!mkdir_p(path_)) fail("cannot create " + path_); }
  bool exists(const std::string& key) override { struct stat st; return stat(p(key).c_str(), &st) == 0; }
  void put(const std::string& key, const std::string& body) override {
    std::string f = p(key), tmp = f + ".tmp" + std::to_string(getpid());
    if (!write_whole(tmp, body) || rename(tmp.c_str(), f.c_str()) != 0) fail("put " + key + ": " + errno_text());
  }
  std::string get(const std::string& key) override {
    std::string b;
    if (!read_whole(p(key), &b)) fail("get " + key + ": not found");
    return b;
  }
  std::string url(const std::string& key, long long) const override { return "file://" + path_ + "/" + key; }

 private:
  std::string p(const std::string& key) {
    std::string f = path_ + "/" + key;
    mkdir_p(f.substr(0, f.rfind('/')));
    return f;
  }
  std::string path_;
};

class S3Backend : public Store {
 public:
  explicit S3Backend(S3Options o) : o_(o), s_(std::move(o)) {}
  bool exists(const std::string& key) override {
    bool e = false;
    std::string err;
    if (!s_.head(key, &e, &err)) fail("head " + key + ": " + err);
    return e;
  }
  void put(const std::string& key, const std::string& body) override {
    std::string err;
    if (!s_.put(key, body, &err)) fail("put " + key + ": " + err);
  }
  std::string get(const std::string& key) override {
    std::string body, err;
    bool found = false;
    if (!s_.get(key, &body, &found, &err)) fail("get " + key + ": " + err);
    if (!found) fail("get " + key + ": not found");
    return body;
  }
  std::string url(const std::string& key, long long ttl) const override { return s3_presign_get(o_, key, ttl); }
  std::unique_ptr<Store> with_endpoint(const std::string& endpoint) const override {
    S3Options o = o_;
    o.endpoint = endpoint;
    return std::unique_ptr<Store>(new S3Backend(o));
  }

 private:
  S3Options o_;
  S3Store s_;
};
}  // namespace

std::unique_ptr<Store> make_dir_store(const std::string& path) { return std::unique_ptr<Store>(new DirStore(path)); }
std::unique_ptr<Store> make_s3_store(const S3Options& o) { return std::unique_ptr<Store>(new S3Backend(o)); }

// ---- publish -------------------------------------------------------------------------------------------------------------------------------
bool mkdir_p(const std::string& path) {
  if (path.empty()) return true;
  struct stat st;
  if (stat(path.c_str(), &st) == 0) return S_ISDIR(st.st_mode);
  size_t slash = path.rfind('/');
  if (slash != std::string::npos && slash > 0 && !mkdir_p(path.substr(0, slash))) return false;
  if (mkdir(path.c_str(), 0777) != 0 && errno != EEXIST) return false;
  return true;
}

Json publish(const std::string& repo, const std::string& commit_ref, Store& store, const std::string& cache_dir_in, int workers, const LogFn& log,
             const SplitPlan& plan) {
  auto say = [&](const std::string& m) { if (log) log(m); };
  bool ok = false;
  std::string err;
  std::string commit = trim(git_out(repo, {"rev-parse", commit_ref + "^{commit}"}, &ok, &err));
  if (!ok || commit.empty()) fail("cannot resolve " + commit_ref + ": " + tail(trim(err), 200));
  std::string cache_dir = cache_dir_in.empty() ? home_dir() + "/.cache/srcsync" : cache_dir_in;
  mkdir_p(cache_dir + "/shards");
  mkdir_p(cache_dir + "/trees");
  std::map<std::string, std::vector<std::string>> nested;
  auto shards = list_shards(repo, commit, plan, &nested);
  auto nested_of = [&](const std::string& shard) { static const std::vector<std::string> none; auto n = nested.find(shard); return n == nested.end() ? none : n->second; };
  std::vector<std::pair<std::string, std::vector<std::string>>> items(shards.begin(), shards.end());

  struct Entry { std::string path, sha; long long size = 0; };
  std::vector<Entry> entries(items.size());
  std::mutex log_mu;
  auto tree_id = [&](const std::string& shard) -> std::string {
    if (loose_shard(shard)) return "";
    bool o = false;
    std::string t = trim(git_out(repo, {"rev-parse", commit + ":" + shard}, &o));
    if (!o) return "";
    auto n = nested.find(shard);   // the same directory with other subdirectories left out is another shard
    std::string j;
    if (n != nested.end()) for (const auto& x : n->second) j += x + "\n";
    std::string comp = component_dir(shard + "/x");
    for (std::string d = shard; shard.size() > comp.size() && d.size() > comp.size();) {   // a piece of a component is cut with the .gitattributes of the directories above it
      d.resize(d.rfind('/'));
      bool a = false;
      std::string blob = trim(git_out(repo, {"rev-parse", commit + ":" + d + "/.gitattributes"}, &a));
      if (a) j += d + "=" + blob + "\n";
    }
    if (!j.empty()) t += "-" + sha256_hex(j).substr(0, 16);
    return t;
  };
  parallel_for(items.size(), workers, [&](size_t i) {
    const std::string& shard = items[i].first;
    std::string tid = tree_id(shard);
    std::string idx = tid.empty() ? "" : cache_dir + "/trees/" + tid;
    std::string known;
    if (!idx.empty() && read_whole(idx, &known)) {   // the same directory tree was cut before: same shard, no archive to make
      std::istringstream is(known);
      std::string sha;
      long long size = 0;
      if (is >> sha >> size && is_sha256_name(sha)) { entries[i] = {shard, sha, size}; return; }
    }
    std::string body = make_shard(repo, commit, shard, items[i].second, nested_of(shard));
    std::string sha = sha256_hex(body);
    if (!store.exists("shards/" + sha)) {
      store.put("shards/" + sha, body);
      std::lock_guard<std::mutex> l(log_mu);
      say("uploaded " + shard + " (" + std::to_string(body.size()) + " bytes)");
    }
    if (!idx.empty()) write_whole(idx, sha + " " + std::to_string(body.size()));
    entries[i] = {shard, sha, static_cast<long long>(body.size())};
  });
  // a shard found through the local index is in the store only if an earlier publish uploaded it: check, and re-cut if it is not
  std::vector<char> missing(entries.size());
  parallel_for(entries.size(), workers, [&](size_t i) { missing[i] = store.exists("shards/" + entries[i].sha) ? 0 : 1; });
  for (size_t i = 0; i < entries.size(); i++) {
    if (!missing[i]) continue;
    std::string body = make_shard(repo, commit, entries[i].path, items[i].second, nested_of(entries[i].path));
    entries[i].sha = sha256_hex(body);
    entries[i].size = static_cast<long long>(body.size());
    store.put("shards/" + entries[i].sha, body);
    say("re-uploaded " + entries[i].path);
  }
  Json list = Json::array();
  for (const auto& e : entries) {
    Json j(Json::Obj{{"path", Json(e.path)}, {"sha256", Json(e.sha)}, {"size", Json(e.size)}});
    auto n = nested.find(e.path);
    if (n != nested.end() && !n->second.empty()) j["nested"] = true;
    list.push(j);
  }
  Json manifest = Json::object();
  manifest["version"] = plan.enabled ? kManifestVersion : 1;
  if (plan.enabled) manifest["split"] = Json(Json::Obj{{"max_raw", Json(plan.max_raw)}, {"min_raw", Json(plan.min_raw)}});
  manifest["commit"] = commit;
  manifest["shards"] = list;
  store.put("manifests/" + commit + ".json", manifest.dump());
  return manifest;
}

Json with_urls(const Json& manifest, const Store& store_in, const std::vector<std::string>& peers, long long ttl, const std::string& endpoint,
               const std::set<std::string>* only) {
  std::unique_ptr<Store> alt;
  if (!endpoint.empty()) alt = store_in.with_endpoint(endpoint);
  const Store& store = alt ? *alt : store_in;
  Json out = manifest;
  Json list = Json::array();
  for (const auto& e : manifest.get("shards").arr()) {
    if (only && !only->count(e.get("path").str())) { list.push(e); continue; }
    Json urls = Json::array();
    std::string sha = e.get("sha256").str();
    for (const auto& p : peers) {
      std::string base = p;
      while (!base.empty() && base.back() == '/') base.pop_back();
      urls.push(Json(base + "/" + sha));
    }
    urls.push(Json(store.url("shards/" + sha, ttl)));
    Json c = e;
    c["urls"] = urls;
    list.push(c);
  }
  out["shards"] = list;
  return out;
}

// ---- tar ---------------------------------------------------------------------------------------------------------------------------------
bool rm_rf(const std::string& path) {
  struct stat st;
  if (lstat(path.c_str(), &st) != 0) return errno == ENOENT;
  if (!S_ISDIR(st.st_mode)) return unlink(path.c_str()) == 0;
  chmod(path.c_str(), (st.st_mode & 07777) | 0700);
  bool ok = true;
  if (DIR* d = opendir(path.c_str())) {
    std::vector<std::string> names;
    while (struct dirent* e = readdir(d)) {
      std::string n = e->d_name;
      if (n != "." && n != "..") names.push_back(n);
    }
    closedir(d);
    for (const auto& n : names) ok = rm_rf(path + "/" + n) && ok;
  } else ok = false;
  return rmdir(path.c_str()) == 0 && ok;
}

bool link_tree(const std::string& from, const std::string& to) {
  struct stat st;
  if (lstat(from.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) return false;
  if (mkdir(to.c_str(), (st.st_mode & 07777) | 0700) != 0 && errno != EEXIST) return false;
  DIR* d = opendir(from.c_str());
  if (!d) return false;
  std::vector<std::pair<std::string, unsigned char>> names;
  while (struct dirent* e = readdir(d)) {
    std::string n = e->d_name;
    if (n != "." && n != "..") names.push_back({n, e->d_type});
  }
  closedir(d);
  for (const auto& nt : names) {
    std::string a = from + "/" + nt.first, b = to + "/" + nt.first;
    unsigned char t = nt.second;
    struct stat s2;
    if (t == DT_UNKNOWN) { if (lstat(a.c_str(), &s2) != 0) return false; t = S_ISDIR(s2.st_mode) ? DT_DIR : S_ISLNK(s2.st_mode) ? DT_LNK : S_ISREG(s2.st_mode) ? DT_REG : 0; }
    if (t == DT_DIR) { if (!link_tree(a, b)) return false; }
    else if (t == DT_LNK) {
      char buf[4096];
      ssize_t n = readlink(a.c_str(), buf, sizeof buf - 1);
      if (n < 0) return false;
      buf[n] = 0;
      if (symlink(buf, b.c_str()) != 0) return false;
    } else if (t == DT_REG) { if (link(a.c_str(), b.c_str()) != 0) return false; }
  }
  return true;
}

namespace {

unsigned long long parse_octal_or_base256(const char* p, size_t n) {
  if (n && (static_cast<unsigned char>(p[0]) & 0x80)) {   // GNU base-256 for values that do not fit
    unsigned long long v = static_cast<unsigned char>(p[0]) & 0x7f;
    for (size_t i = 1; i < n; i++) v = (v << 8) | static_cast<unsigned char>(p[i]);
    return v;
  }
  unsigned long long v = 0;
  size_t i = 0;
  while (i < n && (p[i] == ' ' || p[i] == '\0')) i++;
  for (; i < n && p[i] >= '0' && p[i] <= '7'; i++) v = v * 8 + static_cast<unsigned long long>(p[i] - '0');
  return v;
}

std::string cstr(const char* p, size_t n) { return std::string(p, strnlen(p, n)); }

// A streaming ustar/pax reader that creates the members below root. Members are written the way `tar -x` writes them for an ordinary user
// (modes minus the umask, the archive's modification time); a path that is absolute or leaves root is refused, and so is one that goes through a
// symlink, so a shard cannot write outside the tree.
class Untar {
 public:
  explicit Untar(std::string root) : root_(std::move(root)) { while (root_.size() > 1 && root_.back() == '/') root_.pop_back(); }
  ~Untar() { close_file(); }
  const std::vector<std::string>& files() const { return files_; }
  bool done() const { return end_; }

  void feed(const char* p, size_t n) {
    while (n > 0 && !end_) {
      if (state_ == Header) {
        size_t take = std::min(n, 512 - hdr_.size());
        hdr_.append(p, take);
        p += take; n -= take;
        if (hdr_.size() == 512) { header(); hdr_.clear(); }
      } else if (state_ == Data) {
        size_t take = static_cast<size_t>(std::min<unsigned long long>(n, remain_));
        data(p, take);
        p += take; n -= take; remain_ -= take;
        if (remain_ == 0) { finish_data(); pad_ = (512 - (size_ % 512)) % 512; state_ = pad_ ? Pad : Header; }
      } else {   // Pad
        size_t take = static_cast<size_t>(std::min<unsigned long long>(n, pad_));
        p += take; n -= take; pad_ -= take;
        if (pad_ == 0) state_ = Header;
      }
    }
  }
  void finish() { if (!end_ && state_ != Header) fail("truncated archive"); if (!end_ && !hdr_.empty()) fail("truncated archive"); }

 private:
  enum State { Header, Data, Pad } state_ = Header;

  void header() {
    const char* h = hdr_.data();
    bool zero = true;
    for (size_t i = 0; i < 512; i++) if (h[i]) { zero = false; break; }
    if (zero) { end_ = true; return; }
    unsigned long long sum = 0, want = parse_octal_or_base256(h + 148, 8);
    for (size_t i = 0; i < 512; i++) sum += (i >= 148 && i < 156) ? ' ' : static_cast<unsigned char>(h[i]);
    if (sum != want) fail("bad tar header checksum");
    type_ = h[156] ? h[156] : '0';
    size_ = parse_octal_or_base256(h + 124, 12);
    mode_ = static_cast<mode_t>(parse_octal_or_base256(h + 100, 8)) & 07777;
    mtime_ = static_cast<time_t>(parse_octal_or_base256(h + 136, 12));
    std::string name = cstr(h, 100), link = cstr(h + 157, 100);
    if (memcmp(h + 257, "ustar", 5) == 0) { std::string prefix = cstr(h + 345, 155); if (!prefix.empty()) name = prefix + "/" + name; }
    if (!pax_path_.empty()) { name = pax_path_; pax_path_.clear(); }
    if (!pax_link_.empty()) { link = pax_link_; pax_link_.clear(); }
    if (!gnu_name_.empty()) { name = gnu_name_; gnu_name_.clear(); }
    if (!gnu_link_.empty()) { link = gnu_link_; gnu_link_.clear(); }
    name_ = name;
    link_ = link;
    meta_.clear();
    remain_ = size_;
    if (type_ == 'x' || type_ == 'g' || type_ == 'L' || type_ == 'K') {
      if (size_ > (1u << 20)) fail("oversized tar metadata record");
      if (size_ == 0) { finish_data(); return; }
      state_ = Data;
      return;
    }
    if (type_ == '0' || type_ == '7') {
      begin_file();
      if (size_ == 0) { finish_data(); return; }
      state_ = Data;
      return;
    }
    // directories, links and everything else carry no data
    remain_ = 0;
    entry_without_data();
    pad_ = (512 - (size_ % 512)) % 512;
    state_ = pad_ ? Pad : Header;
  }

  void data(const char* p, size_t n) {
    if (type_ == 'x' || type_ == 'g' || type_ == 'L' || type_ == 'K') { meta_.append(p, n); return; }
    if (fd_ >= 0) {
      while (n > 0) {
        ssize_t w = ::write(fd_, p, n);
        if (w < 0) { if (errno == EINTR) continue; fail("writing " + name_ + ": " + errno_text()); }
        p += w; n -= static_cast<size_t>(w);
      }
    }
  }

  void finish_data() {
    if (type_ == 'x') parse_pax();
    else if (type_ == 'L') gnu_name_ = cstr(meta_.data(), meta_.size());
    else if (type_ == 'K') gnu_link_ = cstr(meta_.data(), meta_.size());
    else if (type_ == '0' || type_ == '7') close_file();
    meta_.clear();
  }

  void parse_pax() {
    size_t i = 0;
    while (i < meta_.size()) {
      size_t sp = meta_.find(' ', i);
      if (sp == std::string::npos) break;
      size_t len = static_cast<size_t>(atoll(meta_.substr(i, sp - i).c_str()));
      if (len == 0 || i + len > meta_.size()) break;
      std::string rec = meta_.substr(sp + 1, i + len - sp - 1);
      if (!rec.empty() && rec.back() == '\n') rec.pop_back();
      size_t eq = rec.find('=');
      if (eq != std::string::npos) {
        std::string k = rec.substr(0, eq), v = rec.substr(eq + 1);
        if (k == "path") pax_path_ = v;
        else if (k == "linkpath") pax_link_ = v;
      }
      i += len;
    }
  }

  // The destination of the current member, checked.
  std::string target() {
    std::string n = name_;
    while (n.size() > 1 && n.back() == '/') n.pop_back();
    if (n.empty() || n[0] == '/') fail("unsafe path in archive: " + name_);
    size_t i = 0;
    while (i <= n.size()) {
      size_t j = n.find('/', i);
      if (j == std::string::npos) j = n.size();
      std::string c = n.substr(i, j - i);
      if (c == "..") fail("unsafe path in archive: " + name_);
      i = j + 1;
    }
    if (n == ".") return root_;
    return root_ + "/" + n;
  }

  void parents(const std::string& path) {
    size_t slash = path.rfind('/');
    if (slash == std::string::npos || slash < root_.size()) return;
    std::string dir = path.substr(0, slash);
    if (dir.size() <= root_.size() || checked_.count(dir)) return;
    parents(dir);
    struct stat st;
    if (lstat(dir.c_str(), &st) == 0) {
      if (!S_ISDIR(st.st_mode)) fail("unsafe path in archive: " + name_ + " passes through a non-directory");
    } else if (mkdir(dir.c_str(), 0777 & ~current_umask()) != 0 && errno != EEXIST) fail("mkdir " + dir + ": " + errno_text());
    checked_.insert(dir);
  }

  void clear_in_the_way(const std::string& path) {
    struct stat st;
    if (lstat(path.c_str(), &st) != 0) return;
    if (S_ISDIR(st.st_mode)) rm_rf(path);
    else unlink(path.c_str());   // never written through: a hard-linked file of a base tree must stay as it is
  }

  void stamp(const std::string& path, bool follow) {
    struct timespec ts[2] = {{mtime_, 0}, {mtime_, 0}};
    utimensat(AT_FDCWD, path.c_str(), ts, follow ? 0 : AT_SYMLINK_NOFOLLOW);
  }

  void begin_file() {
    std::string path = target();
    parents(path);
    clear_in_the_way(path);
    fd_ = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, mode_ & ~current_umask() & 07777);
    if (fd_ < 0) fail("creating " + path + ": " + errno_text());
    cur_ = path;
    files_.push_back(name_);
  }

  void close_file() {
    if (fd_ < 0) return;
    ::close(fd_);
    fd_ = -1;
    mode_t m = mode_ & ~current_umask() & 07777;
    chmod(cur_.c_str(), m);   // open() applied the umask already; this is for modes with setuid bits
    stamp(cur_, true);
  }

  void entry_without_data() {
    if (type_ == '5') {
      std::string path = target();
      if (path == root_) return;
      parents(path);
      struct stat st;
      if (lstat(path.c_str(), &st) != 0) {
        if (mkdir(path.c_str(), (mode_ & ~current_umask() & 0777) | 0700) != 0 && errno != EEXIST) fail("mkdir " + path + ": " + errno_text());
      } else if (!S_ISDIR(st.st_mode)) fail("unsafe path in archive: " + name_);
      checked_.insert(path);
    } else if (type_ == '2') {
      std::string path = target();
      parents(path);
      clear_in_the_way(path);
      if (symlink(link_.c_str(), path.c_str()) != 0) fail("symlink " + path + ": " + errno_text());
      stamp(path, false);
      files_.push_back(name_);
    } else if (type_ == '1') {
      std::string path = target(), from = link_;
      if (from.empty() || from[0] == '/' || from.find("..") != std::string::npos) fail("unsafe link in archive: " + link_);
      parents(path);
      clear_in_the_way(path);
      if (link((root_ + "/" + from).c_str(), path.c_str()) != 0) fail("link " + path + ": " + errno_text());
      files_.push_back(name_);
    }
    // anything else (devices, fifos) is not in a source tree: skipped
  }

  std::string root_, name_, link_, pax_path_, pax_link_, gnu_name_, gnu_link_, meta_, hdr_, cur_;
  std::vector<std::string> files_;
  std::set<std::string> checked_;
  char type_ = 0;
  unsigned long long size_ = 0, remain_ = 0, pad_ = 0;
  mode_t mode_ = 0;
  time_t mtime_ = 0;
  int fd_ = -1;
  bool end_ = false;
};

}  // namespace

namespace {
// Unpacks a gzipped tar that `more` supplies in pieces (it returns the bytes read into the buffer, 0 at the end): never more than a piece is held.
std::vector<std::string> extract_pieces(const std::string& root, const std::function<size_t(unsigned char*, size_t)>& more) {
  mkdir_p(root);
  Untar tar(root);
  z_stream z;
  memset(&z, 0, sizeof z);
  if (inflateInit2(&z, 15 + 16) != Z_OK) fail("inflateInit2 failed");   // gzip only
  struct Guard { z_stream* z; ~Guard() { inflateEnd(z); } } guard{&z};
  std::vector<unsigned char> in(65536), out(262144);   // not on the stack: a worker thread's stack is small
  int rc = Z_OK;
  bool eof = false;
  do {
    if (z.avail_in == 0 && !eof) {
      size_t n = more(in.data(), in.size());
      if (n == 0) eof = true;
      z.next_in = in.data();
      z.avail_in = static_cast<uInt>(n);
    }
    if (z.avail_in == 0 && eof) fail("gunzip: truncated stream");
    z.next_out = out.data();
    z.avail_out = static_cast<uInt>(out.size());
    rc = inflate(&z, Z_NO_FLUSH);
    if (rc != Z_OK && rc != Z_STREAM_END) fail(std::string("gunzip: ") + (z.msg ? z.msg : "data error"));
    tar.feed(reinterpret_cast<char*>(out.data()), out.size() - z.avail_out);
  } while (rc != Z_STREAM_END);
  tar.finish();
  return tar.files();
}
}  // namespace

std::vector<std::string> extract_tgz(const std::string& gz, const std::string& root) {
  size_t off = 0;
  return extract_pieces(root, [&](unsigned char* buf, size_t n) {
    size_t take = std::min(n, gz.size() - off);
    memcpy(buf, gz.data() + off, take);
    off += take;
    return take;
  });
}

std::vector<std::string> extract_tgz_file(const std::string& path, const std::string& root) {
  int fd = open(path.c_str(), O_RDONLY);
  if (fd < 0) fail("cannot read " + path + ": " + errno_text());
  struct Closer { int fd; ~Closer() { ::close(fd); } } closer{fd};
  return extract_pieces(root, [&](unsigned char* buf, size_t n) -> size_t {
    for (;;) {
      ssize_t r = ::read(fd, buf, n);
      if (r >= 0) return static_cast<size_t>(r);
      if (errno != EINTR) fail("reading " + path + ": " + errno_text());
    }
  });
}

// ---- fetch -------------------------------------------------------------------------------------------------------------------------------
namespace {

std::string without_query(const std::string& u) { return u.substr(0, u.find('?')); }

// Streams the body of a URL into `file` (http(s) through the client, file:// from disk), hashing it on the way; the body is never held whole. Returns the bytes
// written, and the digest in *sha. The file is left behind when it throws (the caller removes it).
long long download_to(const std::string& url, int timeout, const std::string& file, std::string* sha) {
  int fd = open(file.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd < 0) fail("cannot write " + file + ": " + errno_text());
  Sha256 h;
  long long total = 0;
  struct Closer { int fd; ~Closer() { if (fd >= 0) ::close(fd); } } closer{fd};
  auto put = [&](const char* p, size_t n) {
    h.update(p, n);
    total += static_cast<long long>(n);
    while (n > 0) {
      ssize_t w = ::write(fd, p, n);
      if (w < 0) { if (errno == EINTR) continue; return false; }
      p += w; n -= static_cast<size_t>(w);
    }
    return true;
  };
  if (url.rfind("file://", 0) == 0) {
    int in = open(url.substr(7).c_str(), O_RDONLY);
    if (in < 0) fail("cannot read " + url);
    std::vector<char> buf(65536);
    for (;;) {
      ssize_t n = ::read(in, buf.data(), buf.size());
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) { ::close(in); if (n < 0) fail("cannot read " + url); break; }
      if (!put(buf.data(), static_cast<size_t>(n))) { ::close(in); fail("cannot write " + file + ": " + errno_text()); }
    }
  } else {
    size_t scheme = url.find("://");
    if (scheme == std::string::npos) fail("not a URL");
    size_t slash = url.find('/', scheme + 3);
    std::string endpoint = url.substr(0, slash), path = slash == std::string::npos ? "/" : url.substr(slash);
    Response r;
    std::string err;
    BodySink sink = put;
    if (!http_request(endpoint, "GET", path, {}, "", &r, &err, timeout, &sink)) fail(err);
    if (r.status != 200) fail("HTTP " + std::to_string(r.status));
  }
  if (::close(fd) != 0) { closer.fd = -1; fail("cannot write " + file + ": " + errno_text()); }
  closer.fd = -1;
  *sha = h.finish_hex();
  return total;
}

std::atomic<unsigned long> g_part{0};

// Takes the shard from the first source that has the right bytes. Returns the URL (without the query) it came from.
std::atomic<long long> g_taken_bytes{0};   // bytes this process has downloaded for shards (the fetch reports its own difference)

std::string take(const std::vector<std::string>& urls, const std::string& dest_file, const std::string& sha, const FetchOptions& opt) {
  std::string last = "no source";
  for (size_t i = 0; i < urls.size(); i++) {
    std::string tmp = dest_file + ".part" + std::to_string(getpid()) + "." + std::to_string(g_part.fetch_add(1));
    try {
      std::string got;
      long long n = 0;
      try { n = download_to(urls[i], i + 1 < urls.size() ? opt.peer_timeout : opt.store_timeout, tmp, &got); }
      catch (...) { unlink(tmp.c_str()); throw; }
      g_taken_bytes += n;   // wrong bytes cost the network too
      if (got != sha) { unlink(tmp.c_str()); last = "digest mismatch from " + without_query(urls[i]); continue; }
      if (rename(tmp.c_str(), dest_file.c_str()) != 0) { unlink(tmp.c_str()); fail("cannot rename " + tmp); }
      return without_query(urls[i]);
    } catch (const std::exception& e) {   // try the next source
      last = without_query(urls[i]) + ": " + e.what();
    }
  }
  fail("cannot fetch shard " + sha.substr(0, 12) + ": " + last);
}

// {sha: [farmd endpoint]} from the node's own holder table and then the first farmd in `mesh` that answers.
std::map<std::string, std::vector<std::string>> mesh_holders(const FetchOptions& opt, const std::set<std::string>& shas) {
  std::map<std::string, std::vector<std::string>> out;
  if (shas.empty()) return out;
  if (opt.holders) {
    try { out = opt.holders(shas); } catch (const std::exception&) {}
  }
  std::set<std::string> want;
  for (const auto& s : shas) if (!out.count(s)) want.insert(s);
  if (want.empty()) return out;
  Json body = Json::object();
  Json list = Json::array();
  for (const auto& s : want) list.push(Json(s));
  body["sha"] = list;
  for (const auto& ep : opt.mesh) {
    std::string base = ep;
    while (!base.empty() && base.back() == '/') base.pop_back();
    Response r;
    std::string err;
    if (!http_request(base, "POST", "/v1/mesh/src", {{"Content-Type", "application/json"}}, body.dump(), &r, &err, 10) || r.status != 200) continue;
    Json j;
    if (!Json::parse(r.body, &j, &err)) continue;
    for (const auto& kv : j.get("holders").obj()) {
      auto& v = out[kv.first];
      for (const auto& h : kv.second.arr()) if (std::find(v.begin(), v.end(), h.str()) == v.end()) v.push_back(h.str());
    }
    break;
  }
  return out;
}

std::string loose_names_file(const std::string& part, const std::string& shard) {
  std::string t = shard;
  std::replace(t.begin(), t.end(), '/', '_');
  return part + "/.loose-" + t + ".txt";
}

// A shard whose directory holds the directories of other shards owns its files one by one: where they are is kept in dest/.nested/<shard>, so it can be
// replaced without touching the others.
std::string nested_names_file(const std::string& tree, const std::string& shard) {
  std::string t;
  for (char c : shard) { if (c == '/') t += "%2F"; else if (c == '%') t += "%25"; else t += c; }
  return tree + "/.nested/" + t + ".txt";
}

bool has_descendant(const std::set<std::string>& paths, const std::string& p) {
  auto it = paths.lower_bound(p + "/");
  return it != paths.end() && it->compare(0, p.size() + 1, p + "/") == 0;
}

bool write_names(const std::string& file, const std::vector<std::string>& names) {
  std::string list;
  for (const auto& nm : names) list += (list.empty() ? "" : "\n") + nm;
  mkdir_p(file.substr(0, file.rfind('/')));
  return write_fresh(file, list);
}

// Removes the files a names list records (and the list); false when there is no list.
bool unlink_listed(const std::string& tree, const std::string& list_file) {
  std::string names;
  if (!read_whole(list_file, &names)) return false;
  std::istringstream is(names);
  std::string nm;
  while (std::getline(is, nm)) if (!nm.empty()) unlink((tree + "/" + nm).c_str());
  unlink(list_file.c_str());
  return true;
}

// Moves the files an extraction left in `stage` into `dest`, each by one rename, the BUILD files last: a directory is not a package for Bazel before its
// BUILD file is there, so a build that starts meanwhile does not see half of one.
void install_staged(const std::string& stage, const std::string& dest, const std::vector<std::string>& names) {
  auto is_build = [](const std::string& n) { size_t s = n.rfind('/'); std::string b = s == std::string::npos ? n : n.substr(s + 1); return b == "BUILD" || b == "BUILD.bazel"; };
  for (int pass = 0; pass < 2; pass++)
    for (const auto& nm : names) {
      if (is_build(nm) != (pass == 1)) continue;
      std::string to = dest + "/" + nm;
      size_t slash = nm.rfind('/');
      if (slash != std::string::npos && !mkdir_p(dest + "/" + nm.substr(0, slash))) fail("cannot create the parent of " + nm);
      struct stat st;
      if (lstat(to.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) rm_rf(to);
      if (rename((stage + "/" + nm).c_str(), to.c_str()) != 0) fail("cannot move " + nm + " into the tree: " + errno_text());
    }
}

}  // namespace

namespace {

struct Counts { std::atomic<long long> cached{0}, fetched{0}, peer{0}, store{0}; long long from_mesh = 0; };

// Puts the shards of `todo` (indices into `shards`) in the cache: its own copy first, then the mesh holders, the listed peers, the store.
void acquire(const std::vector<Json>& shards, const std::vector<size_t>& todo, const FetchOptions& opt, Counts* n) {
  auto say = [&](const std::string& m) { if (opt.log) opt.log(m); };
  std::vector<std::vector<std::string>> urls(shards.size());
  for (size_t i : todo) for (const auto& u : shards[i].get("urls").arr()) urls[i].push_back(u.str());
  if (opt.holders || !opt.mesh.empty()) {   // announced holders go first, ahead of the static peers and the store; shuffled so that holders share the load
    std::set<std::string> lacking;
    for (size_t i : todo) {
      struct stat st;
      std::string sha = shards[i].get("sha256").str();
      if (stat((opt.cache + "/" + sha).c_str(), &st) != 0) lacking.insert(sha);
    }
    say(std::to_string(lacking.size()) + " shards are not in the cache; asking the mesh who holds them");
    auto holders = mesh_holders(opt, lacking);
    say(std::to_string(holders.size()) + " of them are announced by mesh members");
    std::mt19937 rng{std::random_device{}()};
    for (size_t i : todo) {
      std::string sha = shards[i].get("sha256").str();
      auto it = holders.find(sha);
      if (it == holders.end()) continue;
      std::vector<std::string> hs = it->second;
      std::shuffle(hs.begin(), hs.end(), rng);
      std::vector<std::string> v;
      for (const auto& h : hs) {
        std::string b = h;
        while (!b.empty() && b.back() == '/') b.pop_back();
        v.push_back(b + "/v1/src/" + sha);
      }
      v.insert(v.end(), urls[i].begin(), urls[i].end());
      urls[i] = std::move(v);
      n->from_mesh++;
    }
  }
  parallel_for(todo.size(), opt.jobs, [&](size_t k) {
    size_t i = todo[k];
    std::string sha = shards[i].get("sha256").str(), f = opt.cache + "/" + sha;
    bool ok = false;
    std::string have_sha = sha256_file_hex(f, &ok);
    if (ok && have_sha == sha) { n->cached++; return; }
    std::string src = take(urls[i], f, sha, opt);
    long long nf = ++n->fetched;
    if (nf % 100 == 0) say(std::to_string(nf) + " shards fetched");
    if (!urls[i].empty() && src == without_query(urls[i].back())) n->store++; else n->peer++;
  }, opt.cancelled);
}

// {path: sha} from a tree's .shards.json.
bool read_shards_json(const std::string& tree, std::map<std::string, std::string>* out) {
  std::string text, perr;
  Json hj;
  if (!read_whole(tree + "/.shards.json", &text) || !Json::parse(text, &hj, &perr) || !hj.is_object()) return false;
  for (const auto& kv : hj.obj()) (*out)[kv.first] = kv.second.str();
  return true;
}

std::string shards_json(const std::vector<std::string>& order, const std::map<std::string, std::string>& m) {
  std::string sj = "{";
  bool first = true;
  for (const auto& p : order) {
    auto it = m.find(p);
    if (it == m.end()) continue;
    sj += (first ? "" : ", ") + Json(p).dump() + ": " + Json(it->second).dump();
    first = false;
  }
  return sj + "}";
}

// Holds an exclusive flock on `path` for its lifetime: callers extending the same tree take turns, in this process and across processes.
class DirLock {
 public:
  explicit DirLock(const std::string& path) { fd_ = open(path.c_str(), O_RDWR | O_CREAT, 0644); if (fd_ >= 0) flock(fd_, LOCK_EX); }
  ~DirLock() { if (fd_ >= 0) { flock(fd_, LOCK_UN); ::close(fd_); } }
  bool ok() const { return fd_ >= 0; }
 private:
  int fd_ = -1;
};

// Adds the missing shards of opt.only to the tree at opt.dest, in place.
Json extend_tree(const Json& manifest, const FetchOptions& opt) {
  auto say = [&](const std::string& m) { if (opt.log) opt.log(m); };
  DirLock lock(opt.dest + ".lock");
  if (!lock.ok()) fail("cannot lock " + opt.dest + ".lock: " + errno_text());
  std::map<std::string, std::string> have;
  if (!read_shards_json(opt.dest, &have)) fail("cannot extend " + opt.dest + ": it has no .shards.json (it is not a tree assembled by this code)");
  std::vector<Json> shards(manifest.get("shards").arr().begin(), manifest.get("shards").arr().end());
  std::set<std::string> known;   // every shard path the tree or the request names: a shard whose directory holds another is a nested one
  for (const auto& kv : have) known.insert(kv.first);
  for (const auto& e : shards) known.insert(e.get("path").str());
  std::vector<std::string> order;
  std::vector<size_t> todo;
  for (size_t i = 0; i < shards.size(); i++) {
    std::string path = shards[i].get("path").str();
    order.push_back(path);
    if (!opt.only.empty() && !opt.only.count(path)) continue;
    auto it = have.find(path);
    if (it == have.end() || it->second != shards[i].get("sha256").str()) todo.push_back(i);
  }
  say(std::to_string(todo.size()) + " of " + std::to_string(opt.only.empty() ? shards.size() : opt.only.size()) + " wanted shards are not in " + opt.dest);
  Counts n;
  long long bytes0 = g_taken_bytes.load();
  acquire(shards, todo, opt, &n);
  std::string stage = opt.dest + ".stage" + std::to_string(getpid());
  long long added = 0;
  for (size_t i : todo) {   // one at a time: each becomes visible whole, by one rename, so a build that starts now never sees half a package
    if (opt.cancelled && opt.cancelled()) fail("cancelled");
    std::string path = shards[i].get("path").str(), sha = shards[i].get("sha256").str();
    const std::string file = opt.cache + "/" + sha;
    struct stat fst;
    if (stat(file.c_str(), &fst) != 0) fail("shard " + path + " is not in the cache");
    bool listed = !loose_shard(path) && (shards[i].get("nested").as_bool(false) || has_descendant(known, path));
    if (loose_shard(path)) {
      std::vector<std::string> names;
      try { names = extract_tgz_file(file, opt.dest); } catch (const std::exception& e) { fail("extracting " + path + ": " + e.what()); }
      write_names(loose_names_file(opt.dest, path), names);
    } else if (listed) {   // its directory holds other shards: replace its own files only
      if (have.count(path) && !unlink_listed(opt.dest, nested_names_file(opt.dest, path))) {   // a tree that has it whole (an older plan): it goes, and what was in it
        rm_rf(opt.dest + "/" + path);
        for (auto it = have.lower_bound(path + "/"); it != have.end() && it->first.compare(0, path.size() + 1, path + "/") == 0;) it = have.erase(it);
      }
      rm_rf(stage);
      std::vector<std::string> names;
      try { names = extract_tgz_file(file, stage); install_staged(stage, opt.dest, names); } catch (const std::exception& e) { rm_rf(stage); fail("extracting " + path + ": " + e.what()); }
      rm_rf(stage);
      write_names(nested_names_file(opt.dest, path), names);
    } else {
      rm_rf(stage);
      try { extract_tgz_file(file, stage); } catch (const std::exception& e) { rm_rf(stage); fail("extracting " + path + ": " + e.what()); }
      size_t slash = path.rfind('/');
      if (slash != std::string::npos && !mkdir_p(opt.dest + "/" + path.substr(0, slash))) { rm_rf(stage); fail("cannot create the parent of " + path); }
      rm_rf(opt.dest + "/" + path);
      if (rename((stage + "/" + path).c_str(), (opt.dest + "/" + path).c_str()) != 0) { std::string e = errno_text(); rm_rf(stage); fail("cannot move " + path + " into the tree: " + e); }
      rm_rf(stage);
    }
    have[path] = sha;
    added++;
    std::string tmp = opt.dest + "/.shards.json.new";   // after every shard: a crash keeps what is whole
    std::vector<std::string> held;   // every shard the tree has, not only those this request names
    for (const auto& kv : have) held.push_back(kv.first);
    if (!write_whole(tmp, shards_json(held, have)) || rename(tmp.c_str(), (opt.dest + "/.shards.json").c_str()) != 0) fail("cannot write " + opt.dest + "/.shards.json");
  }
  // a request that carries only the entries it needs says how many shards the commit has ("total"); the tree is whole when it holds that many
  size_t total = manifest.has("total") ? static_cast<size_t>(manifest.get("total").as_int()) : shards.size();
  bool complete = have.size() >= total;
  if (complete) { write_whole(opt.dest + "/.synced", ""); unlink((opt.dest + "/.synced-partial").c_str()); }
  Json st = Json::object();
  st["cached"] = n.cached.load(); st["fetched"] = n.fetched.load(); st["peer"] = n.peer.load(); st["store"] = n.store.load(); st["reused"] = static_cast<long long>(shards.size() - todo.size());
  st["added"] = added; st["fetched_bytes"] = g_taken_bytes.load() - bytes0; st["partial"] = !complete; st["present"] = static_cast<long long>(have.size()); st["total"] = static_cast<long long>(total);
  say("extended " + opt.dest + ": " + std::to_string(added) + " shards added, " + std::to_string(have.size()) + " of " + std::to_string(total) + " present");
  return st;
}

}  // namespace

Json fetch(const Json& manifest, const FetchOptions& opt) {
  auto say = [&](const std::string& m) { if (opt.log) opt.log(m); };
  if (opt.dest.empty() || opt.cache.empty()) fail("fetch needs a destination and a cache");
  if (!mkdir_p(opt.cache)) fail("cannot create " + opt.cache);
  check_manifest(manifest);
  if (opt.extend) return extend_tree(manifest, opt);
  std::vector<Json> shards(manifest.get("shards").arr().begin(), manifest.get("shards").arr().end());
  std::atomic<long long> reused{0};
  Counts n;
  long long bytes0 = g_taken_bytes.load();

  // only what a base tree cannot supply needs to be in the cache at all
  std::map<std::string, std::string> have;
  bool have_base = false;
  if (!opt.base.empty()) have_base = read_shards_json(opt.base, &have);
  std::vector<size_t> todo;   // wanted (all, or the `only` set) and not supplied by the base tree
  for (size_t i = 0; i < shards.size(); i++) {
    if (!opt.only.empty() && !opt.only.count(shards[i].get("path").str())) continue;
    auto it = have.find(shards[i].get("path").str());
    if (it == have.end() || it->second != shards[i].get("sha256").str()) todo.push_back(i);
  }
  say(std::to_string(todo.size()) + " of " + std::to_string(shards.size()) + " shards are not in the base tree" + (opt.only.empty() ? "" : " (on demand: " + std::to_string(opt.only.size()) + " wanted)"));
  acquire(shards, todo, opt, &n);

  say("all wanted shards are in the cache; assembling " + opt.dest);
  std::string part = opt.dest + ".partial";
  rm_rf(part);
  if (have_base) {
    if (!link_tree(opt.base, part)) { rm_rf(part); have_base = false; have.clear(); }   // hard links: nothing is copied
  }
  if (!mkdir_p(part)) fail("cannot create " + part);
  if (have_base) { unlink((part + "/.synced").c_str()); unlink((part + "/.synced-partial").c_str()); }
  std::map<std::string, std::string> wanted, present;
  std::vector<std::string> order;
  for (const auto& e : shards) { wanted[e.get("path").str()] = e.get("sha256").str(); order.push_back(e.get("path").str()); }
  std::set<std::string> wanted_paths, have_paths;   // a shard whose directory holds another shard's is a nested one, in the new plan or in the base's
  for (const auto& kv : wanted) wanted_paths.insert(kv.first);
  for (const auto& kv : have) have_paths.insert(kv.first);
  std::map<std::string, bool> nested_flag;
  for (const auto& e : shards) nested_flag[e.get("path").str()] = e.get("nested").as_bool(false);
  auto is_listed = [&](const std::string& p) { return !loose_shard(p) && (nested_flag[p] || has_descendant(wanted_paths, p)); };
  for (const auto& kv : have) {   // shards the new commit no longer has, and shards that changed
    auto w = wanted.find(kv.first);
    if (w == wanted.end() || w->second != kv.second) {
      if (loose_shard(kv.first)) continue;
      std::string lf = nested_names_file(part, kv.first), probe;
      if (has_descendant(have_paths, kv.first) || read_whole(lf, &probe)) unlink_listed(part, lf);   // a nested shard: its own files only, the others stay
      else rm_rf(part + "/" + kv.first);
    }
    else present[kv.first] = kv.second;
  }
  // loose-file shards are replaced file by file: remove the old ones the base carried, by their recorded names
  for (const char* loose : {".", "pkgs/."}) {
    auto h = have.find(loose);
    if (h == have.end()) continue;
    auto w = wanted.find(loose);
    if (w != wanted.end() && w->second == h->second) continue;
    std::string names, nf = loose_names_file(part, loose);
    if (read_whole(nf, &names)) {
      std::istringstream is(names);
      std::string nm;
      while (std::getline(is, nm)) if (!nm.empty()) unlink((part + "/" + nm).c_str());
    }
  }
  std::mutex pmu;
  parallel_for(shards.size(), opt.jobs, [&](size_t i) {
    std::string path = shards[i].get("path").str(), sha = shards[i].get("sha256").str();
    if (!opt.only.empty() && !opt.only.count(path)) return;
    auto h = have.find(path);
    if (h != have.end() && h->second == sha) { reused++; return; }
    const std::string file = opt.cache + "/" + sha;
    struct stat fst;
    if (stat(file.c_str(), &fst) != 0) fail("shard " + path + " is not in the cache");
    std::vector<std::string> names;
    try { names = extract_tgz_file(file, part); } catch (const std::exception& e) { fail("extracting " + path + ": " + e.what()); }
    if (loose_shard(path)) write_names(loose_names_file(part, path), names);   // remember which files the loose shard owns
    else if (is_listed(path)) write_names(nested_names_file(part, path), names);   // and the nested one
    std::lock_guard<std::mutex> l(pmu);
    present[path] = sha;
  }, opt.cancelled);
  bool complete = present.size() == wanted.size();
  if (!write_fresh(part + "/.shards.json", shards_json(order, present))) fail("cannot write " + part + "/.shards.json");
  rm_rf(opt.dest);
  if (rename(part.c_str(), opt.dest.c_str()) != 0) fail("cannot move " + part + " to " + opt.dest + ": " + errno_text());
  if (!write_whole(opt.dest + (complete ? "/.synced" : "/.synced-partial"), "")) fail("cannot write the marker of " + opt.dest);
  Json st = Json::object();
  st["cached"] = n.cached.load(); st["fetched"] = n.fetched.load(); st["peer"] = n.peer.load(); st["store"] = n.store.load(); st["reused"] = reused.load();
  st["fetched_bytes"] = g_taken_bytes.load() - bytes0;
  if (opt.holders || !opt.mesh.empty()) st["mesh"] = n.from_mesh;
  if (!opt.only.empty()) { st["partial"] = !complete; st["present"] = static_cast<long long>(present.size()); st["total"] = static_cast<long long>(wanted.size()); }
  say("shards: " + std::to_string(n.cached.load()) + " cached, " + std::to_string(n.fetched.load()) + " fetched (" + std::to_string(n.peer.load()) + " from peers, " +
      std::to_string(n.store.load()) + " from the store), " + std::to_string(reused.load()) + " reused from the base tree" + (complete ? "" : "; partial tree: " + std::to_string(present.size()) + " of " + std::to_string(wanted.size()) + " shards"));
  return st;
}

// ---- gc ----------------------------------------------------------------------------------------------------------------------------------
std::set<std::string> busy_trees(const std::string& farm_dir, const Json& tasks) {
  std::set<std::string> names;
  std::string base = farm_dir;
  while (base.size() > 1 && base.back() == '/') base.pop_back();
  base += "/";
  for (const auto& t : tasks.get("tasks").arr()) {
    std::string state = t.get("state").str();
    if (!state.empty() && state != "running" && state != "queued") continue;
    for (const auto& a : t.get("args").arr()) {
      const std::string& s = a.str();
      // the workspace is an argument, or a path inside a script argument ("cd TREE && bazel ..."): the name ends at the first separator
      size_t pos = 0;
      while ((pos = s.find(base, pos)) != std::string::npos) {
        size_t b = pos + base.size(), e = s.find_first_of("/ \t\r\n\"'`;&|$()<>\\", b);
        std::string name = s.substr(b, e == std::string::npos ? std::string::npos : e - b);
        if (!name.empty() && name != "." && name != "..") names.insert(name);
        pos = b;
      }
    }
  }
  return names;
}

bool mentions_tree(const std::string& text, const std::string& name) {
  if (name.empty()) return false;
  std::string needle = "/" + name;
  size_t pos = 0;
  while ((pos = text.find(needle, pos)) != std::string::npos) {
    size_t end = pos + needle.size();
    if (end >= text.size()) return true;
    char c = text[end];
    if (!(isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-')) return true;
    pos = end;
  }
  return false;
}

Json gc(const GcOptions& opt) {
  auto say = [&](const std::string& m) { if (opt.log) opt.log(m); };
  struct Tree { double mtime; std::string name; };
  std::vector<Tree> trees;
  if (DIR* d = opendir(opt.farm_dir.c_str())) {
    std::vector<std::string> names;
    while (struct dirent* e = readdir(d)) { std::string n = e->d_name; if (n != "." && n != "..") names.push_back(n); }
    closedir(d);
    for (const auto& n : names) {
      for (const char* marker : {".shards.json", ".synced"}) {   // trees from an older sync (an archive or a diff) count too: they take the same disk
        struct stat st;
        if (stat((opt.farm_dir + "/" + n + "/" + marker).c_str(), &st) == 0) { trees.push_back({static_cast<double>(st.st_mtime), n}); break; }
      }
    }
  }
  std::sort(trees.begin(), trees.end(), [](const Tree& a, const Tree& b) { return a.mtime != b.mtime ? a.mtime > b.mtime : a.name > b.name; });
  long long removed_trees = 0;
  std::set<std::string> keep_names;
  for (size_t i = 0; i < trees.size(); i++) {
    const std::string& n = trees[i].name;
    if (i < static_cast<size_t>(std::max(0, opt.keep))) { keep_names.insert(n); continue; }
    if (opt.cancelled && opt.cancelled()) break;
    bool busy = opt.busy.count(n) != 0;
    for (size_t k = 0; !busy && k < opt.task_args.size(); k++) busy = mentions_tree(opt.task_args[k], n);
    if (busy) {   // a running or queued task builds in it: removing it would pull the workspace out from under Bazel
      say("kept tree " + n + ": in use by a task");
      keep_names.insert(n);
      continue;
    }
    if (static_cast<double>(time(nullptr)) - trees[i].mtime < static_cast<double>(opt.min_age)) {   // just assembled, or a task about to start in it
      say("kept tree " + n + ": newer than " + std::to_string(opt.min_age) + " s");
      keep_names.insert(n);
      continue;
    }
    rm_rf(opt.farm_dir + "/" + n);
    removed_trees++;
    say("removed tree " + n);
  }
  std::set<std::string> used;
  for (const auto& n : keep_names) {
    std::string text;
    Json j;
    std::string perr;
    if (read_whole(opt.farm_dir + "/" + n + "/.shards.json", &text) && Json::parse(text, &j, &perr))
      for (const auto& kv : j.obj()) used.insert(kv.second.str());
  }
  long long removed_shards = 0;
  if (DIR* d = opendir(opt.cache.c_str())) {
    std::vector<std::string> names;
    while (struct dirent* e = readdir(d)) { std::string n = e->d_name; if (n != "." && n != "..") names.push_back(n); }
    closedir(d);
    double now = static_cast<double>(time(nullptr));
    for (const auto& f : names) {
      bool shard = is_sha256_name(f), partial = f.size() > 65 && is_sha256_name(f.substr(0, 64)) && f.compare(64, 5, ".part") == 0;
      if (!(shard && !used.count(f)) && !partial) continue;   // only shards and the leftovers of an interrupted download are ours to remove
      struct stat st;
      if (stat((opt.cache + "/" + f).c_str(), &st) != 0) continue;
      if (now - static_cast<double>(st.st_mtime) <= static_cast<double>(opt.min_age)) continue;
      if (unlink((opt.cache + "/" + f).c_str()) == 0) removed_shards++;
    }
  }
  say("gc: " + std::to_string(removed_trees) + " trees removed, " + std::to_string(removed_shards) + " unused shards removed");
  Json r = Json::object();
  r["trees_removed"] = removed_trees;
  r["shards_removed"] = removed_shards;
  return r;
}

}  // namespace srcsync
}  // namespace farmd
