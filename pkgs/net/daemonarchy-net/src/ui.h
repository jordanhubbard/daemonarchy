// daemonarchy-net screens: one small interface, three implementations: plain text lines (a pipe, a log), Daemonarchy's own screens (the installer's
// look), and a scripted one for tests. The screens in screens.cc are written against Ui only.
#pragma once
#include <functional>
#include <istream>
#include <memory>
#include <ostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "pkgs/sysutils/daemonarchy-tui/tui.h"

namespace dnet {

struct Cancelled : std::runtime_error {
  explicit Cancelled(const std::string &w = "cancelled") : std::runtime_error(w) {}
};

class Ui {
 public:
  using Items = std::vector<std::pair<std::string, std::string>>;  // tag, text
  virtual ~Ui() = default;
  virtual void progress(const std::string &text) = 0;   // a status line while work goes on (a non-blocking box)
  virtual void notice(const std::string &text) = 0;     // read and acknowledge
  virtual std::string menu(const std::string &title, const std::string &prompt, const Items &items) = 0;  // returns a tag; Cancelled on escape
  virtual std::string input(const std::string &prompt, const std::string &def = "") = 0;
  virtual std::string password(const std::string &prompt) = 0;
  virtual bool yesno(const std::string &prompt, bool def) = 0;
};

class PlainUi : public Ui {
 public:
  using Secret = std::function<std::string(const std::string &)>;
  PlainUi(std::istream *in, std::ostream *out, Secret secret = nullptr);
  void progress(const std::string &text) override;
  void notice(const std::string &text) override;
  std::string menu(const std::string &title, const std::string &prompt, const Items &items) override;
  std::string input(const std::string &prompt, const std::string &def) override;
  std::string password(const std::string &prompt) override;
  bool yesno(const std::string &prompt, bool def) override;
 private:
  std::istream *in_;
  std::ostream *out_;
  Secret secret_;
};

// Daemonarchy's own screens (//pkgs/sysutils/daemonarchy-tui): the logo, the title, a menu, field, Yes/No or message on the console or a serial line.
// The terminal is replaceable for tests (keys through a pipe).
class ScreenUi : public Ui {
 public:
  ScreenUi();                                   // standard input and output
  explicit ScreenUi(dtui::Terminal &terminal);
  void progress(const std::string &text) override;
  void notice(const std::string &text) override;
  std::string menu(const std::string &title, const std::string &prompt, const Items &items) override;
  std::string input(const std::string &prompt, const std::string &def) override;
  std::string password(const std::string &prompt) override;
  bool yesno(const std::string &prompt, bool def) override;
 private:
  std::unique_ptr<dtui::Terminal> own_;
  dtui::Terminal &t_;
};

}  // namespace dnet
