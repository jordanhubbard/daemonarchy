#include "screens.h"

#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <regex>
#include <set>
#include <sstream>

#include "plan.h"

namespace dinst {

namespace {
std::string lower(std::string s) {
  for (auto &c : s) c = (char)tolower((unsigned char)c);
  return s;
}
bool is_dir(const std::string &p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
bool is_file(const std::string &p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}
}  // namespace

// ---------------------------------------------------------------- keyboards

// The layouts of the Omarchy setup form that FreeBSD's vt(4) and Hyprland both know, with the vt keymap file of the 1.6.x keymap table. The
// layouts that need an input method (Chinese, Korean, Taiwan, Hong Kong, Japanese on a US keyboard, Lao) are desktop-only and are not here.
const std::vector<Keyboard> &keyboards() {
  static const std::vector<Keyboard> k = {
      {"English (US)", "us", "", "us.kbd", "us", "", "en_US"},
      {"English (UK)", "uk", "", "uk.kbd", "gb", "", "en_GB"},
      {"English (US, Dvorak)", "dvorak", "", "us.dvorak.kbd", "us", "dvorak", "en_US"},
      {"English (US, Colemak)", "colemak", "", "us.colemak.kbd", "us", "colemak", "en_US"},
      {"Belarusian", "by", "", "by.kbd", "by", "", ""},
      {"Belgian", "be-latin1", "be", "be.kbd", "be", "", ""},
      {"Bulgarian", "bg-cp1251", "", "bg.bds.kbd", "bg", "", "bg_BG"},
      {"Croatian", "croat", "", "hr.kbd", "hr", "", "hr_HR"},
      {"Czech", "cz", "", "cz.kbd", "cz", "", "cs_CZ"},
      {"Danish", "dk-latin1", "", "dk.kbd", "dk", "", "da_DK"},
      {"Dutch", "nl", "", "nl.kbd", "nl", "", "nl_NL"},
      {"Estonian", "et", "", "ee.kbd", "ee", "", "et_EE"},
      {"Finnish", "fi", "", "fi.kbd", "fi", "", "fi_FI"},
      {"French", "fr-latin1", "fr", "fr.kbd", "fr", "", "fr_FR"},
      {"French (Canada)", "cf", "", "ca-fr.kbd", "ca", "fr", "fr_CA"},
      {"French (Switzerland)", "fr_CH-latin1", "fr_CH", "ch-fr.kbd", "ch", "fr", "fr_FR"},
      {"Georgian", "ge", "", "", "ge", "", ""},
      {"German", "de-latin1", "de", "de.kbd", "de", "", "de_DE"},
      {"German (Switzerland)", "de_CH-latin1", "", "ch.kbd", "ch", "", "de_DE"},
      {"Greek", "gr", "", "gr.kbd", "gr", "", "el_GR"},
      {"Hebrew", "il", "", "il.kbd", "il", "", "he_IL"},
      {"Hungarian", "hu", "", "hu.101.kbd", "hu", "", "hu_HU"},
      {"Icelandic", "is-latin1", "", "is.kbd", "is", "", "is_IS"},
      {"Irish", "ie", "", "", "ie", "", "ga_IE"},
      {"Italian", "it", "", "it.kbd", "it", "", "it_IT"},
      {"Japanese", "jp106", "", "jp.kbd", "jp", "", "ja_JP"},
      {"Kazakh", "kazakh", "", "kz.io.kbd", "kz", "", ""},
      {"Kyrgyz", "kyrgyz", "", "", "kg", "", ""},
      {"Latvian", "lv", "", "", "lv", "", "lv_LV"},
      {"Lithuanian", "lt", "", "", "lt", "", "lt_LT"},
      {"Macedonian", "mk-utf", "", "", "mk", "", ""},
      {"Norwegian", "no-latin1", "", "no.kbd", "no", "", "nb_NO"},
      {"Polish", "pl", "", "pl.kbd", "pl", "", "pl_PL"},
      {"Portuguese", "pt-latin1", "", "pt.kbd", "pt", "", "pt_PT"},
      {"Portuguese (Brazil)", "br-abnt2", "", "br.kbd", "br", "", "pt_BR"},
      {"Romanian", "ro", "", "", "ro", "", "ro_RO"},
      {"Russian", "ru", "", "ru.kbd", "ru", "", "ru_RU"},
      {"Serbian", "sr-latin", "", "", "rs", "latin", ""},
      {"Slovak", "sk-qwertz", "", "", "sk", "", "sk_SK"},
      {"Slovenian", "slovene", "", "si.kbd", "si", "", "sl_SI"},
      {"Spanish", "es", "", "es.kbd", "es", "", "es_ES"},
      {"Spanish (Latin American)", "la-latin1", "", "latinamerican.kbd", "latam", "", "es_MX"},
      {"Swedish", "sv-latin1", "", "se.kbd", "se", "", "sv_SE"},
      {"Tajik", "tj_alt-UTF8", "", "", "tj", "", ""},
      {"Turkish", "trq", "", "tr.kbd", "tr", "", "tr_TR"},
      {"Ukrainian", "ua", "", "ua.kbd", "ua", "", "uk_UA"},
  };
  return k;
}

const Keyboard *find_keyboard(const std::string &key) {
  for (auto &k : keyboards()) if (k.code == key || (!k.alias.empty() && k.alias == key)) return &k;
  for (auto &k : keyboards()) if (lower(k.label) == lower(key)) return &k;
  return nullptr;
}

std::string keyboard_vt_map(const Keyboard &k, const std::string &dir) {
  if (k.vt.empty() || !is_file(dir + "/" + k.vt)) return "";
  return k.vt;
}

// ---------------------------------------------------------------- locales

const std::vector<Locale> &locales() {
  static const std::vector<Locale> l = {
      {"en_US.UTF-8", "English (United States)"}, {"en_GB.UTF-8", "English (United Kingdom)"}, {"en_CA.UTF-8", "English (Canada)"},
      {"en_AU.UTF-8", "English (Australia)"}, {"de_DE.UTF-8", "Deutsch"}, {"fr_FR.UTF-8", "Francais"}, {"fr_CA.UTF-8", "Francais (Canada)"},
      {"es_ES.UTF-8", "Espanol"}, {"es_MX.UTF-8", "Espanol (Mexico)"}, {"it_IT.UTF-8", "Italiano"}, {"pt_PT.UTF-8", "Portugues"},
      {"pt_BR.UTF-8", "Portugues (Brasil)"}, {"nl_NL.UTF-8", "Nederlands"}, {"sv_SE.UTF-8", "Svenska"}, {"nb_NO.UTF-8", "Norsk"},
      {"da_DK.UTF-8", "Dansk"}, {"fi_FI.UTF-8", "Suomi"}, {"is_IS.UTF-8", "Islenska"}, {"ga_IE.UTF-8", "Gaeilge"}, {"pl_PL.UTF-8", "Polski"},
      {"cs_CZ.UTF-8", "Cestina"}, {"sk_SK.UTF-8", "Slovencina"}, {"sl_SI.UTF-8", "Slovenscina"}, {"hr_HR.UTF-8", "Hrvatski"},
      {"hu_HU.UTF-8", "Magyar"}, {"ro_RO.UTF-8", "Romana"}, {"bg_BG.UTF-8", "Balgarski"}, {"ru_RU.UTF-8", "Russkij"},
      {"uk_UA.UTF-8", "Ukrainska"}, {"lt_LT.UTF-8", "Lietuviu"}, {"lv_LV.UTF-8", "Latviesu"}, {"et_EE.UTF-8", "Eesti"},
      {"el_GR.UTF-8", "Ellinika"}, {"tr_TR.UTF-8", "Turkce"}, {"he_IL.UTF-8", "Ivrit"}, {"ja_JP.UTF-8", "Nihongo"},
      {"C.UTF-8", "No language (C, UTF-8)"},
  };
  return l;
}

bool valid_locale(const std::string &code) {
  static const std::regex re("[a-z]{2,3}_[A-Z]{2}\\.UTF-8|C\\.UTF-8");
  return std::regex_match(code, re);
}

// ---------------------------------------------------------------- time zones

namespace {
const char *const REGIONS[] = {"Africa", "America", "Antarctica", "Arctic", "Asia", "Atlantic", "Australia", "Europe", "Indian", "Pacific"};

void walk(const std::string &root, const std::string &rel, std::vector<std::string> &out, int depth) {
  DIR *d = opendir((root + "/" + rel).c_str());
  if (!d) return;
  std::vector<std::string> names;
  while (struct dirent *e = readdir(d)) {
    std::string n = e->d_name;
    if (n.empty() || n[0] < 'A' || n[0] > 'Z') continue;   // skips ., .., posix, right, zone.tab, localtime
    names.push_back(n);
  }
  closedir(d);
  std::sort(names.begin(), names.end());
  for (auto &n : names) {
    std::string r = rel + "/" + n, full = root + "/" + r;
    if (is_dir(full)) { if (depth < 2) walk(root, r, out, depth + 1); }
    else if (is_file(full) && std::regex_match(r, std::regex("[A-Za-z0-9_+-]+(/[A-Za-z0-9_+-]+){1,2}"))) out.push_back(r);
  }
}

ZoneList builtin_zones() {
  ZoneList z;
  z.zones["Africa"] = {"Africa/Cairo", "Africa/Johannesburg", "Africa/Lagos", "Africa/Nairobi"};
  z.zones["America"] = {"America/Anchorage", "America/Argentina/Buenos_Aires", "America/Chicago", "America/Denver", "America/Halifax", "America/Los_Angeles",
                        "America/Mexico_City", "America/New_York", "America/Phoenix", "America/Sao_Paulo", "America/Toronto", "America/Vancouver"};
  z.zones["Asia"] = {"Asia/Dubai", "Asia/Hong_Kong", "Asia/Jerusalem", "Asia/Kolkata", "Asia/Seoul", "Asia/Shanghai", "Asia/Singapore", "Asia/Tokyo"};
  z.zones["Atlantic"] = {"Atlantic/Reykjavik"};
  z.zones["Australia"] = {"Australia/Melbourne", "Australia/Perth", "Australia/Sydney"};
  z.zones["Europe"] = {"Europe/Amsterdam", "Europe/Athens", "Europe/Berlin", "Europe/Dublin", "Europe/Helsinki", "Europe/Istanbul", "Europe/Kyiv",
                       "Europe/Lisbon", "Europe/London", "Europe/Madrid", "Europe/Moscow", "Europe/Oslo", "Europe/Paris", "Europe/Prague", "Europe/Rome",
                       "Europe/Stockholm", "Europe/Vienna", "Europe/Warsaw", "Europe/Zurich"};
  z.zones["Pacific"] = {"Pacific/Auckland", "Pacific/Honolulu"};
  for (auto &r : REGIONS) if (z.zones.count(r)) z.regions.push_back(r);
  z.regions.push_back("UTC");
  z.zones["UTC"] = {"UTC"};
  return z;
}
}  // namespace

ZoneList load_zones(const std::string &root) {
  ZoneList z;
  for (auto &r : REGIONS) {
    std::vector<std::string> v;
    walk(root, r, v, 1);
    if (!v.empty()) { z.regions.push_back(r); z.zones[r] = v; }
  }
  if (z.regions.empty()) return builtin_zones();
  z.regions.push_back("UTC");
  z.zones["UTC"] = {"UTC"};
  return z;
}

std::string default_zone_for_locale(const std::string &locale) {
  static const std::map<std::string, std::string> m = {
      {"en_US", "America/New_York"}, {"en_GB", "Europe/London"}, {"en_CA", "America/Toronto"}, {"en_AU", "Australia/Sydney"},
      {"de_DE", "Europe/Berlin"}, {"fr_FR", "Europe/Paris"}, {"fr_CA", "America/Toronto"}, {"es_ES", "Europe/Madrid"}, {"es_MX", "America/Mexico_City"},
      {"it_IT", "Europe/Rome"}, {"pt_PT", "Europe/Lisbon"}, {"pt_BR", "America/Sao_Paulo"}, {"nl_NL", "Europe/Amsterdam"}, {"sv_SE", "Europe/Stockholm"},
      {"nb_NO", "Europe/Oslo"}, {"da_DK", "Europe/Copenhagen"}, {"fi_FI", "Europe/Helsinki"}, {"is_IS", "Atlantic/Reykjavik"}, {"ga_IE", "Europe/Dublin"},
      {"pl_PL", "Europe/Warsaw"}, {"cs_CZ", "Europe/Prague"}, {"sk_SK", "Europe/Bratislava"}, {"sl_SI", "Europe/Ljubljana"}, {"hr_HR", "Europe/Zagreb"},
      {"hu_HU", "Europe/Budapest"}, {"ro_RO", "Europe/Bucharest"}, {"bg_BG", "Europe/Sofia"}, {"ru_RU", "Europe/Moscow"}, {"uk_UA", "Europe/Kyiv"},
      {"lt_LT", "Europe/Vilnius"}, {"lv_LV", "Europe/Riga"}, {"et_EE", "Europe/Tallinn"}, {"el_GR", "Europe/Athens"}, {"tr_TR", "Europe/Istanbul"},
      {"he_IL", "Asia/Jerusalem"}, {"ja_JP", "Asia/Tokyo"}};
  auto it = m.find(locale.substr(0, 5));
  return it == m.end() ? "UTC" : it->second;
}

// ---------------------------------------------------------------- account and host

Strength password_strength(const std::string &pw, const std::string &user) {
  // the words people pick first, space separated (a list of words to refuse, not credentials)
  static const std::set<std::string> common = [] {
    std::set<std::string> w;
    std::istringstream in("password passw0rd 123456 12345678 123456789 qwerty qwerty123 letmein changeme daemonarchy omarchy freebsd admin welcome iloveyou root toor abc123 111111");
    for (std::string x; in >> x;) w.insert(x);
    return w;
  }();
  Strength s;
  bool lo = false, up = false, dg = false, ot = false;
  std::set<char> uniq;
  for (unsigned char c : pw) {
    if (islower(c)) lo = true;
    else if (isupper(c)) up = true;
    else if (isdigit(c)) dg = true;
    else ot = true;
    uniq.insert((char)c);
  }
  double pool = (lo ? 26 : 0) + (up ? 26 : 0) + (dg ? 10 : 0) + (ot ? 33 : 0);
  double bits = pw.empty() ? 0 : (double)pw.size() * std::log2(pool);
  if (!pw.empty() && uniq.size() * 3 <= pw.size()) bits /= 2;                    // aaaaaaaa, abababab
  std::string l = lower(pw), u = lower(user);
  bool weakword = common.count(l) > 0 || (!u.empty() && l.find(u) != std::string::npos);
  s.score = bits < 28 ? 0 : bits < 36 ? 1 : bits < 50 ? 2 : bits < 64 ? 3 : 4;
  if (weakword) s.score = 0;
  static const char *labels[] = {"very weak", "weak", "fair", "good", "strong"};
  s.label = labels[s.score];
  if (weakword) s.advice = "It is a common word or contains your account name. Pick something else.";
  else if (s.score <= 1) s.advice = pw.size() < 12 ? "Make it longer: twelve characters or more, or four unrelated words." : "Mix in capitals, digits or symbols.";
  else if (s.score == 2) s.advice = "Acceptable. A longer phrase would be better.";
  return s;
}

bool valid_username(const std::string &n) { return std::regex_match(n, std::regex("[a-z_][a-z0-9_-]{0,31}")); }

bool reserved_username(const std::string &n) {
  static const std::set<std::string> r = {"root", "bin", "daemon", "mail", "ftp", "http", "nobody", "dbus", "git", "avahi", "cups", "lp", "polkitd", "rtkit",
                                          "qemu", "pcscd", "sddm", "toor", "operator", "sshd", "www", "uucp", "news", "games", "man", "smmsp", "mailnull",
                                          "proxy", "tty", "kmem", "wheel", "admin", "postmaster", "hast", "unbound", "ntpd", "_dhcp", "_pflogd", "_ypldap"};
  return r.count(n) > 0;
}

bool valid_hostname(const std::string &n) {
  return n.size() <= 253 && std::regex_match(n, std::regex("[A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?(\\.[A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?)*"));
}

namespace {
std::string slug(const std::string &s) {
  std::string o;
  bool dash = false;
  for (unsigned char c : s) {
    if (isalnum(c)) { if (dash && !o.empty()) o += '-'; dash = false; o += (char)tolower(c); }
    else dash = true;
  }
  return o;
}
std::vector<std::string> words(const std::string &s) {
  std::vector<std::string> w;
  std::string cur;
  for (char c : slug(s) + "-") { if (c == '-') { if (!cur.empty()) w.push_back(cur); cur.clear(); } else cur += c; }
  return w;
}
bool placeholder(const std::string &s) {
  std::string l = lower(s);
  for (const char *p : {"to be filled", "system manufacturer", "system product name", "default string", "not applicable", "none"}) if (l.find(p) != std::string::npos) return true;
  return false;
}
}  // namespace

// omarchy_generate_hostname: the user and the machine ("dhh-dell-xps14"); virtual machines are "vm"; placeholders from boards nobody filled in are nothing.
std::string suggest_hostname(const std::string &user, const std::string &maker_in, const std::string &product_in, const std::string &version) {
  std::string vendor = maker_in, model = product_in, l = lower(maker_in + " " + product_in);
  for (const char *v : {"qemu", "virtualbox", "vmware", "virtual machine", "kvm", "parallels", "bochs", "xen "}) if (l.find(v) != std::string::npos) { vendor = "vm"; model = ""; }
  if (lower(vendor) == "lenovo" && !version.empty()) model = version;      // the product name is a part number; the name on the lid is the version
  if (placeholder(vendor)) vendor = "";
  if (placeholder(model)) model = "";
  std::string first = vendor.empty() ? "" : slug(vendor.substr(0, vendor.find(' ')));
  std::string maker = first == "asustek" ? "asus" : first == "micro-star" ? "msi" : first == "hewlett-packard" ? "hp" : first;
  std::string m = "vm";
  if (vendor != "vm") {
    std::string stripped;
    int depth = 0;
    for (char c : model) { if (c == '(') depth++; else if (c == ')') { if (depth) depth--; } else if (!depth) stripped += c; }
    auto w = words(stripped);
    if (!w.empty() && (w[0] == maker || w[0] == first)) w.erase(w.begin());
    m = (w.size() > 0 ? w[0] : "") + (w.size() > 1 ? w[1] : "");
    m = maker.substr(0, 12) + (maker.empty() || m.empty() ? "" : "-") + m.substr(0, 16);
  }
  if (m.empty()) m = "daemonarchy";
  std::string h = slug(user.substr(0, 30) + " " + m);
  while (!h.empty() && h.back() == '-') h.pop_back();
  return valid_hostname(h) ? h : "daemonarchy";
}

std::vector<std::string> account_groups(const std::string &profile_id) {
  return profile_id.rfind("desktop", 0) == 0 ? std::vector<std::string>{"wheel", "video"} : std::vector<std::string>{"wheel"};
}

bool valid_ssh_public_key(const std::string &line) {
  static const std::set<std::string> kinds{"ssh-ed25519", "ssh-rsa", "ecdsa-sha2-nistp256", "ecdsa-sha2-nistp384", "ecdsa-sha2-nistp521", "sk-ssh-ed25519@openssh.com"};
  if (line.find('\n') != std::string::npos || line.find('\r') != std::string::npos) return false;
  size_t sp = line.find(' ');
  if (sp == std::string::npos || !kinds.count(line.substr(0, sp))) return false;
  size_t e = line.find(' ', sp + 1);
  std::string blob = line.substr(sp + 1, e == std::string::npos ? std::string::npos : e - sp - 1);
  return blob.size() >= 16 && std::regex_match(blob, std::regex("[A-Za-z0-9+/]+=*"));
}

// ---------------------------------------------------------------- swap and disk

int64_t default_swap_mib(int64_t ram) {
  int64_t gib = (ram + GIB - 1) / GIB;
  return std::min<int64_t>(std::max<int64_t>(gib, 2), 8) * 1024;      // as much as the memory, between 2 and 8 GiB
}

std::vector<SwapChoice> swap_choices(int64_t ram, int64_t disk_bytes, int64_t esp_mib) {
  int64_t room_mib = (disk_bytes - esp_mib * MIB - ZFS_FLOOR) / MIB - 128;   // what the pool's floor leaves, less the partition table and alignment
  std::set<int64_t> sizes{0, default_swap_mib(ram), 2048, 4096, 8192, 16384};
  std::vector<SwapChoice> out;
  for (int64_t s : sizes) {
    if (s > room_mib) continue;
    std::string l = s == 0 ? "No swap" : (s % 1024 == 0 ? std::to_string(s / 1024) + " GiB" : std::to_string(s) + " MiB");
    if (s == default_swap_mib(ram)) l += " (recommended)";
    out.push_back({s, l});
  }
  if (out.empty()) out.push_back({0, "No swap"});
  return out;
}

namespace {
std::string gib(int64_t b) {
  char buf[32];
  snprintf(buf, sizeof buf, b >= 10 * GIB ? "%.0f GiB" : "%.1f GiB", (double)b / (double)GIB);
  return buf;
}
}  // namespace

std::string disk_summary(const Disk &d, int64_t esp_mib, int64_t swap_mib, const std::string &title) {
  std::string t = "Disk " + d.name + ": " + gib(d.size) + (d.model.empty() ? "" : ", " + d.model) + ".\n\n";
  if (d.partitions.empty()) t += "It has no partitions now.\n";
  else {
    t += "What is on it now:\n";
    for (auto &p : d.partitions) t += "  " + p.name + "  " + gib(p.size) + "  " + (p.kind.empty() ? "unknown" : p.kind) + "\n";
  }
  t += "\nEverything on " + d.name + " will be ERASED, including any other operating system on it. Nothing on it is kept.\n\nAfterwards it holds:\n";
  t += "  a boot partition of " + std::to_string(esp_mib) + " MiB\n";
  if (swap_mib) t += "  swap space of " + (swap_mib % 1024 == 0 ? std::to_string(swap_mib / 1024) + " GiB" : std::to_string(swap_mib) + " MiB") + "\n";
  int64_t rest = d.size - esp_mib * MIB - swap_mib * MIB;
  t += "  " + title + " on the remaining " + gib(rest > 0 ? rest : 0) + " (ZFS, with boot environments)\n";
  return t;
}

}  // namespace dinst
