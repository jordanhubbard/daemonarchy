#include "ui.h"

#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <iostream>

#include "util.h"

namespace dnet {

static std::string console_secret(const std::string &prompt) {
  fputs((prompt + ": ").c_str(), stderr);
  struct termios old, quiet;
  bool tty = tcgetattr(0, &old) == 0;
  if (tty) { quiet = old; quiet.c_lflag &= ~(tcflag_t)ECHO; tcsetattr(0, TCSAFLUSH, &quiet); }
  std::string line;
  std::getline(std::cin, line);
  if (tty) tcsetattr(0, TCSAFLUSH, &old);
  fputs("\n", stderr);
  if (std::cin.eof() && line.empty()) throw Cancelled("end of input");
  return line;
}

PlainUi::PlainUi(std::istream *in, std::ostream *out, Secret secret) : in_(in ? in : &std::cin), out_(out ? out : &std::cout), secret_(secret ? secret : Secret(console_secret)) {}
void PlainUi::progress(const std::string &t) { *out_ << t << std::endl; }
void PlainUi::notice(const std::string &t) { *out_ << t << std::endl; }
std::string PlainUi::input(const std::string &prompt, const std::string &def) {
  *out_ << prompt << (def.empty() ? "" : " [" + def + "]") << ": " << std::flush;
  std::string line;
  if (!std::getline(*in_, line)) throw Cancelled("end of input");
  line = trim(line);
  return line.empty() ? def : line;
}
std::string PlainUi::password(const std::string &prompt) { return secret_(prompt); }
bool PlainUi::yesno(const std::string &prompt, bool def) {
  std::string a = lower(input(prompt + (def ? " (Y/n)" : " (y/N)"), ""));
  return a.empty() ? def : a[0] == 'y';
}
std::string PlainUi::menu(const std::string &title, const std::string &prompt, const Items &items) {
  *out_ << "\n" << title << "\n";
  for (size_t i = 0; i < items.size(); i++) *out_ << "  " << (i + 1) << ". " << items[i].second << "\n";
  for (;;) {
    std::string a = input(prompt + " (number, q to cancel)", "1");
    if (a == "q" || a == "Q") throw Cancelled();
    if (!a.empty() && a.size() < 9 && a.find_first_not_of("0123456789") == std::string::npos && std::stoul(a) >= 1 && std::stoul(a) <= items.size()) return items[std::stoul(a) - 1].first;
    *out_ << "Choose a number from 1 to " << items.size() << ".\n";
  }
}

// bsddialog draws its screen with curses on its standard output, which must stay the terminal; the answer comes back on fd 3.
static int run_dialog(const std::vector<std::string> &argv, std::string *out) {
  int p[2];
  if (pipe(p) != 0) return -1;
  fflush(nullptr);
  pid_t pid = fork();
  if (pid < 0) { close(p[0]); close(p[1]); return -1; }
  if (pid == 0) {
    close(p[0]);
    if (p[1] != 3) { dup2(p[1], 3); close(p[1]); }
    std::vector<std::string> real;
    for (auto &s : argv) { if (s == "--stdout") { real.push_back("--output-fd"); real.push_back("3"); } else real.push_back(s); }
    std::vector<char *> a;
    for (auto &s : real) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  close(p[1]);
  char buf[4096];
  ssize_t n;
  std::string got;
  while ((n = read(p[0], buf, sizeof buf)) > 0 || (n < 0 && errno == EINTR)) if (n > 0) got.append(buf, (size_t)n);
  close(p[0]);
  int st = 0;
  waitpid(pid, &st, 0);
  if (out) *out = got;
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

DialogUi::DialogUi(std::string binary, Run run) : binary_(std::move(binary)), run_(run ? run : Run(run_dialog)) {}
std::string DialogUi::ask(const std::vector<std::string> &args) {
  std::vector<std::string> argv = {binary_, "--stdout"};
  argv.insert(argv.end(), args.begin(), args.end());
  std::string out;
  if (run_(argv, &out) != 0) throw Cancelled();
  return trim(out);
}
void DialogUi::progress(const std::string &t) { std::string o; run_({binary_, "--infobox", t, "0", "0"}, &o); }
void DialogUi::notice(const std::string &t) { std::string o; run_({binary_, "--msgbox", t, "0", "0"}, &o); }
std::string DialogUi::input(const std::string &prompt, const std::string &def) { std::string a = ask({"--inputbox", prompt, "0", "0", def}); return a.empty() ? def : a; }
std::string DialogUi::password(const std::string &prompt) { return ask({"--insecure", "--passwordbox", prompt, "0", "0"}); }
bool DialogUi::yesno(const std::string &prompt, bool def) {
  std::vector<std::string> argv = {binary_};
  if (!def) argv.push_back("--default-no");
  argv.insert(argv.end(), {"--yesno", prompt, "0", "0"});
  std::string o;
  return run_(argv, &o) == 0;
}
std::string DialogUi::menu(const std::string &title, const std::string &prompt, const Items &items) {
  std::vector<std::string> a = {"--title", title, "--menu", prompt, "0", "0", std::to_string(items.size())};
  for (auto &kv : items) { a.push_back(kv.first); a.push_back(kv.second); }
  return ask(a);
}

}  // namespace dnet
