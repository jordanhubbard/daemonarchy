// SPDX-License-Identifier: BSD-2-Clause
// scene-preview ENTRY.lua OUT_PREFIX [--size COLSxROWS] [--depth 16|256|truecolor] [--shots N,N,...] [--keys "F:action,F1-F2:action"] [--frames N]
// Run a Lua scene headless at 30 frames a second with scripted actions and write what the vt(4) console would show at the chosen frames
// as OUT_PREFIX-FRAME.png (see gfx::rasterize). For previews, snapshot review and screendump-style checks of games and animations.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <set>
#include <sstream>

#include "luascene.hpp"
#include "gfx.hpp"

using namespace davisual;

int main(int argc, char** argv) {
  if (argc < 3) { std::fprintf(stderr, "usage: scene-preview ENTRY.lua OUT_PREFIX [--size CxR] [--depth D] [--shots N,..] [--keys SPEC] [--frames N] [--seed N]\n"); return 2; }
  std::string entry = argv[1], prefix = argv[2], depth = "16", keys;
  int cols = 80, rows = 25, frames = 0;
  unsigned seed = 1;
  std::set<int> shots;
  for (int i = 3; i < argc; ++i) {
    std::string a = argv[i];
    auto val = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
    if (a == "--size") std::sscanf(val().c_str(), "%dx%d", &cols, &rows);
    else if (a == "--depth") depth = val();
    else if (a == "--keys") keys = val();
    else if (a == "--frames") frames = std::atoi(val().c_str());
    else if (a == "--seed") seed = static_cast<unsigned>(std::atoi(val().c_str()));
    else if (a == "--shots") { std::stringstream ss(val()); std::string t; while (std::getline(ss, t, ',')) shots.insert(std::atoi(t.c_str())); }
  }
  struct Key { int a, b; std::string action; };
  std::vector<Key> script;
  { std::stringstream ss(keys); std::string t;
    while (std::getline(ss, t, ',')) {
      size_t c = t.find(':');
      if (c == std::string::npos) continue;
      int a = 0, b = 0;
      std::string range = t.substr(0, c);
      if (std::sscanf(range.c_str(), "%d-%d", &a, &b) < 2) b = a;
      script.push_back({a, b, t.substr(c + 1)});
    } }
  if (frames == 0) for (int s : shots) frames = std::max(frames, s);
  LuaSceneConfig cfg; cfg.seed = seed;
  LuaScene scene(entry, cfg);
  if (!scene.loaded()) { std::fprintf(stderr, "scene failed to load: %s (%s)\n", scene.failure.c_str(), scene.error_detail().c_str()); return 1; }
  Capabilities caps;
  caps.depth = depth; caps.width = cols; caps.height = rows;
  auto audio = std::make_shared<RecordingAudio>();
  Context ctx(&caps, audio);
  scene.start(ctx);
  for (int f = 1; f <= frames; ++f) {
    std::vector<std::string> actions;
    for (auto& k : script) if (f >= k.a && f <= k.b) actions.push_back(k.action);
    scene.update(1.0 / 30, ctx, actions);
    if (!scene.loaded()) { std::fprintf(stderr, "frame %d: %s (%s)\n", f, scene.failure.c_str(), scene.error_detail().c_str()); return 1; }
    if (shots.count(f)) {
      Canvas canvas(cols, rows);
      scene.draw(canvas, ctx);
      if (!scene.loaded()) { std::fprintf(stderr, "draw at frame %d: %s (%s)\n", f, scene.failure.c_str(), scene.error_detail().c_str()); return 1; }
      std::string path = prefix + "-" + std::to_string(f) + ".png";
      gfx::write_png(gfx::rasterize(canvas, depth == "16" ? "16" : "truecolor"), path);
      std::printf("%s (cues heard: %zu)\n", path.c_str(), audio->heard.size());
    }
  }
  return 0;
}
