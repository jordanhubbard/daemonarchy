// SPDX-License-Identifier: BSD-2-Clause
// sdk.gfx in sandboxed Lua scenes: drawing, canvas:surface, transitions and the limits.
#include <cstdlib>
#include <fstream>
#include <iostream>

#include "luascene.hpp"

using namespace davisual;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)

static std::string write_script(const std::string& name, const std::string& body) {
  std::string dir = std::getenv("TEST_TMPDIR") ? std::getenv("TEST_TMPDIR") : "/tmp";
  std::string path = dir + "/" + name;
  std::ofstream(path) << body;
  return path;
}

static const char* GOOD = R"(
function create(api)
  local scene = { title = "gfx" }
  function scene.draw(self, canvas, ctx)
    local pw, ph = canvas:pixels("quad")
    local s = sdk.gfx.new(pw, ph, "#000000")
    s:gradient_v(0, 0, pw, ph, { "#000000", "#ffffff" })
    s:disc(pw / 2, ph / 2, 5, { 255, 0, 0 })
    s:text(1, 1, "Hi", "#00ff00", 1, true)
    local spr = sdk.gfx.sprite({ "aa", ".a" }, { a = "#0000ff" })
    s:blit(spr, 0, 0, 1, 1)
    local t = sdk.gfx.transition(s, sdk.gfx.new(pw, ph, "#ff0000"), "dissolve", 0.5, 3)
    assert(t.w == pw and t.h == ph and #sdk.gfx.transitions >= 8)
    local r, g, b, a = t:get(0, 0)
    assert(a == 255)
    local q = sdk.gfx.quantize(s, "vt16", "bayer4")
    assert(q.w == pw)
    local sp = sdk.gfx.sparks(5)
    sp:emit(10, 10, 20)
    sp:step(0.05)
    sp:draw(s)
    assert(sp:count() == 20)
    assert(sdk.gfx.text_width("abc", 2) == 48)
    assert(sdk.gfx.ease("out", 0.5) > 0.5)
    canvas:surface(s, 0, 0, "quad")
  end
  return scene
end
)";

int main() {
  Capabilities caps;
  caps.depth = "16"; caps.width = 40; caps.height = 12;
  Context ctx(&caps);
  {
    LuaScene scene(write_script("luagfx_good.lua", GOOD));
    CHECK(scene.loaded());
    Canvas c(40, 12);
    scene.start(ctx);
    scene.draw(c, ctx);
    if (!scene.failure.empty()) std::cerr << "lua: " << scene.error_detail() << "\n";
    CHECK(scene.failure.empty());
    int styled = 0;
    for (int y = 0; y < 12; ++y)
      for (int x = 0; x < 40; ++x) styled += c.styles[y][x].bg.has_value();
    CHECK(styled > 200);  // the whole canvas was drawn with fitted cells
  }
  struct Bad { const char* name; const char* body; } bad[] = {
      {"huge", "function create() return { draw = function(self, canvas) sdk.gfx.new(5000, 5000) end } end"},
      {"budget", "function create() return { draw = function(self, canvas) local t = {} for i = 1, 100 do t[i] = sdk.gfx.new(1000, 1000) end end } end"},
      {"badcolour", "function create() return { draw = function(self, canvas) sdk.gfx.new(4, 4):rect(0, 0, 1, 1, 5) end } end"},
      {"nonsurface", "function create() return { draw = function(self, canvas) canvas:surface({}, 0, 0) end } end"},
      {"mismatch", "function create() return { draw = function(self, canvas) sdk.gfx.transition(sdk.gfx.new(2, 2), sdk.gfx.new(3, 3), 'fade', 0.5) end } end"},
  };
  for (auto& b : bad) {
    LuaScene scene(write_script(std::string("luagfx_") + b.name + ".lua", b.body));
    Canvas c(40, 12);
    scene.start(ctx);
    scene.draw(c, ctx);
    if (scene.failure.empty()) { ++failures; std::cerr << "FAIL: " << b.name << " was not refused\n"; }
  }
  std::cout << (failures ? "FAILED\n" : "luagfx_test: all passed\n");
  return failures ? 1 : 0;
}
