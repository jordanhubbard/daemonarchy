// SPDX-License-Identifier: BSD-2-Clause
// Ports of the non-terminal parts of the former tests/installer-extensions.py (1.6.x only): the menu's catalog from a signed feed, downloads,
// refusals, offline behaviour, the menu scene, sound datagrams and the command line without a terminal.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <atomic>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <set>
#include <thread>

#include "extensions.hpp"

using namespace daeext;
using davisual_util::Json;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)
#define RUN(name) do { std::cout << "run " #name "\n"; name(); } while (0)
static bool has(const std::string& s, const std::string& n) { return s.find(n) != std::string::npos; }
static const std::string FEED = "extensions-16-amd64-1.4.1";

static std::string tmpdir() {
  std::string t = std::string(std::getenv("TEST_TMPDIR") ? std::getenv("TEST_TMPDIR") : "/tmp") + "/extXXXXXX";
  std::vector<char> b(t.begin(), t.end()); b.push_back(0);
  return mkdtemp(b.data());
}
static void sh(const std::string& cmd) { if (std::system((cmd + " >/dev/null 2>&1").c_str()) != 0) { ++failures; std::cerr << "FAIL command: " << cmd << "\n"; } }

static std::string make_extension(const std::string& root, const std::string& id, const std::string& type, std::vector<int> min = {40, 12}) {
  std::string dir = root + "/" + id;
  sh("mkdir -p " + dir);
  std::string body = "local S = {title = 'x'}\nS.__index = S\nfunction create(api) return setmetatable({}, S) end\n";
  for (int i = 0; i < 100; ++i) body += "-- padding padding padding padding\n";
  spit_file(dir + "/game.lua", body);
  Json m = Json::object(), c = Json::array(), ms = Json::array();
  c.push("draw"); c.push("input");
  ms.push(min[0]); ms.push(min[1]);
  m["schema"] = davisual::plugin::SCHEMA; m["id"] = id; m["name"] = id; m["version"] = "1.0.0"; m["type"] = type; m["api"] = "2.0";
  m["entry"] = "game.lua"; m["entry_sha256"] = std::string(64, '0'); m["capabilities"] = c; m["min_size"] = ms; m["description"] = "The " + id + " extension."; m["limits"] = Json::object();
  spit_file(dir + "/manifest.json", m.dump());
  std::string err;
  davisual::plugin::seal_manifest(dir, &err);
  return dir;
}

// Serves files under `root` on loopback.
struct Server {
  int fd = -1, port = 0;
  std::string root;
  std::atomic<bool> stop{false};
  std::atomic<int> hits{0};
  std::thread th;
  explicit Server(std::string r) : root(std::move(r)) {
    fd = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1; setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a); listen(fd, 8);
    socklen_t l = sizeof a; getsockname(fd, reinterpret_cast<sockaddr*>(&a), &l); port = ntohs(a.sin_port);
    th = std::thread([this] {
      while (!stop) {
        int c = accept(fd, nullptr, nullptr);
        if (c < 0) break;
        char buf[4096]; ssize_t n = recv(c, buf, sizeof buf - 1, 0);
        std::string req(buf, n > 0 ? static_cast<size_t>(n) : 0), path;
        size_t a1 = req.find(' '), a2 = req.find(' ', a1 + 1);
        if (a1 != std::string::npos && a2 != std::string::npos) path = req.substr(a1 + 1, a2 - a1 - 1);
        ++hits;
        bool ok = false;
        std::string body = path.find("..") == std::string::npos ? slurp(root + path, &ok) : "";
        std::string head = ok ? "HTTP/1.0 200 OK\r\nContent-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" : "HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\n\r\n";
        std::string all = head + (ok ? body : "");
        size_t off = 0;
        while (off < all.size()) { ssize_t w = send(c, all.data() + off, all.size() - off, MSG_NOSIGNAL); if (w <= 0) break; off += static_cast<size_t>(w); }
        close(c);
      }
    });
  }
  ~Server() { stop = true; shutdown(fd, SHUT_RDWR); close(fd); if (th.joinable()) th.join(); }
  std::string url() const { return "http://127.0.0.1:" + std::to_string(port); }
};

struct World {
  std::string root, share, feed, cache, key, pub;
  std::vector<Json> entries;
  std::map<std::string, std::string> env;
  explicit World(bool pinned = true, const std::string& tag = FEED) {
    root = tmpdir(); share = root + "/share"; feed = root + "/feed"; cache = root + "/cache";
    sh("mkdir -p " + share + " " + feed);
    key = root + "/dev.key"; pub = share + "/daemonarchy.pub";
    sh("openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out " + key);
    if (pinned) sh("openssl pkey -in " + key + " -pubout -out " + pub);
    spit_file(share + "/version", "1.4.1\n");
    entries.push_back(build_bundle(make_extension(root + "/src", "alpha", "game", {40, 12}), feed));
    entries.push_back(build_bundle(make_extension(root + "/src", "beta", "tool", {300, 80}), feed));
    spit_file(feed + "/" + INDEX_NAME, compress(build_index(entries, tag, "amd64", "2026-10-30T00:00:00Z")));
    sign_file(feed + "/" + INDEX_NAME, key);
    for (auto& e : entries) sign_file(feed + "/" + e.get("bundle").get("file").as_string(), key);
    env["ISO_SHARE"] = share; env["DAEMONARCHY_EXTENSIONS_CACHE"] = cache; env["DAEMONARCHY_GAMES_PREEMPT"] = root + "/preempt";
    env["DAEMONARCHY_TRACE_FILE"] = root + "/trace.jsonl";
  }
  Settings settings() const { return Settings::from_env(env); }
  // The feed tag depends on this machine's architecture and kernel; pin it to the staged one for the test.
  Feed make_feed(const std::string& url) {
    env["DAEMONARCHY_EXTENSIONS_URL"] = url;
    Feed f(settings(), env);
    f.tag = FEED;
    return f;
  }
};

static void tags() {
  World w;
  CHECK(feed_tag(w.settings(), "x86_64", "16.0-CURRENT") == "extensions-16-amd64-1.4.1");
  CHECK(feed_tag(w.settings(), "arm64", "15.1-RELEASE") == "extensions-15-aarch64-1.4.1");
  CHECK(feed_tag(w.settings(), "riscv", "16.0").empty());
  Settings none = w.settings(); none.share = w.root + "/nowhere";
  CHECK(feed_tag(none, "amd64", "16.0").empty());
  CHECK(human(512) == "512 B" && human(2048) == "2.0 KB");
  CHECK(wrap("aaa bbb ccc", 7).size() == 2);
}

static void menu_flow() {
  World w;
  Server srv(w.feed);
  // the url layout is flat: /<file>
  Feed feed = w.make_feed(srv.url());
  CHECK(feed.unavailable().empty());
  Trace trace(w.root + "/trace.jsonl");
  std::string notice;
  auto rows = catalog(feed, trace, &notice);
  CHECK(notice.empty() && rows.size() == 2);
  CHECK(rows[0].id == "alpha" && rows[0].category == "Games" && rows[0].network == "download" && has(rows[0].source, "GitHub release " + FEED));
  CHECK(rows[1].category == "Tools" && !rows[0].size.empty());
  // choosing downloads, verifies and loads; the second time needs no network
  std::string log0 = slurp(w.root + "/trace.jsonl");
  CHECK(has(log0, "ext_fetch") && has(log0, "ext_verify"));
  auto plugin = feed.obtain(rows[0].entry, trace);
  CHECK(plugin.id == "alpha");
  struct stat st;
  CHECK(stat((w.cache + "/bundles/" + rows[0].entry.get("bundle").get("file").as_string()).c_str(), &st) != 0);  // no leftovers
  int hits = srv.hits;
  rows = catalog(feed, trace, &notice);
  CHECK(rows[0].cached && rows[0].network == "cached" && rows[0].source == "already downloaded");
  CHECK(srv.hits > hits);  // the index is fetched again; a cached run needs none:
  Feed offline = w.make_feed("http://127.0.0.1:1");
  auto have = cached_plugins(w.settings());
  CHECK(have.size() == 1 && have.count("alpha") == 1);
  rows = catalog(offline, trace, &notice);
  CHECK(has(notice, "No network") && rows.size() == 1 && rows[0].id == "alpha" && rows[0].cached);
  // the menu scene: the games category is the starting point; a terminal too small is told so and nothing downloads
  davisual::Capabilities caps; caps.depth = "16"; caps.width = 100; caps.height = 30;
  davisual::Context ctx(&caps, std::make_shared<davisual::NullAudio>());
  auto all = catalog(feed, trace, &notice);
  Menu menu(all, "", "tools");
  CHECK(menu.index == 1);
  menu.update(0.1, ctx, {"select"});
  CHECK(!menu.done && has(menu.notice, "needs a terminal of at least 300x80"));
  Menu games(all, "", "games");
  games.update(0.1, ctx, {"down", "up", "select"});
  CHECK(games.done && games.chosen == 0);
  davisual::Canvas canvas(100, 30);
  games.draw(canvas, ctx);
  std::string text;
  for (auto& l : canvas.plain()) text += l + "\n";
  CHECK(has(text, "DAEMONARCHY EXTENSIONS") && has(text, "alpha") && has(text, "Network:") && has(text, "Source:"));
}

static void refusals() {
  { World w; Server srv(w.feed);
    // the wrong key
    sh("openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out " + w.root + "/o.key");
    sh("openssl pkey -in " + w.root + "/o.key -pubout -out " + w.pub);
    Feed feed = w.make_feed(srv.url()); Trace t; std::string notice;
    auto rows = catalog(feed, t, &notice);
    CHECK(rows.empty() && has(notice, "refused") && has(notice, "signature")); }
  { World w(true, "extensions-16-amd64-9.9.9"); Server srv(w.feed);
    Feed feed = w.make_feed(srv.url()); Trace t; std::string notice;
    auto rows = catalog(feed, t, &notice);
    CHECK(rows.empty() && has(notice, "not '" + FEED + "'")); }
  { World w(false); Server srv(w.feed);
    Feed feed = w.make_feed(srv.url()); Trace t; std::string notice;
    auto rows = catalog(feed, t, &notice);
    CHECK(rows.empty() && has(notice, "no pinned repository key") && srv.hits == 0); }
  { World w; Server srv(w.feed);
    // a tampered bundle is refused at download time and never loads
    Feed feed = w.make_feed(srv.url()); Trace t; std::string notice;
    auto rows = catalog(feed, t, &notice);
    std::string f = w.feed + "/" + rows[0].entry.get("bundle").get("file").as_string();
    std::string data = slurp(f); data[data.size() / 2] ^= 1; spit_file(f, data);
    bool refused = false;
    try { feed.obtain(rows[0].entry, t); } catch (const BundleError& e) { refused = !dynamic_cast<const Unreachable*>(&e); }
    CHECK(refused && cached_plugins(w.settings()).empty()); }
  { World w;
    Server srv(w.feed); Feed feed = w.make_feed(srv.url()); Trace t; std::string notice;
    auto rows = catalog(feed, t, &notice);
    // re-signed by another key
    sh("openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out " + w.root + "/o.key");
    std::string f = w.feed + "/" + rows[1].entry.get("bundle").get("file").as_string();
    sign_file(f, w.root + "/o.key");
    bool refused = false;
    try { feed.obtain(rows[1].entry, t); } catch (const BundleError& e) { refused = has(e.what(), "signature"); }
    CHECK(refused); }
  { World w;  // offline and nothing cached
    Feed feed = w.make_feed("http://127.0.0.1:1"); Trace t; std::string notice;
    CHECK(catalog(feed, t, &notice).empty() && has(notice, "No network"));
    bool unreachable = false;
    try { feed.obtain(w.entries[0], t); } catch (const Unreachable&) { unreachable = true; } catch (...) {}
    CHECK(unreachable); }
  { World w; setenv("DAEMONARCHY_GAMES", "off", 1);
    Server srv(w.feed); Feed feed = w.make_feed(srv.url()); Trace t; std::string notice;
    CHECK(catalog(feed, t, &notice).empty() && srv.hits == 0);
    CHECK(run_main({"x", "menu"}, [&] { auto e = w.env; e["DAEMONARCHY_GAMES"] = "off"; return e; }(), "x") == 0);
    unsetenv("DAEMONARCHY_GAMES"); }
}

static void command_line() {
  World w;
  Server srv(w.feed);
  w.env["DAEMONARCHY_EXTENSIONS_URL"] = srv.url();
  CHECK(run_main({"x", "bogus"}, w.env, "x") == 2);
  // without an interactive terminal the menu and run say so and succeed or refuse plainly
  CHECK(run_main({"x", "menu"}, w.env, "x") == 0);
  CHECK(run_main({"x", "run", "alpha"}, w.env, "x") == 0);
  // preempted
  spit_file(w.root + "/preempt", "");
  CHECK(run_main({"x", "run", "alpha"}, w.env, "x") == 0);
}

static void sound() {
  char tmpl[] = "/tmp/dasXXXXXX";  // short: a unix socket path is limited to about 100 bytes
  std::string dir = mkdtemp(tmpl);
  std::string sock = dir + "/sock";
  int rx = socket(AF_UNIX, SOCK_DGRAM, 0);
  sockaddr_un a{}; a.sun_family = AF_UNIX; std::strcpy(a.sun_path, sock.c_str());
  CHECK(bind(rx, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0);
  struct timeval tv = {1, 0}; setsockopt(rx, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  auto recv_one = [&]() { char buf[2100]; ssize_t n = recv(rx, buf, sizeof buf, 0); return n > 0 ? std::string(buf, static_cast<size_t>(n)) : std::string(); };
  std::map<std::string, std::string> env = {{"DAEMONARCHY_SOUND_DIR", dir}};
  { SoundAudio s(env);
    CHECK(s.cue("laser")); CHECK(recv_one() == "{\"cue\":\"game_laser\"}");
    CHECK(s.cue("blip")); CHECK(recv_one() == "{\"cue\":\"tick\"}");
    CHECK(s.blip(440, 80, "sq", 0.3)); CHECK(recv_one() == "{\"blip\":[440,80,\"sq\",30]}");
    CHECK(!s.blip(440, 80, "saw", 0.3)); }
  spit_file(dir + "/settings", "muted=1\n");
  { SoundAudio s(env); CHECK(!s.cue("laser")); CHECK(!s.audible()); }
  spit_file(dir + "/settings", "mode=quiet\nvolume=50\n");
  { SoundAudio s(env); CHECK(!s.cue("laser")); CHECK(!s.blip(440, 80, "sq", 0.3)); }
  env["DAEMONARCHY_SOUND"] = "off";
  spit_file(dir + "/settings", "");
  { SoundAudio s(env); CHECK(!s.cue("laser")); }
  close(rx);
}

// The games installed with the system: the sealed plugins of extensions/games, as menu rows and by id.
static void installed_games() {
  std::string root = tmpdir() + "/games";
  CHECK(std::system(("cp -RL extensions/games " + root).c_str()) == 0);
  std::map<std::string, std::string> env = {{"DAEMONARCHY_GAMES_ROOT", root}};
  CHECK(games_root(env) == root);
  CHECK(games_root({}) == "/usr/local/share/daemonarchy-games");
  davisual::plugin::Registry registry(root);
  CHECK(registry.refused.empty());
  auto rows = game_rows(registry);
  CHECK(rows.size() >= 6);   // the animations (type tool or animation) are not games
  std::set<std::string> ids;
  for (auto& r : rows) { ids.insert(r.id); CHECK(r.cached && r.category == "games" && !r.name.empty()); }
  for (const char* g : {"shatter", "hordeshot", "rockdrift", "wyrm", "stackfall", "volley", "chompers"}) CHECK(ids.count(g) == 1);
  // not a terminal here: the command lists the games and succeeds
  CHECK(run_main({"daemonarchy-extensions", "games"}, env, "/nonexistent/daemonarchy-extensions") == 0);
  CHECK(run_main({"daemonarchy-extensions", "games"}, {{"DAEMONARCHY_GAMES_ROOT", "/nonexistent"}}, "/x") == 1);
  CHECK(run_main({"daemonarchy-extensions", "games"}, {{"DAEMONARCHY_GAMES", "off"}}, "/x") == 0);
}

int main() {
  RUN(tags); RUN(installed_games); RUN(menu_flow); RUN(refusals); RUN(command_line); RUN(sound);
  std::cout << (failures ? "FAILED\n" : "extensions_test: all passed\n");
  return failures ? 1 : 0;
}
