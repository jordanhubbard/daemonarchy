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

ScreenUi::ScreenUi() : own_(new dtui::Terminal(0, 1, dtui::Options::from_environment())), t_(*own_) {}
ScreenUi::ScreenUi(dtui::Terminal &terminal) : t_(terminal) {}

template <class F> static auto screen(F &&f) -> decltype(f()) {
  try {
    return f();
  } catch (const dtui::Cancelled &e) {
    throw Cancelled(e.what());
  }
}
void ScreenUi::progress(const std::string &t) { t_.set_title("Network"); t_.status(t); }
void ScreenUi::notice(const std::string &t) { screen([&] { t_.notice(t); return 0; }); }
std::string ScreenUi::input(const std::string &prompt, const std::string &def) { std::string a = trim(screen([&] { return t_.input(prompt, def); })); return a.empty() ? def : a; }
std::string ScreenUi::password(const std::string &prompt) { return screen([&] { return t_.password(prompt); }); }
bool ScreenUi::yesno(const std::string &prompt, bool def) { return screen([&] { return t_.yesno(prompt, def); }); }
std::string ScreenUi::menu(const std::string &title, const std::string &prompt, const Items &items) {
  t_.set_title(title);
  return screen([&] { return t_.menu(prompt, items); });
}

}  // namespace dnet
