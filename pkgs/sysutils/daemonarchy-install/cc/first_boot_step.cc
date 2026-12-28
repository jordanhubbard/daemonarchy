#include "first_boot_step.h"

#include <sys/stat.h>

#include "pkgs/sysutils/daemonarchy-first-boot/first_boot.h"
#include "screens.h"

namespace dinst {

Json first_boot_params(const InstallConfig &config, const std::string &target) {
  Json p = jobj();
  p.set("target", jstr(target));
  p.set("keyboard", jstr(config.keyboard));
  p.set("locale", jstr(config.locale));
  p.set("hostname", jstr(config.hostname));
  p.set("user", jstr(config.accounts.empty() ? "" : config.accounts[0].name));
  p.set("ssh_enable", jbool(config.ssh_enable));
  return p;
}

void h_first_boot(Context &ctx, const Json &p) {
  std::string target = p.at("target").s;
  dfb::Answers a;
  if (const Keyboard *k = find_keyboard(p.at("keyboard").s)) {
    a.keymap = keyboard_vt_map(*k, target + "/usr/share/vt/keymaps");       // the installed system's own keymap files decide
    a.xkb_layout = k->xkb_layout;
    if (a.keymap.empty() && !k->vt.empty()) ctx.say("keymap " + k->vt + " is not in the installed system; the console stays as it is");
  }
  a.locale = p.at("locale").s;
  a.hostname = p.at("hostname").s;
  a.user = p.at("user").s;
  a.ssh_enable = p.at("ssh_enable").b;
  std::string dir = target + "/var/db/daemonarchy";
  for (size_t i = 1; i <= dir.size(); i++) if (i == dir.size() || dir[i] == '/') mkdir(dir.substr(0, i).c_str(), 0755);
  FILE *f = fopen((target + "/" + dfb::ANSWERS_FILE).c_str(), "w");
  if (!f) throw StepError("cannot write the first-boot answers");
  std::string text = a.render();
  bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
  ok = fclose(f) == 0 && ok;
  if (!ok) throw StepError("cannot write the first-boot answers");
  if (!dfb::set_rc_var(target, "daemonarchy_first_boot_enable", "YES")) throw StepError("cannot enable the first-boot service");
}

}  // namespace dinst
