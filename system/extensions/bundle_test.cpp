// SPDX-License-Identifier: BSD-2-Clause
// Ports of tests/extension-bundles.py: packing, index and signatures, safe extraction, downloads.
#include <archive.h>
#include <archive_entry.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <thread>

#include "bundle.hpp"
#include "plugin.hpp"
#include "system/farmd-cpp/sha256.hpp"

using namespace daeext;
using farmd::Json;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)
#define RUN(name) do { std::cout << "run " #name "\n"; name(); } while (0)
template <class F> static std::string refused(F f) { try { f(); } catch (const BundleError& e) { return e.what(); } return ""; }
template <class F> static bool throws(F f) { try { f(); } catch (const BundleError&) { return true; } return false; }
static bool has(const std::string& s, const std::string& n) { return s.find(n) != std::string::npos; }

static const std::string FEED = "extensions-16-amd64-1.4.1";

static std::string tmpdir() {
  std::string t = std::string(std::getenv("TEST_TMPDIR") ? std::getenv("TEST_TMPDIR") : "/tmp") + "/bndXXXXXX";
  std::vector<char> b(t.begin(), t.end()); b.push_back(0);
  return mkdtemp(b.data());
}
static void sh(const std::string& cmd) { if (std::system((cmd + " >/dev/null 2>&1").c_str()) != 0) { ++failures; std::cerr << "FAIL command: " << cmd << "\n"; } }

struct Keys {
  std::string priv, pub;
  Keys(const std::string& dir, const std::string& name) : priv(dir + "/" + name + ".key"), pub(dir + "/" + name + ".pub") {
    sh("openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out " + priv);
    sh("openssl pkey -in " + priv + " -pubout -out " + pub);
  }
};

static std::string make_extension(const std::string& root, const std::string& id, const std::string& type = "tool", const std::string& version = "1.0.0",
                                  std::vector<std::string> caps = {"draw", "input"}) {
  std::string dir = root + "/" + id;
  mkdir(root.c_str(), 0755); mkdir(dir.c_str(), 0755);
  std::string body = "function create(api) end\n";
  for (int i = 0; i < 200; ++i) body += "-- padding padding padding\n";
  spit_file(dir + "/game.lua", body);
  Json m = Json::object(), c = Json::array(), ms = Json::array();
  for (auto& x : caps) c.push(x);
  ms.push(40); ms.push(12);
  m["schema"] = davisual::plugin::SCHEMA; m["id"] = id; m["name"] = id; m["version"] = version; m["type"] = type; m["api"] = "2.0";
  m["entry"] = "game.lua"; m["entry_sha256"] = std::string(64, '0'); m["capabilities"] = c; m["min_size"] = ms; m["description"] = "The " + id + " extension."; m["limits"] = Json::object();
  spit_file(dir + "/manifest.json", m.dump());
  std::string err;
  davisual::plugin::seal_manifest(dir, &err);
  return dir;
}

struct Staged {
  std::string root, feed;
  Keys keys;
  std::vector<Json> entries;
  explicit Staged(const std::string& r) : root(r), feed(r + "/feed"), keys(r, "dev") {
    std::vector<std::string> sources = {make_extension(root + "/src", "alpha", "game"), make_extension(root + "/src", "beta", "tool")};
    for (auto& s : sources) entries.push_back(build_bundle(s, feed));
    spit_file(feed + "/" + INDEX_NAME, compress(build_index(entries, FEED, "amd64", "2026-10-30T00:00:00Z")));
    sign(keys.priv);
  }
  void sign(const std::string& key) {
    sign_file(feed + "/" + INDEX_NAME, key);
    for (auto& e : entries) sign_file(feed + "/" + e.get("bundle").get("file").as_string(), key);
  }
};

struct TarItem { std::string name; int type; std::string data, link; };
static std::string make_tar(const std::vector<TarItem>& items) {
  struct archive* a = archive_write_new();
  archive_write_set_format_pax_restricted(a);
  std::string out;
  archive_write_open(a, &out, nullptr, [](struct archive*, void* ud, const void* b, size_t n) -> la_ssize_t { static_cast<std::string*>(ud)->append(static_cast<const char*>(b), n); return static_cast<la_ssize_t>(n); }, nullptr);
  for (auto& it : items) {
    struct archive_entry* e = archive_entry_new();
    archive_entry_set_pathname(e, it.name.c_str());
    archive_entry_set_filetype(e, static_cast<unsigned>(it.type));
    archive_entry_set_perm(e, 0644);
    if (it.type == AE_IFLNK) archive_entry_set_symlink(e, it.link.c_str());
    else if (!it.link.empty()) archive_entry_set_hardlink(e, it.link.c_str());
    if (it.type == AE_IFREG) archive_entry_set_size(e, static_cast<la_int64_t>(it.data.size()));
    archive_write_header(a, e);
    if (it.type == AE_IFREG && !it.data.empty()) archive_write_data(a, it.data.data(), it.data.size());
    archive_entry_free(e);
  }
  archive_write_close(a); archive_write_free(a);
  return out;
}

static std::string list_dir(const std::string& d) {
  std::string out;
  std::string cmd = "ls -A " + d;
  FILE* p = popen(cmd.c_str(), "r");
  char buf[256];
  while (p && fgets(buf, sizeof buf, p)) out += buf;
  if (p) pclose(p);
  return out;
}

static void packing() {
  std::string root = tmpdir();
  std::string src = make_extension(root, "demo");
  std::string a = pack(src), b = pack(src);
  CHECK(a == b);
  Json entry = build_bundle(src, root + "/out");
  CHECK(entry.get("bundle").get("file").as_string() == "ext-demo-1.0.0.tar.xz");
  CHECK(entry.get("bundle").get("bytes").as_int() < entry.get("bundle").get("raw_bytes").as_int());
  CHECK(entry.get("category").as_string() == "Games" || entry.get("category").as_string() == "Tools");
  // only plain visible files
  spit_file(src + "/.hidden", "x");
  CHECK(throws([&] { pack(src); }));
  unlink((src + "/.hidden").c_str());
  symlink("/etc/passwd", (src + "/link").c_str());
  CHECK(throws([&] { pack(src); }));
  unlink((src + "/link").c_str());
  // bad or unsealed manifests
  { std::string d = make_extension(root, "bad"); Json m; std::string e; Json::parse(slurp(d + "/manifest.json"), &m, &e); m["entry_sha256"] = "zz"; spit_file(d + "/manifest.json", m.dump());
    CHECK(has(refused([&] { build_bundle(d, root + "/out"); }), "entry_sha256")); }
  { std::string d = make_extension(root, "old"); Json m; std::string e; Json::parse(slurp(d + "/manifest.json"), &m, &e); m["api"] = "1.3"; spit_file(d + "/manifest.json", m.dump());
    CHECK(has(refused([&] { build_bundle(d, root + "/out"); }), "unsupported SDK api")); }
  // every extension type is allowed and categorised; window is a capability
  for (auto& t : std::vector<std::pair<std::string, std::string>>{{"game", "Games"}, {"tool", "Tools"}, {"animation", "Visuals"}, {"visualizer", "Visuals"}}) {
    std::string d = make_extension(root + "/t", "x" + t.first, t.first);
    CHECK(build_bundle(d, root + "/out").get("category").as_string() == t.second);
  }
  CHECK(build_bundle(make_extension(root + "/w", "wind", "game", "1.0.0", {"draw", "window"}), root + "/out").get("capabilities").arr().size() == 2);
}

static void signatures() {
  std::string root = tmpdir();
  Staged s(root);
  std::vector<FeedRow> rows;
  Json index = verify_feed(s.feed, s.keys.pub, FEED, &rows);
  CHECK(index.get("extensions").arr().size() == 2 && rows.size() == 3);
  Keys other(root, "other");
  CHECK(has(refused([&] { verify_feed(s.feed, other.pub, FEED); }), "signature"));
  // missing signature
  std::string idx = s.feed + "/" + INDEX_NAME;
  std::string sig = slurp(idx + ".sig");
  unlink((idx + ".sig").c_str());
  CHECK(has(refused([&] { verify_feed(s.feed, s.keys.pub, FEED); }), "signature"));
  spit_file(idx + ".sig", sig);
  // a swapped bundle signature
  std::string b0 = s.feed + "/" + s.entries[0].get("bundle").get("file").as_string(), b1 = s.feed + "/" + s.entries[1].get("bundle").get("file").as_string();
  std::string sig0 = slurp(b0 + ".sig");
  spit_file(b0 + ".sig", slurp(b1 + ".sig"));
  CHECK(has(refused([&] { verify_feed(s.feed, s.keys.pub, FEED); }), "signature"));
  spit_file(b0 + ".sig", sig0);
  CHECK(!refused([&] { verify_feed(s.feed, s.keys.pub, FEED); }).size());
  // a tampered bundle
  std::string good = slurp(b0);
  std::string bad = good; bad[bad.size() / 2] ^= 1;
  spit_file(b0, bad);
  CHECK(throws([&] { verify_feed(s.feed, s.keys.pub, FEED); }));
  spit_file(b0, good);
  // the wrong feed
  CHECK(has(refused([&] { verify_feed(s.feed, s.keys.pub, "extensions-16-amd64-9.9.9"); }), "not 'extensions-16-amd64-9.9.9'"));
  // a correctly signed bundle the index does not list is still refused
  std::string stray = make_extension(root + "/src", "gamma", "game");
  Json e = build_bundle(stray, s.feed);
  sign_file(s.feed + "/" + e.get("bundle").get("file").as_string(), s.keys.priv);
  Json listed = parse_index(slurp(idx));
  CHECK(throws([&] { verify_bundle(s.feed + "/" + e.get("bundle").get("file").as_string(), listed.get("extensions").arr()[0], s.keys.pub); }));
  // re-signing with the release key changes only the signatures
  Keys release(root, "release");
  std::string before = slurp(b0);
  s.sign(release.priv);
  CHECK(slurp(b0) == before);
  CHECK(!throws([&] { verify_feed(s.feed, release.pub, FEED); }));
  CHECK(throws([&] { verify_feed(s.feed, s.keys.pub, FEED); }));
  // a key that cannot verify is a refusal, not a crash
  spit_file(root + "/junk.pub", "not a key");
  CHECK(throws([&] { verify_feed(s.feed, root + "/junk.pub", FEED); }));
}

static void index_rules() {
  Json entry = Json::object();
  std::string root = tmpdir();
  Json good = build_bundle(make_extension(root, "okay"), root + "/o");
  auto mk = [&](Json e, const std::string& feed = FEED) { return compress(build_index({e}, feed, "amd64")); };
  CHECK(!throws([&] { parse_index(mk(good), FEED); }));
  CHECK(throws([&] { build_index({good}, "latest", "amd64"); }));
  CHECK(throws([&] { build_index({good, good}, FEED, "amd64"); }));
  { Json e = good; e["bundle"]["file"] = "ext-other-1.0.0.tar.xz"; CHECK(throws([&] { parse_index(mk(e)); })); }
  { Json e = good; e["bundle"]["sha256"] = "xyz"; CHECK(throws([&] { parse_index(mk(e)); })); }
  { Json e = good; e["bundle"]["bytes"] = 99999999; CHECK(throws([&] { parse_index(mk(e)); })); }
  { Json e = good; e["type"] = "virus"; CHECK(throws([&] { parse_index(mk(e)); })); }
  { Json e = good; Json ms = Json::array(); ms.push(500); ms.push(1); e["min_size"] = ms; CHECK(throws([&] { parse_index(mk(e)); })); }
  CHECK(throws([&] { parse_index(compress("{\"schema\":\"other\"}")); }));
  CHECK(throws([&] { parse_index(compress("not json")); }));
  // an index that expands without limit is refused
  CHECK(has(refused([&] { parse_index(compress(std::string(6 << 20, ' '))); }), "expands"));
  CHECK(throws([&] { parse_index("garbage"); }));
}

static Json entry_for(const std::string& id, const std::string& raw_dir_hint, const std::string& dir) {
  (void)raw_dir_hint;
  Json e = build_bundle(dir, tmpdir());
  (void)id;
  return e;
}

static void extraction() {
  std::string root = tmpdir();
  std::string src = make_extension(root + "/src", "demo", "game");
  Json entry = entry_for("demo", "", src);
  std::string raw = pack(src);
  std::string dest = root + "/dest";
  std::string dir = extract(raw, entry, dest);
  struct stat st;
  CHECK(stat((dir + "/game.lua").c_str(), &st) == 0 && (st.st_mode & 0777) == 0644);
  CHECK(stat(dir.c_str(), &st) == 0 && (st.st_mode & 0777) == 0755);
  CHECK(list_dir(dest) == "demo\n");  // no staging directory left
  spit_file(dir + "/stale", "old");
  extract(raw, entry, dest);
  CHECK(stat((dir + "/stale").c_str(), &st) != 0);
  // hostile archives
  std::string manifest = slurp(src + "/manifest.json");
  const int REG = AE_IFREG, DIR_ = AE_IFDIR;
  struct { const char* what; std::vector<TarItem> items; } hostile[] = {
      {"symlink", {{"demo/", DIR_, "", ""}, {"demo/manifest.json", REG, manifest, ""}, {"demo/game.lua", AE_IFLNK, "", "/etc/passwd"}}},
      {"hard link", {{"demo/", DIR_, "", ""}, {"demo/game.lua", REG, "", "demo/manifest.json"}}},
      {"absolute", {{"/etc/evil", REG, "x", ""}}},
      {"parent", {{"demo/../evil", REG, "x", ""}}},
      {"other root", {{"evil/manifest.json", REG, manifest, ""}}},
      {"nested", {{"demo/", DIR_, "", ""}, {"demo/sub/", DIR_, "", ""}, {"demo/sub/x", REG, "x", ""}}},
      {"duplicate", {{"demo/game.lua", REG, "a", ""}, {"demo/game.lua", REG, "b", ""}}},
      {"device", {{"demo/", DIR_, "", ""}, {"demo/dev", AE_IFCHR, "", ""}}},
  };
  for (auto& h : hostile) {
    std::string d = root + "/h";
    CHECK(throws([&] { extract(make_tar(h.items), entry, d); }));
    CHECK(list_dir(d).find("evil") == std::string::npos);
    CHECK(access("/etc/evil", F_OK) != 0);
  }
  { std::vector<TarItem> many = {{"demo/", DIR_, "", ""}};
    for (int i = 0; i < 70; ++i) many.push_back({"demo/f" + std::to_string(i), REG, "x", ""});
    CHECK(throws([&] { extract(make_tar(many), entry, root + "/h"); })); }
  // the manifest must agree with the signed index and its entry hash
  { Json m; std::string e; Json::parse(manifest, &m, &e); m["name"] = "Renamed";
    std::string game = slurp(src + "/game.lua");
    CHECK(has(refused([&] { extract(make_tar({{"demo/", DIR_, "", ""}, {"demo/manifest.json", REG, m.dump(), ""}, {"demo/game.lua", REG, game, ""}}), entry, root + "/h"); }), "name differs")); }
  CHECK(has(refused([&] { extract(make_tar({{"demo/", DIR_, "", ""}, {"demo/manifest.json", REG, manifest, ""}, {"demo/game.lua", REG, "evil = 1\n", ""}}), entry, root + "/h"); }), "entry file"));
  // an extracted tree loads through the plugin registry
  { std::string installed = root + "/installed";
    extract(raw, entry, installed);
    davisual::plugin::write_index(installed);
    davisual::plugin::Registry r(installed);
    CHECK(r.plugins.count("demo") == 1 && r.refused.empty()); }
}

// A one-file HTTP server on loopback.
struct Server {
  int fd = -1, port = 0;
  std::string body;
  std::atomic<bool> stop{false};
  std::thread th;
  explicit Server(std::string b) : body(std::move(b)) {
    fd = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1; setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = 0;
    bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a); listen(fd, 8);
    socklen_t l = sizeof a; getsockname(fd, reinterpret_cast<sockaddr*>(&a), &l); port = ntohs(a.sin_port);
    th = std::thread([this] {
      while (!stop) {
        int c = accept(fd, nullptr, nullptr);
        if (c < 0) break;
        char buf[2048]; ssize_t n = recv(c, buf, sizeof buf, 0); (void)n;
        std::string head = "HTTP/1.0 200 OK\r\nContent-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n";
        std::string all = head + body;
        size_t off = 0;
        while (off < all.size()) { ssize_t w = send(c, all.data() + off, all.size() - off, MSG_NOSIGNAL); if (w <= 0) break; off += static_cast<size_t>(w); }
        close(c);
      }
    });
  }
  ~Server() { stop = true; shutdown(fd, SHUT_RDWR); close(fd); if (th.joinable()) th.join(); }
  std::string url() const { return "http://127.0.0.1:" + std::to_string(port) + "/ext-x.tar.xz"; }
};

static void downloads() {
  std::string root = tmpdir();
  CHECK(allowed_url("https://github.com/x/y"));
  CHECK(allowed_url("http://127.0.0.1:8000/a"));
  CHECK(allowed_url("http://localhost/a"));
  CHECK(!allowed_url("http://example.com/a"));
  CHECK(!allowed_url("ftp://example.com/a"));
  CHECK(!allowed_url("file:///etc/passwd"));
  CHECK(has(refused([&] { fetch("http://example.com/a", root + "/x", 100); }), "https"));
  std::string payload(5000, 'q');
  {
    Server srv(payload);
    std::string trace_path = root + "/trace.jsonl";
    spit_file(trace_path, "{\"t_us\":1000}\n");
    Trace trace(trace_path);
    long got = fetch(srv.url(), root + "/got", 10000, &trace, "ext-x");
    CHECK(got == 5000 && slurp(root + "/got") == payload);
    std::string log = slurp(trace_path);
    CHECK(has(log, "\"event\":\"ext_fetch\"") && has(log, "\"bytes\":5000") && has(log, "ext-x"));
  }
  { Server srv(payload);
    CHECK(has(refused([&] { fetch(srv.url(), root + "/big", 1000); }), "larger"));
    struct stat st; CHECK(stat((root + "/big").c_str(), &st) != 0); }
  { bool unreachable = false;
    try { fetch("http://127.0.0.1:1/x", root + "/off", 1000, nullptr, "x", 3); } catch (const Unreachable&) { unreachable = true; } catch (const BundleError&) {}
    CHECK(unreachable); }
  // without a trace, fetch still works and writes nothing
  { Server srv(payload); setenv("DAEMONARCHY_TRACE_FILE", "", 1); unlink("/tmp/daemonarchy-install-trace.jsonl");
    CHECK(fetch(srv.url(), root + "/nt", 10000) == 5000); struct stat st; CHECK(stat("/tmp/daemonarchy-install-trace.jsonl", &st) != 0); }
}

// The bundled games bundle, sign and verify like any extension, and their sources are small text that compresses.
static void bundled_games() {
  std::string root = tmpdir();
  Keys keys(root, "dev");
  std::vector<Json> entries;
  long raw = 0, packed = 0;
  for (const char* g : {"hordeshot", "shatter", "rockdrift", "wyrm", "fishtank"}) {
    // the registry-free copy: bundle_test runs with runfiles symlinks, which pack() refuses, so copy the directory
    std::string dst = root + "/src/" + g;
    sh(std::string("mkdir -p ") + root + "/src && cp -RL extensions/games/" + g + " " + dst);
    Json e = build_bundle(dst, root + "/feed");
    raw += static_cast<long>(e.get("bundle").get("raw_bytes").as_int()); packed += static_cast<long>(e.get("bundle").get("bytes").as_int());
    entries.push_back(e);
  }
  CHECK(packed < raw / 2);
  spit_file(root + "/feed/" + INDEX_NAME, compress(build_index(entries, FEED, "amd64", "2026-10-30T00:00:00Z")));
  sign_file(root + "/feed/" + INDEX_NAME, keys.priv);
  for (auto& e : entries) sign_file(root + "/feed/" + e.get("bundle").get("file").as_string(), keys.priv);
  CHECK(verify_feed(root + "/feed", keys.pub, FEED).get("extensions").arr().size() == 5);
}

int main() {
  RUN(packing); RUN(signatures); RUN(index_rules); RUN(extraction); RUN(downloads); RUN(bundled_games);
  std::cout << (failures ? "FAILED\n" : "bundle_test: all passed\n");
  return failures ? 1 : 0;
}
