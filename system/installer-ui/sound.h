// Installer sounds: procedural cues played through OSS. C++ port of sound.py. The synthesis primitives (tone, bell,
// noise) are C++; the cues themselves are Lua (sound-cues.lua), so a cue can be changed or added without a rebuild.
// Front ends send datagrams to one player per user with MSG_DONTWAIT, so a missing player, a full queue or a broken
// device can never slow or fail an install. The wire format is the same JSON the Python player used.
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "activity.h"
#include "progress_model.h"

namespace dainstall::sound {

constexpr const char *kPlayerPath = "/usr/bin/sound_player";   // where the installer-ui package puts it
constexpr int kRate = 22050;
constexpr int kVolumeDefault = 70, kVolumeStep = 10;
using Env = std::map<std::string, std::string>;
Env current_env();

extern const std::vector<std::string> kModes;  // on, quiet, off
bool is_major(const std::string &cue);

// ---- settings and state
std::string runtime_dir(const Env &env);
using Settings = std::map<std::string, std::string>;
Settings read_settings(const std::string &path);
bool write_settings(const std::string &path, const Settings &settings);
std::string console_kind(const Env &env, std::optional<std::string> tty = std::nullopt);
bool device_present(const Env &env);
std::string device_path(const Env &env);
// (mode, reason). Explicit choices win; then the automatic silences. console/device/kenv_value override probing (tests).
std::pair<std::string, std::string> resolve(const Env &env, std::optional<Settings> settings = std::nullopt,
                                            std::optional<std::string> kenv_value = std::nullopt,
                                            std::optional<std::string> console = std::nullopt,
                                            std::optional<bool> device = std::nullopt);

struct State {
  explicit State(const Env &env);
  State &refresh();
  bool audible() const { return mode != "off" && !muted && volume > 0 && device_error.empty(); }
  std::string label(bool unicode = true) const;
  std::string short_label(bool unicode = true) const;
  Env env;
  std::string dir, mode, reason, device_error;
  int volume = kVolumeDefault;
  bool muted = false, ambient = true;
};

// ---- synthesis (cues are Lua; see sound-cues.lua)
using Pcm = std::vector<int16_t>;
class Cues {
 public:
  // Loads the cue script; false (and no cues) when it is missing or broken: sound never fails a caller.
  bool load(const std::string &path);
  bool has(const std::string &cue) const;
  std::vector<std::string> names() const;
  const Pcm &render(const std::string &cue, int step = 0);
  Pcm blip(double freq, double ms, const std::string &wave, double volume);  // empty if not acceptable
  std::string description(const std::string &cue) const;
  ~Cues();
  Cues();
  Cues(const Cues &) = delete;
  Cues &operator=(const Cues &) = delete;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
std::string default_cues_path(const Env &env);

// The player's ambient chiptune layer: cpu drives the arpeggio, disk the bass, network the hi-hats; levels decay to
// zero without fresh measurements, so a machine that is not working is silent.
class Ambient {
 public:
  Ambient();
  void update(double cpu, double disk, double net, double now);
  bool active(double now);
  void fill(std::vector<double> &mix, int64_t start_sample, double now);
  double cpu = 0, disk = 0, net = 0;

 private:
  struct Voice { int64_t offset; std::vector<double> samples; double gain; };
  std::vector<Voice> voices_;
  std::map<std::string, std::vector<double>> cache_;
  const std::vector<double> &note(const std::string &name, double seconds, const std::string &wave, double duty);
  double updated_;
  int64_t step_ = 0, next_step_ = 0;
};

// ---- client (fire and forget)
class Client {
 public:
  explicit Client(const Env &env = current_env());
  bool wants(const std::string &cue);
  bool play(const std::string &cue, std::optional<int> step = std::nullopt);  // false when dropped
  bool blip(double freq, double ms, const std::string &wave, double volume);
  bool ambient(double cpu, double disk, double net);
  bool reload();
  bool keepalive();
  bool send(const std::string &json);
  State state;
  double checked = 0.0;
  void set_known_cues(std::set<std::string> cues) { known_ = std::move(cues); have_known_ = true; }

 private:
  State &fresh();
  Env env_;
  std::string path_;
  int fd_ = -1;
  double blip_budget_ = 8.0, blip_at_;
  std::set<std::string> known_;
  bool have_known_ = false;

 public:
  ~Client();
};

State ctl(const std::string &action, const Env &env = current_env());  // throws std::invalid_argument
bool ensure(const Env &env, double idle_exit = 900.0, const std::string &self_exe = "");
void stop(const Env &env);
int serve(const Env &env, std::optional<double> idle_exit = std::nullopt);
int player_pid(const std::string &dir);

// ---- turning the progress model's events into cues
struct Cue { std::string name; std::optional<int> step; };
std::vector<Cue> cues_for(const Event &event);
// levels from measured activity only; nullopt without any
std::optional<std::array<double, 3>> ambient_levels(const ActivityValues *current, const std::map<std::string, double> &peaks);

class Director {
 public:
  explicit Director(Client &client, Clock clock = monotonic_now);
  void feed(const std::deque<Event> &events, bool done, const ActivityValues *activity,
            const std::map<std::string, double> &peaks);
  std::vector<std::string> played;

 private:
  void cue(const Cue &c);
  Client &client_;
  Clock clock_;
  std::optional<int64_t> seen_;
  double last_tick_, last_ambient_, last_keepalive_;
};

// ---- previews
std::string raw8k(const Pcm &samples);
void write_wav(const std::string &path, const Pcm &samples);
std::vector<std::string> preview(const std::string &directory, Cues &cues);

}  // namespace dainstall::sound
