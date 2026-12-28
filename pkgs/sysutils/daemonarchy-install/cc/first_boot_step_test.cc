// first_boot_step_test: the plan step that leaves the first-boot answers in the installed tree.
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <fstream>
#include <sstream>

#include "first_boot_step.h"
#include "plan.h"

using namespace dinst;

static int failures = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)
static std::string slurp(const std::string &p) { std::ifstream f(p); std::stringstream s; s << f.rdbuf(); return s.str(); }
static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }

int main() {
  std::string root = "/tmp/first_boot_step_test." + std::to_string(getpid());
  for (const char *d : {"", "/usr", "/usr/share", "/usr/share/vt", "/usr/share/vt/keymaps"}) mkdir((root + d).c_str(), 0755);
  std::ofstream(root + "/usr/share/vt/keymaps/de.kbd") << "x";
  Json j = Json::parse("{\"disk\":\"nda0\",\"profile\":\"base\",\"keyboard\":\"de\",\"locale\":\"de_DE.UTF-8\",\"hostname\":\"box\",\"ssh_enable\":true,"
                       "\"accounts\":[{\"name\":\"alice\"}]}");
  InstallConfig c = parse_config(j);
  Json p = first_boot_params(c, root);
  CHECK(p.at("keyboard").s == "de-latin1" && p.at("user").s == "alice" && p.at("ssh_enable").b);
  Context ctx;
  ctx.config = &c;
  std::string said;
  ctx.log = [&](const std::string &m) { said += m + "\n"; };
  h_first_boot(ctx, p);
  std::string a = slurp(root + "/var/db/daemonarchy/first-boot.conf");
  CHECK(has(a, "keymap=de.kbd\n") && has(a, "xkb_layout=de\n") && has(a, "locale=de_DE.UTF-8\n") && has(a, "user=alice\n") && has(a, "ssh_enable=yes\n"));
  CHECK(has(slurp(root + "/etc/rc.conf.local"), "daemonarchy_first_boot_enable=\"YES\""));
  // a layout whose keymap the installed system does not carry leaves the console alone and says so
  Json q = first_boot_params(parse_config(Json::parse("{\"disk\":\"nda0\",\"profile\":\"base\",\"keyboard\":\"fr\"}")), root);
  said.clear();
  h_first_boot(ctx, q);
  CHECK(has(slurp(root + "/var/db/daemonarchy/first-boot.conf"), "keymap=\n") && has(said, "fr.kbd is not in the installed system"));
  fprintf(stderr, "%d checks, %d failures\n", checks, failures);
  std::string cmd = "rm -rf " + root;
  if (system(cmd.c_str())) {}
  return failures ? 1 : 0;
}
