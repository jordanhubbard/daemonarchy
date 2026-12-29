// The models behind the configurator's screens (the 1.6.x configurator, ported): keyboard layouts, locales, time zones by region, account and
// host name rules, password strength, swap sizes and the plain-words disk summary. No screen is drawn here; interview.cc asks, these decide.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "model.h"

namespace dinst {

struct Keyboard {
  std::string label, code, alias, vt, xkb_layout, xkb_variant, locale;   // vt: the vt(4) keymap file, "" when FreeBSD has none (the console stays US)
};
const std::vector<Keyboard> &keyboards();
const Keyboard *find_keyboard(const std::string &code_or_label);   // by the code, a legacy code (fr, de) or the label
// The vt keymap's name when the file exists in dir, else "" (an unknown layout leaves the console as it is).
std::string keyboard_vt_map(const Keyboard &k, const std::string &dir = "/usr/share/vt/keymaps");

struct Locale { std::string code, label; };
const std::vector<Locale> &locales();
bool valid_locale(const std::string &code);

struct ZoneList {
  std::vector<std::string> regions;                         // "Europe", ...; "UTC" is a region of its own with the one zone UTC
  std::map<std::string, std::vector<std::string>> zones;    // region -> "Europe/Berlin", ... sorted
};
// Read the zones from a zoneinfo directory; a missing or empty one yields the built-in short list.
ZoneList load_zones(const std::string &root = "/usr/share/zoneinfo");
// The zone a locale suggests (de_DE.UTF-8 -> Europe/Berlin), "UTC" when it names none.
std::string default_zone_for_locale(const std::string &locale);

struct Strength {
  int score = 0;                // 0 very weak .. 4 strong
  std::string label, advice;    // advice is empty for a good password
};
Strength password_strength(const std::string &password, const std::string &username = "");

bool valid_username(const std::string &name);
bool reserved_username(const std::string &name);
bool valid_hostname(const std::string &name);
// "dell-xps14" from the user and the SMBIOS maker and product strings; "daemonarchy" when nothing usable is there
std::string suggest_hostname(const std::string &username, const std::string &maker, const std::string &product, const std::string &version = "");
// The groups the first account gets: wheel, and video for a desktop profile (a desktop user reaches the camera, /dev/video*). One rule for the
// interview and for the answers file.
std::vector<std::string> account_groups(const std::string &profile_id);
bool valid_ssh_public_key(const std::string &line);

struct SwapChoice { int64_t mib; std::string label; };
int64_t default_swap_mib(int64_t ram_bytes);
// None, the default, and a few sizes around it that still leave the ZFS pool its floor on a disk of disk_bytes.
std::vector<SwapChoice> swap_choices(int64_t ram_bytes, int64_t disk_bytes, int64_t esp_mib);

// What will happen to a disk, in plain words: what is on it now, what it will hold afterwards, that all of it goes away.
std::string disk_summary(const Disk &d, int64_t esp_mib, int64_t swap_mib, const std::string &profile_title);

}  // namespace dinst
