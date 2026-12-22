// SPDX-License-Identifier: BSD-2-Clause
// Ports of tests/sdk-windows.py: the manager's rules with a fake backend, backends without windows, the inline panels, and
// a Lua extension that opens, resizes, retitles, selects, lists and closes windows through the real child process.
#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>

#include "plugin.hpp"
#include "windows.hpp"

using namespace davisual;
using namespace davisual::windows;
using davisual_util::Json;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)
#define CHECK_EQ(a, b) do { auto x_ = (a); auto y_ = (b); if (!(x_ == y_)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #a " == " #b "\n"; } } while (0)
#define TEST(name) static void name()
#define RUN(name) do { std::cout << "run " #name "\n"; name(); } while (0)

static const char* CHILD = "system/visual/daemonarchy-plugin-child";
static bool contains(const std::string& s, const std::string& n) { return s.find(n) != std::string::npos; }
static std::string tmpdir() {
  std::string t = std::string(std::getenv("TEST_TMPDIR") ? std::getenv("TEST_TMPDIR") : "/tmp") + "/winXXXXXX";
  std::vector<char> b(t.begin(), t.end()); b.push_back(0);
  return mkdtemp(b.data());
}
static void spit(const std::string& p, const std::string& t) { std::ofstream(p, std::ios::binary) << t; }

static Json parse(const std::string& s) { Json j; std::string e; Json::parse(s, &j, &e); return j; }

struct Fake : Backend {
  std::vector<std::string> calls;
  bool fail_open = false;
  std::string name() const override { return "fake"; }
  bool available() override { return true; }
  std::string open(Window& w) override { calls.push_back("open" + std::to_string(w.wid)); return fail_open ? "tmux-refused" : ""; }
  void close(Window& w) override { calls.push_back("close" + std::to_string(w.wid)); }
  void resize(Window& w) override { calls.push_back("resize" + std::to_string(w.wid)); }
  void select(Window& w) override { calls.push_back("select" + std::to_string(w.wid)); }
  void retitle(Window& w) override { calls.push_back("title:" + w.title); }
};

static std::string kinds(WindowManager& m) {
  std::string s;
  for (auto& e : m.take_events()) s += e.get("e").str() + (e.has("reason") ? ":" + e.get("reason").str() : "") + " ";
  return s;
}

TEST(titles) {
  CHECK_EQ(clean_title("  Hello 'world' `x` $y; "), "Hello world x y");
  CHECK_EQ(clean_title("\x01\x02"), "window");
  CHECK_EQ(clean_title(std::string(100, 'a')).size(), size_t(40));
}

TEST(manager_rules) {
  Fake f;
  WindowManager m(&f, true, 2);
  m.handle(parse(R"([{"op":"open","cols":30,"rows":8,"title":"A","ref":1}])"));
  CHECK_EQ(kinds(m), "opened ");
  m.handle(parse(R"([{"op":"open","cols":30,"rows":8,"ref":2},{"op":"open","cols":30,"rows":8,"ref":3}])"));
  CHECK_EQ(kinds(m), "opened refused:limit ");
  m.handle(parse(R"([{"op":"close","w":1},{"op":"open","cols":5,"rows":8},{"op":"open","cols":30,"rows":99},{"op":"open","cols":"x","rows":8}])"));
  CHECK_EQ(kinds(m), "closed refused:size refused:size refused:size ");
  m.handle(parse(R"([{"op":"close","w":77},{"op":"resize","w":77,"cols":30,"rows":8},{"op":"select","w":77},{"op":"title","w":77,"title":"x"}])"));
  CHECK_EQ(kinds(m), "refused:not-yours refused:not-yours refused:not-yours refused:not-yours ");
  m.handle(parse(R"([{"op":"frobnicate"},5,{"op":"open"}])"));
  CHECK_EQ(kinds(m), "refused:bad-request refused:bad-request refused:size ");
  std::string many = "[";
  for (int i = 0; i < 12; ++i) many += std::string(i ? "," : "") + R"({"op":"list"})";
  m.handle(parse(many + "]"));
  auto ev = m.take_events();
  int lists = 0, rate = 0;
  for (auto& e : ev) { if (e.get("e").str() == "list") ++lists; if (e.get("reason").str() == "rate") ++rate; }
  CHECK_EQ(lists, 8); CHECK_EQ(rate, 4);
  m.handle(parse(R"([{"op":"select","w":0}])"));
  CHECK_EQ(kinds(m), "selected ");
  m.close_all();
  CHECK(m.windows.empty());
}

TEST(capability_and_backend_refusals) {
  Fake f;
  { WindowManager m(&f, false, 2); m.handle(parse(R"([{"op":"open","cols":30,"rows":8}])")); CHECK_EQ(kinds(m), "refused:no-window-capability "); }
  { f.fail_open = true; WindowManager m(&f, true, 2); m.handle(parse(R"([{"op":"open","cols":30,"rows":8}])")); CHECK_EQ(kinds(m), "refused:tmux-refused "); CHECK(m.windows.empty()); f.fail_open = false; }
  { NoWindows n; WindowManager m(&n, true, 2); m.handle(parse(R"([{"op":"open","cols":30,"rows":8}])")); CHECK_EQ(kinds(m), "refused:no-windows "); }
  { Fake g; WindowManager m(&g, true, 9); CHECK_EQ(m.max_windows, 4); WindowManager z(&g, true, 0); CHECK_EQ(z.max_windows, 1); }
}

TEST(operations_reach_backend) {
  Fake f;
  WindowManager m(&f, true, 2);
  m.handle(parse(R"([{"op":"open","cols":30,"rows":8,"title":"A"}])"));
  m.handle(parse(R"([{"op":"resize","w":1,"cols":40,"rows":10},{"op":"select","w":1},{"op":"title","w":1,"title":"B"},{"op":"list"}])"));
  CHECK_EQ(m.windows[1]->cols, 40); CHECK_EQ(m.selected, 1);
  CHECK_EQ(f.calls.size(), size_t(4));
  auto ev = m.take_events();
  const Json& list = ev.back();
  CHECK_EQ(list.get("windows").arr().size(), size_t(2));
  CHECK_EQ(list.get("windows").arr()[1].get("title").str(), "B");
  m.handle(parse(R"([{"op":"close","w":1}])"));
  CHECK_EQ(m.selected, 0);
}

TEST(inline_compose) {
  InlineBackend in;
  WindowManager m(&in, true, 2);
  m.handle(parse(R"([{"op":"open","cols":30,"rows":6,"title":"Aux"}])"));
  Json rows = parse(R"({"f":[[["hello window",0]]],"s":[[null,null,false]]})");
  plugin::FrameRows fr;
  CHECK(plugin::decode_frame(rows, 30, 6, &fr));
  m.set_frames({{1, fr}});
  Canvas c(60, 20);
  std::vector<const Window*> ws = {m.windows[1].get()};
  in.compose(c, ws);
  std::string all;
  for (auto& l : c.plain()) all += l + "\n";
  CHECK(contains(all, "hello window")); CHECK(contains(all, "Aux")); CHECK(contains(all, "┌"));
}

static const std::string WINDOW_EXT = R"(
local S = { title = "wintest" }
S.__index = S
function S.start(self, ctx) self.n = 0; self.log = {}; self.w = nil end
function S.on_window_event(self, ev, ctx)
  local e = ev.e
  if ev.reason then e = e .. ":" .. ev.reason end
  if ev.by then e = e .. ":" .. ev.by end
  self.log[#self.log + 1] = e
  if ev.e == "opened" then self.w = ev.w end
end
function S.update(self, dt, ctx, actions)
  self.n = self.n + 1
  local w = ctx.windows
  if self.n == 1 then w.open{ cols = 30, rows = 8, title = "Aux" }
  elseif self.n == 3 and self.w then w.resize(self.w, 40, 10)
  elseif self.n == 4 and self.w then w.select(self.w)
  elseif self.n == 5 then w.list()
  elseif self.n == 6 and self.w then w.close(self.w)
  elseif self.n == 7 and self.w then w.close(self.w)
  elseif self.n >= 10 then self.done = true; self.result = table.concat(self.log, ",") end
end
function S.draw(self, canvas, ctx) canvas:put(0, 0, "main n=" .. self.n) end
function S.draw_window(self, canvas, wid, ctx) canvas:put(0, 0, "hello window " .. wid) end
function create(api) return setmetatable({}, S) end
)";

static plugin::Plugin make_ext(const std::string& root, const std::string& source) {
  std::string dir = root + "/wext";
  mkdir(dir.c_str(), 0755);
  spit(dir + "/game.lua", source);
  Json m = Json::object(), caps = Json::array();
  caps.push("draw"); caps.push("window");
  m["schema"] = plugin::SCHEMA; m["id"] = "wext"; m["name"] = "wext"; m["version"] = "1.0.0"; m["type"] = "game";
  m["api"] = "2.0"; m["entry"] = "game.lua"; m["entry_sha256"] = std::string(64, '0'); m["capabilities"] = caps; m["limits"] = Json::object();
  spit(dir + "/manifest.json", m.dump());
  std::string err;
  plugin::seal_manifest(dir, &err);
  plugin::write_index(root);
  plugin::Registry r(root);
  return r.plugins["wext"];
}

static Capabilities caps_of() { Capabilities c; c.depth = "16"; c.width = 60; c.height = 20; return c; }

static std::string run_ext(const plugin::Plugin& p, std::unique_ptr<Backend> backend, std::string* text, Backend** raw = nullptr) {
  plugin::RemoteScene scene(p, CHILD);
  if (raw) *raw = backend.get();
  scene.set_backend(std::move(backend));
  RunOptions o;
  o.clock = std::make_shared<ManualClock>();
  std::ostringstream out;
  Capabilities c = caps_of();
  ListSource src(std::vector<std::vector<std::string>>(40));
  RunResult r = run_scene(scene, c, out, src, o);
  scene.stop();
  *text = out.str();
  return r.failure.empty() ? r.result : "FAILED:" + r.failure;
}

TEST(lua_extension_inline) {
  std::string root = tmpdir();
  auto p = make_ext(root, WINDOW_EXT);
  std::string text;
  std::string result = run_ext(p, std::make_unique<InlineBackend>(), &text);
  CHECK_EQ(result, "opened,resize,selected,list,closed:extension,refused:not-yours");
  CHECK(contains(text, "hello window 1"));
}

TEST(lua_extension_no_windows) {
  std::string root = tmpdir();
  auto p = make_ext(root, WINDOW_EXT);
  std::string text;
  std::string result = run_ext(p, std::make_unique<NoWindows>(), &text);
  CHECK(contains(result, "refused:no-windows"));
  CHECK(!contains(result, "opened"));
  CHECK(!contains(text, "hello window"));
}

TEST(window_capability_required) {
  std::string root = tmpdir();
  auto p = make_ext(root, WINDOW_EXT);
  p.capabilities = {"draw"};
  std::string text;
  std::string result = run_ext(p, std::make_unique<InlineBackend>(), &text);
  // Without the capability the child never gets the window API surface: the request is a plain Lua error or is ignored.
  CHECK(!contains(result, "opened"));
}

int main() {
  RUN(titles); RUN(manager_rules); RUN(capability_and_backend_refusals); RUN(operations_reach_backend); RUN(inline_compose);
  RUN(lua_extension_inline); RUN(lua_extension_no_windows); RUN(window_capability_required);
  std::cout << (failures ? "FAILED\n" : "windows_test: all passed\n");
  return failures ? 1 : 0;
}
