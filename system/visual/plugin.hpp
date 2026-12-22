// SPDX-License-Identifier: BSD-2-Clause
// Plugins: content-identified, capability-scoped, preemptible and failure-isolated scenes.
//
// A plugin is a directory with a manifest.json and one Lua entry file (extension API 2.0; Python entries are refused).
// A Registry loads plugins only from a trusted root and only when an index.json there names the exact SHA-256 of each
// manifest, and each manifest names the exact SHA-256 of its entry file. run_plugin runs the entry in a separate process
// (daemonarchy-plugin-child) that draws to a virtual canvas and reports frames over a pipe; the host owns the terminal.
// A plugin that crashes, hangs, overruns its frame budget, sends a malformed frame or exceeds its limits ends as a failed
// run; the host is never affected.
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "davisual.hpp"
#include "json.hpp"

namespace davisual {
namespace windows { class Backend; class WindowManager; }
namespace plugin {

extern const char* const SCHEMA;        // daemonarchy/extension@1
extern const char* const INDEX_SCHEMA;  // daemonarchy/visual-plugin-index@1

struct Limits { int fps = 15, memory_mb = 192, cpu_seconds = 900, frame_ms = 250, windows = 2; };

struct Plugin {
  std::string directory, id, name, version, type, entry, description;
  std::vector<std::string> capabilities;
  Limits limits;
  std::pair<int, int> min_size{0, 0};
  bool has(const std::string& capability) const;
};

// Reasons a manifest is unacceptable (empty: acceptable).
std::vector<std::string> check_manifest(const davisual_util::Json& manifest);

class Registry {
 public:
  explicit Registry(const std::string& root);
  std::string root;
  std::map<std::string, Plugin> plugins;
  std::map<std::string, std::string> refused;  // name -> reason
  std::vector<Plugin> list(const std::string& type = "") const;

 private:
  void load();
  void load_one(const std::string& name, const std::string& directory, const davisual_util::Json& listed);
};

// Build steps (not used at run time): index.json for every plugin directory under root, and a manifest's entry_sha256.
std::map<std::string, std::string> write_index(const std::string& root);
bool seal_manifest(const std::string& directory, std::string* error);
// JSON as `json.dump(indent=2, sort_keys=True)` writes it.
std::string pretty_json(const davisual_util::Json& value);

// One decoded run of a frame row.
struct Run { int x; std::string text; Style style; };
using FrameRows = std::vector<std::vector<Run>>;
// Validate and decode a reply's frame ("f" rows, "s" style table) for a surface of width x height; false if malformed.
bool decode_frame(const davisual_util::Json& reply, int width, int height, FrameRows* out);

// A scene whose logic runs in the plugin's process. The host's run_scene drives it like any scene.
class RemoteScene : public Scene {
 public:
  RemoteScene(const Plugin& plugin, std::string child_path);
  ~RemoteScene() override;
  void start(Context& ctx) override;
  void update(double dt, Context& ctx, const std::vector<std::string>& actions) override;
  void draw(Canvas& canvas, Context& ctx) override;
  std::vector<std::string> plain_lines(Context&) override { return {title + " needs a color terminal."}; }
  void stop();
  // Window backend override (tests); by default the backend follows the terminal (tmux, inline panels, or none).
  void set_backend(std::unique_ptr<windows::Backend> backend);
  windows::WindowManager* window_manager() { return windows_.get(); }
  bool running() const { return pid_ > 0; }

 private:
  void fail(const std::string& reason);
  Plugin plugin_;
  std::string child_path_;
  int pid_ = 0, in_fd_ = -1, out_fd_ = -1, strikes_ = 0;
  std::string buffer_;
  FrameRows frame_;
  bool has_frame_ = false;
  std::unique_ptr<windows::Backend> backend_;
  std::unique_ptr<windows::WindowManager> windows_;
};

// Run a plugin under the host's loop. A plugin failure is RunResult::failure.
RunResult run_plugin(const Plugin& plugin, Capabilities& caps, std::ostream& out, Source& source, RunOptions options,
                     const std::string& child_path);

}  // namespace plugin
}  // namespace davisual
