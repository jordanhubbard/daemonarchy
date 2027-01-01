// SPDX-License-Identifier: BSD-2-Clause
// daemonarchy-plugin-child PLUGIN_DIR ENTRY CONFIG_JSON : the process a plugin runs in. Started only by the host
// (plugin.cpp); not a public entry point. It lowers its own limits and privileges, loads the plugin's Lua entry file in the
// sandbox, then answers one JSON line per tick from the host with one JSON line holding a frame (rows of styled runs), the
// audio cues requested and whether the scene is done. It reads no files of the host's, cannot write to the terminal (stdout is
// the protocol; the sandbox has no print) and holds none of the installer's state.
#include <grp.h>
#include <sys/resource.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <string>

#include "system/farmd-cpp/json.hpp"
#include "luascene.hpp"

using davisual::Audio;
using davisual::Canvas;
using davisual::Capabilities;
using davisual::Context;
using davisual::Style;
using farmd::Json;

namespace {
constexpr uid_t NOBODY = 65534;

void set_limit(int what, rlim_t value) {
  struct rlimit rl = {value, value};
  setrlimit(what, &rl);
}

void harden(const Json& limits) {
  rlim_t mem = static_cast<rlim_t>(limits.get("memory_mb").as_int(64)) * 1024 * 1024;
  set_limit(RLIMIT_AS, mem);
  set_limit(RLIMIT_CPU, static_cast<rlim_t>(limits.get("cpu_seconds").as_int(900)));
  set_limit(RLIMIT_NOFILE, 32);
  set_limit(RLIMIT_FSIZE, 0);
  set_limit(RLIMIT_CORE, 0);
#ifdef RLIMIT_NPROC
  set_limit(RLIMIT_NPROC, 0);
#endif
  if (chdir("/") != 0) _exit(126);
  if (geteuid() == 0) {
    if (setgroups(0, nullptr) != 0 || setgid(NOBODY) != 0 || setuid(NOBODY) != 0 || geteuid() == 0) _exit(126);  // never run a plugin as root
  }
}

struct Sink : Audio {
  bool audio_cap = false;
  std::vector<std::string> cues;
  std::vector<Json> tones;

 protected:
  bool play(const std::string& name) override {
    if (audio_cap && cues.size() < 16) cues.push_back(name);
    return true;
  }
  bool tone(double f, double ms, const std::string& w, double v) override {
    if (audio_cap && tones.size() < 16) {
      Json t = Json::array();
      t.push(f); t.push(ms); t.push(w); t.push(v);
      tones.push_back(t);
    }
    return true;
  }
};

Json encode(const Canvas& canvas, Json* table_out) {
  std::vector<Style> table;
  Json rows = Json::array();
  for (int y = 0; y < canvas.height; ++y) {
    Json runs = Json::array();
    std::u32string text;
    size_t current = static_cast<size_t>(-1);
    auto flush = [&] {
      if (text.empty()) return;
      Json run = Json::array();
      run.push(davisual::utf8(text));
      run.push(static_cast<long long>(current));
      runs.push(run);
      text.clear();
    };
    for (int x = 0; x < canvas.width; ++x) {
      const Style& st = canvas.styles[y][x];
      size_t idx = table.size();
      for (size_t i = 0; i < table.size(); ++i) if (table[i] == st) { idx = i; break; }
      if (idx == table.size()) table.push_back(st);
      if (idx != current) { flush(); current = idx; }
      text += canvas.chars[y][x];
    }
    flush();
    rows.push(runs);
  }
  Json styles = Json::array();
  for (auto& s : table) {
    Json e = Json::array();
    for (auto& c : {s.fg, s.bg}) {
      if (c) { Json col = Json::array(); col.push(c->r); col.push(c->g); col.push(c->b); e.push(col); } else e.push(Json());
    }
    e.push(s.bold);
    styles.push(e);
  }
  *table_out = styles;
  return rows;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 4) return 2;
  std::string dir = argv[1], entry = argv[2];
  Json config;
  std::string err;
  if (!Json::parse(argv[3], &config, &err)) return 2;
  // The protocol stays on a private descriptor.
  FILE* protocol = fdopen(dup(1), "w");
  if (!protocol) return 2;
  freopen("/dev/null", "w", stdout);
  harden(config.get("limits"));

  bool want_input = false, want_audio = false, want_window = false;
  for (auto& c : config.get("capabilities").arr()) {
    if (c.str() == "input") want_input = true;
    if (c.str() == "audio") want_audio = true;
    if (c.str() == "window") want_window = true;
  }
  davisual::LuaLimits limits;
  limits.memory_bytes = static_cast<size_t>(config.get("limits").get("memory_mb").as_int(64)) * 1024 * 1024 * 3 / 4;
  davisual::LuaSceneConfig lc;
  lc.input = want_input;
  lc.seed = static_cast<unsigned>(std::time(nullptr)) & 0xFFFF;
  davisual::LuaScene scene(dir + "/" + entry, lc, limits);
  if (!scene.loaded()) return 1;  // a plugin that cannot load exits without a word
  Capabilities caps;
  caps.depth = config.get("depth").str("16");
  caps.unicode = config.get("unicode").as_bool(true);
  caps.reduced = config.get("reduced").as_bool(false);
  caps.console = config.get("console").as_bool(false);
  caps.width = static_cast<int>(config.get("width").as_int(80));
  caps.height = static_cast<int>(config.get("height").as_int(24));
  caps.audio = want_audio;
  auto sink = std::make_shared<Sink>();
  sink->audio_cap = want_audio;
  Context ctx(&caps, sink);
  scene.start(ctx);
  auto send = [&](const Json& j) { std::string s = j.dump() + "\n"; std::fwrite(s.data(), 1, s.size(), protocol); std::fflush(protocol); };
  auto fail_reply = [&]() {
    std::string reason = scene.failure;
    const std::string prefix = "plugin raised ";
    if (reason.rfind(prefix, 0) == 0) reason = reason.substr(prefix.size());
    Json e = Json::object();
    e["e"] = reason;
    send(e);
  };
  if (!scene.loaded()) { fail_reply(); return 1; }

  std::string line;
  while (std::getline(std::cin, line)) {
    Json tick;
    if (!Json::parse(line, &tick, &err)) { Json e = Json::object(); e["e"] = "ValueError"; send(e); return 1; }
    caps.width = static_cast<int>(tick.get("w").as_int(caps.width));
    caps.height = static_cast<int>(tick.get("h").as_int(caps.height));
    if (want_window) {
      std::vector<Json> events;
      for (auto& e : tick.get("ev").arr()) events.push_back(e);
      if (!events.empty()) scene.window_events(events, ctx);
      for (auto& kv : tick.get("wa").obj()) {
        std::vector<std::string> wacts;
        for (auto& a : kv.second.arr()) for (auto& known : davisual::ACTIONS) if (a.str() == known) wacts.push_back(known);
        if (!wacts.empty()) scene.window_input(std::atoi(kv.first.c_str()), wacts, ctx);
      }
    }
    std::vector<std::string> actions;
    if (want_input)
      for (auto& a : tick.get("a").arr())
        for (auto& known : davisual::ACTIONS) if (a.str() == known) actions.push_back(known);
    double dt = std::min(0.1, std::max(0.0, tick.get("t").as_double()));
    scene.update(dt, ctx, actions);
    if (!scene.loaded()) { fail_reply(); return 1; }
    Canvas canvas(std::max(1, caps.width), std::max(1, caps.height));
    scene.draw(canvas, ctx);
    if (!scene.loaded()) { fail_reply(); return 1; }
    Json styles;
    Json rows = encode(canvas, &styles);
    Json reply = Json::object();
    reply["f"] = rows;
    reply["s"] = styles;
    Json cues = Json::array();
    for (auto& c : sink->cues) cues.push(c);
    reply["c"] = cues;
    Json tones = Json::array();
    for (auto& t : sink->tones) tones.push(t);
    reply["b"] = tones;
    reply["d"] = scene.done;
    reply["r"] = scene.result.empty() ? Json() : Json(scene.result);
    if (want_window) {
      Json ops = Json::array();
      for (auto& o : scene.take_window_ops()) ops.push(o);
      reply["o"] = ops;
      Json frames = Json::object();
      int n = 0;
      for (auto& kv : tick.get("ws").obj()) {
        if (n++ >= 4 || !kv.second.is_array() || kv.second.arr().size() != 2) continue;
        int c = static_cast<int>(kv.second.arr()[0].as_int()), r = static_cast<int>(kv.second.arr()[1].as_int());
        if (c < 1 || c > 200 || r < 1 || r > 60) continue;
        Canvas wc(c, r);
        if (!scene.draw_window(wc, std::atoi(kv.first.c_str()), ctx)) continue;
        if (!scene.loaded()) { fail_reply(); return 1; }
        Json wst;
        Json entry = Json::object();
        entry["f"] = encode(wc, &wst);
        entry["s"] = wst;
        frames[kv.first] = entry;
      }
      reply["F"] = frames;
    }
    sink->cues.clear();
    sink->tones.clear();
    send(reply);
    if (scene.done) return 0;
  }
  return 0;
}
