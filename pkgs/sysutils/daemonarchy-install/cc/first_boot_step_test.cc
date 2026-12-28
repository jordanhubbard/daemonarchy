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
  // the Wi-Fi step: the programs' output lands in the installed tree, the psk only on standard input, the wpa_supplicant.conf at 0600
  {
    const std::string key(12, 'k');
    InstallConfig w = parse_config(Json::parse("{\"disk\":\"nda0\",\"profile\":\"base\",\"network\":{\"mode\":\"wifi\",\"interface\":\"iwlwifi0\",\"wifi_ssid\":\"Home\","
                                               "\"wifi_psk\":\"" + key + "\",\"wifi_country\":\"DE\",\"wifi_hidden\":true}}"));
    Context wc;
    wc.config = &w;
    wc.log = [&](const std::string &m) { said += m + "\n"; };
    Json wp = wifi_params(w, root);
    wp.set("net_bin", jstr("echo"));                               // prints its arguments: proves what the step asked for
    h_wifi(wc, wp);
    std::string wpa = slurp(root + "/etc/wpa_supplicant.conf"), rcl = slurp(root + "/etc/rc.conf.local");
    CHECK(has(wpa, "wifi config Home --psk-stdin --hidden --country DE") && !has(wpa, key) && has(rcl, "wifi rcconf iwlwifi0 --country DE"));
    struct stat sb;
    CHECK(stat((root + "/etc/wpa_supplicant.conf").c_str(), &sb) == 0 && (sb.st_mode & 0777) == 0600);
    wp.set("net_bin", jstr("true"));                               // prints nothing: a refusal, not an empty config
    bool refused = false;
    try { h_wifi(wc, wp); } catch (const StepError &) { refused = true; }
    CHECK(refused);
    // the common case: the live session's saved profile is used as it is; the answers carry no key
    {
      InstallConfig d = parse_config(Json::parse("{\"disk\":\"nda0\",\"profile\":\"base\"}"));
      Context dc;
      dc.config = &d;
      dc.log = [&](const std::string &m) { said += m + "\n"; };
      std::string saved = root + "/saved";
      mkdir(saved.c_str(), 0700);
      Json sp = wifi_params(d, root);
      sp.set("net_bin", jstr("echo"));
      sp.set("saved_dir", jstr(saved));
      said.clear();
      h_wifi(dc, sp);
      CHECK(has(said, "nothing to write"));                      // nothing saved: no Wi-Fi was used
      std::ofstream(saved + "/wifi.conf") << "network={ssid=\"Live\"}\n";
      std::ofstream(saved + "/wifi-parent") << "ath0\n";
      std::string rc2 = slurp(root + "/etc/rc.conf.local");
      h_wifi(dc, sp);
      CHECK(has(slurp(root + "/etc/wpa_supplicant.conf"), "ssid=\"Live\"") && has(slurp(root + "/etc/rc.conf.local"), "wifi rcconf ath0"));
      CHECK(stat((root + "/etc/wpa_supplicant.conf").c_str(), &sb) == 0 && (sb.st_mode & 0777) == 0600);
      std::ofstream(saved + "/wifi-parent") << "../etc\n";
      bool bad = false;
      try { h_wifi(dc, sp); } catch (const StepError &) { bad = true; }
      CHECK(bad);                                                // a radio name that is not a radio name is refused
      (void)rc2;
    }
    Json dp = jobj();
    dp.set("target", jstr(root));
    dp.set("debug_bin", jstr("echo"));
    said.clear();
    h_debug_export(wc, dp);
    CHECK(has(said, "retained remote-debug grant"));
    dp.set("debug_bin", jstr("false"));                       // nothing retained: the install goes on
    said.clear();
    h_debug_export(wc, dp);
    CHECK(has(said, "no remote-debug grant exported"));
    dp.set("debug_bin", jstr("/nonexistent/daemonarchy-debug"));
    h_debug_export(wc, dp);
    CHECK(has(said, "no remote-debug grant exported"));
  }
  fprintf(stderr, "%d checks, %d failures\n", checks, failures);
  std::string cmd = "rm -rf " + root;
  if (system(cmd.c_str())) {}
  return failures ? 1 : 0;
}
