// Sound behaviour, ported from SoundEventTests and SoundControlTests of tests/installer-progress.py.
// argv[1] = the sound binary, argv[2] = sound-cues.lua.
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <thread>

#include "sound.h"

using namespace dainstall;
using namespace dainstall::sound;
static int failures = 0;
#define CHECK(...) do { if (!(__VA_ARGS__)) { fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #__VA_ARGS__); failures++; } } while (0)

static std::string tmpdir() { char t[] = "/tmp/sound-test-XXXXXX"; if (!mkdtemp(t)) abort(); return t; }
static std::string slurp(const std::string &p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }
static const char *kNote = "\xE2\x99\xAA";

static Env clean_env(const std::string &dir) {
  Env e;
  for (const char *k : {"PATH", "HOME", "TMPDIR"}) if (const char *v = getenv(k)) e[k] = v;
  e["DAEMONARCHY_SOUND_DIR"] = dir + "/sound";
  return e;
}

static Event ev(int64_t serial, const std::string &kind) { Event e; e.serial = serial; e.kind = kind; return e; }

static void test_model_events() {
  std::string d = tmpdir(), log = d + "/log", status = d + "/status";
  std::ofstream(log) << "@@phase disk\n@@step partition 1\n@@step pool 2\n@@phase base\n@@phase install\n";
  { std::ofstream f(log, std::ios::app); for (int i = 1; i <= 60; i++) f << "[" << i << "/120] Installing p" << i << "-1.0...\n"; }
  double now = 1000.0;
  Monitor m(log, status, "", std::nullopt, [&] { return now; });
  m.poll();
  std::vector<std::pair<std::string, std::string>> kinds;
  for (auto &e : m.events.rows) kinds.push_back({e.kind, e.stage});
  CHECK(kinds.size() >= 6);
  std::vector<std::pair<std::string, std::string>> want = {{"stage-start", "partition"}, {"stage-done", "partition"}, {"stage-start", "pool"},
                                                          {"stage-done", "pool"}, {"stage-start", "base"}, {"stage-done", "base"}};
  CHECK(std::vector<std::pair<std::string, std::string>>(kinds.begin(), kinds.begin() + 6) == want);
  Event last_packages;
  for (auto &e : m.events.rows) if (e.kind == "packages") last_packages = e;
  CHECK(last_packages.current == 60 && last_packages.total == 120 && last_packages.milestone);
  int64_t serial = m.events.serial;
  now += 20.0 - 1;
  m.poll();
  CHECK(m.events.serial == serial);
  now += 2;
  m.poll(); m.poll();
  CHECK(m.events.rows.back().kind == "waiting" && m.events.serial == serial + 1);
  std::ofstream(status) << "3\n";
  m.poll();
  auto &done = m.events.rows.back();
  CHECK(done.kind == "done" && done.result == 3 && !done.succeeded);
}

static void test_event_to_sound_mapping() {
  std::string d = tmpdir();
  Env env = clean_env(d);
  env["DAEMONARCHY_SOUND"] = "on";
  Client client(env);
  double clock = 0;
  Director director(client, [&] { return clock; });
  std::deque<Event> history = {ev(1, "stage-start")};
  director.feed(history, false, nullptr, {});
  CHECK(director.played.empty());  // a screen that starts late does not replay history
  std::deque<Event> all = history;
  all.push_back(ev(2, "stage-done"));
  all.push_back(ev(3, "stage-start"));
  Event p = ev(4, "packages"); p.current = 49; p.total = 120; all.push_back(p);
  p = ev(5, "packages"); p.current = 50; p.total = 120; p.milestone = true; all.push_back(p);
  all.push_back(ev(6, "warning"));
  all.push_back(ev(7, "waiting"));
  Event done = ev(8, "done"); done.succeeded = true; all.push_back(done);
  director.feed(all, false, nullptr, {});
  CHECK((director.played == std::vector<std::string>{"stage_done", "stage", "tick", "milestone", "net_fail", "attract", "fanfare"}));
  clock += 1;
  p = ev(9, "packages"); p.current = 51; all.push_back(p);
  director.feed(all, false, nullptr, {});
  CHECK(director.played.back() == "tick");
  Client c2(env);
  Director failed(c2);
  Event bad = ev(4, "done"); bad.result = 1;
  failed.feed({bad}, false, nullptr, {});
  CHECK((failed.played == std::vector<std::string>{"error"}));
  CHECK(cues_for(ev(1, "failed")).size() == 1 && cues_for(ev(1, "failed"))[0].name == "error");
}

static void test_ambient_levels() {
  CHECK(!ambient_levels(nullptr, {}));
  ActivityValues idle;
  idle.cores = {0.0, 0.0};
  auto l = ambient_levels(&idle, {});
  CHECK(l && (*l)[0] == 0 && (*l)[1] == 0 && (*l)[2] == 0);
  ActivityValues busy;
  busy.cores = {0.5};
  busy.disk_write = 8 << 20;
  auto b = ambient_levels(&busy, {{"disk_write", 8.0 * (1 << 20)}});
  CHECK(b && (*b)[1] > 0.5);
  Ambient amb;
  std::vector<double> block(4096, 0.0);
  amb.update(0, 0, 0, 0.0);
  amb.fill(block, 0, 0.0);
  double peak = 0;
  for (double v : block) peak = std::max(peak, std::fabs(v));
  CHECK(peak == 0.0);  // no measured activity, no music
  amb.update((*b)[0], (*b)[1], (*b)[2], 0.0);
  amb.fill(block, 4096, 0.0);
  for (double v : block) peak = std::max(peak, std::fabs(v));
  CHECK(peak > 0.0);
  CHECK(!amb.active(5.0));  // measurements stopped arriving
}

static void test_mode_resolution() {
  std::string d = tmpdir();
  Env env = clean_env(d);
  CHECK(resolve(env, Settings{}, "", "vt", true) == std::make_pair(std::string("on"), std::string("default")));
  CHECK(resolve(env, Settings{}, "", "serial", true).first == "off");
  CHECK(resolve(env, Settings{}, "", "none", true).first == "off");
  CHECK(resolve(env, Settings{}, "", "vt", false) == std::make_pair(std::string("off"), std::string("no audio device")));
  Env un = env; un["DAEMONARCHY_UNATTENDED"] = "1";
  CHECK(has(resolve(un, Settings{}, "", "vt", true).second, "unattended"));
  CHECK(resolve(un, Settings{}, "on", "vt", true).first == "on");
  Env q = un; q["DAEMONARCHY_SOUND"] = "quiet";
  CHECK(resolve(q, Settings{}, "", "vt", true).first == "quiet");
  CHECK(resolve(env, Settings{}, "off", "vt", true).first == "off");
  CHECK(resolve(env, Settings{{"mode", "quiet"}}, "off", "vt", true).first == "quiet");
  CHECK(console_kind({}, "/dev/ttyu0") == "serial");
  CHECK(console_kind({}, "/dev/ttyv0") == "vt");
  CHECK(console_kind({{"TERM", "vt100"}}, "/dev/ttyv0") == "serial");
  CHECK(console_kind({}, "") == "none");
  CHECK(console_kind({{"WAYLAND_DISPLAY", "wayland-1"}}, "") == "vt");
}

static void test_controls_and_labels() {
  std::string d = tmpdir();
  Env env = clean_env(d);
  env["DAEMONARCHY_SOUND"] = "on";
  env["DAEMONARCHY_SOUND_DEVICE"] = "file:" + d + "/dsp0";
  std::ofstream(d + "/dsp0") << "";
  State state(env);
  CHECK(state.label() == std::string(kNote) + " 70%");
  CHECK(ctl("toggle-mute", env).label() == std::string(kNote) + " muted");
  CHECK(ctl("toggle-mute", env).label() == std::string(kNote) + " 70%");
  State s = state;
  for (int i = 0; i < 6; i++) s = ctl("up", env);
  CHECK(s.volume == 100);
  for (int i = 0; i < 12; i++) s = ctl("down", env);
  CHECK(s.volume == 0 && s.muted && !s.audible());
  ctl("up", env);
  CHECK(!ctl("ambient", env).ambient);
  CHECK(ctl("ambient", env).ambient);
  Env chosen = env;
  chosen.erase("DAEMONARCHY_SOUND");
  State quiet = ctl("mode=quiet", chosen);
  CHECK(quiet.label() == std::string(kNote) + " quiet 10%");
  Client client(chosen);
  CHECK(!client.wants("tick"));  // quiet keeps only the moments that matter
  CHECK(client.wants("fanfare"));
  bool threw = false;
  try { ctl("mode=loud", env); } catch (const std::invalid_argument &) { threw = true; }
  CHECK(threw);
  stop(env);
  Env off = clean_env(tmpdir());
  off["DAEMONARCHY_SOUND"] = "off";
  State o(off);
  CHECK(!o.audible() && has(o.label(false), "off") && o.label(false).find_first_of("\xE2") == std::string::npos);
}

static void test_sending_never_blocks() {
  std::string d = tmpdir();
  Env env = clean_env(d);
  env["DAEMONARCHY_SOUND"] = "on";
  Client client(env);
  double started = monotonic_now();
  for (int i = 0; i < 500; i++) CHECK(!client.play("tick"));  // no player: dropped
  mkdir((d + "/sound").c_str(), 0700);
  int server = socket(AF_UNIX, SOCK_DGRAM, 0);
  sockaddr_un a{};
  a.sun_family = AF_UNIX;
  strcpy(a.sun_path, (d + "/sound/sock").c_str());
  CHECK(bind(server, (sockaddr *)&a, sizeof a) == 0);
  bool first = client.play("fanfare"), last = true;
  for (int i = 0; i < 5000; i++) last = client.play("fanfare");  // a player that never reads: its queue fills
  CHECK(first);
  CHECK(!last);
  close(server);
  CHECK(monotonic_now() - started < 3.0);
}

static int run(const std::string &bin, const Env &env, const std::vector<std::string> &args, std::string *out = nullptr) {
  int pipefd[2];
  if (pipe(pipefd) != 0) return -1;
  pid_t pid = fork();
  if (pid == 0) {
    dup2(pipefd[1], 1);
    close(pipefd[0]);
    std::vector<std::string> envs;
    for (auto &kv : env) envs.push_back(kv.first + "=" + kv.second);
    std::vector<char *> envp, argv;
    for (auto &s : envs) envp.push_back(s.data());
    envp.push_back(nullptr);
    std::string b = bin;
    argv.push_back(b.data());
    std::vector<std::string> a2 = args;
    for (auto &s : a2) argv.push_back(s.data());
    argv.push_back(nullptr);
    execve(bin.c_str(), argv.data(), envp.data());
    _exit(127);
  }
  close(pipefd[1]);
  std::string text;
  char buf[512];
  ssize_t n;
  while ((n = read(pipefd[0], buf, sizeof buf)) > 0) text.append(buf, (size_t)n);
  close(pipefd[0]);
  int st = 0;
  waitpid(pid, &st, 0);
  if (out) *out = text;
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

static void test_player(const std::string &bin, const std::string &cues_path) {
  std::string d = tmpdir(), pcm = d + "/dsp.raw";
  Env env = clean_env(d);
  env["DAEMONARCHY_SOUND"] = "on";
  env["DAEMONARCHY_SOUND_DEVICE"] = "file:" + pcm;
  env["DAEMONARCHY_SOUND_CUES"] = cues_path;
  env["DAEMONARCHY_SOUND_BIN"] = bin;
  Cues cues;
  CHECK(cues.load(cues_path));
  size_t expected = cues.render("stage_done").size() * 2;
  CHECK(run(bin, env, {"ensure"}) == 0);
  CHECK(run(bin, env, {"play", "stage_done"}) == 0);
  double deadline = monotonic_now() + 5;
  struct stat st;
  while ((stat(pcm.c_str(), &st) != 0 || (size_t)st.st_size < expected) && monotonic_now() < deadline) usleep(50000);
  CHECK(stat(pcm.c_str(), &st) == 0 && (size_t)st.st_size >= expected);
  off_t written = -1;
  double until = monotonic_now() + 8;
  while (stat(pcm.c_str(), &st) == 0 && written != st.st_size && monotonic_now() < until) { written = st.st_size; usleep(500000); }
  run(bin, env, {"ctl", "mute"});
  run(bin, env, {"play", "fanfare"});
  usleep(600000);
  stat(pcm.c_str(), &st);
  CHECK(st.st_size == written);  // muted: nothing reaches the device
  std::string label;
  run(bin, env, {"label", "--long"}, &label);
  CHECK(has(label, "muted"));
  run(bin, env, {"stop"});
}

static void test_player_idle_exit(const std::string &bin, const std::string &cues_path) {
  std::string d = tmpdir();
  Env env = clean_env(d);
  env["DAEMONARCHY_SOUND"] = "on";
  env["DAEMONARCHY_SOUND_DEVICE"] = "file:" + d + "/dsp.raw";
  env["DAEMONARCHY_SOUND_CUES"] = cues_path;
  pid_t pid = fork();
  if (pid == 0) {
    std::vector<std::string> envs;
    for (auto &kv : env) envs.push_back(kv.first + "=" + kv.second);
    std::vector<char *> envp;
    for (auto &s : envs) envp.push_back(s.data());
    envp.push_back(nullptr);
    std::string b = bin, s1 = "serve", s2 = "--idle-exit", s3 = "1";
    char *argv[] = {b.data(), s1.data(), s2.data(), s3.data(), nullptr};
    int null = open("/dev/null", O_RDWR);
    dup2(null, 1); dup2(null, 2);
    execve(bin.c_str(), argv, envp.data());
    _exit(127);
  }
  Client client(env);
  double deadline = monotonic_now() + 2.5;
  while (monotonic_now() < deadline) { client.send("{\"hello\":1}"); usleep(300000); }
  int st;
  CHECK(waitpid(pid, &st, WNOHANG) == 0);  // a front end that keeps in touch keeps the player
  double until = monotonic_now() + 6;
  pid_t r = 0;
  while ((r = waitpid(pid, &st, WNOHANG)) == 0 && monotonic_now() < until) usleep(100000);
  CHECK(r == pid && WIFEXITED(st) && WEXITSTATUS(st) == 0);  // left alone, the player exits by itself
  CHECK(access((d + "/sound/pid").c_str(), F_OK) != 0);
}

static void test_no_device() {
  std::string d = tmpdir();
  Env env = clean_env(d);
  env["DAEMONARCHY_SOUND"] = "on";
  env["DAEMONARCHY_SOUND_DEVICE"] = "/nonexistent/dsp";
  CHECK(!ensure(env));
  CHECK(State(env).label() == std::string(kNote) + " off (no audio device)");
  Env serial = clean_env(tmpdir());
  serial["TERM"] = "vt100";
  CHECK(!ensure(serial));
}

static void test_previews(const std::string &cues_path) {
  Cues cues;
  CHECK(cues.load(cues_path));
  CHECK(cues.names().size() == 25);
  for (auto &name : cues.names()) {
    const Pcm &s = cues.render(name);
    CHECK(s.size() > kRate * 0.01 && s.size() < kRate * 3);
    int peak = 0;
    for (auto v : s) peak = std::max(peak, std::abs((int)v));
    CHECK(peak > 500 && peak < 32767);
    CHECK(!cues.description(name).empty());
  }
  CHECK(cues.render("tick", 1) != cues.render("tick", 2));  // the ticker walks a scale
  std::string d = tmpdir();
  auto written = preview(d, cues);
  CHECK(written.size() == cues.names().size() + 2);
  std::string header = slurp(d + "/tour.wav").substr(0, 44);
  CHECK(header.substr(0, 4) == "RIFF" && header.substr(8, 8) == "WAVEfmt ");
  std::string raw = raw8k(cues.render("boot"));
  CHECK(std::fabs((double)raw.size() / 8000 - (double)cues.render("boot").size() / kRate) < 0.01);
  Cues missing;
  CHECK(!missing.load("/nonexistent/cues.lua"));
  CHECK(missing.render("boot").empty());
}

int main(int argc, char **argv) {
  if (argc < 3) { fprintf(stderr, "usage: sound_test SOUND_BIN CUES_LUA\n"); return 2; }
  std::string bin = argv[1], cues = argv[2];
  test_model_events();
  test_event_to_sound_mapping();
  test_ambient_levels();
  test_mode_resolution();
  test_controls_and_labels();
  test_sending_never_blocks();
  test_no_device();
  test_previews(cues);
  test_player(bin, cues);
  test_player_idle_exit(bin, cues);
  if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
  puts("sound_test: ok");
  return 0;
}
