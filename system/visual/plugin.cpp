// SPDX-License-Identifier: BSD-2-Clause
#include "plugin.hpp"
#include "windows.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <sstream>

#include "system/farmd-cpp/sha256.hpp"

namespace davisual {
namespace plugin {

using farmd::Json;

const char* const SCHEMA = "daemonarchy/extension@1";
const char* const INDEX_SCHEMA = "daemonarchy/visual-plugin-index@1";
static const std::vector<std::string> TYPES = {"game", "tool", "animation", "visualizer"};
static const std::vector<std::string> CAPABILITIES = {"draw", "input", "audio", "window"};
constexpr size_t MAX_REPLY = 1 << 20;

bool Plugin::has(const std::string& c) const { return std::find(capabilities.begin(), capabilities.end(), c) != capabilities.end(); }

namespace {
bool matches(const std::string& s, const char* re) { return std::regex_match(s, std::regex(re)); }
bool is_int(const Json& j) { return j.is_int(); }
bool read_file(const std::string& path, std::string* out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  std::stringstream ss;
  ss << in.rdbuf();
  *out = ss.str();
  return true;
}
bool is_link(const std::string& path) {
  struct stat st;
  return lstat(path.c_str(), &st) == 0 && S_ISLNK(st.st_mode);
}
bool is_dir(const std::string& path) {
  struct stat st;
  return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
bool is_file(const std::string& path) {
  struct stat st;
  return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}
std::string real_path(const std::string& p) {
  char buf[4096];
  return realpath(p.c_str(), buf) ? std::string(buf) : p;
}
std::string file_sha(const std::string& path, bool* ok) { return farmd::sha256_file_hex(path, ok); }
std::vector<std::string> sorted_names(const std::string& dir) {
  std::vector<std::string> names;
  if (DIR* d = opendir(dir.c_str())) {
    while (dirent* e = readdir(d)) {
      std::string n = e->d_name;
      if (n != "." && n != "..") names.push_back(n);
    }
    closedir(d);
  }
  std::sort(names.begin(), names.end());
  return names;
}
}  // namespace

std::vector<std::string> check_manifest(const Json& m) {
  std::vector<std::string> problems;
  if (!m.is_object()) return {"manifest is not an object"};
  if (!m.get("schema").is_string() || m.get("schema").as_string() != SCHEMA) problems.push_back("wrong schema");
  if (!m.get("id").is_string() || !matches(m.get("id").as_string(), "^[a-z][a-z0-9-]{1,31}$")) problems.push_back("bad id");
  for (const char* key : {"name", "version"})
    if (!m.get(key).is_string() || m.get(key).as_string().empty() || m.get(key).as_string().size() > 64) problems.push_back(std::string("bad ") + key);
  if (!m.get("type").is_string() || std::find(TYPES.begin(), TYPES.end(), m.get("type").as_string()) == TYPES.end()) problems.push_back("bad type");
  if (!m.get("api").is_string() || !compatible(m.get("api").as_string()))
    problems.push_back("needs SDK API " + (m.get("api").is_string() ? "'" + m.get("api").as_string() + "'" : std::string("None")));
  if (m.get("entry").is_string() && m.get("entry").as_string().size() > 3 && m.get("entry").as_string().substr(m.get("entry").as_string().size() - 3) == ".py")
    problems.push_back("Python extensions are no longer supported (extension API 2.0 entries are Lua)");
  else if (!m.get("entry").is_string() || !matches(m.get("entry").as_string(), "^[A-Za-z0-9_][A-Za-z0-9_.-]{0,63}\\.lua$"))
    problems.push_back("bad entry name");
  if (!m.get("entry_sha256").is_string() || !matches(m.get("entry_sha256").as_string(), "^[0-9a-f]{64}$")) problems.push_back("bad entry_sha256");
  const Json& caps = m.get("capabilities");
  bool caps_ok = caps.is_array() && !caps.arr().empty();
  bool has_draw = false;
  if (caps_ok)
    for (auto& c : caps.arr()) {
      if (!c.is_string() || std::find(CAPABILITIES.begin(), CAPABILITIES.end(), c.as_string()) == CAPABILITIES.end()) caps_ok = false;
      else if (c.as_string() == "draw") has_draw = true;
    }
  if (!caps_ok || !has_draw) problems.push_back("capabilities must be a non-empty subset of draw, input, audio, window including draw");
  if (m.has("min_size")) {
    const Json& s = m.get("min_size");
    bool ok = s.is_array() && s.arr().size() == 2 && is_int(s.arr()[0]) && is_int(s.arr()[1]) && s.arr()[0].as_int() >= 0 && s.arr()[0].as_int() <= 200 &&
              s.arr()[1].as_int() >= 0 && s.arr()[1].as_int() <= 100;
    if (!ok) problems.push_back("bad min_size");
  }
  if (m.has("limits")) {
    const Json& l = m.get("limits");
    if (!l.is_object()) problems.push_back("bad limits");
    else
      for (auto& kv : l.obj()) {
        static const std::map<std::string, std::pair<int, int>> bounds = {
            {"fps", {1, 30}}, {"memory_mb", {96, 512}}, {"cpu_seconds", {10, 3600}}, {"frame_ms", {20, 1000}}, {"windows", {1, 4}}};
        auto it = bounds.find(kv.first);
        if (it == bounds.end() || !is_int(kv.second) || kv.second.as_int() < it->second.first || kv.second.as_int() > it->second.second)
          problems.push_back("limit " + kv.first + " out of bounds");
      }
  }
  return problems;
}

static Plugin make_plugin(const std::string& dir, const Json& m) {
  Plugin p;
  p.directory = dir;
  p.id = m.get("id").str(); p.name = m.get("name").str(); p.version = m.get("version").str(); p.type = m.get("type").str();
  p.entry = m.get("entry").str(); p.description = m.get("description").str();
  for (auto& c : m.get("capabilities").arr()) p.capabilities.push_back(c.str());
  const Json& l = m.get("limits");
  p.limits.fps = static_cast<int>(l.has("fps") ? l.get("fps").as_int() : 15);
  p.limits.memory_mb = static_cast<int>(l.has("memory_mb") ? l.get("memory_mb").as_int() : 192);
  p.limits.cpu_seconds = static_cast<int>(l.has("cpu_seconds") ? l.get("cpu_seconds").as_int() : 900);
  p.limits.frame_ms = static_cast<int>(l.has("frame_ms") ? l.get("frame_ms").as_int() : 250);
  p.limits.windows = static_cast<int>(l.has("windows") ? l.get("windows").as_int() : 2);
  if (m.has("min_size")) p.min_size = {static_cast<int>(m.get("min_size").arr()[0].as_int()), static_cast<int>(m.get("min_size").arr()[1].as_int())};
  return p;
}

Registry::Registry(const std::string& r) : root(real_path(r)) { load(); }

void Registry::load() {
  std::string text;
  Json index;
  std::string err;
  std::string path = root + "/index.json";
  if (!read_file(path, &text)) { refused["index.json"] = "unreadable index: cannot read"; return; }
  if (!Json::parse(text, &index, &err)) { refused["index.json"] = "unreadable index: " + err; return; }
  if (!index.is_object() || index.get("schema").str() != INDEX_SCHEMA || !index.get("plugins").is_object()) {
    refused["index.json"] = "unreadable index: wrong index schema";
    return;
  }
  for (auto& name : sorted_names(root)) {
    std::string dir = root + "/" + name;
    if (name == "index.json" || !is_dir(dir)) continue;
    load_one(name, dir, index.get("plugins"));
  }
}

void Registry::load_one(const std::string& name, const std::string& dir, const Json& listed) {
  if (is_link(dir) || real_path(dir) != root + "/" + name) { refused[name] = "not a plain directory under the root"; return; }
  if (!listed.has(name) || !listed.get(name).is_object()) { refused[name] = "not listed in the index"; return; }
  std::string mpath = dir + "/manifest.json";
  bool ok = false;
  if (is_link(mpath)) { refused[name] = "manifest does not match the index"; return; }
  std::string sha = file_sha(mpath, &ok);
  std::string text;
  if (!ok || !read_file(mpath, &text)) { refused[name] = "unreadable manifest: cannot read"; return; }
  if (sha != listed.get(name).get("manifest_sha256").str()) { refused[name] = "manifest does not match the index"; return; }
  Json manifest;
  std::string err;
  if (!Json::parse(text, &manifest, &err)) { refused[name] = "unreadable manifest: " + err; return; }
  auto problems = check_manifest(manifest);
  if (manifest.get("id").str() != name) problems.push_back("id does not match its directory");
  if (!problems.empty()) {
    std::string joined;
    for (size_t i = 0; i < problems.size(); ++i) joined += (i ? "; " : "") + problems[i];
    refused[name] = joined;
    return;
  }
  std::string epath = dir + "/" + manifest.get("entry").str();
  bool eok = false;
  std::string esha = is_link(epath) ? "" : file_sha(epath, &eok);
  if (is_link(epath) || (eok && esha != manifest.get("entry_sha256").str())) { refused[name] = "entry file does not match its manifest"; return; }
  if (!eok) { refused[name] = "unreadable entry: cannot read"; return; }
  plugins[name] = make_plugin(dir, manifest);
}

std::vector<Plugin> Registry::list(const std::string& type) const {
  std::vector<Plugin> out;
  for (auto& kv : plugins) if (type.empty() || kv.second.type == type) out.push_back(kv.second);
  return out;
}

// ---- building ----
static void pretty_to(const Json& v, int depth, std::string* out) {
  std::string pad(static_cast<size_t>(depth + 1) * 2, ' '), end(static_cast<size_t>(depth) * 2, ' ');
  if (v.is_array()) {
    if (v.arr().empty()) { *out += "[]"; return; }
    *out += "[\n";
    for (size_t i = 0; i < v.arr().size(); ++i) { *out += pad; pretty_to(v.arr()[i], depth + 1, out); *out += i + 1 < v.arr().size() ? ",\n" : "\n"; }
    *out += end + "]";
  } else if (v.is_object()) {
    if (v.obj().empty()) { *out += "{}"; return; }
    *out += "{\n";
    size_t i = 0;
    for (auto& kv : v.obj()) { *out += pad + Json(kv.first).dump() + ": "; pretty_to(kv.second, depth + 1, out); *out += ++i < v.obj().size() ? ",\n" : "\n"; }
    *out += end + "}";
  } else *out += v.dump();
}
std::string pretty_json(const Json& v) { std::string s; pretty_to(v, 0, &s); return s; }

std::map<std::string, std::string> write_index(const std::string& root) {
  std::map<std::string, std::string> plugins;
  Json obj = Json::object();
  for (auto& name : sorted_names(root)) {
    std::string m = root + "/" + name + "/manifest.json";
    bool ok = false;
    if (is_file(m)) {
      std::string sha = file_sha(m, &ok);
      if (ok) { plugins[name] = sha; Json e = Json::object(); e["manifest_sha256"] = sha; obj[name] = e; }
    }
  }
  Json index = Json::object();
  index["schema"] = INDEX_SCHEMA;
  index["plugins"] = obj;
  std::ofstream(root + "/index.json", std::ios::binary) << pretty_json(index) << "\n";
  return plugins;
}

bool seal_manifest(const std::string& dir, std::string* error) {
  std::string text;
  Json m;
  std::string err;
  if (!read_file(dir + "/manifest.json", &text) || !Json::parse(text, &m, &err)) { *error = "unreadable manifest"; return false; }
  bool ok = false;
  std::string sha = file_sha(dir + "/" + m.get("entry").str(), &ok);
  if (!ok) { *error = "unreadable entry"; return false; }
  m["entry_sha256"] = sha;
  std::ofstream(dir + "/manifest.json", std::ios::binary) << pretty_json(m) << "\n";
  return true;
}

// ---- frames ----
bool decode_frame(const Json& reply, int width, int height, FrameRows* out) {
  if (!reply.has("s") || !reply.has("f") || !reply.get("s").is_array() || !reply.get("f").is_array()) return false;
  std::vector<Style> styles;
  const auto& table = reply.get("s").arr();
  for (size_t i = 0; i < table.size() && i < 512; ++i) {
    const Json& e = table[i];
    if (!e.is_array() || e.arr().size() != 3) return false;
    Style st;
    for (int k = 0; k < 2; ++k) {
      const Json& c = e.arr()[k];
      if (c.is_null()) continue;
      if (!c.is_array() || c.arr().size() != 3) return false;
      Color col;
      int* v[3] = {&col.r, &col.g, &col.b};
      for (int q = 0; q < 3; ++q) {
        if (!c.arr()[q].is_int() || c.arr()[q].as_int() < 0 || c.arr()[q].as_int() > 255) return false;
        *v[q] = static_cast<int>(c.arr()[q].as_int());
      }
      (k == 0 ? st.fg : st.bg) = col;
    }
    st.bold = e.arr()[2].is_bool() ? e.arr()[2].as_bool() : e.arr()[2].as_int() != 0;
    styles.push_back(st);
  }
  const auto& rows = reply.get("f").arr();
  if (static_cast<int>(rows.size()) > height + 2) return false;
  out->clear();
  for (auto& runs : rows) {
    if (!runs.is_array()) return false;
    std::vector<Run> row;
    int x = 0;
    for (auto& run : runs.arr()) {
      if (!run.is_array() || run.arr().size() != 2 || !run.arr()[0].is_string() || !run.arr()[1].is_int()) return false;
      long long si = run.arr()[1].as_int();
      if (si < 0 || si >= static_cast<long long>(styles.size())) return false;
      row.push_back({x, run.arr()[0].as_string(), styles[static_cast<size_t>(si)]});
      x += static_cast<int>(utf32(run.arr()[0].as_string()).size());
      if (x > width + 2) return false;
    }
    out->push_back(std::move(row));
  }
  return true;
}

// ---- the remote scene ----
RemoteScene::RemoteScene(const Plugin& p, std::string child_path) : plugin_(p), child_path_(real_path(child_path)) {  // absolute: the child starts in /
  this->title = p.name;
  if (p.min_size.first || p.min_size.second) min_size = p.min_size;
}
RemoteScene::~RemoteScene() { stop(); }
void RemoteScene::set_backend(std::unique_ptr<windows::Backend> b) { backend_ = std::move(b); }

void RemoteScene::fail(const std::string& reason) {
  failure = reason;
  done = true;
  result.clear();
  stop();
}

void RemoteScene::stop() {
  if (windows_) windows_->close_all();
  if (pid_ > 0) {
    kill(pid_, SIGKILL);
    int st = 0;
    waitpid(pid_, &st, 0);
    pid_ = 0;
  }
  if (in_fd_ >= 0) { close(in_fd_); in_fd_ = -1; }
  if (out_fd_ >= 0) { close(out_fd_); out_fd_ = -1; }
}

void RemoteScene::start(Context& ctx) {
  Json config = Json::object();
  Json caps = Json::array();
  for (auto& c : plugin_.capabilities) caps.push(c);
  config["capabilities"] = caps;
  Json limits = Json::object();
  limits["fps"] = plugin_.limits.fps; limits["memory_mb"] = plugin_.limits.memory_mb; limits["cpu_seconds"] = plugin_.limits.cpu_seconds;
  limits["frame_ms"] = plugin_.limits.frame_ms; limits["windows"] = plugin_.limits.windows;
  config["limits"] = limits;
  config["depth"] = ctx.caps->depth; config["unicode"] = ctx.caps->unicode; config["reduced"] = ctx.caps->reduced;
  config["console"] = ctx.caps->console; config["width"] = ctx.width(); config["height"] = ctx.height();
  std::string cfg = config.dump();
  std::string entry = plugin_.directory + "/" + plugin_.entry;
  int to_child[2], from_child[2];
  if (pipe(to_child) != 0) return fail("could not start: pipe");
  if (pipe(from_child) != 0) { close(to_child[0]); close(to_child[1]); return fail("could not start: pipe"); }
  signal(SIGPIPE, SIG_IGN);
  pid_t pid = fork();
  if (pid < 0) { close(to_child[0]); close(to_child[1]); close(from_child[0]); close(from_child[1]); return fail("could not start: fork"); }
  if (pid == 0) {
    dup2(to_child[0], 0);
    dup2(from_child[1], 1);
    int dn = open("/dev/null", O_WRONLY);
    if (dn >= 0) dup2(dn, 2);
    for (int fd = 3; fd < 256; ++fd) close(fd);
    if (chdir("/") != 0) _exit(126);
    char* envp[] = {const_cast<char*>("PATH=/usr/bin:/bin"), const_cast<char*>("LANG=C.UTF-8"), nullptr};
    char* args[] = {const_cast<char*>(child_path_.c_str()), const_cast<char*>(plugin_.directory.c_str()), const_cast<char*>(plugin_.entry.c_str()),
                    const_cast<char*>(cfg.c_str()), nullptr};
    execve(child_path_.c_str(), args, envp);
    _exit(127);
  }
  (void)entry;
  close(to_child[0]);
  close(from_child[1]);
  pid_ = pid;
  in_fd_ = to_child[1];
  out_fd_ = from_child[0];
  if (plugin_.has("window")) {
    if (!backend_) {
      Env env;
      if (const char* t = std::getenv("TMUX")) env["TMUX"] = t;
      size_t slash = child_path_.rfind('/');
      std::string viewer = (slash == std::string::npos ? std::string(".") : child_path_.substr(0, slash)) + "/daemonarchy-window-view";
      backend_ = windows::choose_backend(*ctx.caps, env, "tmux", viewer);
    }
    windows_ = std::make_unique<windows::WindowManager>(backend_.get(), true, plugin_.limits.windows);
  }
}

static bool write_all(int fd, const std::string& s) {
  size_t off = 0;
  while (off < s.size()) {
    ssize_t n = write(fd, s.data() + off, s.size() - off);
    if (n < 0) { if (errno == EINTR) continue; return false; }
    off += static_cast<size_t>(n);
  }
  return true;
}

void RemoteScene::update(double dt, Context& ctx, const std::vector<std::string>& actions) {
  if (pid_ <= 0) return;
  double budget = plugin_.limits.frame_ms / 1000.0;
  Json tick = Json::object();
  tick["t"] = dt;
  Json a = Json::array();
  if (plugin_.has("input")) for (auto& x : actions) a.push(x);
  tick["a"] = a;
  tick["w"] = ctx.width();
  tick["h"] = ctx.height();
  if (windows_) {
    windows_->primary_cols = ctx.width();
    windows_->primary_rows = ctx.height();
    Json wa = Json::object();
    for (auto& kv : windows_->poll()) {
      Json l = Json::array();
      for (auto& x : kv.second) l.push(x);
      wa[std::to_string(kv.first)] = l;
    }
    tick["wa"] = wa;
    Json ev = Json::array();
    for (auto& e : windows_->take_events()) ev.push(e);
    tick["ev"] = ev;
    Json ws = Json::object();
    for (auto& kv : windows_->sizes()) { Json sz = Json::array(); sz.push(kv.second.first); sz.push(kv.second.second); ws[std::to_string(kv.first)] = sz; }
    tick["ws"] = ws;
  }
  if (!write_all(in_fd_, tick.dump() + "\n")) return fail("plugin exited");
  auto deadline = std::chrono::steady_clock::now() + std::chrono::duration<double>(budget * 3);
  // read one line
  for (;;) {
    size_t nl = buffer_.find('\n');
    if (nl != std::string::npos) break;
    if (buffer_.size() > MAX_REPLY) return fail("malformed frame");
    auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
    struct pollfd p = {out_fd_, POLLIN, 0};
    int r = left > 0 ? poll(&p, 1, static_cast<int>(left)) : 0;
    if (r < 0 && errno == EINTR) continue;
    if (r <= 0) {
      if (++strikes_ >= 3) fail("too slow");
      return;
    }
    char chunk[65536];
    ssize_t n = read(out_fd_, chunk, sizeof chunk);
    if (n <= 0) return fail("plugin exited");
    buffer_.append(chunk, static_cast<size_t>(n));
  }
  strikes_ = 0;
  size_t nl = buffer_.find('\n');
  std::string line = buffer_.substr(0, nl);
  buffer_.erase(0, nl + 1);
  Json reply;
  std::string err;
  if (!Json::parse(line, &reply, &err) || !reply.is_object()) return fail("malformed frame");
  if (reply.has("e")) return fail("plugin raised " + reply.get("e").str().substr(0, 40));
  if (!decode_frame(reply, ctx.width(), ctx.height(), &frame_)) return fail("malformed frame");
  has_frame_ = true;
  if (windows_) {
    windows_->handle(reply.get("o"));
    std::map<int, FrameRows> frames;
    auto sizes = windows_->sizes();
    for (auto& kv : reply.get("F").obj()) {
      int wid = std::atoi(kv.first.c_str());
      auto sz = sizes.find(wid);
      FrameRows rows;
      if (sz == sizes.end() || !decode_frame(kv.second, sz->second.first, sz->second.second, &rows)) continue;
      frames[wid] = std::move(rows);
    }
    windows_->set_frames(frames);
  }
  if (plugin_.has("audio")) {
    int n = 0;
    for (auto& c : reply.get("c").arr()) if (c.is_string() && n++ < 16) ctx.audio->cue(c.as_string());
    n = 0;
    for (auto& b : reply.get("b").arr())
      if (b.is_array() && b.arr().size() == 4 && n++ < 16) ctx.audio->blip(b.arr()[0].as_double(), b.arr()[1].as_double(), b.arr()[2].str("sq"), b.arr()[3].as_double());
  }
  if (reply.get("d").as_bool()) {
    done = true;
    const Json& r = reply.get("r");
    result = r.is_string() ? r.as_string() : r.is_number() ? r.dump() : r.is_bool() ? (r.as_bool() ? "true" : "false") : "";
  }
}

void RemoteScene::draw(Canvas& canvas, Context&) {
  if (!has_frame_) return;
  for (size_t y = 0; y < frame_.size(); ++y)
    for (auto& run : frame_[y]) canvas.put(run.x, static_cast<int>(y), run.text, run.style);
  if (windows_) {
    auto* in = dynamic_cast<windows::InlineBackend*>(backend_.get());
    if (in) {
      std::vector<const windows::Window*> ws;
      for (auto& kv : windows_->windows) ws.push_back(kv.second.get());
      in->compose(canvas, ws);
    }
  }
}

RunResult run_plugin(const Plugin& plugin, Capabilities& caps, std::ostream& out, Source& source, RunOptions options, const std::string& child_path) {
  RemoteScene scene(plugin, child_path);
  options.fps = options.fps == 15 ? plugin.limits.fps : options.fps;
  RunResult r = run_scene(scene, caps, out, source, options);
  scene.stop();
  return r;
}

}  // namespace plugin
}  // namespace davisual
