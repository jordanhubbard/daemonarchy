#include "sound.h"

#include <fcntl.h>
#include <glob.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <random>
#include <sstream>
#include <thread>

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

#include "json_lite.h"
#include "system/common/posix.hpp"

extern char **environ;

namespace dainstall::sound {

using json_lite::Json;

const std::vector<std::string> kModes = {"on", "quiet", "off"};
static const std::set<std::string> kMajor = {"boot", "fanfare", "error", "warn", "commit", "net_ok", "net_fail",
                                              "stage", "stage_done", "greeting", "volume"};
bool is_major(const std::string &cue) { return kMajor.count(cue) > 0; }

static constexpr double kBlipLoudest = 0.3;
static constexpr int kBlipVoices = 4;
static constexpr double kBlipPerSecond = 20;
static constexpr int kBlock = 1024;

Env current_env() {
  Env e;
  for (char **p = environ; p && *p; p++) {
    const char *eq = strchr(*p, '=');
    if (eq) e[std::string(*p, eq - *p)] = eq + 1;
  }
  return e;
}
static std::string get(const Env &e, const std::string &k, const std::string &d = "") {
  auto it = e.find(k);
  return it == e.end() ? d : it->second;
}
static bool in_modes(const std::string &m) { return std::find(kModes.begin(), kModes.end(), m) != kModes.end(); }
static std::string lower(std::string s) { for (auto &c : s) c = (char)tolower((unsigned char)c); return s; }
static std::string trim(const std::string &s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// ------------------------------------------------------------------ settings

std::string runtime_dir(const Env &env) {
  std::string base = get(env, "DAEMONARCHY_SOUND_DIR");
  if (!base.empty()) return base;
  return get(env, "TMPDIR", "/tmp") + "/daemonarchy-sound-" + std::to_string(getuid());
}

Settings read_settings(const std::string &path) {
  Settings out, values;
  std::ifstream f(path, std::ios::binary);
  if (f) {
    std::string text(4096, '\0');
    f.read(text.data(), 4096);
    text.resize((size_t)f.gcount());
    std::istringstream in(text);
    std::string line;
    for (int n = 0; n < 32 && std::getline(in, line); n++) {
      auto eq = line.find('=');
      if (eq != std::string::npos) values[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
  }
  if (in_modes(values["mode"])) out["mode"] = values["mode"];
  if (values.count("volume")) {
    const std::string &v = values["volume"];
    bool ok = !v.empty() && (isdigit((unsigned char)v[0]) || (v[0] == '-' && v.size() > 1));
    for (size_t i = 1; ok && i < v.size(); i++) ok = isdigit((unsigned char)v[i]);
    if (ok && v.size() < 10) out["volume"] = std::to_string(std::max(0, std::min(100, std::stoi(v))));
  }
  for (const char *k : {"muted", "ambient"})
    if (values[k] == "0" || values[k] == "1") out[k] = values[k];
  if (!values["reason"].empty()) out["reason"] = values["reason"].substr(0, 80);
  return out;
}

static bool mkdirs(const std::string &dir) {
  for (size_t i = 1; i <= dir.size(); i++)
    if (i == dir.size() || dir[i] == '/') {
      std::string p = dir.substr(0, i);
      if (mkdir(p.c_str(), 0700) != 0 && errno != EEXIST) return false;
    }
  return true;
}

bool write_settings(const std::string &path, const Settings &settings) {
  auto slash = path.rfind('/');
  if (slash != std::string::npos && !mkdirs(path.substr(0, slash))) return false;
  std::string body;
  for (auto &kv : settings)
    if (kv.first == "mode" || kv.first == "volume" || kv.first == "muted" || kv.first == "ambient" || kv.first == "reason")
      body += kv.first + '=' + kv.second + '\n';
  dposix::WriteOptions opt;
  opt.fsync_file = false;
  return dposix::write_file_atomic(path, body, opt);
}

static std::string kenv(const std::string &name) {
#ifdef __FreeBSD__
  static std::map<std::string, std::string> cache;
  auto it = cache.find(name);
  if (it != cache.end()) return it->second;
  std::string out;
  if (FILE *p = popen(("kenv -q " + name + " 2>/dev/null").c_str(), "r")) {
    char b[256];
    if (fgets(b, sizeof b, p)) out = trim(b);
    pclose(p);
  }
  return cache[name] = out;
#else
  (void)name;
  return "";
#endif
}

std::string console_kind(const Env &env, std::optional<std::string> tty_in) {
  if (get(env, "DAEMONARCHY_LIVE") == "1" || !get(env, "WAYLAND_DISPLAY").empty() || !get(env, "DISPLAY").empty()) return "vt";
  if (get(env, "DAEMONARCHY_CONSOLE") == "vt") return "vt";
  std::string tty;
  if (tty_in) tty = *tty_in;
  else if (const char *t = ttyname(0)) tty = t;
  auto starts = [&](const char *p) { return tty.rfind(p, 0) == 0; };
  if (starts("/dev/ttyu") || starts("/dev/cuau") || starts("/dev/ttyS") || starts("/dev/ttyAMA")) return "serial";
  std::string term = get(env, "TERM");
  if (term == "vt100" || term == "vt102" || term == "vt220" || term == "ansi" || term == "dumb") return "serial";
  bool digits = tty.size() > 8 && std::all_of(tty.begin() + 8, tty.end(), [](unsigned char c) { return isdigit(c); });
  if (starts("/dev/ttyv") || (starts("/dev/tty") && digits)) return "vt";
  if (starts("/dev/pts/")) return !get(env, "TMUX").empty() || !get(env, "DAEMONARCHY_INSTALL_SCREEN").empty() ? "vt" : "none";
  return "none";
}

std::string device_path(const Env &env) { return get(env, "DAEMONARCHY_SOUND_DEVICE", "/dev/dsp"); }

bool device_present(const Env &env) {
  std::string path = device_path(env);
  if (path.rfind("file:", 0) == 0) return true;
  if (access(path.c_str(), F_OK) == 0) return true;
  if (path != "/dev/dsp") return false;
  glob_t g;
  bool any = glob("/dev/dsp[0-9]*", 0, nullptr, &g) == 0 && g.gl_pathc > 0;
  globfree(&g);
  return any;
}

std::pair<std::string, std::string> resolve(const Env &env, std::optional<Settings> settings_in,
                                            std::optional<std::string> kenv_value, std::optional<std::string> console,
                                            std::optional<bool> device) {
  Settings settings = settings_in ? *settings_in : read_settings(runtime_dir(env) + "/settings");
  std::string forced = lower(get(env, "DAEMONARCHY_SOUND"));
  if (in_modes(forced)) return {forced, "DAEMONARCHY_SOUND"};
  if (settings.count("mode") && in_modes(settings["mode"]))
    return {settings["mode"], settings.count("reason") ? settings["reason"] : "chosen in the installer"};
  std::string value = lower(kenv_value ? *kenv_value : kenv("daemonarchy.sound"));
  if (in_modes(value)) return {value, "loader daemonarchy.sound"};
  if (get(env, "DAEMONARCHY_UNATTENDED") == "1") return {"off", "unattended install (daemonarchy.sound=on enables it)"};
  std::string kind = console ? *console : console_kind(env);
  if (kind == "serial") return {"off", "serial console"};
  if (kind != "vt") return {"off", "no local console"};
  if (!(device ? *device : device_present(env))) return {"off", "no audio device"};
  return {"on", "default"};
}

State::State(const Env &e) : env(e), dir(runtime_dir(e)) { refresh(); }

State &State::refresh() {
  Settings s = read_settings(dir + "/settings");
  auto r = resolve(env, s);
  mode = r.first; reason = r.second;
  volume = s.count("volume") ? std::stoi(s["volume"]) : kVolumeDefault;
  muted = s.count("muted") ? s["muted"] == "1" : false;
  ambient = s.count("ambient") ? s["ambient"] == "1" : true;
  Settings st = read_settings(dir + "/status");
  device_error = st["mode"] == "off" ? st["reason"] : "";
  // A device that was not there when a player last looked (USB audio still attaching, or plugged in since) is not remembered.
  if (device_error == "no audio device" && device_present(env)) device_error.clear();
  return *this;
}

std::string State::label(bool unicode) const {
  std::string note = unicode ? "\xE2\x99\xAA" : "Sound";
  if (mode == "off") return note + " off (" + reason + ")";
  if (!device_error.empty()) return note + " off (" + device_error + ")";
  if (muted) return note + " muted";
  return note + (mode == "quiet" ? " quiet " : " ") + std::to_string(volume) + "%";
}

std::string State::short_label(bool unicode) const {
  std::string note = unicode ? "\xE2\x99\xAA" : "snd";
  if (mode == "off" || !device_error.empty()) return note + " off";
  if (muted) return note + " muted";
  return note + std::to_string(volume) + "%";
}

// ------------------------------------------------------------------ synthesis

namespace {
double midi(double note) { return 440.0 * std::pow(2.0, (note - 69) / 12); }
double pitch_of(const std::string &name) {
  static const std::map<std::string, int> idx = {{"C", 0}, {"C#", 1}, {"D", 2}, {"D#", 3}, {"E", 4}, {"F", 5},
                                                 {"F#", 6}, {"G", 7}, {"G#", 8}, {"A", 9}, {"A#", 10}, {"B", 11}};
  if (name.size() < 2) throw std::invalid_argument("bad note " + name);
  auto it = idx.find(name.substr(0, name.size() - 1));
  if (it == idx.end()) throw std::invalid_argument("bad note " + name);
  return midi(it->second + 12 * (name.back() - '0' + 1));
}

std::vector<double> envelope(size_t n, double attack, double release, bool decay, double curve) {
  size_t a = std::max<size_t>(1, (size_t)(attack * kRate)), r = std::max<size_t>(1, (size_t)(release * kRate));
  std::vector<double> env(n);
  for (size_t i = 0; i < n; i++) {
    double level = i < a ? (double)i / (double)a
                         : (decay ? std::exp(-curve * (double)(i - a) / (double)std::max<size_t>(1, n - a)) : 1.0);
    if (i + r >= n) level *= std::max(0.0, (double)(n - i) / (double)r);
    env[i] = level;
  }
  return env;
}

struct ToneOpts {
  std::string wave = "square";
  double volume = 0.3, attack = 0.004, release = 0.03, duty = 0.5, slide = 0, vibrato = 0, curve = 3.0;
  bool decay = false;
};

std::vector<double> tone(double freq, double seconds, const ToneOpts &o) {
  size_t n = std::max<size_t>(1, (size_t)(seconds * kRate));
  auto env = envelope(n, o.attack, o.release, o.decay, o.curve);
  std::vector<double> out(n);
  double phase = 0, ratio = o.slide > 0 ? o.slide / freq : 1.0;
  for (size_t i = 0; i < n; i++) {
    double t = (double)i / (double)n, f = freq * std::pow(ratio, t);
    if (o.vibrato != 0) f *= 1.0 + o.vibrato * std::sin(2 * M_PI * 5.5 * (double)i / kRate) * std::min(1.0, (double)i / (0.15 * kRate));
    phase = std::fmod(phase + f / kRate, 1.0);
    double v;
    if (o.wave == "square") v = phase < o.duty ? 1.0 : -1.0;
    else if (o.wave == "triangle") v = 4 * std::fabs(phase - 0.5) - 1;
    else if (o.wave == "saw") v = 2 * phase - 1;
    else v = std::sin(2 * M_PI * phase);
    out[i] = v * env[i] * o.volume;
  }
  return out;
}

std::vector<double> bell(double freq, double seconds, double volume) {
  size_t n = (size_t)(seconds * kRate);
  std::vector<double> out(n, 0.0);
  const double partials[4][3] = {{1.0, 1.0, 3.0}, {2.0, 0.5, 5.0}, {2.76, 0.35, 7.0}, {5.4, 0.18, 11.0}};
  for (auto &p : partials) {
    double step = 2 * M_PI * freq * p[0] / kRate;
    for (size_t i = 0; i < n; i++) out[i] += std::sin(step * (double)i) * p[1] * std::exp(-p[2] * (double)i / kRate);
  }
  size_t attack = (size_t)(0.002 * kRate);
  for (size_t i = 0; i < std::min(n, attack); i++) out[i] *= (double)i / (double)attack;
  for (auto &v : out) v = v * volume / 2.0;
  return out;
}

std::vector<double> noise(double seconds, double volume, double low, double high, int seed, bool decay) {
  std::mt19937 rng((unsigned)seed);
  std::uniform_real_distribution<double> uni(-1.0, 1.0);
  size_t n = (size_t)(seconds * kRate);
  std::vector<double> out(n);
  double y = 0;
  double lo = low > 0 ? low : 8000, hi = high > 0 ? high : lo;
  for (size_t i = 0; i < n; i++) {
    double t = (double)i / (double)std::max<size_t>(1, n - 1);
    double cutoff = lo * std::pow(hi / lo, t);
    double alpha = 1 - std::exp(-2 * M_PI * cutoff / kRate);
    y += alpha * (uni(rng) - y);
    out[i] = y * volume * (decay ? std::exp(-4 * t) : std::sin(M_PI * t));
  }
  return out;
}

Pcm to_pcm(const std::vector<double> &data, double gain = 1.0) {
  Pcm out;
  out.reserve(data.size());
  for (double v : data) {
    v = std::tanh(v * gain * 1.2) / std::tanh(1.2);
    out.push_back((int16_t)(std::max(-1.0, std::min(1.0, v)) * 32000));
  }
  return out;
}
}  // namespace

// ---- Lua binding

struct Cues::Impl {
  lua_State *L = nullptr;
  std::map<std::string, Pcm> cache;
  std::map<std::string, Pcm> blips;
  std::vector<std::string> cue_names;
  std::map<std::string, std::string> descriptions;
};

static const char *kSamples = "daemonarchy.samples";

static std::vector<double> *check_samples(lua_State *L, int i) {
  return static_cast<std::vector<double> *>(luaL_checkudata(L, i, kSamples));
}
static int push_samples(lua_State *L, std::vector<double> &&v) {
  void *mem = lua_newuserdatauv(L, sizeof(std::vector<double>), 0);
  new (mem) std::vector<double>(std::move(v));
  luaL_setmetatable(L, kSamples);
  return 1;
}
static double opt_num(lua_State *L, int idx, const char *key, double def) {
  lua_getfield(L, idx, key);
  double v = lua_isnumber(L, -1) ? lua_tonumber(L, -1) : def;
  lua_pop(L, 1);
  return v;
}
static int l_pitch(lua_State *L) {
  try { lua_pushnumber(L, pitch_of(luaL_checkstring(L, 1))); } catch (const std::exception &e) { return luaL_error(L, "%s", e.what()); }
  return 1;
}
static int l_tone(lua_State *L) {
  double freq = luaL_checknumber(L, 1), seconds = luaL_checknumber(L, 2);
  ToneOpts o;
  if (lua_istable(L, 3)) {
    lua_getfield(L, 3, "wave");
    if (lua_isstring(L, -1)) o.wave = lua_tostring(L, -1);
    lua_pop(L, 1);
    o.volume = opt_num(L, 3, "volume", o.volume); o.attack = opt_num(L, 3, "attack", o.attack);
    o.release = opt_num(L, 3, "release", o.release); o.duty = opt_num(L, 3, "duty", o.duty);
    o.slide = opt_num(L, 3, "slide", 0); o.vibrato = opt_num(L, 3, "vibrato", 0); o.curve = opt_num(L, 3, "curve", o.curve);
    lua_getfield(L, 3, "decay");
    o.decay = lua_toboolean(L, -1);
    lua_pop(L, 1);
  }
  if (!(freq > 0) || seconds < 0 || seconds > 10) return luaL_error(L, "tone out of range");
  return push_samples(L, tone(freq, seconds, o));
}
static int l_bell(lua_State *L) {
  double s = luaL_checknumber(L, 2);
  if (s < 0 || s > 10) return luaL_error(L, "bell length out of range");
  return push_samples(L, bell(luaL_checknumber(L, 1), s, luaL_optnumber(L, 3, 0.25)));
}
static int l_noise(lua_State *L) {
  double s = luaL_checknumber(L, 1);
  if (s < 0 || s > 10) return luaL_error(L, "noise length out of range");
  bool decay = lua_isnone(L, 6) || lua_toboolean(L, 6);
  return push_samples(L, noise(s, luaL_optnumber(L, 2, 0.2), luaL_optnumber(L, 3, 0), luaL_optnumber(L, 4, 0),
                               (int)luaL_optinteger(L, 5, 7), decay));
}
static int l_gc(lua_State *L) {
  check_samples(L, 1)->~vector();
  return 0;
}

Cues::Cues() : impl_(std::make_unique<Impl>()) {}
Cues::~Cues() { if (impl_->L) lua_close(impl_->L); }

bool Cues::load(const std::string &path) {
  if (impl_->L) { lua_close(impl_->L); impl_->L = nullptr; }
  impl_->cache.clear(); impl_->cue_names.clear(); impl_->descriptions.clear();
  lua_State *L = luaL_newstate();
  if (!L) return false;
  // Only the safe libraries: a cue script synthesizes samples and nothing else.
  for (auto lib : {std::pair<const char *, lua_CFunction>{"_G", luaopen_base}, {"table", luaopen_table},
                   {"string", luaopen_string}, {"math", luaopen_math}}) {
    luaL_requiref(L, lib.first, lib.second, 1);
    lua_pop(L, 1);
  }
  luaL_newmetatable(L, kSamples);
  lua_pushcfunction(L, l_gc);
  lua_setfield(L, -2, "__gc");
  lua_pop(L, 1);
  lua_register(L, "pitch", l_pitch);
  lua_register(L, "tone", l_tone);
  lua_register(L, "bell", l_bell);
  lua_register(L, "noise", l_noise);
  if (luaL_dofile(L, path.c_str()) != 0 || !lua_istable(L, -1)) { lua_close(L); return false; }
  impl_->L = L;
  // The script returns { cues = {name = function}, descriptions = {name = text} }.
  lua_getfield(L, -1, "cues");
  if (lua_istable(L, -1)) {
    lua_pushnil(L);
    while (lua_next(L, -2)) {
      if (lua_type(L, -2) == LUA_TSTRING && lua_isfunction(L, -1)) impl_->cue_names.push_back(lua_tostring(L, -2));
      lua_pop(L, 1);
    }
  }
  lua_pop(L, 1);
  lua_getfield(L, -1, "descriptions");
  if (lua_istable(L, -1)) {
    lua_pushnil(L);
    while (lua_next(L, -2)) {
      if (lua_type(L, -2) == LUA_TSTRING && lua_type(L, -1) == LUA_TSTRING)
        impl_->descriptions[lua_tostring(L, -2)] = lua_tostring(L, -1);
      lua_pop(L, 1);
    }
  }
  lua_pop(L, 1);
  lua_setglobal(L, "daemonarchy_cues");
  std::sort(impl_->cue_names.begin(), impl_->cue_names.end());
  return true;
}

bool Cues::has(const std::string &cue) const {
  return std::find(impl_->cue_names.begin(), impl_->cue_names.end(), cue) != impl_->cue_names.end();
}
std::vector<std::string> Cues::names() const { return impl_->cue_names; }
std::string Cues::description(const std::string &cue) const {
  auto it = impl_->descriptions.find(cue);
  return it == impl_->descriptions.end() ? "" : it->second;
}

const Pcm &Cues::render(const std::string &cue, int step) {
  static const Pcm empty;
  int key_step = cue == "tick" ? ((step % 15) + 15) % 15 : 0;
  std::string key = cue + "/" + std::to_string(key_step);
  auto it = impl_->cache.find(key);
  if (it != impl_->cache.end()) return it->second;
  if (!impl_->L || !has(cue)) return empty;
  lua_State *L = impl_->L;
  int top = lua_gettop(L);
  lua_getglobal(L, "daemonarchy_cues");
  lua_getfield(L, -1, "cues");
  lua_getfield(L, -1, cue.c_str());
  lua_pushinteger(L, key_step);
  Pcm pcm;
  if (lua_pcall(L, 1, 1, 0) == LUA_OK && lua_istable(L, -1)) {
    lua_getfield(L, -1, "seconds");
    double seconds = lua_isnumber(L, -1) ? lua_tonumber(L, -1) : 0;
    lua_pop(L, 1);
    if (seconds > 0 && seconds <= 10) {
      std::vector<double> mix((size_t)(seconds * kRate), 0.0);
      lua_getfield(L, -1, "layers");
      int count = lua_istable(L, -1) ? (int)lua_rawlen(L, -1) : 0;
      for (int i = 1; i <= count; i++) {
        lua_rawgeti(L, -1, i);  // layer = {start, samples}
        lua_rawgeti(L, -1, 1);
        double start = lua_isnumber(L, -1) ? lua_tonumber(L, -1) : 0;
        lua_pop(L, 1);
        lua_rawgeti(L, -1, 2);
        auto *s = static_cast<std::vector<double> *>(luaL_testudata(L, -1, kSamples));
        if (s) {
          int64_t offset = (int64_t)(start * kRate);
          for (int64_t k = std::max<int64_t>(0, offset); k < (int64_t)mix.size() && k - offset < (int64_t)s->size(); k++)
            mix[(size_t)k] += (*s)[(size_t)(k - offset)];
        }
        lua_pop(L, 2);
      }
      lua_pop(L, 1);
      pcm = to_pcm(mix);
    }
  }
  lua_settop(L, top);
  return impl_->cache[key] = std::move(pcm);
}

Pcm Cues::blip(double freq, double ms, const std::string &wave, double volume) {
  if ((wave != "sq" && wave != "tri" && wave != "noise") || !std::isfinite(freq) || !std::isfinite(ms) || !std::isfinite(volume))
    return {};
  int f = (int)std::max(30.0, std::min(8000.0, freq));
  int m = (int)std::max(5.0, std::min(400.0, ms));
  double level = kBlipLoudest * std::max(0.0, std::min(100.0, volume)) / 100.0;
  int kf = (int)(std::lround(f / 10.0) * 10);
  if (!kf) kf = 30;
  int km = (int)(std::lround(m / 5.0) * 5);
  char buf[96];
  snprintf(buf, sizeof buf, "%d/%d/%s/%.2f", kf, km, wave.c_str(), level);
  auto it = impl_->blips.find(buf);
  if (it != impl_->blips.end()) return it->second;
  if (impl_->blips.size() >= 64) impl_->blips.clear();
  double seconds = km / 1000.0;
  std::vector<double> voice;
  if (wave == "noise") voice = noise(seconds, level, std::min(8000, kf * 4), std::max(200, kf), 7, true);
  else {
    ToneOpts o;
    o.wave = wave == "sq" ? "square" : "triangle";
    o.volume = level; o.attack = 0.002; o.release = std::min(0.02, seconds / 3); o.decay = true;
    voice = tone(kf, seconds, o);
  }
  std::vector<double> mix((size_t)(seconds * kRate), 0.0);
  for (size_t i = 0; i < mix.size() && i < voice.size(); i++) mix[i] = voice[i];
  return impl_->blips[buf] = to_pcm(mix);
}

std::string default_cues_path(const Env &env) {
  std::string p = get(env, "DAEMONARCHY_SOUND_CUES");
  return p.empty() ? "/usr/local/share/daemonarchy-installer/sound-cues.lua" : p;
}

// ------------------------------------------------------------------ ambient

Ambient::Ambient() : updated_(-INFINITY) {}

void Ambient::update(double c, double d, double n, double now) { cpu = c; disk = d; net = n; updated_ = now; }

bool Ambient::active(double now) {
  if (now - updated_ > 2.0) cpu = disk = net = 0;
  return cpu > 0.03 || disk > 0.03 || net > 0.03;
}

const std::vector<double> &Ambient::note(const std::string &name, double seconds, const std::string &wave, double duty) {
  std::string key = name + "/" + std::to_string(seconds) + "/" + wave + "/" + std::to_string(duty);
  auto it = cache_.find(key);
  if (it != cache_.end()) return it->second;
  ToneOpts o;
  o.wave = wave; o.volume = 1.0; o.duty = duty; o.decay = true; o.release = 0.02;
  return cache_[key] = tone(pitch_of(name), seconds, o);
}

void Ambient::fill(std::vector<double> &mix, int64_t start_sample, double now) {
  static const struct { const char *bass; const char *arp[4]; } chords[4] = {
      {"D3", {"D5", "F5", "A5", "F5"}}, {"A#2", {"D5", "F5", "A#5", "F5"}}, {"F3", {"C5", "F5", "A5", "F5"}},
      {"C3", {"C5", "E5", "G5", "E5"}}};
  if (!active(now)) { next_step_ = std::max(next_step_, start_sample); return; }
  double bpm = 92 + 48 * cpu;
  int64_t step_samples = (int64_t)(kRate * 60 / bpm / 4);
  int64_t end = start_sample + (int64_t)mix.size();
  while (next_step_ < end) {
    int64_t at = next_step_ - start_sample;
    auto &chord = chords[(step_ / 16) % 4];
    int beat = (int)(step_ % 16);
    if (cpu > 0.03) voices_.push_back({at, note(chord.arp[beat % 4], 0.11, "square", 0.25), 0.05 + 0.10 * cpu});
    if (disk > 0.03 && beat % 4 == 0) voices_.push_back({at, note(chord.bass, 0.28, "triangle", 0.5), 0.10 + 0.22 * disk});
    if (net > 0.03 && beat % 2 == 1) {
      if (!cache_.count("hat")) cache_["hat"] = noise(0.04, 1.0, 7000, 9000, 3, true);
      voices_.push_back({at, cache_["hat"], 0.04 + 0.10 * net});
    }
    step_++;
    next_step_ += step_samples;
  }
  std::vector<Voice> keep;
  for (auto &v : voices_) {
    for (int64_t i = std::max<int64_t>(0, v.offset); i < (int64_t)mix.size() && i - v.offset < (int64_t)v.samples.size(); i++)
      mix[(size_t)i] += v.samples[(size_t)(i - v.offset)] * v.gain;
    if (v.offset + (int64_t)v.samples.size() > (int64_t)mix.size()) {
      v.offset -= (int64_t)mix.size();
      keep.push_back(std::move(v));
    }
  }
  voices_ = std::move(keep);
}

// ------------------------------------------------------------------ client

Client::Client(const Env &env) : state(env), env_(env), path_(runtime_dir(env) + "/sock"), blip_at_(monotonic_now()) {}
Client::~Client() { if (fd_ >= 0) close(fd_); }

State &Client::fresh() {
  double now = monotonic_now();
  if (now - checked > 1.0) { checked = now; state.refresh(); }
  return state;
}

bool Client::send(const std::string &json) {
  if (fd_ < 0) {
    fd_ = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (fd_ < 0) return false;
    fcntl(fd_, F_SETFL, fcntl(fd_, F_GETFL) | O_NONBLOCK);
    fcntl(fd_, F_SETFD, FD_CLOEXEC);
  }
  sockaddr_un a{};
  a.sun_family = AF_UNIX;
  if (path_.size() >= sizeof a.sun_path) return false;
  strcpy(a.sun_path, path_.c_str());
  std::string msg = json.substr(0, 2048);
  return sendto(fd_, msg.data(), msg.size(), MSG_DONTWAIT, (sockaddr *)&a, sizeof a) >= 0;
}

bool Client::wants(const std::string &cue) {
  State &s = fresh();
  if (!s.audible()) return false;
  return s.mode == "quiet" ? is_major(cue) : true;
}

bool Client::play(const std::string &cue, std::optional<int> step) {
  if (have_known_ && !known_.count(cue)) return false;
  if (!wants(cue)) return false;
  std::string m = "{\"cue\":\"" + cue + "\"";
  if (step) m += ",\"step\":" + std::to_string(*step);
  return send(m + "}");
}

bool Client::blip(double freq, double ms, const std::string &wave, double volume) {
  if ((wave != "sq" && wave != "tri" && wave != "noise") || !std::isfinite(freq) || !std::isfinite(ms) || !std::isfinite(volume)) return false;
  State &s = fresh();
  if (!s.audible() || s.mode != "on") return false;
  double now = monotonic_now();
  blip_budget_ = std::min(8.0, blip_budget_ + (now - blip_at_) * kBlipPerSecond);
  blip_at_ = now;
  if (blip_budget_ < 1.0) return false;
  blip_budget_ -= 1.0;
  char b[160];
  snprintf(b, sizeof b, "{\"blip\":[%d,%d,\"%s\",%d]}", (int)std::max(30.0, std::min(8000.0, freq)),
           (int)std::max(5.0, std::min(400.0, ms)), wave.c_str(), (int)std::max(0.0, std::min(100.0, volume)));
  return send(b);
}

bool Client::ambient(double cpu, double disk, double net) {
  State &s = fresh();
  if (!s.audible() || s.mode != "on" || !s.ambient) return false;
  auto c = [](double v) { return std::max(0.0, std::min(1.0, v)); };
  char b[160];
  snprintf(b, sizeof b, "{\"ambient\":{\"cpu\":%.4f,\"disk\":%.4f,\"net\":%.4f}}", c(cpu), c(disk), c(net));
  return send(b);
}

bool Client::reload() { return send("{\"reload\":1}"); }

bool Client::keepalive() {
  State &s = fresh();
  if (s.mode == "off") return false;
  if (!player_pid(runtime_dir(env_))) ensure(env_);
  return send("{\"hello\":1}");
}

State ctl(const std::string &action, const Env &env) {
  std::string dir = runtime_dir(env);
  Settings settings = read_settings(dir + "/settings");
  State state(env);
  auto b = [](bool v) { return std::string(v ? "1" : "0"); };
  if (action == "mute" || action == "unmute" || action == "toggle-mute")
    settings["muted"] = b(action == "toggle-mute" ? !state.muted : action == "mute");
  else if (action == "up" || action == "down") {
    int volume = settings.count("volume") ? std::stoi(settings["volume"]) : kVolumeDefault;
    volume = std::max(0, std::min(100, volume + (action == "up" ? kVolumeStep : -kVolumeStep)));
    settings["volume"] = std::to_string(volume);
    settings["muted"] = b(volume == 0);
  } else if (action == "ambient" || action == "ambient-on" || action == "ambient-off")
    settings["ambient"] = b(action == "ambient" ? !state.ambient : action == "ambient-on");
  else if (action.rfind("mode=", 0) == 0) {
    std::string mode = action.substr(5);
    if (!in_modes(mode)) throw std::invalid_argument("unknown sound mode " + mode);
    settings["mode"] = mode;
    settings["reason"] = "chosen in the installer";
    settings["muted"] = "0";
  } else throw std::invalid_argument("unknown sound control " + action);
  write_settings(dir + "/settings", settings);
  state.refresh();
  Client client(env);
  client.reload();
  if (action.rfind("mode=", 0) == 0 && state.mode != "off") ensure(env);
  if ((state.audible() && (action == "unmute" || action == "toggle-mute" || action == "up" || action == "down")) ||
      action.rfind("mode=", 0) == 0) {
    client.checked = 0.0;
    client.play("volume");
  }
  return state;
}

// ------------------------------------------------------------------ player

int player_pid(const std::string &dir) {
  std::ifstream f(dir + "/pid");
  long pid = 0;
  if (!(f >> pid) || pid <= 0) return 0;
  if (kill((pid_t)pid, 0) != 0 && errno != EPERM) return 0;
  return (int)pid;
}

namespace {

struct Device {
  std::string path, error;
  int fd = -1;
  bool open_device() {
    if (fd >= 0) return true;
    if (path.rfind("file:", 0) == 0) {
      fd = ::open(path.c_str() + 5, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
      if (fd < 0) { error = ("audio device unavailable: " + std::string(strerror(errno))).substr(0, 80); return false; }
      return true;
    }
    int f = ::open(path.c_str(), O_WRONLY | O_CLOEXEC);
    if (f < 0) { error = ("audio device unavailable: " + std::string(strerror(errno))).substr(0, 80); return false; }
    // OSS: SNDCTL_DSP_SETFRAGMENT, SETFMT (AFMT_S16_LE), CHANNELS (mono), SPEED; the same numbers on FreeBSD and Linux.
    struct Step { uint32_t req; int value; };
    const Step steps[4] = {{0xC004500Au, 0x0006000B}, {0xC0045005u, 0x10}, {0xC0045006u, 1}, {0xC0045002u, kRate}};
    for (auto &s : steps) {
      int v = s.value;
      if (ioctl(f, (unsigned long)s.req, &v) != 0 || (s.req == 0xC0045005u && v != 0x10) || (s.req == 0xC0045006u && v != 1)) {
        error = "audio device unavailable: device refuses the format";
        ::close(f);
        return false;
      }
    }
    fd = f;
    error.clear();
    return true;
  }
  bool write_all(const void *data, size_t n) {
    const char *p = static_cast<const char *>(data);
    while (n) {
      ssize_t w = ::write(fd, p, n);
      if (w < 0) { if (errno == EINTR) continue; return false; }
      p += w; n -= (size_t)w;
    }
    return true;
  }
  void close_device() { if (fd >= 0) ::close(fd); fd = -1; }
};

struct PlayerVoice { size_t offset = 0; Pcm samples; bool blip = false; };

class Player {
 public:
  Player(const Env &env, Cues &cues) : dir_(runtime_dir(env)), state_(env), cues_(cues) {
    state_.device_error.clear();
    device_.path = device_path(env);
    silent_since_ = last_message_ = monotonic_now();
  }
  void status(const std::string &mode, const std::string &reason = "") {
    Settings s{{"mode", mode}};
    if (!reason.empty()) s["reason"] = reason;
    write_settings(dir_ + "/status", s);
  }
  double gain() const {
    if (!state_.audible()) return 0.0;
    return std::pow(state_.volume / 100.0, 1.6) * (state_.mode == "quiet" ? 0.5 : 1.0);
  }
  // Returns false when the player should quit.
  bool handle(const std::string &data, double now) {
    last_message_ = now;
    if (data.find("\"blip\"") != std::string::npos) {
      // {"blip":[freq,ms,"wave",volume]}: a fixed shape, parsed by hand because the generic reader keeps no array elements.
      unsigned f, ms, v;
      char wave[8];
      if (sscanf(data.c_str(), "{\"blip\":[%u,%u,\"%7[a-z]\",%u]}", &f, &ms, wave, &v) != 4) return true;
      int blips = 0;
      for (auto &x : voices_) blips += x.blip;
      if (!state_.audible() || state_.mode != "on" || blips >= kBlipVoices || voices_.size() >= 12) return true;
      Pcm s = cues_.blip(f, ms, wave, v);
      if (!s.empty()) voices_.push_back({0, std::move(s), true});
      return true;
    }
    Json m;
    try { m = json_lite::parse(data); } catch (const std::exception &) { return true; }
    if (m.type != Json::Object) return true;
    if (m.find("reload")) { state_.refresh(); state_.device_error.clear(); }
    else if (m.find("quit")) return false;
    else if (const Json *a = m.find("ambient"); a && a->type == Json::Object) {
      auto num = [&](const char *k) {
        const Json *x = a->find(k);
        return x && x->type == Json::Float ? x->d : (x && x->type == Json::Int ? (double)x->i : 0.0);
      };
      ambient_.update(num("cpu"), num("disk"), num("net"), now);
    } else if (const Json *c = m.find("cue"); c && c->type == Json::String && cues_.has(c->s)) {
      if (!state_.audible() || voices_.size() >= 12) return true;  // never queue a backlog: drop rather than play late
      int step = 0;
      if (const Json *s = m.find("step"); s && s->type == Json::Int) step = (int)s->i;
      voices_.push_back({0, cues_.render(c->s, step), false});
    }
    return true;
  }
  Pcm mix(double now) {
    std::vector<double> block(kBlock, 0.0);
    for (auto &v : voices_) {
      size_t end = std::min(v.samples.size(), v.offset + (size_t)kBlock);
      for (size_t i = v.offset; i < end; i++) block[i - v.offset] += v.samples[i] / 32000.0;
      v.offset = end;
    }
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [](auto &v) { return v.offset >= v.samples.size(); }), voices_.end());
    if (state_.mode == "on" && state_.ambient) ambient_.fill(block, samples_, now);
    samples_ += kBlock;
    double g = gain();
    Pcm out(kBlock);
    for (int i = 0; i < kBlock; i++)
      out[(size_t)i] = (int16_t)(std::max(-1.0, std::min(1.0, std::tanh(block[(size_t)i] * g * 1.3) / 0.862)) * 32000);
    return out;
  }
  bool busy(double now) {
    if (!state_.audible()) { voices_.clear(); return false; }
    return !voices_.empty() || (state_.mode == "on" && state_.ambient && ambient_.active(now));
  }
  bool drain(int sock) {
    char buf[4096];
    for (;;) {
      ssize_t n = recv(sock, buf, sizeof buf, MSG_DONTWAIT);
      if (n < 0) return true;
      if (!handle(std::string(buf, (size_t)n), monotonic_now())) return false;
    }
  }
  int serve(int sock, std::optional<double> idle_exit) {
    status("on");
    double retry_at = 0;
    bool paced = device_.path.rfind("file:", 0) == 0;
    double file_started = monotonic_now();
    int64_t file_samples = 0;
    for (;;) {
      double now = monotonic_now();
      bool b = busy(now);
      double timeout = b && device_.fd >= 0 ? 0.0 : (b ? 0.05 : 1.0);
      fd_set rs;
      FD_ZERO(&rs);
      FD_SET(sock, &rs);
      timeval tv{(time_t)timeout, (suseconds_t)((timeout - std::floor(timeout)) * 1e6)};
      if (select(sock + 1, &rs, nullptr, nullptr, &tv) > 0 && !drain(sock)) return 0;
      now = monotonic_now();
      if (!busy(now)) {
        if (device_.fd >= 0 && now - silent_since_ > 2.0) device_.close_device();
        if (idle_exit && now - std::max(silent_since_, last_message_) > *idle_exit) return 0;
        continue;
      }
      silent_since_ = now;
      if (device_.fd < 0) {
        if (now < retry_at || !device_.open_device()) {
          if (now >= retry_at) { retry_at = now + 5.0; status("off", device_.error); }
          voices_.clear();  // without a device, cues are dropped, never delayed
          continue;
        }
        status("on");
      }
      bool ok = true;
      if (paced) {
        // A file stands in for /dev/dsp (tests, recordings): keep it in step with the wall clock, silence included.
        int64_t behind = (int64_t)((now - file_started) * kRate) - file_samples;
        if (behind > kBlock) {
          behind = std::min<int64_t>(behind, (int64_t)kRate * 600);
          std::vector<char> zeros((size_t)behind * 2, 0);
          ok = device_.write_all(zeros.data(), zeros.size());
          file_samples += behind;
        }
      }
      if (ok) {
        Pcm out = mix(now);
        ok = device_.write_all(out.data(), out.size() * 2);
      }
      if (ok) {
        if (paced) {
          file_samples += kBlock;
          std::this_thread::sleep_for(std::chrono::microseconds((int64_t)(1e6 * kBlock / kRate)));
        }
        continue;
      }
      device_.close_device();
      device_.error = ("audio write failed: " + std::string(strerror(errno))).substr(0, 80);
      status("off", device_.error);
      retry_at = now + 5.0;
      voices_.clear();
    }
  }

 private:
  std::string dir_;
  State state_;
  Cues &cues_;
  Device device_;
  std::vector<PlayerVoice> voices_;
  Ambient ambient_;
  int64_t samples_ = 0;
  double silent_since_, last_message_;
};

}  // namespace

int serve(const Env &env, std::optional<double> idle_exit) {
  std::string dir = runtime_dir(env);
  if (!mkdirs(dir)) return 0;
  std::string path = dir + "/sock";
  int sock = socket(AF_UNIX, SOCK_DGRAM, 0);
  if (sock < 0) return 0;
  sockaddr_un a{};
  a.sun_family = AF_UNIX;
  if (path.size() >= sizeof a.sun_path) { close(sock); return 0; }
  strcpy(a.sun_path, path.c_str());
  if (bind(sock, (sockaddr *)&a, sizeof a) != 0) {
    if (player_pid(dir)) { close(sock); return 0; }  // a live player owns it
    unlink(path.c_str());
    if (bind(sock, (sockaddr *)&a, sizeof a) != 0) { close(sock); return 0; }
  }
  chmod(path.c_str(), 0600);
  { std::ofstream(dir + "/pid") << getpid() << '\n'; }
  struct sigaction sa{};
  sa.sa_handler = [](int) {
    _exit(0);
  };
  sigaction(SIGTERM, &sa, nullptr);
  sigaction(SIGHUP, &sa, nullptr);
  Cues cues;
  cues.load(default_cues_path(env));
  int rc = 0;
  {
    Player player(env, cues);
    rc = player.serve(sock, idle_exit);
  }
  close(sock);
  unlink(path.c_str());
  unlink((dir + "/pid").c_str());
  return rc;
}

bool ensure(const Env &env, double idle_exit, const std::string &self_exe) {
  std::string dir = runtime_dir(env);
  auto r = resolve(env);
  if (r.first == "off") { write_settings(dir + "/status", {{"mode", "off"}, {"reason", r.second}}); return false; }
  if (!device_present(env)) { write_settings(dir + "/status", {{"mode", "off"}, {"reason", "no audio device"}}); return false; }
  if (player_pid(dir)) return true;
  std::string exe = self_exe.empty() ? get(env, "DAEMONARCHY_SOUND_BIN") : self_exe;
  if (exe.empty()) exe = kPlayerPath;   // a front end that is not the player itself (the dashboard, the first boot)
  pid_t pid = fork();
  if (pid < 0) return false;
  if (pid == 0) {
    setsid();
    int null = open("/dev/null", O_RDWR);
    if (null >= 0) { dup2(null, 0); dup2(null, 1); dup2(null, 2); }
    for (int fd = 3; fd < 256; fd++) close(fd);
    std::vector<std::string> store = {exe, "serve", "--idle-exit", std::to_string(idle_exit)};
    std::vector<char *> argv;
    for (auto &s : store) argv.push_back(s.data());
    argv.push_back(nullptr);
    std::vector<std::string> envs;
    for (auto &kv : env) envs.push_back(kv.first + "=" + kv.second);
    std::vector<char *> envp;
    for (auto &s : envs) envp.push_back(s.data());
    envp.push_back(nullptr);
    execve(exe.c_str(), argv.data(), envp.data());
    _exit(127);
  }
  double deadline = monotonic_now() + 0.5;
  while (monotonic_now() < deadline && access((dir + "/sock").c_str(), F_OK) != 0) usleep(20000);
  return true;
}

void stop(const Env &env) {
  int pid = player_pid(runtime_dir(env));
  if (pid) kill(pid, SIGTERM);
}

// ------------------------------------------------------------------ events

std::vector<Cue> cues_for(const Event &e) {
  if (e.kind == "stage-start") return {{"stage", std::nullopt}};
  if (e.kind == "stage-done") return {{"stage_done", std::nullopt}};
  if (e.kind == "packages") {
    std::vector<Cue> c = {{"tick", (int)e.current}};
    if (e.milestone) c.push_back({"milestone", std::nullopt});
    return c;
  }
  if (e.kind == "warning") return {{"net_fail", std::nullopt}};
  if (e.kind == "failed") return {{"error", std::nullopt}};
  if (e.kind == "done") return {{e.succeeded ? "fanfare" : "error", std::nullopt}};
  if (e.kind == "waiting") return {{"attract", std::nullopt}};
  return {};
}

static double norm(double value, double peak, double floor_) {
  peak = std::max(peak, floor_);
  if (!(value > 0)) return 0.0;
  return std::max(0.0, std::min(1.0, std::log1p(value / floor_) / std::log1p(peak / floor_)));
}

std::optional<std::array<double, 3>> ambient_levels(const ActivityValues *c, const std::map<std::string, double> &peaks) {
  if (!c) return std::nullopt;
  auto peak = [&](const char *k) { auto it = peaks.find(k); return it == peaks.end() ? 0.0 : it->second; };
  double sum = 0;
  for (double x : c->cores) sum += x;
  double cpu = c->cores.empty() ? 0.0 : sum / (double)c->cores.size();
  double disk = std::max(norm(c->disk_write, peak("disk_write"), 1 << 20), norm(c->disk_read, peak("disk_read"), 1 << 20));
  double net = norm(c->net_rx + c->net_tx, peak("net_rx") + peak("net_tx"), 64 << 10);
  return std::array<double, 3>{cpu, disk, net};
}

Director::Director(Client &client, Clock clock)
    : client_(client), clock_(std::move(clock)), last_tick_(-INFINITY), last_ambient_(-INFINITY) {
  last_keepalive_ = clock_();
}

void Director::cue(const Cue &c) {
  played.push_back(c.name);
  if (played.size() > 64) played.erase(played.begin());
  client_.play(c.name, c.step);
}

void Director::feed(const std::deque<Event> &events, bool done, const ActivityValues *activity,
                    const std::map<std::string, double> &peaks) {
  if (!seen_) {
    // A screen that starts late (or restarts) does not replay history, except a result that is already known.
    int64_t m = 0;
    for (auto &e : events) m = std::max(m, e.serial);
    seen_ = m;
    for (auto &e : events) if (e.kind == "done") for (auto &c : cues_for(e)) cue(c);
  }
  double now = clock_();
  for (auto &e : events) {
    if (e.serial <= *seen_) continue;
    seen_ = e.serial;
    for (auto &c : cues_for(e)) {
      if (c.name == "tick") {
        if (now - last_tick_ < 0.09) continue;  // a backlog of package lines is one blip, not a drum roll
        last_tick_ = now;
      }
      cue(c);
    }
  }
  if (now - last_keepalive_ >= 30.0) { last_keepalive_ = now; client_.keepalive(); }
  if (now - last_ambient_ >= 0.25 && !done) {
    last_ambient_ = now;
    if (auto l = ambient_levels(activity, peaks)) client_.ambient((*l)[0], (*l)[1], (*l)[2]);
  }
}

// ------------------------------------------------------------------ previews

std::string raw8k(const Pcm &samples) {
  std::vector<double> filtered;
  double y = 0, alpha = 1 - std::exp(-2 * M_PI * 3400 / kRate);
  for (auto v : samples) { y += alpha * (v / 32768.0 - y); filtered.push_back(y); }
  std::string out;
  double step = (double)kRate / 8000, position = 0;
  while (position < (double)filtered.size() - 1) {
    size_t i = (size_t)position;
    double frac = position - (double)i, value = filtered[i] * (1 - frac) + filtered[i + 1] * frac;
    out.push_back((char)std::max(0, std::min(255, (int)(128 + value * 127))));
    position += step;
  }
  return out;
}

void write_wav(const std::string &path, const Pcm &samples) {
  std::ofstream f(path, std::ios::binary);
  auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; i++) f.put((char)(v >> (8 * i))); };
  auto u16 = [&](uint16_t v) { f.put((char)v); f.put((char)(v >> 8)); };
  uint32_t bytes = (uint32_t)samples.size() * 2;
  f.write("RIFF", 4); u32(36 + bytes); f.write("WAVEfmt ", 8);
  u32(16); u16(1); u16(1); u32(kRate); u32(kRate * 2); u16(2); u16(16);
  f.write("data", 4); u32(bytes);
  for (auto s : samples) u16((uint16_t)s);
}

std::vector<std::string> preview(const std::string &directory, Cues &cues) {
  mkdirs(directory);
  std::vector<std::string> written;
  for (auto &name : cues.names()) {
    std::string p = directory + "/" + name + ".wav";
    write_wav(p, cues.render(name, 0));
    written.push_back(p);
  }
  Pcm gap((size_t)(kRate * 0.45), 0), tour;
  auto add = [&](const Pcm &p) { tour.insert(tour.end(), p.begin(), p.end()); };
  for (const char *n : {"boot", "select", "whoosh", "net_ok", "net_ok", "net_fail", "net_ok", "whoosh", "warn", "commit", "stage", "stage_done", "stage"}) {
    add(cues.render(n)); add(gap);
  }
  for (int i = 60; i < 100; i++) {
    add(cues.render("tick", i));
    add(Pcm((size_t)(kRate * 0.08), 0));
    if (i == 99) add(cues.render("milestone"));
  }
  for (const char *n : {"stage_done", "attract", "stage", "stage_done", "fanfare", "error", "greeting"}) { add(gap); add(cues.render(n)); }
  write_wav(directory + "/tour.wav", tour);
  written.push_back(directory + "/tour.wav");
  Ambient amb;
  Pcm out;
  int64_t pos = 0;
  const double seconds = 12.0;
  while (pos < seconds * kRate) {
    double t = (double)pos / kRate;
    double rise = std::max(0.0, std::min(1.0, (t - 1.0) / 2.0)) * std::max(0.0, std::min(1.0, (11.0 - t) / 1.5));
    amb.update(0.6 * rise, rise * (t < 7 ? 0.9 : 0.3), rise * (t < 5 ? 0.0 : 0.8), t);
    std::vector<double> block(1024, 0.0);
    amb.fill(block, pos, t);
    for (double v : block) out.push_back((int16_t)(std::max(-1.0, std::min(1.0, std::tanh(v * 1.3) / 0.862)) * 32000 * 0.7));
    pos += 1024;
  }
  write_wav(directory + "/ambient.wav", out);
  written.push_back(directory + "/ambient.wav");
  return written;
}

}  // namespace dainstall::sound
