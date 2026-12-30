// SPDX-License-Identifier: BSD-2-Clause
// Installer extensions: optional extras that are downloaded when you choose them. C++ port of daemonarchy-extensions.
//
//   daemonarchy-extensions menu [category]   list what is available and run what you choose (q leaves)
//   daemonarchy-extensions run ID            run one extension that is already downloaded and verified
//   daemonarchy-extensions list              what the feed offers and what is already downloaded
//   daemonarchy-extensions games [ID]        play the games installed with the system (no feed, no network; also `daemonarchy-games`)
//
// Nothing is on the install media: the menu fetches the feed's signed, compressed index, checks its signature against the
// public key the image pins for its package repository, and shows each extension's name, description, size, source and
// whether the network is needed. Choosing one downloads its bundle, verifies it and only then runs it in its own window (a
// new tmux window when the installer's tmux session is present, otherwise this terminal). Downloaded extensions live only in
// DAEMONARCHY_EXTENSIONS_CACHE (default /tmp/daemonarchy-extensions) and are not installed onto the target system.
//
// An extension is a separate low-priority process that never reads or changes installation state. The install screen asks
// extensions to stop by creating the preempt file (DAEMONARCHY_GAMES_PREEMPT, default /tmp/daemonarchy-games.preempt).
// DAEMONARCHY_GAMES=off disables the menu. Sound goes to the installer's player (datagrams on its socket) and follows its
// mute, volume and quiet mode.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "bundle.hpp"
#include "davisual.hpp"
#include "plugin.hpp"

namespace daeext {

struct Settings {
  std::string share = "/usr/local/share/daemonarchy-installer";  // ISO_SHARE
  std::string cache = "/tmp/daemonarchy-extensions";             // DAEMONARCHY_EXTENSIONS_CACHE
  std::string preempt = "/tmp/daemonarchy-games.preempt";        // DAEMONARCHY_GAMES_PREEMPT
  static Settings from_env(const std::map<std::string, std::string>& env);
};

std::string human(long size);
std::vector<std::string> wrap(const std::string& text, size_t width);
// extensions-<os>-<arch>-<image version>, for example extensions-16-amd64-1.4.1; "" if this image has none.
std::string feed_tag(const Settings& s, const std::string& machine = "", const std::string& release = "");

class Feed {
 public:
  Feed(const Settings& s, const std::map<std::string, std::string>& env);
  Settings settings;
  std::string tag, pubkey, base;
  std::string unavailable() const;  // why there is no feed ("" if there is)
  Json index(Trace& trace) const;   // throws Unreachable offline, BundleError if not trusted
  davisual::plugin::Plugin obtain(const Json& entry, Trace& trace) const;  // download, verify, unpack, load
  std::string installed_root() const { return settings.cache + "/installed"; }
};

std::map<std::string, davisual::plugin::Plugin> cached_plugins(const Settings& s);


struct Row {
  std::string id, name, description, category, type;
  Json entry;
  bool cached = false;
  std::string size, unpacked, source, network;
  std::pair<int, int> min_size{0, 0};
  std::vector<std::string> capabilities;
};
// The rows the menu shows and a notice saying why the list may be short.
std::vector<Row> catalog(const Feed& feed, Trace& trace, std::string* notice);
// The games installed with the system (sealed plugins under DAEMONARCHY_GAMES_ROOT, default /usr/local/share/daemonarchy-games), as menu rows.
std::string games_root(const std::map<std::string, std::string>& env);
std::vector<Row> game_rows(const davisual::plugin::Registry& registry);

class Menu : public davisual::Scene {
 public:
  Menu(std::vector<Row> rows, std::string notice, const std::string& category = "");
  void update(double dt, davisual::Context& ctx, const std::vector<std::string>& actions) override;
  void draw(davisual::Canvas& canvas, davisual::Context& ctx) override;
  std::vector<std::string> plain_lines(davisual::Context&) override { return {"Extensions need an interactive color terminal."}; }
  std::vector<Row> rows;
  std::string notice;
  size_t index = 0;
  double age = 0.0;
  int chosen = -1;
};

// The installer's player as SDK audio: datagrams on <runtime dir>/sock. Silent if it is not there; never waits.
class SoundAudio : public davisual::Audio {
 public:
  explicit SoundAudio(const std::map<std::string, std::string>& env);
  ~SoundAudio() override;
  bool audible() const;

 protected:
  bool play(const std::string& name) override;
  bool tone(double freq, double ms, const std::string& wave, double volume) override;

 private:
  void refresh();
  bool send(const std::string& json);
  std::string dir_, forced_;
  std::string mode_ = "on";
  int volume_ = 70;
  bool muted_ = false, device_error_ = false;
  double checked_ = 0, budget_ = 8.0, budget_at_ = 0;
  int fd_ = -1;
};

int run_main(const std::vector<std::string>& args, const std::map<std::string, std::string>& env, const std::string& self);

}  // namespace daeext
