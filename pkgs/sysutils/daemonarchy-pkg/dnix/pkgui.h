// What the window shows and does, without a toolkit, so it is tested without a display: which applications in which view for which
// query, what one application is, the queue of requested changes and the plans it makes, one run of the privileged helper from the
// plan the user reviews to the result, and the colours. gui/window.cc only draws these and calls them.
#pragma once
#include <sys/types.h>

#include <optional>
#include <string>
#include <vector>

#include "plan.h"
#include "repo.h"

namespace dnix {

enum class View { Browse, Installed, Updates, Queue, Repositories };
const char *view_name(View v);

struct Row {
  std::string name, version, comment, badge, category, kind;   // badge: installed, update or available
};

struct Detail {
  std::string name, title, comment, note, category, kind, version, installed_version;
  int64_t size = 0, installed_size = 0;
  std::vector<std::string> requires_;
  std::vector<std::string> actions;   // of install, upgrade, remove
  std::string unavailable;            // why nothing can be done, when so
};

struct QueueEntry {
  std::string action, name;           // install, upgrade or remove
};

class Browser {
 public:
  Browser(Catalog catalog, std::vector<Installed> installed, RepoConfig config, std::string root);
  // The rows of a view for a query (names, comments and categories; every word). total is the number matching before the limit.
  std::vector<Row> rows(View view, const std::string &query, size_t limit = 200, size_t *total = nullptr) const;
  std::optional<Detail> detail(const std::string &name) const;
  std::vector<std::string> repository_lines() const;
  size_t updates() const;

  // The queue of requested changes; asking for the same thing twice changes nothing, asking for the opposite replaces it.
  void enqueue(const std::string &action, const std::string &name);
  void dequeue(const std::string &name);
  void clear_queue() { queue_.clear(); }
  const std::vector<QueueEntry> &queue() const { return queue_; }
  // One plan per action in the queue: installs, upgrades, then removals.
  std::vector<Plan> plans() const;

 private:
  Catalog catalog_;
  std::vector<Installed> installed_;
  RepoConfig config_;
  std::string root_;
  std::vector<QueueEntry> queue_;
  std::string badge(const App &a) const;
};

// The command that runs a plan as root: [elevate...] helper ACTION --identity ID [extra...] NAME...
std::vector<std::string> helper_argv(const Plan &plan, const std::string &helper, const std::vector<std::string> &elevate,
                                     const std::vector<std::string> &extra = {});
// How the window gains administrator rights: sudo with the user's askpass program when there is one (a window has no terminal),
// else sudo that never prompts (it works when the user's rules allow it, and fails clearly when not).
std::vector<std::string> default_elevate();

// One run of the helper as the window sees it, built from its output lines.
struct Progress {
  std::string state = "idle";         // idle, running, done, failed or refused
  std::string phase, reason, detail, identity;
  int total = 0, started = 0, exit_code = 0, generation = 0;
  std::vector<std::string> log;
  void begin(int items);
  void feed(const std::string &line);
  void finish_process(int status);    // the process ended: a run that said nothing final failed
  double fraction() const;            // 0..1
  std::string text() const;           // one line for the sheet
};

// A child process whose output is read without blocking, from the window's main loop.
class Child {
 public:
  ~Child();
  bool start(const std::vector<std::string> &argv, std::string *error);
  int fd() const { return fd_; }
  std::vector<std::string> read_lines();            // what arrived since the last call (whole lines)
  bool finished(int *status);                       // true once the process has ended and its output is drained
  void terminate();

 private:
  pid_t pid_ = -1;
  int fd_ = -1;
  std::string partial_;
  bool exited_ = false;
  int status_ = 0;
};

// The colours of the window as one CSS text: the SDK palette (daemonarchy_visual.palette) turned into the toolkit's style sheet.
std::string theme_css();
std::string chip_text(const std::string &kind);   // the word that goes with a colour: colour is never the only meaning

}  // namespace dnix
