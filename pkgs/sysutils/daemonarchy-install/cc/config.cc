#include "config.h"

#include <algorithm>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

#include "screens.h"

namespace dinst {
namespace {

bool re(const std::string &s, const char *pat) { return std::regex_match(s, std::regex(pat)); }
void need(bool cond, const std::string &field, const std::string &why) {
  if (!cond) throw ConfigError(field + ": " + why);
}
std::string pyr(const std::string &s) { return "'" + s + "'"; }   // Python's %r for plain text

std::string get_str(const Json &d, const char *key, const std::string &def = "") {
  const Json *v = d.find(key);
  if (!v) return def;
  need(v->is(Json::String), key, "must be a string");
  return v->s;
}
int64_t get_int(const Json &d, const char *key, int64_t def) {
  const Json *v = d.find(key);
  if (!v) return def;
  need(v->is(Json::Int) && v->i >= 0, key, "must be a non-negative integer");
  return v->i;
}
bool get_bool(const Json &d, const char *key, bool def = false) {
  const Json *v = d.find(key);
  if (!v) return def;
  need(v->is(Json::Bool), key, "must be true or false");
  return v->b;
}
std::vector<std::string> get_strs(const Json &d, const char *key) {
  std::vector<std::string> out;
  const Json *v = d.find(key);
  if (!v) return out;
  need(v->is(Json::Array), key, "must be a list of non-empty strings");
  for (auto &x : v->a) {
    need(x.is(Json::String) && !x.s.empty(), key, "must be a list of non-empty strings");
    out.push_back(x.s);
  }
  return out;
}

const char *HOSTNAME = "[A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?(\\.[A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?)*";
const char *USER = "[a-z_][a-z0-9_-]{0,31}";
const char *POOL = "[A-Za-z][A-Za-z0-9_.:-]{0,63}";
const char *LABEL = "[A-Za-z][A-Za-z0-9_.-]{0,62}";
const char *HASH = "\\$[0-9a-z]+\\$[./A-Za-z0-9$,=+-]+";
const char *TIMEZONE = "[A-Za-z0-9_+-]+(/[A-Za-z0-9_+-]+){0,2}";

Account parse_account(const Json &d) {
  need(d.is(Json::Object), "accounts", "each account must be an object");
  Account a;
  a.name = get_str(d, "name");
  need(re(a.name, USER), "accounts.name", pyr(a.name) + " is not a valid account name");
  need(a.name != "root", "accounts.name", "root is configured by root_password_hash, not as an account");
  a.password_hash = get_str(d, "password_hash");
  need(a.password_hash.empty() || re(a.password_hash, HASH), "accounts.password_hash", "must be a crypt(3) hash, never a plain password");
  a.ssh_keys = get_strs(d, "ssh_keys");
  static const std::set<std::string> kinds{"ssh-ed25519", "ssh-rsa", "ecdsa-sha2-nistp256", "ecdsa-sha2-nistp384", "ecdsa-sha2-nistp521",
                                           "sk-ssh-ed25519@openssh.com"};
  for (auto &k : a.ssh_keys)
    need(kinds.count(k.substr(0, k.find(' '))) > 0, "accounts.ssh_keys", "not a public key line (a private key must never be placed here)");
  auto g = get_strs(d, "groups");
  if (!g.empty()) a.groups = g;
  for (auto &x : a.groups) need(re(x, USER), "accounts.groups", pyr(x) + " is not a valid group name");
  a.shell = get_str(d, "shell", "/bin/sh");
  bool dots = false;
  {
    std::stringstream ss(a.shell);
    std::string part;
    while (std::getline(ss, part, '/')) if (part == "..") dots = true;
  }
  need(!a.shell.empty() && a.shell[0] == '/' && !dots, "accounts.shell", "must be an absolute path");
  a.uid = get_int(d, "uid", 0);
  a.full_name = get_str(d, "full_name");
  return a;
}

Network parse_network(const Json &d) {
  need(d.is(Json::Object), "network", "must be an object");
  Network n;
  n.mode = get_str(d, "mode", "dhcp");
  need(n.mode == "dhcp" || n.mode == "static" || n.mode == "wifi", "network.mode", "must be dhcp, static or wifi");
  n.interface = get_str(d, "interface");
  n.address = get_str(d, "address");
  n.gateway = get_str(d, "gateway");
  n.dns = get_strs(d, "dns");
  n.wifi_ssid = get_str(d, "wifi_ssid");
  n.wifi_psk = get_str(d, "wifi_psk");
  n.wifi_country = get_str(d, "wifi_country");
  n.wifi_hidden = get_bool(d, "wifi_hidden");
  if (n.mode == "wifi") {
    need(!n.interface.empty() && re(n.interface, "[a-z]+[0-9]+"), "network", "wifi needs the radio as interface (iwlwifi0, ...)");
    need(!n.wifi_ssid.empty() && n.wifi_ssid.size() <= 32 && n.wifi_ssid[0] != '-' && n.wifi_ssid.find_first_of("\n\r") == std::string::npos, "network.wifi_ssid",
         "wifi needs a network name of 1 to 32 characters, not starting with -");
    need(n.wifi_psk.empty() || (n.wifi_psk.size() >= 8 && n.wifi_psk.size() <= 63 && n.wifi_psk.find_first_of("\n\r") == std::string::npos), "network.wifi_psk",
         "must be 8 to 63 characters, or empty for an open network");
    need(n.wifi_country.empty() || re(n.wifi_country, "[A-Z]{2}"), "network.wifi_country", "is two capital letters, like US or DE");
  } else {
    need(n.wifi_ssid.empty() && n.wifi_psk.empty() && n.wifi_country.empty() && !n.wifi_hidden, "network", "wifi_* fields are only for mode wifi");
  }
  if (n.mode == "static") need(!n.interface.empty() && !n.address.empty() && !n.gateway.empty(), "network", "static needs interface, address and gateway");
  return n;
}

bool starts(const std::string &s, const char *p) { return s.rfind(p, 0) == 0; }

}  // namespace

InstallConfig parse_config(const Json &data) {
  need(data.is(Json::Object), "config", "must be a JSON object");
  if (const Json *f = data.find("format")) need(f->is(Json::String) && f->s == CONFIG_FORMAT, "format", std::string("unsupported; expected ") + CONFIG_FORMAT);
  static const std::set<std::string> known{"format", "disk", "profile", "confirm_erase", "hostname", "timezone", "locale", "pool",
                                           "boot_environment", "keyboard", "ssh_enable", "esp_mib", "swap_mib", "compression", "accounts", "root_password_hash",
                                           "network", "sources", "trusted_keys", "allow_unsigned_dev", "crash_reporting", "manifest",
                                           "confirm_unverified_manifest", "source", "source_set", "source_git", "sound"};
  std::vector<std::string> extra;
  for (auto &kv : data.o) if (!known.count(kv.first)) extra.push_back(kv.first);
  std::sort(extra.begin(), extra.end());
  need(extra.empty(), extra.empty() ? "config" : extra[0], "unknown field");
  InstallConfig c;
  c.disk = get_str(data, "disk");
  need(re(c.disk, "[a-z]+[0-9]+"), "disk", "must be a device name such as nda0, not a path");
  c.profile = get_str(data, "profile");
  const Json *man = data.find("manifest");
  bool has_manifest = man && ((man->is(Json::String) && !man->s.empty()) || (!man->is(Json::String) && !man->is(Json::Null)));
  need(re(c.profile, "[a-z0-9][a-z0-9._-]*") || (c.profile.empty() && has_manifest), "profile",
       "must be a profile id (it may be left out only when a manifest is named)");
  c.hostname = get_str(data, "hostname", "daemonarchy");
  need(c.hostname.size() <= 253 && re(c.hostname, HOSTNAME), "hostname", pyr(c.hostname) + " is not a valid host name");
  c.timezone = get_str(data, "timezone", "UTC");
  need(re(c.timezone, TIMEZONE) && c.timezone.find("..") == std::string::npos, "timezone", pyr(c.timezone) + " is not a zone name");
  c.pool = get_str(data, "pool", "zroot");
  static const std::set<std::string> reserved{"mirror", "raidz", "raidz1", "raidz2", "raidz3", "spare", "log", "cache", "special", "dedup"};
  need(re(c.pool, POOL) && !reserved.count(c.pool), "pool", pyr(c.pool) + " is not a usable pool name");
  c.boot_environment = get_str(data, "boot_environment", "default");
  need(re(c.boot_environment, LABEL), "boot_environment", pyr(c.boot_environment) + " is not a usable name");
  c.esp_mib = get_int(data, "esp_mib", 1024);
  c.swap_mib = get_int(data, "swap_mib", 4096);
  need(c.esp_mib >= 260, "esp_mib", "the ESP must hold the loader, kernel and modules: at least 260 MiB");
  c.compression = get_str(data, "compression", "lz4");
  need(c.compression == "off" || c.compression == "lz4" || c.compression == "zstd" || c.compression == "zstd-3", "compression", "must be off, lz4, zstd or zstd-3");
  c.root_password_hash = get_str(data, "root_password_hash");
  need(c.root_password_hash.empty() || re(c.root_password_hash, HASH), "root_password_hash", "must be a crypt(3) hash, never a plain password");
  if (const Json *a = data.find("accounts")) {
    need(a->is(Json::Array), "accounts", "must be a list");
    for (auto &x : a->a) c.accounts.push_back(parse_account(x));
  }
  {
    std::set<std::string> names;
    for (auto &a : c.accounts) names.insert(a.name);
    need(names.size() == c.accounts.size(), "accounts", "duplicate account name");
  }
  if (const Json *cr = data.find("crash_reporting")) {
    bool ok = cr->is(Json::Object);
    if (ok) for (auto &kv : cr->o) if (kv.first != "install_failures" && kv.first != "platform_success") ok = false;
    need(ok, "crash_reporting", "unknown field");
    c.crash_reporting.install_failures = get_bool(*cr, "install_failures");
    c.crash_reporting.platform_success = get_bool(*cr, "platform_success");
  }
  c.sources = get_strs(data, "sources");
  for (auto &s : c.sources)
    need(s == "discover" || starts(s, "http://") || starts(s, "https://") || starts(s, "/"), "sources", pyr(s) + " is not a directory, URL or 'discover'");
  c.manifest = get_str(data, "manifest");
  need(c.manifest.empty() || starts(c.manifest, "http://") || starts(c.manifest, "https://") || starts(c.manifest, "/") || starts(c.manifest, "./") ||
           re(c.manifest, "[a-z0-9][a-z0-9._-]*"),
       "manifest", "must be a manifest digest or name, a path or an http(s) URL");
  c.source = get_str(data, "source", "none");
  need(c.source == "none" || c.source == "set" || c.source == "git", "source", "must be none, set or git");
  c.source_set = get_str(data, "source_set");
  c.source_git = get_str(data, "source_git");
  need(c.source_set.empty() || re(c.source_set, "[0-9a-f]{64}"), "source_set", "must be a SHA-256 hex digest");
  need(c.source == "git" || c.source_git.empty(), "source_git", "is only for source git");
  need(c.source != "git" || starts(c.source_git, "https://"), "source_git", "source git needs an https URL");
  need(c.source == "set" || c.source_set.empty(), "source_set", "is only for source set");
  c.trusted_keys = get_strs(data, "trusted_keys");
  for (auto &k : c.trusted_keys) need(re(k, "[A-Za-z0-9_.@:-]+:[A-Za-z0-9+/=]+"), "trusted_keys", "not a name:base64 public key");
  c.network = parse_network(data.find("network") ? *data.find("network") : jobj());
  c.allow_unsigned_dev = get_bool(data, "allow_unsigned_dev");
  c.confirm_erase = get_str(data, "confirm_erase");
  c.locale = get_str(data, "locale", "en_US.UTF-8");
  need(valid_locale(c.locale), "locale", pyr(c.locale) + " is not a UTF-8 locale name such as en_US.UTF-8");
  c.keyboard = get_str(data, "keyboard", "us");
  const Keyboard *kb = find_keyboard(c.keyboard);
  need(kb != nullptr, "keyboard", pyr(c.keyboard) + " is not a known keyboard layout");
  c.keyboard = kb->code;
  c.ssh_enable = get_bool(data, "ssh_enable");
  if (const Json *s = data.find("sound")) {
    need(s->is(Json::String) && (s->s == "on" || s->s == "quiet" || s->s == "off"), "sound", "must be on, quiet or off");
    c.sound = s->s;
  }
  need(c.swap_mib <= 64 * 1024, "swap_mib", "at most 65536 MiB");
  c.confirm_unverified_manifest = get_bool(data, "confirm_unverified_manifest");
  return c;
}

InstallConfig load_config(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw ConfigError("config: cannot read " + path);
  std::stringstream ss;
  ss << f.rdbuf();
  Json j;
  try {
    j = Json::parse(ss.str());
  } catch (const dnix::Error &e) {
    throw ConfigError(std::string("config: not valid JSON: ") + e.what());
  }
  return parse_config(j);
}

Json InstallConfig::redacted() const {
  Json o = jobj();
  o.set("disk", jstr(disk));
  o.set("profile", jstr(profile));
  o.set("confirm_erase", jstr(confirm_erase));
  o.set("hostname", jstr(hostname));
  o.set("timezone", jstr(timezone));
  o.set("locale", jstr(locale));
  o.set("keyboard", jstr(keyboard));
  o.set("ssh_enable", jbool(ssh_enable));
  if (!sound.empty()) o.set("sound", jstr(sound));
  o.set("pool", jstr(pool));
  o.set("boot_environment", jstr(boot_environment));
  o.set("esp_mib", jint(esp_mib));
  o.set("swap_mib", jint(swap_mib));
  o.set("compression", jstr(compression));
  Json accts; accts.type = Json::Array;
  for (auto &a : accounts) {
    Json x = jobj();
    x.set("name", jstr(a.name));
    x.set("uid", jint(a.uid));
    x.set("groups", jarr(a.groups));
    x.set("password_hash", jstr(a.password_hash.empty() ? "" : "<set>"));
    x.set("ssh_keys", jarr(a.ssh_keys));
    x.set("shell", jstr(a.shell));
    x.set("full_name", jstr(a.full_name));
    accts.a.push_back(x);
  }
  o.set("accounts", accts);
  o.set("root_password_hash", jstr(root_password_hash.empty() ? "" : "<set>"));
  Json n = jobj();
  n.set("mode", jstr(network.mode));
  n.set("interface", jstr(network.interface));
  n.set("address", jstr(network.address));
  n.set("gateway", jstr(network.gateway));
  n.set("dns", jarr(network.dns));
  if (network.mode == "wifi") {
    n.set("wifi_ssid", jstr(network.wifi_ssid)); n.set("wifi_psk", jstr(network.wifi_psk.empty() ? "" : "<set>"));
    n.set("wifi_country", jstr(network.wifi_country)); n.set("wifi_hidden", jbool(network.wifi_hidden));
  }
  o.set("network", n);
  o.set("sources", jarr(sources));
  o.set("trusted_keys", jarr(trusted_keys));
  o.set("allow_unsigned_dev", jbool(allow_unsigned_dev));
  o.set("manifest", jstr(manifest));
  o.set("confirm_unverified_manifest", jbool(confirm_unverified_manifest));
  o.set("source", jstr(source));
  o.set("source_set", jstr(source_set));
  o.set("source_git", jstr(source_git));
  Json cr = jobj();
  cr.set("install_failures", jbool(crash_reporting.install_failures));
  cr.set("platform_success", jbool(crash_reporting.platform_success));
  o.set("crash_reporting", cr);
  return o;
}

}  // namespace dinst
