// SPDX-License-Identifier: BSD-2-Clause
// daemonarchy-gpu-report: which GPU the desktop renders on and whether it is accelerated.
// C++17 port of the former Python tool; the text and JSON output and the exit status are unchanged.
#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace gpureport {

// Insertion-ordered string map (the report keeps the order keys were first seen, as the JSON output shows it).
struct Fields {
  std::vector<std::pair<std::string, std::string>> items;
  void set(const std::string& key, const std::string& value);
  const std::string* get(const std::string& key) const;
  std::string value(const std::string& key) const { auto* p = get(key); return p ? *p : std::string(); }
  bool has(const std::string& key) const { return get(key) != nullptr; }
};

struct Gpu { std::string device, vendor_id, device_id, vendor, name; };
struct SmiRow { long index; std::string name, driver, bus; };
struct Session {
  std::string via, renderer;
  bool has_vendor = false;  std::string vendor;
  bool has_api = false;     std::string api_version;
  std::string classification;
  bool has_gpu = false;     std::string gpu, pci;
};
struct Report {
  std::vector<Gpu> gpus;
  std::vector<std::string> drivers;
  bool hybrid = false;
  std::vector<Fields> egl_devices;  // platform, renderer, vendor, class, versions
  std::vector<SmiRow> nvidia_smi;
  bool has_session = false;
  Session session;
  std::string verdict = "unknown";
  bool software_devices_present = false;
};

using Inputs = std::map<std::string, std::string>;

std::string classify(const std::string& renderer, bool present = true);
bool vendor_of(const std::string& text, std::string* out);
std::vector<Gpu> parse_pciconf(const std::string& text);
std::vector<std::string> parse_kldstat(const std::string& text);
std::vector<Fields> parse_egl(const std::string& text);
Fields parse_glx(const std::string& text);
std::vector<SmiRow> parse_nvidia_smi(const std::string& text);
Report build_report(const Inputs& inputs);
std::string render(const Report& report);
std::string to_json(const Report& report);
Inputs collect_saved(const std::string& directory);
Inputs collect_live();
// stdout of argv (with stderr appended for eglinfo and glxinfo), "" when it cannot run or takes longer than timeout_s.
std::string run_command(const std::vector<std::string>& argv, int timeout_s = 30);
int exit_status(const Report& report);
extern const char* const USAGE;
int run_main(int argc, char** argv, std::string* out, std::string* err);

}  // namespace gpureport
