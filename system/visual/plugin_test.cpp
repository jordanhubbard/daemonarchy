// SPDX-License-Identifier: BSD-2-Clause
// Ports of tests/plugins-and-games.py (registry trust, process isolation, frame validation) and tests/lua-extensions.py
// (pixel surface, held keys, the Lua sandbox, manifest rules) for Lua-only extensions (API 2.0).
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>

#include "luascene.hpp"
#include "plugin.hpp"

using namespace davisual;
using namespace davisual::plugin;
using davisual_util::Json;
using Strs = std::vector<std::string>;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)
#define CHECK_EQ(a, b) do { auto x_ = (a); auto y_ = (b); if (!(x_ == y_)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #a " == " #b "\n"; } } while (0)
#define TEST(name) static void name()
#define RUN(name) do { std::cout << "run " #name "\n"; name(); } while (0)

static const char* CHILD = "system/visual/daemonarchy-plugin-child";

static bool contains(const std::string& s, const std::string& n) { return s.find(n) != std::string::npos; }
static std::string tmpdir() {
  std::string t = std::string(std::getenv("TEST_TMPDIR") ? std::getenv("TEST_TMPDIR") : "/tmp") + "/plgXXXXXX";
  std::vector<char> b(t.begin(), t.end()); b.push_back(0);
  return mkdtemp(b.data());
}
static void spit(const std::string& p, const std::string& t) { std::ofstream(p, std::ios::binary) << t; }
static std::string slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static std::string replace(std::string s, const std::string& a, const std::string& b) {
  size_t p = s.find(a);
  if (p != std::string::npos) s.replace(p, a.size(), b);
  return s;
}

static const std::string TINY = R"(
local S = { title = "tiny" }
S.__index = S
function S.start(self, ctx) self.n = 0; self.seen = {} end
function S.update(self, dt, ctx, actions)
  self.n = self.n + 1
  for _, a in ipairs(actions) do self.seen[#self.seen + 1] = a end
  ctx.audio:cue("blip")
  if self.n >= 6 then self.done = true; self.result = "done" end
end
function S.draw(self, canvas, ctx) canvas:put(0, 0, "n=" .. self.n .. " seen=" .. table.concat(self.seen, ",")) end
function create(api) return setmetatable({}, S) end
)";

struct Make {
  std::vector<std::string> caps{"draw", "input", "audio"};
  Json limits = Json::object();
  std::string api = "2.0";
  bool index = true;
  std::string entry = "game.lua";
};
static std::string make_plugin(const std::string& root, const std::string& id, const std::string& source, const Make& m = Make()) {
  std::string dir = root + "/" + id;
  mkdir(dir.c_str(), 0755);
  spit(dir + "/" + m.entry, source);
  Json manifest = Json::object();
  Json caps = Json::array();
  for (auto& c : m.caps) caps.push(c);
  manifest["schema"] = SCHEMA; manifest["id"] = id; manifest["name"] = id; manifest["version"] = "1.0.0"; manifest["type"] = "game";
  manifest["api"] = m.api; manifest["entry"] = m.entry; manifest["entry_sha256"] = std::string(64, '0'); manifest["capabilities"] = caps;
  manifest["limits"] = m.limits;
  spit(dir + "/manifest.json", manifest.dump());
  std::string err;
  seal_manifest(dir, &err);
  if (m.index) write_index(root);
  return dir;
}

static Capabilities caps_of(int w = 60, int h = 20) { Capabilities c; c.depth = "16"; c.width = w; c.height = h; return c; }

struct Ran { RunResult result; std::string text; std::shared_ptr<RecordingAudio> rec; };
static Ran run(const std::string& root, const std::string& id, std::vector<Strs> script = {}, RunOptions o = RunOptions()) {
  Registry registry(root);
  auto it = registry.plugins.find(id);
  if (it == registry.plugins.end()) { ++failures; std::cerr << "FAIL: plugin " << id << " not loaded";
    for (auto& r : registry.refused) { std::cerr << " " << r.first << ": " << r.second; }
    std::cerr << "\n"; return {}; }
  auto rec = std::make_shared<RecordingAudio>();
  o.audio = rec;
  if (!o.clock) o.clock = std::make_shared<ManualClock>();
  std::ostringstream out;
  ListSource src(std::move(script));
  Capabilities c = caps_of();
  RunResult r = run_plugin(it->second, c, out, src, o, CHILD);
  return {r, out.str(), rec};
}

TEST(registry_trust) {
  { std::string root = tmpdir(); make_plugin(root, "tiny", TINY);
    Registry r(root);
    CHECK_EQ(r.plugins.size(), size_t(1)); CHECK(r.refused.empty()); CHECK_EQ(r.plugins["tiny"].limits.fps, 15); }
  { std::string root = tmpdir();
    make_plugin(root, "good", TINY);
    std::string d = make_plugin(root, "edited", TINY);
    spit(d + "/game.lua", TINY + "\n-- tampered\n");
    std::string d2 = make_plugin(root, "remanifested", TINY);
    spit(d2 + "/manifest.json", replace(slurp(d2 + "/manifest.json"), "remanifested", "remanifested") + " ");
    Make unlisted; unlisted.index = false; make_plugin(root, "unlisted", TINY, unlisted);
    Registry r(root);
    CHECK_EQ(r.plugins.size(), size_t(1)); CHECK(r.plugins.count("good"));
    CHECK(contains(r.refused["edited"], "entry file does not match"));
    CHECK(contains(r.refused["remanifested"], "manifest does not match the index"));
    CHECK(contains(r.refused["unlisted"], "not listed in the index")); }
  { std::string root = tmpdir();
    struct Case { const char* name; Make m; };
    std::vector<Case> cases;
    { Make m; m.caps = {"input"}; cases.push_back({"nodraw", m}); }
    { Make m; m.caps = {"draw", "network"}; cases.push_back({"badcap", m}); }
    { Make m; m.api = "3.0"; cases.push_back({"future", m}); }
    { Make m; m.api = "1.5"; cases.push_back({"oldapi", m}); }
    { Make m; m.limits["fps"] = 500; cases.push_back({"toofast", m}); }
    { Make m; m.limits["memory_mb"] = 1; cases.push_back({"tinymem", m}); }
    { Make m; m.limits["root"] = 1; cases.push_back({"unknownlimit", m}); }
    { Make m; m.entry = "game.py"; cases.push_back({"python", m}); }
    for (auto& c : cases) make_plugin(root, c.name, TINY, c.m);
    Registry r(root);
    CHECK(r.plugins.empty()); CHECK_EQ(r.refused.size(), cases.size());
    CHECK(contains(r.refused["python"], "Python extensions are no longer supported")); }
  { std::string root = tmpdir();
    std::string d = make_plugin(root, "real", TINY);
    std::string cp = "cp -r " + d + " " + root + "/alias";
    CHECK(system(cp.c_str()) == 0);
    write_index(root);
    CHECK(symlink(d.c_str(), (root + "/linked").c_str()) == 0);
    write_index(root);
    Registry r(root);
    CHECK_EQ(r.plugins.size(), size_t(1)); CHECK(r.plugins.count("real"));
    CHECK(contains(r.refused["alias"], "id does not match its directory"));
    CHECK(contains(r.refused["linked"], "not a plain directory"));
    std::string d3 = make_plugin(root, "sym", TINY);
    unlink((d3 + "/game.lua").c_str());
    CHECK(symlink((d + "/game.lua").c_str(), (d3 + "/game.lua").c_str()) == 0);
    CHECK(Registry(root).refused.count("sym")); }
  { std::string root = tmpdir(); Make m; m.index = false; make_plugin(root, "tiny", TINY, m);
    CHECK(Registry(root).plugins.empty());
    spit(root + "/index.json", R"({"schema": "x", "plugins": {}})");
    Registry r(root);
    CHECK(r.plugins.empty()); CHECK(r.refused.count("index.json")); }
  { std::string root = tmpdir(); std::string d = make_plugin(root, "esc", TINY);
    spit(d + "/manifest.json", replace(slurp(d + "/manifest.json"), "\"game.lua\"", "\"../esc/game.lua\""));
    write_index(root);
    CHECK(contains(Registry(root).refused["esc"], "bad entry name")); }
}

TEST(manifest_rules) {
  Json base = Json::object();
  Json caps = Json::array(); caps.push("draw");
  base["api"] = "2.0"; base["capabilities"] = caps; base["entry"] = "x.lua"; base["entry_sha256"] = std::string(64, '0');
  base["id"] = "xx"; base["name"] = "X"; base["schema"] = SCHEMA; base["type"] = "animation"; base["version"] = "1.0.0";
  CHECK(check_manifest(base).empty());
  Json w = base; Json c2 = Json::array(); c2.push("draw"); c2.push("window"); w["capabilities"] = c2;
  CHECK(check_manifest(w).empty());  // window is available to Lua scenes
  Json sh = base; sh["entry"] = "x.sh"; CHECK(!check_manifest(sh).empty());
  Json py = base; py["entry"] = "x.py"; CHECK(!check_manifest(py).empty());
  Json old = base; old["api"] = "1.5"; CHECK(!check_manifest(old).empty());
}

TEST(plugin_process) {
  { std::string root = tmpdir(); make_plugin(root, "tiny", TINY);
    auto r = run(root, "tiny", {{"left"}, {"fire"}, {}, {}, {}, {}, {}, {}});
    CHECK_EQ(r.result.reason, "done"); CHECK_EQ(r.result.result, "done");
    std::string plain = r.text; for (size_t p; (p = plain.find("\033[0m")) != std::string::npos;) plain.erase(p, 4);
    CHECK(contains(plain, "seen=left,fire")); CHECK(r.rec) ;
    CHECK(std::find(r.rec->heard.begin(), r.rec->heard.end(), "blip") != r.rec->heard.end()); }
  { std::string root = tmpdir(); Make m; m.caps = {"draw", "audio"}; make_plugin(root, "tiny", TINY, m);
    auto r = run(root, "tiny", {{"left"}, {"fire"}, {}, {}, {}, {}, {}});
    CHECK(!contains(r.text, "seen=left")); CHECK(contains(r.text, "seen=")); }
  { std::string root = tmpdir(); Make m; m.caps = {"draw", "input"}; make_plugin(root, "tiny", TINY, m);
    auto r = run(root, "tiny", std::vector<Strs>(8)); CHECK(r.rec->heard.empty()); }
  { std::string root = tmpdir(); make_plugin(root, "boom", replace(TINY, "self.n = self.n + 1", "error('boom')"));
    auto r = run(root, "boom", std::vector<Strs>(5));
    CHECK_EQ(r.result.reason, "done"); CHECK_EQ(r.result.failure, "plugin raised error");
    { const std::string tail = "\033[?25h\033[2J\033[H"; CHECK(r.text.size() > tail.size() && r.text.compare(r.text.size() - tail.size(), tail.size(), tail) == 0); } }
  { std::string root = tmpdir(); make_plugin(root, "broken", "this is not lua\n");
    auto r = run(root, "broken", std::vector<Strs>(3)); CHECK_EQ(r.result.failure, "plugin exited"); }
  { std::string root = tmpdir(); Make m; m.limits["frame_ms"] = 20;
    make_plugin(root, "hang", replace(TINY, "self.n = self.n + 1", "while true do end"), m);
    auto t0 = std::chrono::steady_clock::now();
    auto r = run(root, "hang", std::vector<Strs>(40));
    CHECK(!r.result.failure.empty());
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(10)); }
  { std::string root = tmpdir(); Make m; m.limits["memory_mb"] = 96;
    make_plugin(root, "hog", replace(TINY, "self.n = self.n + 1", "local s = 'x' while true do s = s .. s end"), m);
    auto r = run(root, "hog", std::vector<Strs>(5)); CHECK_EQ(r.result.failure, "plugin raised MemoryError"); }
  { std::string root = tmpdir();
    make_plugin(root, "chatty", replace(TINY, "self.n = self.n + 1", "self.n = self.n + 1; print('}{ not json')"));
    auto r = run(root, "chatty", std::vector<Strs>(8)); CHECK(!r.result.failure.empty());  // print does not exist: a failure, never a corrupt frame
    CHECK(!contains(r.text, "not json")); }
  { std::string root = tmpdir();
    for (const char* attack : {"io.open('/tmp/x','w')", "os.execute('true')", "os.exit(0)", "require('os')"}) {
      make_plugin(root, "atk", replace(TINY, "self.n = self.n + 1", std::string("self.n = self.n + 1; ") + attack));
      auto r = run(root, "atk", std::vector<Strs>(8)); CHECK(!r.result.failure.empty()); } }
  { std::string root = tmpdir(); make_plugin(root, "tiny", replace(TINY, "self.n >= 6", "self.n >= 100000"));
    Registry registry(root);
    RemoteScene remote(registry.plugins["tiny"], CHILD);
    int flags = 0;
    RunOptions o; o.fps = 30; o.preempt = [&] { return ++flags > 4; };
    std::ostringstream out; Capabilities c = caps_of(); NoInput none;
    auto t0 = std::chrono::steady_clock::now();
    auto r = run_scene(remote, c, out, none, o);
    CHECK_EQ(r.reason, "preempted"); CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(3));
    remote.stop(); CHECK(!remote.running()); }
  { std::string root = tmpdir(); make_plugin(root, "tiny", TINY);
    std::vector<bool> suspended = {true, true, true};
    size_t i = 0; RunOptions o; o.suspended = [&] { return i < suspended.size() ? suspended[i++] : false; };
    auto r = run(root, "tiny", std::vector<Strs>(20), o); CHECK_EQ(r.result.result, "done"); }
}

TEST(frame_validation) {
  Json ok; std::string err;
  CHECK(Json::parse(R"({"f":[[["ab",0],["c",1]]],"s":[[[1,2,3],null,true],[null,null,false]]})", &ok, &err));
  FrameRows rows;
  CHECK(decode_frame(ok, 80, 24, &rows));
  CHECK(rows[0][0].x == 0 && rows[0][0].text == "ab" && rows[0][0].style.bold && rows[0][0].style.fg->r == 1);
  CHECK_EQ(rows[0][1].x, 2);
  std::string wide(500, 'x'), many = "[[[\"x\",0]]";
  for (int i = 0; i < 199; ++i) many += ",[[\"x\",0]]";
  many += "]";
  const std::vector<std::string> bad = {
      R"({"f":[[["x",5]]],"s":[[null,null,false]]})", "{\"f\":[[[\"" + wide + "\",0]]],\"s\":[[null,null,false]]}",
      "{\"f\":" + many + ",\"s\":[[null,null,false]]}", R"({"f":[[["x",0]]],"s":[[[999,0,0],null,false]]})",
      R"({"f":[[[1,0]]],"s":[[null,null,false]]})", R"({"f":[[["x","0"]]],"s":[[null,null,false]]})", R"({"s":[]})"};
  for (auto& b : bad) { Json j; CHECK(Json::parse(b, &j, &err)); CHECK(!decode_frame(j, 80, 24, &rows)); }
}

// ---- the Lua pixel plugins and the sandbox ----
static std::unique_ptr<LuaScene> pixel_scene(const std::string& source, bool input = true) {
  std::string dir = tmpdir();
  spit(dir + "/p.lua", source);
  LuaSceneConfig cfg; cfg.input = input;
  return std::make_unique<LuaScene>(dir + "/p.lua", cfg);
}

TEST(pixel_surface) {
  PixelSurface s(2, 4);
  s.pixel(0, 0, 3); s.pixel(0, 1, 4); s.pixel(1, 0, 5); s.pixel(1, 1, 5);
  auto a = s.cell(0, 0, true, 1);
  CHECK_EQ(a.first, "▀"); CHECK(a.second.fg && a.second.bg);
  CHECK_EQ(s.cell(1, 0, true, 1).first, "█");
  s.pixel(0, 3, 6);
  CHECK_EQ(s.cell(0, 1, true, 1).first, "▄");
  CHECK_EQ(s.cell(1, 1, true, 1).first, " ");
  PixelSurface t(1, 2); t.pixel(0, 1, 7);
  CHECK_EQ(t.cell(0, 0, false, 1).first, "#");
  PixelSurface u(4, 4);
  u.rect(-5, -5, 100, 100, 2);
  CHECK(std::all_of(u.pixels.begin(), u.pixels.end(), [](unsigned char p) { return p == 2; }));
  u.clear(); u.pixel(99, 99, 3); u.pixel(1, 0, 3);
  Canvas c(40, 20); u.blit(c, 10, 5, true, 1);
  int cells = 0; for (auto& l : c.plain()) for (char ch : l) if (ch != ' ') ++cells;
  CHECK(cells >= 1 && c.plain()[5].size() > 10);
  CHECK_EQ(fit_scale(128, 40), 2); CHECK_EQ(fit_scale(63, 40), 0);
}

TEST(held_keys) {
  HeldKeys k;
  k.press("left", 10.0);
  CHECK((k.held(10.3) == Strs{"left"}));
  CHECK(k.held(10.5).empty());
  k.press("left", 10.6); k.press("left", 10.64);
  CHECK((k.held(10.7) == Strs{"left"}));
  CHECK(k.held(10.9).empty());
}

TEST(sandbox) {
  auto step = [](LuaScene& s, const Strs& actions, double dt = 0.033) {
    Capabilities caps = caps_of(); auto rec = std::make_shared<RecordingAudio>();
    Context ctx(&caps, rec);
    s.update(dt, ctx, actions);
    return rec;
  };
  { auto s = pixel_scene("function tick(dt)\n  gfx.rect(0, 0, 4, 2, input.held('left') and 5 or 6)\n  if input.held('fire') then sfx.blip(440, 50, 'sq', 0.5) end\nend\n");
    CHECK(s->loaded());
    auto rec = step(*s, {"left", "fire"});
    CHECK(s->failure.empty());
    CHECK(rec->tones.size() == 1 && std::get<0>(rec->tones[0]) == 440 && std::get<3>(rec->tones[0]) == 0.5); }
  for (const char* attack : {"os.execute('true')", "io.open('/etc/passwd')", "require('os')", "load('return 1')()", "dofile('/etc/passwd')", "debug.sethook()",
                             "getmetatable('').__index.dump()", "package.loadlib('x','y')", "collectgarbage('stop')", "print('x')", "pcall(error)",
                             "string.dump(function() end)", "coroutine.wrap(function() end)()"}) {
    auto s = pixel_scene(std::string("function tick(dt) ") + attack + " end");
    step(*s, {}); CHECK_EQ(s->failure, "plugin raised error"); }
  { auto s = pixel_scene("function tick(dt) while true do end end"); step(*s, {}); CHECK_EQ(s->failure, "plugin raised error"); }
  { auto s = pixel_scene("function tick(dt) local s = ('x'):rep(1000000) end"); step(*s, {}); CHECK_EQ(s->failure, "plugin raised error"); }
  { auto s = pixel_scene("function tick(dt) local s = 'x' while true do s = s .. s end end"); step(*s, {}); CHECK(!s->failure.empty()); }
  { auto s = pixel_scene("function tick(dt) for i = 1, 100000 do gfx.pixel(0, 0, 1) end end"); step(*s, {}); CHECK_EQ(s->failure, "plugin raised error"); }
  for (const char* call : {"gfx.pixel('a', 0, 1)", "gfx.pixel(0/0, 0, 1)", "gfx.rect(nil, 0, 1, 1, 1)"}) {
    auto s = pixel_scene(std::string("function tick(dt) ") + call + " end"); step(*s, {}); CHECK_EQ(s->failure, "plugin raised error"); }
  { auto s = pixel_scene("this is not lua"); CHECK(!s->loaded()); }
  { std::string dir = tmpdir(); spit(dir + "/p.lua", std::string("\x1bLua", 4)); LuaScene s(dir + "/p.lua"); CHECK(!s.loaded()); }
  { auto s = pixel_scene("function tick(dt) error('boom') end"); step(*s, {}); CHECK_EQ(s->failure, "plugin raised error");
    auto rec = step(*s, {}, 1.0); CHECK(rec->heard.empty()); CHECK_EQ(s->failure, "plugin raised error"); }
  { auto s = pixel_scene("function tick(dt) if input.held('left') then gfx.pixel(0,0,3) end end", false);
    step(*s, {"left"}); /* no input capability: nothing is held */ }
  { auto s = pixel_scene("function tick(dt) end"); CHECK(s->pixel()); CHECK(s->min_size && s->min_size->first == 64 && s->min_size->second == 22); }
}

int main() {
  RUN(registry_trust); RUN(manifest_rules); RUN(plugin_process); RUN(frame_validation);
  RUN(pixel_surface); RUN(held_keys); RUN(sandbox);
  std::cout << (failures ? "FAILED\n" : "plugin_test: all passed\n");
  return failures ? 1 : 0;
}
