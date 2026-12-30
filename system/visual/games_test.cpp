// SPDX-License-Identifier: BSD-2-Clause
// Rule tests for the bundled Lua games (ports of the Python rule tests in tests/plugins-and-games.py), scene smoke runs,
// and the trust check of extensions/games (every manifest and entry sealed, index current).
#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>

#include "luascene.hpp"
#include "plugin.hpp"

using namespace davisual;
using namespace davisual::plugin;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)

static const char* ROOT = "extensions/games";
static const char* CHILD = "system/visual/daemonarchy-plugin-child";

static std::string tmpdir() {
  std::string t = std::string(std::getenv("TEST_TMPDIR") ? std::getenv("TEST_TMPDIR") : "/tmp") + "/gmeXXXXXX";
  std::vector<char> b(t.begin(), t.end()); b.push_back(0);
  return mkdtemp(b.data());
}

static void rules(const std::string& game, const std::string& script) {
  std::cout << "rules " << game << "\n";
  LuaScene scene(std::string(ROOT) + "/" + game + "/game.lua");
  CHECK(scene.loaded());
  std::string path = tmpdir() + "/rules.lua";
  std::ofstream(path) << script;
  std::string err;
  if (!scene.run_script(path, &err)) { ++failures; std::cerr << "FAIL " << game << ": " << err << "\n"; }
}

// A game's own rule tests: extensions/games/NAME/rules_test.lua, run in the scene's environment.
static void rules_file(const std::string& game) {
  std::ifstream in(std::string(ROOT) + "/" + game + "/rules_test.lua", std::ios::binary);
  std::string script((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  CHECK(!script.empty());
  rules(game, script);
}





static void scenes() {
  std::cout << "scenes\n";
  for (const char* game : {"hordeshot", "rockdrift", "wyrm", "shatter", "stackfall", "volley", "chompers"}) {
    LuaScene scene(std::string(ROOT) + "/" + game + "/game.lua");
    CHECK(scene.loaded());
    CHECK(scene.title.size() > 0);
    CHECK(scene.min_size.has_value());
    Capabilities caps; caps.depth = "16"; caps.width = 80; caps.height = 30;
    auto rec = std::make_shared<RecordingAudio>();
    Context ctx(&caps, rec);
    scene.start(ctx);
    const char* keys[] = {"fire", "left", "right", "up", "down"};
    for (int i = 0; i < 400 && !scene.done; ++i) {
      scene.update(1.0 / 30, ctx, {keys[i % 5], keys[(i / 3) % 5]});
      Canvas canvas(80, 30);
      scene.draw(canvas, ctx);
      if (!scene.loaded()) break;
    }
    if (!scene.failure.empty()) { ++failures; std::cerr << "FAIL " << game << " failed: " << scene.failure << "\n"; }
    auto lines = scene.plain_lines(ctx);
    CHECK(!lines.empty());
  }
}

static void trust_and_processes() {
  std::cout << "trust\n";
  // The registry refuses symlinks, which is what runfiles are: copy the tree.
  std::string root = tmpdir() + "/games";
  CHECK(std::system((std::string("cp -RL ") + ROOT + " " + root).c_str()) == 0);
  Registry registry(root);
  for (auto& r : registry.refused) std::cerr << "refused " << r.first << ": " << r.second << "\n";
  CHECK(registry.refused.empty());
  CHECK(registry.plugins.size() == 8);
  for (auto& kv : registry.plugins) {
    CHECK(kv.second.entry.size() > 4 && kv.second.entry.substr(kv.second.entry.size() - 4) == ".lua");
    Capabilities caps; caps.depth = "16"; caps.width = 100; caps.height = 40;
    std::ostringstream out;
    std::vector<std::vector<std::string>> script(60, std::vector<std::string>{"fire", "left"});
    ListSource src(script);
    RunOptions o;
    o.clock = std::make_shared<ManualClock>();
    o.audio = std::make_shared<RecordingAudio>();
    o.max_frames = 60; o.fps = 30;
    RunResult r = run_plugin(kv.second, caps, out, src, o, CHILD);
    if (!r.failure.empty()) { ++failures; std::cerr << "FAIL " << kv.first << " in its own process: " << r.failure << "\n"; }
  }
}

int main() {
  rules_file("hordeshot");
  rules_file("rockdrift");
  rules_file("wyrm");
  rules_file("shatter");
  rules_file("stackfall");
  rules_file("volley");
  rules_file("chompers");
  scenes();
  trust_and_processes();
  std::cout << (failures ? "FAILED\n" : "games_test: all passed\n");
  return failures ? 1 : 0;
}
