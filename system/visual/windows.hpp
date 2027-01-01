// SPDX-License-Identifier: BSD-2-Clause
// Windows for extensions: open, close, resize, select, list and title, mediated by the host.
//
// An extension (a plugin running in its own process) never talks to tmux or the terminal. It asks the host for windows
// through a small protocol; the host performs the operations, enforces the limits and reports back with events. Verbs: open,
// close, resize, select, list, title. Events: opened, refused, closed, resize, selected, list.
//
// Backends: TmuxBackend (each window is a tmux window running daemonarchy-window-view, fed validated frames over a private
// unix socket; only new-window, resize-window, select-window, rename-window, kill-window and list-windows, and only on window
// ids this host created), InlineBackend (framed panels composited inside the one terminal, with a z-order), NoWindows (serial,
// plain or headless: every open is refused with "no-windows"). The host enforces the window capability, at most 1-4 windows,
// size bounds, short printable titles, 8 operations per tick and ownership (window 0 is the run's own window).
#pragma once

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "davisual.hpp"
#include "system/farmd-cpp/json.hpp"
#include "plugin.hpp"

namespace davisual {
namespace windows {

using farmd::Json;
using plugin::FrameRows;

constexpr int COLS_MIN = 20, COLS_MAX = 200, ROWS_MIN = 6, ROWS_MAX = 60, MAX_WINDOWS_MIN = 1, MAX_WINDOWS_MAX = 4, OPS_PER_TICK = 8, TITLE = 40;
constexpr double SETTLE_SECONDS = 3.0;
extern const std::vector<std::string> VERBS;  // open close resize select list title

std::string clean_title(const std::string& text);

struct Window {
  int wid;
  std::string title;
  int cols, rows;
  std::string handle;  // backend identifier (a tmux window id)
  FrameRows frame;
  bool has_frame = false;
  int conn = -1;  // socket to the viewer
  std::string inbox;
  bool gone = false;
  bool settled = false;  // seen at its requested size? Until then, differences are startup noise
  double since;
  Window(int w, std::string t, int c, int r);
};

class Backend {
 public:
  virtual ~Backend() = default;
  virtual std::string name() const { return "none"; }
  virtual bool available() { return false; }
  virtual std::string open(Window&) { return "unsupported"; }  // empty: opened; else the refusal reason
  virtual void close(Window&) {}
  virtual void resize(Window&) {}
  virtual void select(Window&) {}
  virtual void retitle(Window&) {}
  // Observed sizes (a missing wid means the window no longer exists) and the actions typed in each window.
  virtual void observe(const std::vector<Window*>&, std::map<int, std::pair<int, int>>*, std::map<int, std::vector<std::string>>*) {}
  virtual void send_frame(Window&) {}
  virtual void shutdown() {}
};

class NoWindows : public Backend {
 public:
  std::string name() const override { return "none"; }
  std::string open(Window&) override { return "no-windows"; }
};

class InlineBackend : public Backend {
 public:
  std::string name() const override { return "inline"; }
  bool available() override { return true; }
  std::string open(Window& w) override { order.push_back(w.wid); return ""; }
  void close(Window& w) override;
  void select(Window& w) override;
  void observe(const std::vector<Window*>& ws, std::map<int, std::pair<int, int>>* sizes, std::map<int, std::vector<std::string>>*) override;
  // Draw the windows over `canvas`, rearmost first; the selected (last) window has the bright frame.
  void compose(Canvas& canvas, const std::vector<const Window*>& windows) const;
  std::vector<int> order;
};

class TmuxBackend : public Backend {
 public:
  TmuxBackend(std::string tmux = "tmux", std::string socket_name = "", std::string session = "", std::string viewer = "");
  ~TmuxBackend() override;
  std::string name() const override { return "tmux"; }
  bool available() override;
  std::string open(Window& w) override;
  void close(Window& w) override;
  void resize(Window& w) override;
  void select(Window& w) override;
  void retitle(Window& w) override;
  void observe(const std::vector<Window*>& ws, std::map<int, std::pair<int, int>>* sizes, std::map<int, std::vector<std::string>>* actions) override;
  void send_frame(Window& w) override;
  // Run argv in a new, selected tmux window (the run's own window); returns its window id or "".
  std::string spawn(const std::string& title, const std::vector<std::string>& argv, const std::map<std::string, std::string>& env = {});
  void shutdown() override;
  std::set<std::string> created;

 private:
  std::pair<int, std::string> run(const std::vector<std::string>& args, int timeout_s = 3);
  std::vector<std::string> target() const;
  bool owned(const Window& w) const { return !w.handle.empty() && created.count(w.handle); }
  std::vector<Json> read(Window& w);
  std::string tmux_, socket_, session_, viewer_, dir_;
};

// tmux when the terminal is inside it, the inline panels on any other full-screen terminal, else none.
std::unique_ptr<Backend> choose_backend(const Capabilities& caps, const Env& env, const std::string& tmux = "tmux", const std::string& viewer = "");

// Everything an extension may ask of windows, checked and performed on its behalf.
class WindowManager {
 public:
  WindowManager(Backend* backend, bool allowed = true, int max_windows = 2);
  ~WindowManager();
  Backend* backend;
  bool allowed;
  int max_windows;
  std::map<int, std::unique_ptr<Window>> windows;
  int selected = 0, next_id = 1, dropped = 0;
  std::vector<Json> events;
  std::string primary_title;
  int primary_cols = 0, primary_rows = 0;

  void handle(const Json& ops);
  std::map<int, std::vector<std::string>> poll();  // notice windows the user closed or resized; gather input from them
  void set_frames(const std::map<int, FrameRows>& frames);
  std::vector<Json> take_events() { auto e = std::move(events); events.clear(); return e; }
  std::map<int, std::pair<int, int>> sizes() const;
  void close_all();
  void drop(int wid, const std::string& by);

 private:
  void refuse(const Json& ref, const std::string& op, const std::string& reason);
  const Window* owned(const Json& op) const;
  void do_open(const Json& op, const Json& ref);
  void do_close(const Json& op, const Json& ref);
  void do_resize(const Json& op, const Json& ref);
  void do_select(const Json& op, const Json& ref);
  void do_title(const Json& op, const Json& ref);
  void do_list(const Json& op, const Json& ref);
};

}  // namespace windows
}  // namespace davisual
