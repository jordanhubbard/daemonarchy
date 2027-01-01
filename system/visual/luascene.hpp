// SPDX-License-Identifier: BSD-2-Clause
// Lua scenes (extension API 2.0): a sandboxed Lua chunk that is a Scene. Two shapes of entry file:
//   rich    defines global create(api) returning a scene table: start(self, ctx), update(self, dt, ctx, actions),
//           draw(self, canvas, ctx), plain_lines(self, ctx), fields title, min_size, done, result; optional window hooks.
//   pixel   defines tick(dt) and optionally init(): a fixed 64x40 surface with 16 colours (0 transparent), gfx.clear/pixel/rect,
//           sfx.blip(freq, ms, wave, vol), input.held(name), globals W and H. The surface is drawn as half blocks.
// The sandbox has no os, io, require, load, debug or print, a per-call instruction budget, a memory limit and bounded strings.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "davisual.hpp"
#include "system/farmd-cpp/json.hpp"

struct lua_State;

namespace davisual {

struct LuaLimits {
  size_t memory_bytes = 128u << 20;
  long budget = 2000000;  // VM instructions per call
};
struct LuaSceneConfig {
  bool input = true;   // pixel plugins see actions only with the input capability
  unsigned seed = 1;
};

constexpr int PIXEL_W = 64, PIXEL_H = 40;

class LuaScene : public Scene {
 public:
  LuaScene(const std::string& entry_path, LuaSceneConfig config = LuaSceneConfig(), LuaLimits limits = LuaLimits());
  ~LuaScene() override;
  LuaScene(const LuaScene&) = delete;
  LuaScene& operator=(const LuaScene&) = delete;

  bool loaded() const { return failure.empty(); }
  // The Lua error behind `failure` (for diagnostics and tests; never shown to a plugin).
  std::string error_detail() const;
  bool pixel() const { return pixel_; }
  void start(Context& ctx) override;
  void update(double dt, Context& ctx, const std::vector<std::string>& actions) override;
  void draw(Canvas& canvas, Context& ctx) override;
  std::vector<std::string> plain_lines(Context& ctx) override;

  // Runs a Lua test script in the scene's environment (its globals, the sdk, and `scene`): for rule tests only.
  bool run_script(const std::string& path, std::string* error);
  lua_State* state() { return L_; }

  // Windows (rich scenes, window capability): the scene asks through ctx.windows; the host takes the requests, performs them
  // and answers with events. Hooks: on_window_event(self, event, ctx), window_actions(self, wid, actions, ctx),
  // draw_window(self, canvas, wid, ctx). `canvas` is sized to the window.
  std::vector<farmd::Json> take_window_ops();
  void window_events(const std::vector<farmd::Json>& events, Context& ctx);
  void window_input(int wid, const std::vector<std::string>& actions, Context& ctx);
  bool draw_window(Canvas& canvas, int wid, Context& ctx);

 struct Impl;

 private:
  std::unique_ptr<Impl> impl_;
  lua_State* L_ = nullptr;
  bool pixel_ = false;
};

// The pixel surface of a pixel plugin (exposed for tests): rows of palette indices drawn two per terminal row.
class PixelSurface {
 public:
  PixelSurface(int width, int height);
  int width, height;
  std::vector<unsigned char> pixels;
  void clear(int color = 0);
  void pixel(int x, int y, int color);
  void rect(int x, int y, int w, int h, int color);
  void blit(Canvas& canvas, int x, int y, bool unicode, int scale) const;
  std::pair<std::string, Style> cell(int col, int row, bool unicode, int scale) const;
};
int fit_scale(int columns, int rows);  // largest whole scale at which 64x20 cells fit, or 0

// Terminals report key repeat, never release: an action counts as held for a while after its last event.
class HeldKeys {
 public:
  HeldKeys(double first = 0.40, double repeat = 0.12) : first_(first), repeat_(repeat) {}
  void press(const std::string& name, double now);
  std::vector<std::string> held(double now) const;

 private:
  double first_, repeat_;
  std::map<std::string, double> until_;
  std::map<std::string, int> count_;
};

}  // namespace davisual
