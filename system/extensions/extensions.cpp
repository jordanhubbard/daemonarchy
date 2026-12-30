// SPDX-License-Identifier: BSD-2-Clause
#include "extensions.hpp"

#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <regex>
#include <thread>

#include "windows.hpp"

namespace daeext {

using namespace davisual;
using davisual::plugin::Plugin;

static const std::vector<std::string> CATEGORY_ORDER = {"Games", "Tools", "Visuals"};
static std::string getenv_or(const std::map<std::string, std::string>& env, const std::string& k, const std::string& d = "") {
  auto it = env.find(k);
  return it == env.end() ? d : it->second;
}
static double mono() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static bool exists(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }
static bool is_file(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode); }

Settings Settings::from_env(const std::map<std::string, std::string>& env) {
  Settings s;
  s.share = getenv_or(env, "ISO_SHARE", s.share);
  s.cache = getenv_or(env, "DAEMONARCHY_EXTENSIONS_CACHE", s.cache);
  s.preempt = getenv_or(env, "DAEMONARCHY_GAMES_PREEMPT", s.preempt);
  return s;
}

std::string human(long size) {
  if (size >= 1024) { char b[32]; std::snprintf(b, sizeof b, "%.1f KB", static_cast<double>(size) / 1024); return b; }
  return std::to_string(size) + " B";
}

std::vector<std::string> wrap(const std::string& text, size_t width) {
  std::vector<std::string> lines;
  std::string line;
  std::string word;
  std::vector<std::string> words;
  for (char c : text + " ") {
    if (std::isspace(static_cast<unsigned char>(c))) { if (!word.empty()) words.push_back(word); word.clear(); } else word += c;
  }
  for (auto& w : words) {
    if (line.size() + w.size() + 1 > width) { lines.push_back(line); line = w; }
    else line = line.empty() ? w : line + " " + w;
  }
  if (!line.empty()) lines.push_back(line);
  return lines;
}

static std::string pad(const std::string& s, size_t width) {
  size_t n = utf32(s).size();
  return n >= width ? s : s + std::string(width - n, ' ');
}
static std::string clip(const std::string& s, int width) {
  std::u32string u = utf32(s);
  if (width < 0) width = 0;
  if (u.size() > static_cast<size_t>(width)) u.resize(static_cast<size_t>(width));
  return utf8(u);
}

// ---- the feed
std::string feed_tag(const Settings& s, const std::string& machine_in, const std::string& release_in) {
  bool ok = false;
  std::string text = slurp(s.share + "/version", &ok);
  if (!ok) return "";
  size_t a = text.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  std::string version = text.substr(a, text.find_first_of(" \t\r\n", a) - a);
  std::string machine = machine_in, release = release_in;
  struct utsname u;
  if ((machine.empty() || release.empty()) && uname(&u) == 0) { if (machine.empty()) machine = u.machine; if (release.empty()) release = u.release; }
  std::string arch = machine == "x86_64" || machine == "amd64" ? "amd64" : machine == "arm64" || machine == "aarch64" ? "aarch64" : "";
  if (arch.empty()) return "";
  std::string major = release.substr(0, release.find('.'));
  std::string tag = "extensions-" + major + "-" + arch + "-" + version;
  return feed_name_ok(tag) ? tag : "";
}

Feed::Feed(const Settings& s, const std::map<std::string, std::string>& env) : settings(s) {
  tag = feed_tag(s);
  pubkey = s.share + "/daemonarchy.pub";
  base = getenv_or(env, "DAEMONARCHY_EXTENSIONS_URL");
  if (base.empty() && !tag.empty()) {
    bool ok = false;
    std::string err, repo;
    Json j;
    std::string text = slurp(s.share + "/extensions.json", &ok);
    if (ok && Json::parse(text, &j, &err) && j.is_object()) repo = j.get("repository").str();
    if (std::regex_match(repo, std::regex("^[A-Za-z0-9._-]{1,39}/[A-Za-z0-9._-]{1,100}$"))) base = "https://github.com/" + repo + "/releases/download/" + tag;
  }
  while (!base.empty() && base.back() == '/') base.pop_back();
}

std::string Feed::unavailable() const {
  if (tag.empty()) return "This image has no release version, so there is no extension feed for it.";
  if (!is_file(pubkey)) return "This image has no pinned repository key, so extensions cannot be verified and are unavailable.";
  if (base.empty()) return "No extension feed is configured for this image.";
  return "";
}

static void mkdirs(const std::string& path) {
  for (size_t i = 1; i <= path.size(); ++i)
    if (i == path.size() || path[i] == '/') mkdir(path.substr(0, i).c_str(), 0755);
}

Json Feed::index(Trace& trace) const {
  std::string dir = settings.cache + "/index";
  mkdirs(dir);
  std::string path = dir + "/" + INDEX_NAME;
  fetch(base + "/" + INDEX_NAME, path, MAX_INDEX_BYTES, &trace, "", 10);
  fetch(base + "/" + INDEX_NAME + ".sig", path + ".sig", 4096, &trace, "", 10);
  auto started = std::chrono::steady_clock::now();
  struct Done {
    Trace& t; std::chrono::steady_clock::time_point s;
    ~Done() { Json f = Json::object(); f["name"] = INDEX_NAME; f["dur_us"] = static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - s).count()); t.event("ext_verify", f); }
  } done{trace, started};
  return verified_index(path, pubkey, tag);
}

Plugin Feed::obtain(const Json& entry, Trace& trace) const {
  const Json& info = entry.get("bundle");
  std::string file = info.get("file").as_string(), dir = settings.cache + "/bundles";
  mkdirs(dir);
  std::string path = dir + "/" + file;
  struct Leftovers { std::string p; ~Leftovers() { unlink(p.c_str()); unlink((p + ".sig").c_str()); } } leftovers{path};
  fetch(base + "/" + file, path, static_cast<long>(info.get("bytes").as_int()), &trace, "", 30);
  fetch(base + "/" + file + ".sig", path + ".sig", 4096, &trace, "", 30);
  auto started = std::chrono::steady_clock::now();
  std::string raw = verify_bundle(path, entry, pubkey);
  mkdirs(installed_root());
  extract(raw, entry, installed_root());
  davisual::plugin::write_index(installed_root());
  Json f = Json::object();
  f["name"] = file; f["bytes"] = info.get("raw_bytes");
  f["dur_us"] = static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - started).count());
  trace.event("ext_verify", f);
  davisual::plugin::Registry registry(installed_root());
  std::string id = entry.get("id").as_string();
  auto it = registry.plugins.find(id);
  if (it == registry.plugins.end()) {
    auto r = registry.refused.find(id);
    throw BundleError(id + ": " + (r == registry.refused.end() ? "was not loaded" : r->second));
  }
  return it->second;
}

std::string games_root(const std::map<std::string, std::string>& env) {
  auto it = env.find("DAEMONARCHY_GAMES_ROOT");
  return it != env.end() && !it->second.empty() ? it->second : "/usr/local/share/daemonarchy-games";
}

std::vector<Row> game_rows(const davisual::plugin::Registry& registry) {
  std::vector<Row> rows;
  for (const auto& p : registry.list("game")) {
    Row r;
    r.id = p.id; r.name = p.name; r.description = p.description; r.category = "games"; r.type = p.type;
    r.cached = true;
    r.size = ""; r.unpacked = ""; r.source = "installed with the system"; r.network = "no network needed";
    r.min_size = p.min_size;
    r.capabilities = p.capabilities;
    rows.push_back(r);
  }
  return rows;
}

std::map<std::string, Plugin> cached_plugins(const Settings& s) {
  std::string root = s.cache + "/installed";
  struct stat st;
  if (stat(root.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) return {};
  return davisual::plugin::Registry(root).plugins;
}

std::vector<Row> catalog(const Feed& feed, Trace& trace, std::string* notice) {
  auto have = cached_plugins(feed.settings);
  std::vector<Row> rows;
  notice->clear();
  std::string problem = feed.unavailable();
  Json index;
  bool got = false;
  const char* off = std::getenv("DAEMONARCHY_GAMES");
  if (!problem.empty()) *notice = problem;
  else if (!(off && std::string(off) == "off")) {
    try { index = feed.index(trace); got = true; }
    catch (const Unreachable&) { *notice = "No network, so the feed cannot be listed. Extensions already downloaded are shown. Configure the network from the installer options, then open Extensions again."; }
    catch (const BundleError& e) { *notice = std::string("The extension feed was refused and nothing from it will run: ") + e.what(); }
  }
  if (got) {
    for (auto& entry : index.get("extensions").arr()) {
      std::string id = entry.get("id").as_string();
      auto it = have.find(id);
      bool ok = it != have.end() && it->second.version == entry.get("version").as_string();
      Row r;
      r.id = id; r.name = entry.get("name").as_string(); r.description = entry.get("description").str(); r.category = entry.get("category").str();
      r.type = entry.get("type").str(); r.entry = entry; r.cached = ok;
      r.size = human(static_cast<long>(entry.get("bundle").get("bytes").as_int())); r.unpacked = human(static_cast<long>(entry.get("bundle").get("raw_bytes").as_int()));
      r.source = ok ? "already downloaded" : "GitHub release " + feed.tag;
      r.network = ok ? "cached" : "download";
      if (entry.has("min_size")) r.min_size = {static_cast<int>(entry.get("min_size").arr()[0].as_int()), static_cast<int>(entry.get("min_size").arr()[1].as_int())};
      for (auto& c : entry.get("capabilities").arr()) r.capabilities.push_back(c.str());
      rows.push_back(r);
    }
  } else {
    for (auto& kv : have) {
      Row r;
      r.id = kv.first; r.name = kv.second.name; r.description = kv.second.description;
      r.category = category_of(kv.second.type).empty() ? "Tools" : category_of(kv.second.type);
      r.type = kv.second.type; r.cached = true; r.size = "cached"; r.source = "already downloaded"; r.network = "cached";
      r.min_size = kv.second.min_size; r.capabilities = kv.second.capabilities;
      rows.push_back(r);
    }
  }
  auto rank = [](const Row& r) { auto it = std::find(CATEGORY_ORDER.begin(), CATEGORY_ORDER.end(), r.category); return it == CATEGORY_ORDER.end() ? 9 : static_cast<int>(it - CATEGORY_ORDER.begin()); };
  std::stable_sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) { return rank(a) != rank(b) ? rank(a) < rank(b) : a.name < b.name; });
  return rows;
}

// ---- the menu
Menu::Menu(std::vector<Row> r, std::string n, const std::string& category) : rows(std::move(r)), notice(std::move(n)) {
  title = "Extensions";
  min_size = std::make_pair(60, 16);
  for (size_t i = 0; i < rows.size(); ++i) {
    std::string a = rows[i].category, b = category;
    std::transform(a.begin(), a.end(), a.begin(), ::tolower); std::transform(b.begin(), b.end(), b.begin(), ::tolower);
    if (!category.empty() && a == b) { index = i; break; }
  }
}

void Menu::update(double dt, Context& ctx, const std::vector<std::string>& actions) {
  age += dt;
  if (rows.empty()) return;
  for (auto& action : actions) {
    if (action == "up") { index = (index + rows.size() - 1) % rows.size(); ctx.audio->cue("click"); }
    else if (action == "down") { index = (index + 1) % rows.size(); ctx.audio->cue("click"); }
    else if (action == "select" || action == "fire") {
      const Row& row = rows[index];
      auto need = row.min_size;
      if ((need.first || need.second) && (ctx.width() < need.first || ctx.height() < need.second)) {
        notice = row.name + " needs a terminal of at least " + std::to_string(need.first) + "x" + std::to_string(need.second) + "; this one is " +
                 std::to_string(ctx.width()) + "x" + std::to_string(ctx.height()) + ".";
        continue;
      }
      ctx.audio->cue("select");
      chosen = static_cast<int>(index);
      done = true;
    }
  }
}

void Menu::draw(Canvas& canvas, Context& ctx) {
  int width = canvas.width;
  gradient_text(canvas, std::max(0, (width - 21) / 2), 1, "DAEMONARCHY EXTENSIONS", LOGO, ctx.reduced() ? 0.0 : age * 0.1);
  canvas.put(2, 3, "Optional extras, downloaded when you choose them. The installation keeps running.", Style(GRAY));
  canvas.put(2, 5, "  " + pad("NAME", 14) + pad("SIZE", 10) + pad("NETWORK", 10) + "DESCRIPTION", Style(DIM, std::nullopt, true));
  int row_y = 6;
  std::string category;
  for (size_t position = 0; position < rows.size(); ++position) {
    const Row& row = rows[position];
    if (row.category != category) {
      category = row.category;
      canvas.put(2, row_y, std::string(ctx.glyphs.unicode ? "── " : "-- ") + category, Style(CYAN, std::nullopt, true));
      ++row_y;
    }
    bool selected = position == index;
    std::string marker = selected ? (ctx.glyphs.unicode ? "▶ " : "> ") : "  ";
    Style style = selected ? Style(WHITE, std::nullopt, true) : Style(GRAY);
    canvas.put(2, row_y, clip(marker + pad(row.name, 14) + pad(row.size, 10) + pad(row.network, 10) + row.description, width - 4), style);
    ++row_y;
  }
  if (!rows.empty()) {
    const Row& row = rows[index];
    std::string network = row.network == "download" ? "needed to download " + row.size + " (" + row.unpacked + " unpacked); it is verified before it runs" : "not needed: already downloaded and verified";
    std::string caps;
    for (auto& c : row.capabilities) caps += (caps.empty() ? "" : ", ") + c;
    std::vector<std::string> detail = {"Source:  " + row.source, "Network: " + network,
                                       "Runs in: its own window; needs " + std::to_string(row.min_size.first) + "x" + std::to_string(row.min_size.second) + "; capabilities " + caps};
    for (size_t i = 0; i < detail.size(); ++i) canvas.put(2, canvas.height - 9 + static_cast<int>(i), clip(detail[i], width - 4), Style(GRAY));
  } else {
    canvas.put(2, 8, "Nothing is available.", Style(GRAY));
  }
  auto lines = wrap(notice, static_cast<size_t>(std::max(10, width - 6)));
  for (size_t i = 0; i < lines.size() && i < 4; ++i) canvas.put(2, canvas.height - 5 + static_cast<int>(i), lines[i], Style(YELLOW, std::nullopt, true));
  canvas.put(2, canvas.height - 1, "Up/Down choose   Return run   q leave", Style(GRAY));
}

// ---- sound
static const std::map<std::string, std::string> CUE_MAP = {{"click", "click"}, {"select", "select"}, {"blip", "tick"}, {"laser", "game_laser"}, {"hit", "game_hit"},
    {"explode", "game_explode"}, {"bounce", "game_bounce"}, {"pickup", "game_pickup"}, {"levelup", "game_levelup"}, {"gameover", "game_gameover"}, {"win", "game_win"}};
static const std::vector<std::string> MAJOR = {"boot", "fanfare", "error", "warn", "commit", "net_ok", "net_fail", "stage", "stage_done", "greeting", "volume"};

static std::map<std::string, std::string> read_settings(const std::string& path) {
  std::map<std::string, std::string> v;
  bool ok = false;
  std::string text = slurp(path, &ok, 4096);
  if (!ok) return v;
  size_t pos = 0;
  int lines = 0;
  while (pos < text.size() && lines++ < 32) {
    size_t nl = text.find('\n', pos);
    std::string line = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
    size_t eq = line.find('=');
    if (eq != std::string::npos) {
      auto trim = [](std::string s) { size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r"); return a == std::string::npos ? std::string() : s.substr(a, b - a + 1); };
      v[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
    if (nl == std::string::npos) break;
    pos = nl + 1;
  }
  return v;
}

SoundAudio::SoundAudio(const std::map<std::string, std::string>& env) {
  std::string base = getenv_or(env, "DAEMONARCHY_SOUND_DIR");
  if (base.empty()) base = getenv_or(env, "TMPDIR", "/tmp") + "/daemonarchy-sound-" + std::to_string(getuid());
  dir_ = base;
  forced_ = getenv_or(env, "DAEMONARCHY_SOUND");
  std::transform(forced_.begin(), forced_.end(), forced_.begin(), ::tolower);
  budget_at_ = mono();
  refresh();
}
SoundAudio::~SoundAudio() { if (fd_ >= 0) ::close(fd_); }

void SoundAudio::refresh() {
  checked_ = mono();
  auto s = read_settings(dir_ + "/settings");
  auto in = [](const std::string& m) { return m == "on" || m == "quiet" || m == "off"; };
  mode_ = in(forced_) ? forced_ : in(s["mode"]) ? s["mode"] : "on";
  volume_ = 70;
  if (!s["volume"].empty() && std::all_of(s["volume"].begin(), s["volume"].end(), ::isdigit)) volume_ = std::min(100, std::atoi(s["volume"].c_str()));
  muted_ = s["muted"] == "1";
  auto st = read_settings(dir_ + "/status");
  device_error_ = st["mode"] == "off" && !st["reason"].empty();
}
bool SoundAudio::audible() const { return mode_ != "off" && !muted_ && volume_ > 0 && !device_error_; }

bool SoundAudio::send(const std::string& json) {
  if (fd_ < 0) {
    fd_ = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (fd_ < 0) return false;
  }
  sockaddr_un a;
  std::memset(&a, 0, sizeof a);
  a.sun_family = AF_UNIX;
  std::string path = dir_ + "/sock";
  if (path.size() >= sizeof a.sun_path) return false;
  std::strcpy(a.sun_path, path.c_str());
  std::string data = json.substr(0, 2048);
  return sendto(fd_, data.data(), data.size(), MSG_DONTWAIT, reinterpret_cast<sockaddr*>(&a), sizeof a) >= 0;
}

bool SoundAudio::play(const std::string& name) {
  auto it = CUE_MAP.find(name);
  if (it == CUE_MAP.end()) return false;
  if (mono() - checked_ > 1.0) refresh();
  if (!audible()) return false;
  if (mode_ == "quiet" && std::find(MAJOR.begin(), MAJOR.end(), it->second) == MAJOR.end()) return false;
  Json m = Json::object();
  m["cue"] = it->second;
  return send(m.dump());
}
bool SoundAudio::tone(double freq, double ms, const std::string& wave, double volume) {
  if (wave != "sq" && wave != "tri" && wave != "noise") return false;
  if (mono() - checked_ > 1.0) refresh();
  if (!audible() || mode_ != "on") return false;
  double now = mono();
  budget_ = std::min(8.0, budget_ + (now - budget_at_) * 20);
  budget_at_ = now;
  if (budget_ < 1.0) return false;
  budget_ -= 1.0;
  Json b = Json::array();
  b.push(static_cast<long long>(std::max(30.0, std::min(8000.0, freq))));
  b.push(static_cast<long long>(std::max(5.0, std::min(400.0, ms))));
  b.push(wave);
  b.push(static_cast<long long>(std::max(0.0, std::min(100.0, volume * 100))));
  Json m = Json::object();
  m["blip"] = b;
  return send(m.dump());
}

// ---- running
namespace {
class Busy : public Scene {
 public:
  Busy(std::string t, std::atomic<bool>* finished) : text(std::move(t)), finished_(finished) { min_size = std::nullopt; }
  void update(double dt, Context&, const std::vector<std::string>&) override { age += dt; done = finished_->load(); }
  void draw(Canvas& canvas, Context&) override {
    std::string t = text + std::string(static_cast<size_t>(1 + static_cast<int>(age * 3) % 3), '.');
    canvas.put(std::max(0, (canvas.width - static_cast<int>(utf32(t).size())) / 2), canvas.height / 2, t, Style(WHITE, std::nullopt, true));
  }
  std::vector<std::string> plain_lines(Context&) override { return {text}; }
  std::string text;
  double age = 0;

 private:
  std::atomic<bool>* finished_;
};

// True while this tmux window is the one being shown; checked twice a second.
struct Visibility {
  std::string pane;
  bool visible = true;
  double checked = 0;
  explicit Visibility(const std::map<std::string, std::string>& env) : pane(getenv_or(env, "TMUX_PANE")) {}
  bool suspended() {
    if (pane.empty()) return false;
    double now = mono();
    if (now - checked >= 0.5) {
      checked = now;
      auto r = run_capture({"tmux", "display-message", "-p", "-t", pane, "#{window_active}"}, 1);
      visible = !(r.first == 0 && r.second == "0");
    }
    return !visible;
  }
};

void say(const std::string& s) { std::cout << s << "\n" << std::flush; }
std::string dir_of(const std::string& p) { size_t k = p.rfind('/'); return k == std::string::npos ? "." : p.substr(0, k); }

struct Session {
  const std::map<std::string, std::string>& env;
  Settings settings;
  std::string self;
  Capabilities caps;
  Visibility visibility;
  std::shared_ptr<SoundAudio> audio;
  FdSource source{0};
  RunOptions options;
  Session(const std::map<std::string, std::string>& e, const Settings& s, const std::string& self_path)
      : env(e), settings(s), self(self_path), caps(detect(e, 1)), visibility(e), audio(std::make_shared<SoundAudio>(e)) {
    options.audio = audio;
    std::string pre = s.preempt;
    options.preempt = [pre] { return exists(pre); };
    options.suspended = [this] { return visibility.suspended(); };
    options.size = [] { return terminal_size(1); };
  }
  std::string child() const { return dir_of(self) + "/daemonarchy-plugin-child"; }

  RunResult run_here(const Plugin& p) {
    RunOptions o = options;
    return davisual::plugin::run_plugin(p, caps, std::cout, source, o, child());
  }

  // Give the extension its own window: tmux new-window when available, else this terminal. "" means it ran and ended;
  // the pointer form of the original's None (preempted) is signalled by *preempted.
  std::string launch(const Plugin& p, bool* preempted) {
    *preempted = false;
    Env wenv(env.begin(), env.end());
    auto backend = windows::choose_backend(caps, wenv, "tmux", dir_of(self) + "/daemonarchy-window-view");
    if (auto* tmux = dynamic_cast<windows::TmuxBackend*>(backend.get())) {
      std::map<std::string, std::string> pass;
      for (const char* k : {"ISO_SHARE", "DAEMONARCHY_EXTENSIONS_CACHE", "DAEMONARCHY_GAMES_PREEMPT", "DAEMONARCHY_COLOR", "DAEMONARCHY_CONSOLE", "DAEMONARCHY_SOUND", "DAEMONARCHY_REDUCED_MOTION", "DAEMONARCHY_GAMES"}) {
        auto it = env.find(k);
        if (it != env.end()) pass[k] = it->second;
      }
      if (!tmux->spawn(p.name, {self, "run", p.id}, pass).empty())
        return p.name + " is open in its own window (C-b w lists windows, C-b 0 returns to the progress screen).";
    }
    RunResult result = run_here(p);
    if (result.reason == "preempted" || result.reason == "eof") { *preempted = true; return ""; }
    return result.failure.empty() ? "" : p.name + " stopped: " + result.failure + ".";
  }

  // Download and verify in a worker thread while the screen says so. Returns the plugin (id empty if none) and a notice;
  // *preempted is set when the installation needed the screen.
  Plugin obtain(const Feed& feed, const Row& row, Trace& trace, std::string* notice, bool* preempted) {
    Plugin out;
    std::atomic<bool> finished{false};
    std::string problem;
    std::thread worker([&] {
      try { out = feed.obtain(row.entry, trace); }
      catch (const Unreachable&) { problem = "No network: " + row.name + " could not be downloaded. Nothing was run."; }
      catch (const BundleError& e) { problem = row.name + " was refused and did not run: " + e.what(); }
      finished = true;
    });
    Busy scene("Downloading and verifying " + row.name + " (" + row.size + ")", &finished);
    RunOptions o = options;
    o.fps = 10;
    RunResult r = run_scene(scene, caps, std::cout, source, o);
    worker.join();
    *preempted = r.reason == "preempted";
    *notice = problem;
    return out;
  }
};

int stop_message(const RunResult& r) {
  if (r.reason == "preempted") say("The installation needs your attention; extensions have stopped.");
  return 0;
}

// The games installed with the system: a menu of them (or one by id), each run in this terminal. No feed, no network, no installer.
int play_games(const std::map<std::string, std::string>& env, const std::string& self, const std::string& which) {
  using davisual::plugin::Registry;
  std::string root = games_root(env);
  Registry registry(root);
  if (registry.plugins.empty()) { say("No games are installed in " + root + "."); return 1; }
  Capabilities caps = detect(env, 1);
  if (caps.plain || !isatty(0)) {   // nothing to draw on: say what there is
    for (auto& kv : registry.plugins) say(kv.first + "\t" + kv.second.name + "\t" + kv.second.description);
    return 0;
  }
  Settings settings = Settings::from_env(env);
  Session session(env, settings, self);
  Raw raw(0);
  if (!which.empty()) {
    auto it = registry.plugins.find(which);
    if (it == registry.plugins.end()) { say("There is no game called " + which + "."); return 2; }
    session.options.preempt = nullptr;
    return stop_message(session.run_here(it->second));
  }
  session.options.preempt = nullptr;
  auto rows = game_rows(registry);
  std::string notice;
  for (;;) {
    Menu menu(rows, notice, "games");
    RunOptions o = session.options;
    o.fps = 15;
    RunResult result = run_scene(menu, session.caps, std::cout, session.source, o);
    if (result.reason != "done" || menu.chosen < 0) return 0;
    const Row& row = rows[static_cast<size_t>(menu.chosen)];
    RunResult played = session.run_here(registry.plugins.at(row.id));
    notice = played.failure.empty() ? "" : row.name + " stopped: " + played.failure + ".";
  }
}

}  // namespace

int run_main(const std::vector<std::string>& args, const std::map<std::string, std::string>& env, const std::string& self) {
  std::string command = args.size() > 1 ? args[1] : "menu";
  if (command != "menu" && command != "run" && command != "list" && command != "games") {
    std::cerr << "usage: daemonarchy-extensions menu [category] | run ID | list | games [ID]\n";
    return 2;
  }
  std::string argument = args.size() > 2 ? args[2] : "";
  if (command == "games") {
    if (getenv_or(env, "DAEMONARCHY_GAMES") == "off") { say("Games are turned off (DAEMONARCHY_GAMES=off)."); return 0; }
    return play_games(env, self, argument);
  }
  Settings settings = Settings::from_env(env);
  Feed feed(settings, env);
  Trace trace;
  if (command == "list") {
    std::string notice;
    for (auto& row : catalog(feed, trace, &notice)) say(row.id + "\t" + row.category + "\t" + row.name + "\t" + row.size + "\t" + row.network + "\t" + row.source + "\t" + row.description);
    if (!notice.empty()) std::cerr << notice << "\n";
    return 0;
  }
  if (getenv_or(env, "DAEMONARCHY_GAMES") == "off") { say("Extensions are turned off (DAEMONARCHY_GAMES=off)."); return 0; }
  Capabilities caps = detect(env, 1);
  if (caps.plain || !isatty(0)) { say("Extensions need an interactive color terminal."); return 0; }
  if (exists(settings.preempt)) { say("The installation needs your attention; extensions are not available right now."); return 0; }
  if (nice(19) == -1) {}  // an extension must never compete with the installation for CPU
  if (command == "run") {
    auto have = cached_plugins(settings);
    auto it = have.find(argument);
    if (it == have.end()) { say(argument + " has not been downloaded and verified; open the Extensions menu to get it."); return 2; }
    Raw raw(0);
    Session session(env, settings, self);
    return stop_message(session.run_here(it->second));
  }
  say("Checking the extension feed...");
  Session session(env, settings, self);
  Raw raw(0);
  std::string notice;
  auto rows = catalog(feed, trace, &notice);
  for (;;) {
    Menu menu(rows, notice, argument);
    RunOptions o = session.options;
    o.fps = 15;
    RunResult result = run_scene(menu, session.caps, std::cout, session.source, o);
    if (result.reason != "done" || menu.chosen < 0) return stop_message(result);
    Row& row = rows[static_cast<size_t>(menu.chosen)];
    Plugin chosen;
    bool have_plugin = false;
    if (row.cached) {
      auto cached = cached_plugins(settings);
      auto it = cached.find(row.id);
      if (it != cached.end()) { chosen = it->second; have_plugin = true; }
    }
    if (!have_plugin) {
      std::string problem;
      bool preempted = false;
      chosen = session.obtain(feed, row, trace, &problem, &preempted);
      if (chosen.id.empty()) {
        if (preempted) { RunResult p; p.reason = "preempted"; return stop_message(p); }
        notice = problem;
        continue;
      }
      row.cached = true; row.network = "cached"; row.source = "already downloaded";
    }
    bool preempted = false;
    std::string launched = session.launch(chosen, &preempted);
    if (preempted) { RunResult p; p.reason = "preempted"; return stop_message(p); }
    notice = launched;
  }
}

}  // namespace daeext
