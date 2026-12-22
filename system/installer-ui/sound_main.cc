// sound: the installer's sound player and its controls. Same commands as sound.py:
//   ensure | play CUE... | ctl ACTION [--tmux SOCKET] | status | label [--long] | chime CUE... | serve [--idle-exit S]
//   stop | render DIRECTORY | render-raw DIRECTORY CUE...
// Every sound is synthesized (Lua cues over C++ oscillators); nothing here can fail a caller.
#include <fcntl.h>
#include <limits.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>

#include "sound.h"

using namespace dainstall::sound;

static std::string self_path(const char *argv0) {
  char buf[PATH_MAX];
  if (strchr(argv0, '/') && realpath(argv0, buf)) return buf;
  if (const char *p = getenv("PATH")) {
    std::string path = p, dir;
    for (size_t i = 0; i <= path.size(); i++)
      if (i == path.size() || path[i] == ':') {
        std::string cand = dir + "/" + argv0;
        if (access(cand.c_str(), X_OK) == 0 && realpath(cand.c_str(), buf)) return buf;
        dir.clear();
      } else dir += path[i];
  }
  return argv0;
}

static void run_quiet(const std::vector<std::string> &args) {
  pid_t pid = fork();
  if (pid == 0) {
    int null = open("/dev/null", O_RDWR);
    if (null >= 0) { dup2(null, 1); dup2(null, 2); }
    std::vector<char *> argv;
    for (auto &a : args) argv.push_back(const_cast<char *>(a.c_str()));
    argv.push_back(nullptr);
    execvp(argv[0], argv.data());
    _exit(127);
  }
  if (pid > 0) { int st; waitpid(pid, &st, 0); }
}

int main(int argc, char **argv) {
  std::vector<std::string> a(argv + 1, argv + argc);
  if (a.empty()) {
    fprintf(stderr, "usage: sound ensure|play|ctl|status|label|chime|serve|stop|render|render-raw ...\n");
    return 2;
  }
  Env env = current_env();
  std::string exe = self_path(argv[0]);
  if (!env.count("DAEMONARCHY_SOUND_BIN")) env["DAEMONARCHY_SOUND_BIN"] = exe;
  const std::string cmd = a[0];
  std::vector<std::string> rest(a.begin() + 1, a.end());
  try {
    if (cmd == "ensure") { ensure(env); return 0; }
    if (cmd == "serve") {
      std::optional<double> idle;
      if (rest.size() > 1 && rest[0] == "--idle-exit") idle = atof(rest[1].c_str());
      return serve(env, idle);
    }
    if (cmd == "stop") { stop(env); return 0; }
    if (cmd == "play") {
      Cues cues;
      cues.load(default_cues_path(env));
      Client client(env);
      std::set<std::string> known;
      for (auto &n : cues.names()) known.insert(n);
      client.set_known_cues(known);
      bool wanted = false;
      for (auto &n : rest) wanted = wanted || (known.count(n) && client.wants(n));
      if (wanted && !player_pid(runtime_dir(env))) ensure(env);
      for (auto &n : rest) client.play(n);
      return 0;
    }
    if (cmd == "status") {
      State s(env);
      printf("mode=%s reason='%s' volume=%d muted=%d ambient=%d device_error='%s'\n", s.mode.c_str(), s.reason.c_str(),
             s.volume, (int)s.muted, (int)s.ambient, s.device_error.c_str());
      return 0;
    }
    if (cmd == "label") {
      State s(env);
      bool unicode = env["DAEMONARCHY_GLYPHS"] != "ascii";
      puts((!rest.empty() && rest[0] == "--long" ? s.label(unicode) : s.short_label(unicode)).c_str());
      return 0;
    }
    if (cmd == "chime" && !rest.empty()) {
      if (ensure(env, 3.0)) {
        Cues cues;
        cues.load(default_cues_path(env));
        Client client(env);
        for (auto &n : rest) client.play(n);
      }
      return 0;
    }
    if (cmd == "ctl" && !rest.empty()) {
      State s = ctl(rest[0], env);
      if (rest.size() > 2 && rest[1] == "--tmux") {
        std::string sock = rest[2];
        run_quiet({"tmux", "-S", sock, "set", "-g", "@sound", s.short_label()});
        run_quiet({"tmux", "-S", sock, "display-message",
                   s.label() + (s.ambient && s.mode == "on" && s.audible() ? "  (ambient on)" : "")});
      } else puts(s.label().c_str());
      return 0;
    }
    if (cmd == "render-raw" && rest.size() >= 2) {
      Cues cues;
      if (!cues.load(default_cues_path(env))) return 0;
      for (size_t i = 1; i < rest.size(); i++) {
        std::ofstream f(rest[0] + "/" + rest[i] + ".u8", std::ios::binary);
        f << raw8k(cues.render(rest[i]));
      }
      return 0;
    }
    if (cmd == "render" && !rest.empty()) {
      Cues cues;
      if (!cues.load(default_cues_path(env))) { fprintf(stderr, "sound: cannot load the cue script\n"); return 2; }
      for (auto &p : preview(rest[0], cues)) puts(p.c_str());
      return 0;
    }
  } catch (const std::invalid_argument &e) {
    fprintf(stderr, "sound: %s\n", e.what());
    return 2;
  } catch (const std::exception &) {
    return 0;  // sound never fails a caller
  }
  fprintf(stderr, "usage: sound ensure|play|ctl|status|label|chime|serve|stop|render|render-raw ...\n");
  return 2;
}
