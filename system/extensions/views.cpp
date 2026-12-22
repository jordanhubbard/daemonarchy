// SPDX-License-Identifier: BSD-2-Clause
#include "views.hpp"

#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iostream>
#include <regex>
#include <sstream>
#include <thread>

#include "bundle.hpp"
#include "davisual.hpp"

namespace daeext {

static std::string getenv_or(const std::map<std::string, std::string>& env, const std::string& k, const std::string& d = "") {
  auto it = env.find(k);
  return it == env.end() ? d : it->second;
}

const std::vector<Diagnostic>& diagnostics_list() {
  static const std::vector<Diagnostic> list = {
      {"Processes using the most CPU", {"ps", "-axo", "pid,stat,pcpu,rss,etime,comm", "-r"}, 13},
      {"Disks", {"gpart", "show", "-p"}, 40},
      {"ZFS pools", {"zpool", "list", "-v"}, 30},
      {"Encryption", {"geli", "status"}, 10},
      {"Target file systems", {"df", "-h", "/mnt"}, 10},
      {"Network", {"ifconfig", "-u", "-f", "inet:cidr"}, 40},
      {"Kernel messages", {"dmesg"}, -15},
  };
  return list;
}

static bool is_word(unsigned char c) { return std::isalnum(c) || c == '_'; }
static bool is_hex_or_colon(unsigned char c) { return std::isxdigit(c) || c == ':'; }

std::string clean_text(const std::string& input, size_t limit, bool redact) {
  static const std::regex ansi("\x1b\\][^\x07\x1b]*(?:\x07|\x1b\\\\)|\x1b\\[[0-9;?]*[ -/]*[@-~]|\x1b[@-Z\\\\-_]");
  static const std::regex mac("\\b(?:[0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}\\b"), ipv4("\\b(?:[0-9]{1,3}\\.){3}[0-9]{1,3}\\b");
  std::string text = std::regex_replace(input, ansi, "");
  if (redact) {
    for (const std::regex* re : {&mac, &ipv4}) {
      std::string out;
      auto begin = std::sregex_iterator(text.begin(), text.end(), *re), end = std::sregex_iterator();
      size_t last = 0;
      for (auto it = begin; it != end; ++it) {
        out += text.substr(last, static_cast<size_t>(it->position()) - last);
        out += std::string(static_cast<size_t>(it->length()), 'x');
        last = static_cast<size_t>(it->position() + it->length());
      }
      text = out + text.substr(last);
    }
    // IPv6: a '::' or at least four colons, never a clock time such as 00:01:02.
    std::string out;
    size_t i = 0;
    while (i < text.size()) {
      bool starts = is_hex_or_colon(static_cast<unsigned char>(text[i])) && (i == 0 || !(is_word(static_cast<unsigned char>(text[i - 1])) || text[i - 1] == ':'));
      if (starts) {
        size_t j = i;
        while (j < text.size() && is_hex_or_colon(static_cast<unsigned char>(text[j]))) ++j;
        size_t colon = text.find(':', i);
        bool matches = colon != std::string::npos && colon + 1 < j;  // a colon with at least one more run character after it
        if (matches) {
          size_t k = j;
          if (k < text.size() && text[k] == '%' && k + 1 < text.size() && is_word(static_cast<unsigned char>(text[k + 1]))) { ++k; while (k < text.size() && is_word(static_cast<unsigned char>(text[k]))) ++k; }
          std::string m = text.substr(i, k - i);
          size_t colons = static_cast<size_t>(std::count(m.begin(), m.end(), ':'));
          out += (m.find("::") != std::string::npos || colons >= 4) ? std::string(m.size(), 'x') : m;
          i = k;
          continue;
        }
      }
      out += text[i++];
    }
    text = out;
  }
  std::u32string kept;
  for (char32_t c : davisual::utf32(text)) {
    bool printable = c == U'\t' || (c >= 0x20 && c != 0x7f && !(c >= 0x80 && c < 0xA0));
    kept += printable ? c : U' ';
  }
  if (kept.size() > limit) kept.resize(limit);
  return davisual::utf8(kept);
}

std::vector<std::string> snapshot(const std::string& header) {
  std::vector<std::string> rows = {header};
  bool redact = std::getenv("DAEMONARCHY_DIAGNOSTICS_REDACT") && std::string(std::getenv("DAEMONARCHY_DIAGNOSTICS_REDACT")) == "1";
  for (auto& d : diagnostics_list()) {
    std::string cmd;
    for (auto& a : d.argv) cmd += (cmd.empty() ? "" : " ") + a;
    rows.push_back("");
    rows.push_back("== " + d.label + ": " + cmd);
    auto r = run_capture(d.argv, 3);
    std::vector<std::string> lines;
    if (r.first == 127) lines.push_back("unavailable: " + d.argv[0] + ": not found");
    else { std::stringstream ss(r.second); std::string l; while (std::getline(ss, l)) lines.push_back(l); }
    if (d.limit < 0) { size_t n = static_cast<size_t>(-d.limit); if (lines.size() > n) lines.erase(lines.begin(), lines.end() - static_cast<long>(n)); }
    else if (lines.size() > static_cast<size_t>(d.limit)) lines.resize(static_cast<size_t>(d.limit));
    for (auto& l : lines) rows.push_back(clean_text(l, 300, redact));
  }
  return rows;
}

std::vector<std::string> window_menu_args(const std::string& output) {
  std::vector<std::string> args = {"display-menu", "-T", "#[align=centre] Windows "};
  std::stringstream ss(output);
  std::string line;
  while (std::getline(ss, line)) {
    std::vector<std::string> f;
    std::stringstream ls(line);
    std::string p;
    while (std::getline(ls, p, '\t')) f.push_back(p);
    while (f.size() < 3) f.push_back("");
    const std::string& index = f[0];
    if (index.empty() || !std::all_of(index.begin(), index.end(), ::isdigit)) continue;
    args.push_back(index + ":" + clean_text(f[1], 30) + (f[2] == "1" ? "*" : ""));
    args.push_back(index.size() == 1 ? index : "");
    args.push_back("select-window -t :=" + index);
  }
  return args;
}

namespace {
void put(const std::string& s) { std::cout << s; std::cout.flush(); }

void title(const std::map<std::string, std::string>& env, const std::string& name) {
  put(davisual::ansi::title(name));
  std::string tmux = getenv_or(env, "TMUX"), pane = getenv_or(env, "TMUX_PANE");
  if (!tmux.empty() && !pane.empty()) {
    auto r = run_capture({"tmux", "display-message", "-p", "-t", pane, "#{window_panes}"}, 2);
    if (r.first == 0 && r.second == "1") run_capture({"tmux", "rename-window", "-t", pane, name}, 2);
  }
}

bool is_file(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }

int shell(const std::map<std::string, std::string>& env) {
  title(env, "shell");
  std::vector<std::string> argv;
  for (std::string candidate : {getenv_or(env, "DAEMONARCHY_PANE_SHELL"), std::string("/usr/local/bin/bash"), std::string("/bin/sh")}) {
    argv.clear();
    std::stringstream ss(candidate);
    std::string w;
    while (ss >> w) argv.push_back(w);
    if (!argv.empty() && is_file(argv[0])) break;
  }
  if (argv.empty()) argv = {"/bin/sh"};
  std::string base = argv[0].substr(argv[0].rfind('/') == std::string::npos ? 0 : argv[0].rfind('/') + 1);
  if (base == "bash" && argv.size() == 1) { argv.push_back("--noprofile"); argv.push_back("--norc"); argv.push_back("-i"); }
  else if (argv.size() == 1) argv.push_back("-i");
  setenv("PS1", "install-shell# ", 1);
  setenv("DAEMONARCHY_INSTALL_SHELL", "1", 1);
  std::cout << "Root shell beside the installation. The install keeps running; exit closes this pane.\n" << std::flush;
  std::vector<char*> a;
  for (auto& s : argv) a.push_back(const_cast<char*>(s.c_str()));
  a.push_back(nullptr);
  execvp(a[0], a.data());
  return 127;
}

int log_view(const std::map<std::string, std::string>& env) {
  title(env, "log");
  std::string log = getenv_or(env, "DAEMONARCHY_INSTALL_LOG", "/tmp/daemonarchy-install.log");
  std::cout << "Following " << log << ". C-b [ scrolls back (q leaves scroll mode); C-b x closes this pane.\n" << std::flush;
  execlp("tail", "tail", "-n", "5000", "-F", log.c_str(), static_cast<char*>(nullptr));
  return 127;
}

int diagnostics(const std::map<std::string, std::string>& env, bool once) {
  title(env, "diagnostics");
  for (;;) {
    char hb[96];
    std::time_t t = std::time(nullptr);
    std::strftime(hb, sizeof hb, "Diagnostics %H:%M:%S (read-only; refreshes every 5 s; C-b [ scrolls)", std::localtime(&t));
    std::string text;
    for (auto& r : snapshot(hb)) text += (text.empty() ? "" : "\n") + r;
    put(davisual::ansi::clear() + text + "\n");
    if (once) return 0;
    std::this_thread::sleep_for(std::chrono::seconds(5));
  }
}

int remote(const std::map<std::string, std::string>& env, const std::string& self_dir) {
  title(env, "remote-debug");
  std::string command = getenv_or(env, "DAEMONARCHY_REMOTE_DEBUG", self_dir + "/remote-debug");
  std::cout << "Console-approved remote debugging. The installation keeps running whatever you choose here.\n"
               "A listener you keep in the background keeps running after this pane closes.\n\n" << std::flush;
  int result = 127;
  pid_t pid = fork();
  if (pid == 0) { execl(command.c_str(), command.c_str(), "listen", static_cast<char*>(nullptr)); _exit(127); }
  if (pid > 0) { int st = 0; waitpid(pid, &st, 0); result = WIFEXITED(st) ? WEXITSTATUS(st) : 128; }
  std::cout << "\nremote-debug finished (" << result << "). Press Enter to close this pane.\n" << std::flush;
  std::string line;
  std::getline(std::cin, line);
  return 0;
}

std::string read_key() {
  struct termios saved, raw;
  bool tty = tcgetattr(0, &saved) == 0;
  if (tty) { raw = saved; raw.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO)); raw.c_cc[VMIN] = 1; raw.c_cc[VTIME] = 0; tcsetattr(0, TCSANOW, &raw); }
  char buf[16];
  ssize_t n = read(0, buf, sizeof buf);
  if (tty) tcsetattr(0, TCSANOW, &saved);
  return n > 0 ? std::string(buf, static_cast<size_t>(n)) : std::string();
}

int chooser(const std::map<std::string, std::string>& env, const std::string& self_dir) {
  title(env, "choose");
  struct Choice { const char *number, *letter, *label; };
  const Choice choices[] = {{"1", "l", "Install log"}, {"2", "d", "Diagnostics"}, {"3", "r", "Remote debug (console-approved SSH)"}, {"4", "s", "Shell"}};
  std::cout << "What should this pane show?\n\n";
  for (auto& c : choices) std::cout << "  " << c.number << " or " << c.letter << "   " << c.label << "\n";
  std::cout << "\nEnter opens a shell. C-b x closes this pane. The installation keeps running.\n" << std::flush;
  for (;;) {
    std::string key = read_key();
    if (key.empty()) return 0;  // end of input
    if (key == "\r" || key == "\n") return shell(env);
    for (size_t i = 0; i < 4; ++i)
      if (key == choices[i].number || key == choices[i].letter) {
        put(davisual::ansi::clear());
        return i == 0 ? log_view(env) : i == 1 ? diagnostics(env, false) : i == 2 ? remote(env, self_dir) : shell(env);
      }
  }
}

// C-b w: tmux's choose-tree can kill windows, so offer a menu that cannot.
int window_menu() {
  auto r = run_capture({"tmux", "list-windows", "-F", "#{window_index}\t#{window_name}\t#{window_active}"}, 5);
  std::vector<std::string> args = {"tmux"};
  for (auto& a : window_menu_args(r.second)) args.push_back(a);
  std::vector<char*> a;
  for (auto& s : args) a.push_back(const_cast<char*>(s.c_str()));
  a.push_back(nullptr);
  pid_t pid = fork();
  if (pid == 0) { execvp(a[0], a.data()); _exit(127); }
  int st = 0;
  if (pid > 0) waitpid(pid, &st, 0);
  return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
}
}  // namespace

int views_main(const std::vector<std::string>& args, const std::map<std::string, std::string>& env, const std::string& self_dir) {
  std::string view = args.size() > 1 ? args[1] : "chooser";
  if (view == "chooser") return chooser(env, self_dir);
  if (view == "log") return log_view(env);
  if (view == "shell") return shell(env);
  if (view == "remote") return remote(env, self_dir);
  if (view == "diagnostics") return diagnostics(env, false);
  if (view == "diagnostics-once") return diagnostics(env, true);
  if (view == "window-menu") return window_menu();
  std::cerr << "usage: install-views chooser|log|diagnostics|remote|shell|window-menu\n";
  return 2;
}

}  // namespace daeext
