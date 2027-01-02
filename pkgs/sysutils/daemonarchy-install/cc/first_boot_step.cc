#include "first_boot_step.h"

#include <sys/stat.h>
#include <cstdio>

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
  if (!config.sound.empty()) p.set("sound", jstr(config.sound));
  return p;
}

namespace {
bool slurp_file(const std::string &path, std::string *out) {
  FILE *f = fopen(path.c_str(), "r");
  if (!f) return false;
  char buf[4096];
  size_t n;
  out->clear();
  while ((n = fread(buf, 1, sizeof buf, f)) > 0 && out->size() <= 65536) out->append(buf, n);
  fclose(f);
  return true;
}
void put_file(const std::string &path, const std::string &data, bool append, mode_t mode) {
  FILE *fp = fopen(path.c_str(), append ? "a" : "w");
  if (!fp) throw StepError("cannot write " + path);
  fchmod(fileno(fp), mode);
  bool ok = fwrite(data.data(), 1, data.size(), fp) == data.size();
  ok = fclose(fp) == 0 && ok;
  if (!ok) throw StepError("cannot write " + path);
}
}  // namespace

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
  if (const Json *s = p.find("sound")) a.sound = s->s;
  std::string dir = target + "/var/db/daemonarchy";
  for (size_t i = 1; i <= dir.size(); i++) if (i == dir.size() || dir[i] == '/') mkdir(dir.substr(0, i).c_str(), 0755);
  FILE *f = fopen((target + "/" + dfb::ANSWERS_FILE).c_str(), "w");
  if (!f) throw StepError("cannot write the first-boot answers");
  std::string text = a.render();
  bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
  ok = fclose(f) == 0 && ok;
  if (!ok) throw StepError("cannot write the first-boot answers");
  if (!dfb::set_rc_var(target, "daemonarchy_first_boot_enable", "YES")) throw StepError("cannot enable the first-boot service");
  if (!a.sound.empty()) {   // the loader passes it to kenv, where the player reads it at every boot
    mkdir((target + "/boot").c_str(), 0755);
    const std::string conf = target + "/boot/loader.conf.local", line = "daemonarchy.sound=\"" + a.sound + "\"\n";
    std::string have;
    if (!slurp_file(conf, &have) || have.find(line) == std::string::npos) put_file(conf, line, true, 0644);
  }
}

Json wifi_params(const InstallConfig &config, const std::string &target) {
  Json p = jobj();
  p.set("target", jstr(target));
  p.set("mode", jstr(config.network.mode));          // wifi: the answers name the network; otherwise the live session's saved profile, if any
  p.set("radio", jstr(config.network.interface));
  p.set("ssid", jstr(config.network.wifi_ssid));
  p.set("country", jstr(config.network.wifi_country));
  p.set("hidden", jbool(config.network.wifi_hidden));
  return p;
}

void h_wifi(Context &ctx, const Json &p) {
  const InstallConfig &cfg = *ctx.config;
  std::string target = p.at("target").s;
  const Json *nb = p.find("net_bin");                                  // tests name another program; a plan never does
  std::string net = nb && nb->is(Json::String) ? nb->s : "daemonarchy-net";
  std::string dir = target + "/etc";
  mkdir(dir.c_str(), 0755);
  std::string wpa, radio, country = p.at("country").s;
  if (p.at("mode").s == "wifi") {
    // unattended: the answers name the network. The psk is on standard input only, never on a command line.
    radio = p.at("radio").s;
    std::vector<std::string> conf = {net, "wifi", "config", p.at("ssid").s, "--psk-stdin"};
    if (p.at("hidden").b) conf.push_back("--hidden");
    if (!country.empty()) conf.insert(conf.end(), {"--country", country});
    std::string psk = cfg.network.wifi_psk + "\n";
    wpa = default_exec_output(conf, &psk);
    if (wpa.empty()) throw StepError("daemonarchy-net printed no wpa_supplicant.conf");
  } else {
    // the common case: the live session joined a network and `daemonarchy-net wifi save` kept its profile with the debug grant, so the key never
    // passes through the answers. No saved profile means no Wi-Fi was used: nothing to write.
    const Json *sd = p.find("saved_dir");
    std::string saved = sd && sd->is(Json::String) ? sd->s : "/var/db/daemonarchy/remote-debug";
    std::string parent;
    if (!slurp_file(saved + "/wifi.conf", &wpa) || !slurp_file(saved + "/wifi-parent", &parent) || wpa.empty()) {
      ctx.say("no Wi-Fi profile was saved by the live session: nothing to write");
      return;
    }
    while (!parent.empty() && isspace((unsigned char)parent.back())) parent.pop_back();
    if (parent.empty() || parent.size() > 15 || parent.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789") != std::string::npos)
      throw StepError("the saved Wi-Fi radio name is not valid");
    radio = parent;
  }
  std::vector<std::string> rc = {net, "wifi", "rcconf", radio};
  if (!country.empty()) rc.insert(rc.end(), {"--country", country});
  std::string lines = default_exec_output(rc, nullptr);
  if (lines.empty()) throw StepError("daemonarchy-net printed no rc.conf lines for the radio");
  put_file(dir + "/wpa_supplicant.conf", wpa, false, 0600);           // it holds the key
  put_file(dir + "/rc.conf.local", lines, true, 0644);
  ctx.say("Wi-Fi on " + radio + " configured for the installed system");
}

void h_debug_export(Context &ctx, const Json &p) {
  try {
    const Json *db = p.find("debug_bin");
    default_exec_output({db && db->is(Json::String) ? db->s : "daemonarchy-debug", "export", p.at("target").s}, nullptr);
    ctx.say("the retained remote-debug grant and host key are on the installed system");
  } catch (const StepError &e) {
    ctx.say(std::string("no remote-debug grant exported: ") + e.what());   // none retained (exit 1) or no tool on this medium: the install goes on
  }
}

}  // namespace dinst
