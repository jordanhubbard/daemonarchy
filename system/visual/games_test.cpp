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

static const char* HORDESHOT = R"(
local function run(g, n, actions) for _ = 1, n do g:step(1 / 30, actions or {}) end end
local g = Game.new(1)
assert(g.count == 32 and g.lives == 3 and g.score == 0 and g.state == "play")
-- one shot at a time
g:step(1 / 30, { "fire" }); local b = g.bullet; assert(b ~= nil)
g:step(1 / 30, { "fire" }); assert(g.bullet == b)
-- a bullet through a column of the horde kills the lowest alien and scores
g = Game.new(1)
g.ship_x = g:alien_x(0) + 0.5 - 1
g.bomb_clock = 100
run(g, 90, { "fire" })
assert(g.score >= 10 and g.count < 32)
-- a bomb on the ship costs a life and gives a moment of safety
g = Game.new(1)
g.bomb_clock = 100
g.bombs = { { g.ship_x + 1, Game.H - 2.2 } }
g:step(1 / 30, {})
assert(g.lives == 2 and g.invulnerable > 0)
g.bombs = { { g.ship_x + 1, Game.H - 2.2 } }
g:step(1 / 30, {})
assert(g.lives == 2)
-- three lives end the game; fire starts over
g = Game.new(1)
g.lives = 1; g.invulnerable = 0
g.bomb_clock = 100
g.bombs = { { g.ship_x + 1, Game.H - 2.2 } }
g:step(1 / 30, {})
assert(g.state == "over")
g:step(1 / 30, { "fire" })
assert(g.state == "play" and g.lives == 3 and g.score == 0)
-- clearing the wave raises the level and scores a bonus
g = Game.new(1)
for r = 0, 3 do for c = 0, 7 do g:remove_alien(r, c) end end
g:step(1 / 30, {})
assert(g.level == 2 and g.count == 32 and g.score == 100)
-- the horde reaching the cannon ends the game
g = Game.new(1)
g.bomb_clock = 100
g.top = Game.H - 4
g:step(1 / 30, {})
assert(g.state == "over")
-- the ship stays inside the field
g = Game.new(1)
g.bomb_clock = 100
run(g, 200, { "left" }); assert(g.ship_x == 0)
run(g, 200, { "right" }); assert(g.ship_x == Game.W - 3)
)";

static const char* ROCKDRIFT = R"(
local g = Game.new(3)
assert(#g.rocks == 4 and g.lives == 3 and g.safe > 0 and g.state == "play")
-- the world wraps
g.rocks = {}
g.ship.x, g.ship.y, g.ship.vx, g.ship.vy = Game.WU - 0.1, 5, 10, 0
g:step(0.1, {})
assert(g.ship.x < 2)
-- a shot splits a big rock into two smaller ones and scores
g = Game.new(3)
g.rocks = { { x = 3, y = 3, vx = 0, vy = 0, size = 3 } }
g.bullets = { { x = 3, y = 3, vx = 0, vy = 0, life = 1 } }
g.ship.x, g.ship.y = 20, 15
g:step(0.01, {})
assert(#g.rocks == 2 and g.rocks[1].size == 2 and g.score == 20 and #g.bullets == 0)
-- smallest rocks vanish
g.rocks = { { x = 3, y = 3, vx = 0, vy = 0, size = 1 }, { x = 10, y = 10, vx = 0, vy = 0, size = 1 } }
g.bullets = { { x = 3, y = 3, vx = 0, vy = 0, life = 1 } }
g:step(0.01, {})
assert(#g.rocks == 1)
-- at most four bullets
g = Game.new(3)
g.safe = 0
for _ = 1, 8 do g:step(1 / 30, { "fire" }) end
assert(#g.bullets <= 4)
-- a crash costs a life and respawns the ship; no lives ends the game
g = Game.new(3)
g.safe = 0
g.rocks = { { x = g.ship.x, y = g.ship.y, vx = 0, vy = 0, size = 3 } }
g:step(1 / 30, {})
assert(g.lives == 2 and g.safe > 0)
g.lives = 1; g.safe = 0
g.rocks = { { x = g.ship.x, y = g.ship.y, vx = 0, vy = 0, size = 3 } }
g:step(1 / 30, {})
assert(g.state == "over")
g:step(1 / 30, { "fire" })
assert(g.state == "play" and g.lives == 3)
-- an empty sky is the next level
g = Game.new(3)
g.rocks = {}
g:step(1 / 30, {})
assert(g.level == 2 and #g.rocks == 5 and g.score == 150)
)";

static const char* WYRM = R"(
local g = Game.new(5)
assert(#g.snake == 3 and g.heading == "right" and g.state == "play" and g.food ~= nil)
local head = g.snake[1][1]
g:step(g:interval() + 0.001, {})
assert(g.snake[1][1] == head + 1 and #g.snake == 3)
-- it cannot reverse into itself
g:step(0.001, { "left" })
g:step(g:interval() + 0.001, {})
assert(g.heading == "right")
-- turning works
g:step(0.001, { "up" })
g:step(g:interval() + 0.001, {})
assert(g.heading == "up")
-- eating grows and scores, and moves the food
g = Game.new(5)
g.food = { g.snake[1][1] + 1, g.snake[1][2] }
g:step(g:interval() + 0.001, {})
assert(#g.snake == 4 and g.score == 10 and g.events[1] == "pickup")
assert(not (g.food[1] == g.snake[1][1] and g.food[2] == g.snake[1][2]))
-- walls end the game; fire restarts
g = Game.new(5)
for _ = 1, 40 do g:step(g:interval() + 0.001, {}) if g.state == "over" then break end end
assert(g.state == "over")
g:step(0.01, { "fire" })
assert(g.state == "play" and #g.snake == 3)
-- running into itself ends the game
g = Game.new(5)
g.snake = { { 5, 5 }, { 6, 5 }, { 6, 6 }, { 5, 6 }, { 4, 6 }, { 4, 5 }, { 4, 4 } }
g.heading = "down"; g.food = { 20, 14 }
g:step(g:interval() + 0.001, {})
assert(g.state == "over")
-- the tail cell is free to move into
g = Game.new(5)
g.snake = { { 5, 5 }, { 5, 6 }, { 6, 6 }, { 6, 5 } }
g.heading = "right"; g.food = { 20, 14 }
g:step(g:interval() + 0.001, {})
assert(g.state == "play")
)";

static const char* SHATTER = R"(
local g = Game.new(7)
assert(g.brick_count == 50 and g.lives == 3 and g.stuck and g.state == "play")
-- the ball rides the paddle until serve
g:step(1 / 40, { "right" })
assert(g.stuck and g.ball[1] > Game.W / 2 - 1)
g:step(1 / 40, { "fire" })
assert(not g.stuck and g.velocity[2] < 0)
-- a brick breaks, scores and turns the ball
g = Game.new(7)
g.stuck = false
g.ball = { 5.2, 2 + 4 + 0.5 }
g.velocity = { 0, -10 }
g:step(1 / 40, {})
assert(g.brick_count == 49 and g.score == 10 and g.velocity[2] > 0)
-- the paddle sends the ball back up, steered by where it lands
g = Game.new(7)
g.stuck = false
g.paddle = 10
g.ball = { 10 + 7 - 0.5, Game.H - 2.2 }
g.velocity = { 0, 10 }
g:step(1 / 40, {})
assert(g.velocity[2] < 0 and g.velocity[1] > 0)
-- missing the ball costs a life and a new serve; no lives ends the game
g = Game.new(7)
g.stuck = false; g.paddle = 0
g.ball = { 30, Game.H - 1.2 }
g.velocity = { 0, 10 }
g:step(1 / 40, {})
assert(g.lives == 2 and g.stuck)
g.lives = 1; g.stuck = false
g.ball = { 30, Game.H - 1.2 }; g.velocity = { 0, 10 }
g:step(1 / 40, {})
assert(g.state == "over")
g:step(1 / 40, { "fire" })
assert(g.state == "play" and g.lives == 3 and g.brick_count == 50)
-- walls bounce
g = Game.new(7)
g.stuck = false
g.ball = { 0.1, 10 }; g.velocity = { -10, 0 }
g:step(1 / 40, {})
assert(g.velocity[1] > 0)
-- the last brick starts the next level
g = Game.new(7)
g.stuck = false
for r = 0, 4 do for c = 0, 9 do if not (r == 0 and c == 1) then g.bricks[r * 10 + c] = nil end end end
g.brick_count = 1
g.ball = { 5.2, 2.5 }; g.velocity = { 0, -1 }
g:step(1 / 40, {})
assert(g.level == 2 and g.brick_count == 50 and g.stuck and g.score == 50 + 200)
)";

static void scenes() {
  std::cout << "scenes\n";
  for (const char* game : {"hordeshot", "rockdrift", "wyrm", "shatter"}) {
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
  CHECK(registry.plugins.size() == 5);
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
  rules("hordeshot", HORDESHOT);
  rules("rockdrift", ROCKDRIFT);
  rules("wyrm", WYRM);
  rules("shatter", SHATTER);
  scenes();
  trust_and_processes();
  std::cout << (failures ? "FAILED\n" : "games_test: all passed\n");
  return failures ? 1 : 0;
}
