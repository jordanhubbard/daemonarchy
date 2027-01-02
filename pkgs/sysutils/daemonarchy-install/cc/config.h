// The installation configuration (JSON, validated here); see config.py for the rules.
#pragma once
#include <string>
#include <vector>

#include "model.h"

namespace dinst {

constexpr const char *CONFIG_FORMAT = "daemonarchy-install-config/1";

struct Account {
  std::string name;
  int64_t uid = 0;
  std::vector<std::string> groups{"wheel"};
  std::string password_hash;
  std::vector<std::string> ssh_keys;
  std::string shell = "/bin/sh", full_name;
};

struct Network {
  std::string mode = "dhcp", interface, address, gateway;   // mode wifi: interface is the radio (iwlwifi0, ...)
  std::vector<std::string> dns;
  std::string wifi_ssid, wifi_psk, wifi_country;              // wifi: the network the installed system joins; the psk is empty for an open one
  bool wifi_hidden = false;
};

struct CrashReporting {
  bool install_failures = false, platform_success = false;
};

struct InstallConfig {
  std::string disk, profile, confirm_erase, hostname = "daemonarchy", timezone = "UTC", locale = "en_US.UTF-8", keyboard = "us", pool = "zroot",
              boot_environment = "default";
  bool ssh_enable = false;   // sshd on at the first boot (the accounts' ssh_keys are installed either way)
  std::string sound;         // "on", "quiet", "off" or empty (automatic): the installer's sounds and the installed system's chime
  int64_t esp_mib = 1024, swap_mib = 4096;
  std::string compression = "lz4";
  std::vector<Account> accounts;
  std::string root_password_hash;
  Network network;
  std::vector<std::string> sources, trusted_keys;
  bool allow_unsigned_dev = false;
  std::string manifest;
  bool confirm_unverified_manifest = false;
  std::string source = "none", source_set, source_git;
  CrashReporting crash_reporting;
  Json redacted() const;     // password hashes removed
};

InstallConfig parse_config(const Json &data);     // throws ConfigError
InstallConfig load_config(const std::string &path);

}  // namespace dinst
