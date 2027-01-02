#include "answers.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

#include "config.h"
#include "screens.h"

namespace dinst {

namespace {

std::string trim(const std::string &s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// A shell-looking value read as data: 'single' is literal, "double" and bare values take a backslash as "the next character as it is". Nothing is
// expanded: $(...) and `...` stay text.
std::string value_of(const std::string &raw, const std::string &key) {
  std::string v = trim(raw), out;
  if (v.size() >= 2 && v.front() == '\'' && v.back() == '\'') {
    out = v.substr(1, v.size() - 2);
    if (out.find('\'') != std::string::npos) throw ConfigError(key + ": a stray quote in the value");
    return out;
  }
  bool dq = v.size() >= 2 && v.front() == '"' && v.back() == '"';
  if (dq) v = v.substr(1, v.size() - 2);
  for (size_t i = 0; i < v.size(); i++) {
    if (v[i] == '\\' && i + 1 < v.size()) out += v[++i];
    else if (dq && v[i] == '"') throw ConfigError(key + ": a stray quote in the value");
    else out += v[i];
  }
  return out;
}

bool truth(const std::string &v, const std::string &key) {
  std::string l;
  for (char c : v) l += (char)tolower((unsigned char)c);
  if (l == "true" || l == "yes" || l == "1" || l == "on") return true;
  if (l == "false" || l == "no" || l == "0" || l == "off" || l.empty()) return false;
  throw ConfigError(key + ": must be true or false");
}

std::vector<std::string> words(const std::string &s) {
  std::vector<std::string> w;
  std::string cur;
  for (char c : s + " ") { if (c == ' ' || c == ',' || c == '\t') { if (!cur.empty()) w.push_back(cur); cur.clear(); } else cur += c; }
  return w;
}

}  // namespace

Json parse_answers(const std::string &text, std::vector<std::string> *notes, const HashRun &run) {
  std::string t = trim(text);
  if (!t.empty() && t[0] == '{') {
    try {
      Json j = Json::parse(t);
      parse_config(j);                               // fail now, naming the field, not later in the plan
      return j;
    } catch (const dnix::Error &e) {
      throw ConfigError(std::string("answers: not valid JSON: ") + e.what());
    }
  }
  // the 1.6.x keys this installer reads and ignores: the wireless and CUDA steps and the like are other programs' now
  static const std::set<std::string> ignored = {"email_address", "wifi_enterprise_profile", "net_dns_source", "apple_firmware_stage",
                                                "install_cuda", "disk_snapshot", "efi_index", "free_start", "install_size_mib", "partition_index", "password_confirmation"};
  std::map<std::string, std::string> kv;
  std::vector<std::string> ssh_keys;
  std::istringstream in(text);
  std::string line;
  int n = 0;
  while (std::getline(in, line)) {
    n++;
    std::string l = trim(line);
    if (l.empty() || l[0] == '#') continue;
    size_t eq = l.find('=');
    std::string key = eq == std::string::npos ? "" : trim(l.substr(0, eq));
    if (key.empty() || key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos || isdigit((unsigned char)key[0]))
      throw ConfigError("answers line " + std::to_string(n) + ": not a key=value line");
    std::string v = value_of(l.substr(eq + 1), key);
    if (key == "ssh_key") ssh_keys.push_back(v);
    else if (kv.count(key)) throw ConfigError("answers: " + key + " is given twice");
    else kv[key] = v;
  }
  Json c = jobj();
  auto take = [&](const char *key) -> const std::string * {
    auto it = kv.find(key);
    return it == kv.end() ? nullptr : &it->second;
  };
  auto copy = [&](const char *key, const char *to) {
    if (const std::string *v = take(key)) c.set(to, jstr(*v));
  };
  copy("disk", "disk"); copy("profile", "profile"); copy("keyboard", "keyboard"); copy("locale", "locale"); copy("timezone", "timezone");
  copy("hostname", "hostname"); copy("manifest", "manifest");
  if (const std::string *v = take("swap_mib")) {
    if (v->empty() || v->find_first_not_of("0123456789") != std::string::npos || v->size() > 6) throw ConfigError("swap_mib: must be a number of MiB");
    c.set("swap_mib", jint(std::stoll(*v)));
  }
  if (const std::string *v = take("ssh_enable")) c.set("ssh_enable", jbool(truth(*v, "ssh_enable")));
  if (const std::string *v = take("sound"); v && !v->empty()) c.set("sound", jstr(*v));   // parse_config checks the word
  if (const std::string *v = take("encrypt_installation")) {
    if (truth(*v, "encrypt_installation")) throw ConfigError("encrypt_installation: disk encryption is not available in this installer yet");
  }
  if (const std::string *v = take("install_mode")) {
    if (*v != "whole_disk") throw ConfigError("install_mode: only whole_disk is available in this installer (partition and free_space are not)");
  }
  // the account: a plain password is hashed here, a hash is taken as it is
  std::string hash;
  if (const std::string *v = take("password_hash")) hash = *v;
  if (const std::string *v = take("password")) {
    if (!hash.empty()) throw ConfigError("password and password_hash are both given");
    if (v->empty()) throw ConfigError("password: empty");
    hash = hash_password(*v, run);
  }
  if (const std::string *u = take("username")) {
    if (!u->empty()) {
      Json acct = jobj();
      acct.set("name", jstr(*u));
      if (!hash.empty()) acct.set("password_hash", jstr(hash));
      acct.set("groups", jarr({"wheel"}));
      if (const std::string *f = take("full_name")) if (!f->empty()) acct.set("full_name", jstr(*f));
      if (!ssh_keys.empty()) acct.set("ssh_keys", jarr(ssh_keys));
      Json accts; accts.type = Json::Array;
      accts.a.push_back(acct);
      c.set("accounts", accts);
    }
  } else if (!ssh_keys.empty()) throw ConfigError("ssh_key: needs a username to install it for");
  std::string root_hash = hash;                       // as in the interview: the same password for root unless the file gives one
  if (const std::string *v = take("root_password_hash")) root_hash = *v;
  if (const std::string *v = take("root_password")) root_hash = v->empty() ? "" : hash_password(*v, run);
  if (!root_hash.empty()) c.set("root_password_hash", jstr(root_hash));
  // the network
  if (const std::string *m = take("net_mode")) {
    if (*m != "dhcp" && *m != "static" && *m != "wifi") throw ConfigError("net_mode: must be dhcp, static or wifi");
    if (*m == "static") {
      Json net = jobj();
      net.set("mode", jstr("static"));
      for (auto pr : {std::make_pair("net_if", "interface"), std::make_pair("net_addr", "address"), std::make_pair("net_gw", "gateway")})
        if (const std::string *v = take(pr.first)) net.set(pr.second, jstr(*v));
      net.set("dns", jarr(take("net_dns") ? words(*take("net_dns")) : std::vector<std::string>{}));
      c.set("network", net);
    } else if (*m == "wifi") {
      Json net = jobj();
      net.set("mode", jstr("wifi"));
      if (const std::string *v = take("net_if")) net.set("interface", jstr(*v));        // the radio
      for (auto pr : {std::make_pair("wifi_ssid", "wifi_ssid"), std::make_pair("wifi_psk", "wifi_psk"), std::make_pair("wifi_country", "wifi_country")})
        if (const std::string *v = take(pr.first)) net.set(pr.second, jstr(*v));
      if (const std::string *v = take("wifi_hidden")) net.set("wifi_hidden", jbool(truth(*v, "wifi_hidden")));
      net.set("dns", jarr(take("net_dns") ? words(*take("net_dns")) : std::vector<std::string>{}));
      c.set("network", net);
    }
  }
  // what to install besides the system: the monorepo (ports and src are both views of it)
  bool want_src = false;
  for (const char *k : {"install_src", "install_ports"}) if (const std::string *v = take(k)) want_src = truth(*v, k) || want_src;
  if (want_src) {
    c.set("source", jstr("git"));
    c.set("source_git", jstr(DEFAULT_SOURCE_GIT));
  }
  Json cr = jobj();
  cr.set("install_failures", jbool(take("crash_install_failures") ? truth(*take("crash_install_failures"), "crash_install_failures") : false));
  cr.set("platform_success", jbool(take("crash_platform_success") ? truth(*take("crash_platform_success"), "crash_platform_success") : false));
  c.set("crash_reporting", cr);
  static const std::set<std::string> read_keys = {"disk", "profile", "keyboard", "locale", "timezone", "hostname", "manifest", "swap_mib", "ssh_enable", "sound", "encrypt_installation",
                                                  "install_mode", "password_hash", "password", "username", "full_name", "root_password_hash", "root_password", "net_mode",
                                                  "net_if", "net_addr", "net_gw", "net_dns", "wifi_ssid", "wifi_psk", "wifi_country", "wifi_hidden", "install_src", "install_ports", "crash_install_failures", "crash_platform_success"};
  for (auto &p : kv) {
    if (read_keys.count(p.first)) {
      // the Wi-Fi keys mean something only with net_mode=wifi; with a wired answer they are read and left unused, as 1.6.x's fallback was not kept
      if (p.first.rfind("wifi_", 0) == 0 && !(take("net_mode") && *take("net_mode") == "wifi") && notes) notes->push_back(p.first);
      continue;
    }
    if (ignored.count(p.first)) { if (notes) notes->push_back(p.first); continue; }
    throw ConfigError("answers: unknown key " + p.first);
  }
  return c;
}

Resolved resolve_answers(Json a, const std::vector<Disk> &disks, const std::vector<Profile> &profiles, const std::string &arch,
                         const std::vector<std::string> &exclude) {
  Resolved r;
  const Json *d = a.find("disk");
  std::string disk = d && d->is(Json::String) ? d->s : "";
  std::vector<std::string> freed;
  for (auto &x : disks) {
    bool never = x.name.rfind("cd", 0) == 0 || x.name.rfind("md", 0) == 0;
    for (auto &e : exclude) if (e == x.name) never = true;
    if (!x.in_use() && !x.is_install_medium && !never) freed.push_back(x.name);
  }
  if (disk.empty() || disk == "auto") {
    if (freed.size() != 1) {
      std::string l;
      for (size_t i = 0; i < freed.size(); i++) l += (i ? ", " : "") + freed[i];
      throw ConfigError(freed.empty() ? "disk: no disk is free to install on" : "disk=auto needs exactly one free disk; found " + l + ". Name the disk.");
    }
    disk = freed[0];
    a.set("disk", jstr(disk));
  }
  bool named_free = false;
  for (auto &f : freed) if (f == disk) named_free = true;
  if (!named_free) throw ConfigError("disk: " + disk + " is not a free disk (it is mounted, in a pool, the install medium, or not there)");
  a.set("confirm_erase", jstr(disk));      // naming the disk in the answers is the authority to erase it
  std::string pid;
  if (const Json *p = a.find("profile")) if (p->is(Json::String)) pid = p->s;
  const Json *man = a.find("manifest");
  bool has_manifest = man && man->is(Json::String) && !man->s.empty();
  std::vector<Profile> mine;
  for (auto &p : profiles) if (p.arch == arch) mine.push_back(p);
  if (pid.empty() && !has_manifest) {
    const Profile *def = default_profile(profiles, arch);
    if (!def) throw ConfigError("profile: the answers name no profile and the medium has no single default for " + arch);
    pid = def->id;
    a.set("profile", jstr(pid));
  }
  for (auto &p : mine) if (p.id == pid) r.profile = p;
  // as in the interview: a profile that names a signed source set gives the monorepo from it, else a clone of the public repository
  if (const Json *src = a.find("source")) if (src->is(Json::String) && src->s == "git" && !r.profile.source_set.empty()) {
    a.set("source", jstr("set"));
    for (auto it = a.o.begin(); it != a.o.end(); ++it) if (it->first == "source_git") { a.o.erase(it); break; }
  }
  // the same groups as the interview gives (video for a desktop profile)
  if (const Json *accts = a.find("accounts")) {
    Json fixed; fixed.type = Json::Array;
    for (auto acct : accts->a) { acct.set("groups", jarr(account_groups(pid))); fixed.a.push_back(acct); }
    a.set("accounts", fixed);
  }
  r.config = a;
  return r;
}

// ---------------------------------------------------------------- the CIDATA drive

namespace {
bool real_exists(const std::string &p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0;
}
bool real_read(const std::string &p, std::string *out) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  *out = ss.str();
  return true;
}
}  // namespace

CidataEnv::CidataEnv()
    : exists(real_exists),
      run([](const std::vector<std::string> &argv) { std::string out; return run_capture(argv, nullptr, &out); }),
      read(real_read),
      output([](const std::vector<std::string> &argv) { std::string out; return run_capture(argv, nullptr, &out) == 0 ? out : std::string(); }),
      make_dir([]() -> std::string {
        char tmpl[] = "/tmp/cidata.XXXXXX";
        return mkdtemp(tmpl) ? tmpl : "";
      }),
      remove_dir([](const std::string &d) { rmdir(d.c_str()); }) {}

namespace {
// "msdosfs/CIDATA  N/A  nda2p1" in geom label status: the disk under the label
std::string disk_of_label(const CidataEnv &env, const std::string &label) {
  std::istringstream in(env.output ? env.output({"geom", "label", "status"}) : std::string());
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream w(line);
    std::string name, status, comp;
    if (!(w >> name >> status >> comp) || name != label) continue;
    size_t p = comp.rfind('p');
    if (p != std::string::npos && p > 0 && comp.find_first_not_of("0123456789", p + 1) == std::string::npos && p + 1 < comp.size()) comp.erase(p);
    return comp;
  }
  return "";
}
}  // namespace

bool read_cidata(const CidataEnv &env, std::string *text, std::string *disk) {
  // the volume's label is its device node under /dev/<filesystem>/ (geom label), whichever of the three formats it was made as
  static const struct { const char *node, *type; } kinds[] = {{"/dev/msdosfs/CIDATA", "msdosfs"}, {"/dev/iso9660/CIDATA", "cd9660"}, {"/dev/ufs/CIDATA", "ufs"}};
  for (auto &k : kinds) {
    if (!env.exists(k.node)) continue;
    std::string dir = env.make_dir();
    if (dir.empty()) throw ConfigError("CIDATA: cannot make a directory to mount it on");
    if (env.run({"mount", "-t", k.type, "-o", "ro", k.node, dir}) != 0) {
      env.remove_dir(dir);
      throw ConfigError(std::string("CIDATA: cannot mount ") + k.node + " read-only as " + k.type);
    }
    bool ok = env.read(dir + "/" + ANSWERS_NAME, text);
    env.run({"umount", dir});
    env.remove_dir(dir);
    if (!ok) throw ConfigError(std::string("CIDATA: the drive has no ") + ANSWERS_NAME);
    if (disk) *disk = disk_of_label(env, std::string(k.type == std::string("cd9660") ? "iso9660" : k.type) + "/CIDATA");
    return true;
  }
  return false;
}

bool load_answers_text(const std::string &spec, std::string *text, const CidataEnv &env, const HttpGet &get, std::string *cidata_disk) {
  if (spec == "cidata" || spec == "auto") {
    if (read_cidata(env, text, cidata_disk)) return true;
    if (spec == "auto") return false;
    throw ConfigError("CIDATA: no drive with that label is attached");
  }
  if (spec.rfind("http://", 0) == 0 || spec.rfind("https://", 0) == 0) {
    try {
      *text = get(spec, 1 << 20);
    } catch (const std::exception &e) {
      throw ConfigError("answers: cannot fetch " + spec + ": " + e.what());
    }
    return true;
  }
  if (!env.read(spec, text)) throw ConfigError("answers: cannot read " + spec);
  return true;
}

// ---------------------------------------------------------------- the prompter that asks nothing

UnattendedPrompter::UnattendedPrompter(std::ostream *log) : log_(log ? log : &std::cerr) {}
void UnattendedPrompter::say(const std::string &text) { *log_ << text << "\n"; }
std::string UnattendedPrompter::ask(const std::string &prompt, const std::string &) { throw Cancelled("the answers do not say: " + prompt); }
std::string UnattendedPrompter::password(const std::string &prompt) { throw Cancelled("the answers do not say: " + prompt); }
bool UnattendedPrompter::yesno(const std::string &prompt, bool) {
  *log_ << "unattended: not confirmed: " << prompt << "\n";
  return false;
}
std::string UnattendedPrompter::choose(const std::string &prompt, const std::vector<std::pair<std::string, std::string>> &) {
  throw Cancelled("the answers do not say: " + prompt);
}

}  // namespace dinst
