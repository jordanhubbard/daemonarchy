#include "firmware.h"

#include <sys/stat.h>

#include <map>
#include <regex>

#include "ifinfo.h"

namespace dnet {

std::vector<FirmwareRequest> parse_firmware_requests(const std::string &dmesg) {
  static const std::regex quoted("^([a-z][a-z0-9_]*[0-9]+): .*could not (?:load|read|get|find) firmware(?: image)? '([^']+)'");
  static const std::regex bare("^([a-z][a-z0-9_]*[0-9]+): .*could not (?:load|read|get|find) firmware(?: image)? ([A-Za-z0-9_./-]+)");
  static const std::regex good("^([a-z][a-z0-9_]*[0-9]+): .*successfully loaded firmware(?: image)? '([^']+)'");
  std::vector<FirmwareRequest> v;
  auto find = [&](const std::string &dev, const std::string &img) -> FirmwareRequest * {
    for (auto &r : v) if (r.device == dev && r.image == img) return &r;
    return nullptr;
  };
  for (auto &l : split(dmesg, '\n')) {
    std::smatch m;
    bool miss = std::regex_search(l, m, quoted) || std::regex_search(l, m, bare);
    if (miss) {
      auto *r = find(m[1].str(), m[2].str());
      if (r) r->loaded = false; else v.push_back({m[1].str(), m[2].str(), false});
    } else if (std::regex_search(l, m, good)) {
      auto *r = find(m[1].str(), m[2].str());
      if (r) r->loaded = true; else v.push_back({m[1].str(), m[2].str(), true});
    }
  }
  return v;
}

std::string firmware_package(const std::string &image) {
  size_t slash = image.find('/');
  if (slash == std::string::npos) return "";
  std::string dir = image.substr(0, slash), stem = image.substr(image.find_last_of('/') + 1);
  std::string pkg = "wifi-firmware-" + dir + "-kmod";
  if (dir == "rtw88" || dir == "rtw89") {
    std::string chip = stem.substr(0, stem.find('_'));
    if (!chip.empty()) pkg += "-" + chip;
  }
  return pkg;
}

static bool nonempty_file(const std::string &path) {
  struct stat st;
  return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0;
}

std::vector<FirmwareFinding> Firmware::check() {
  std::vector<FirmwareFinding> out;
  Ifaces net(h_);
  auto reqs = parse_firmware_requests(h_.run({"dmesg"}, 20).out);
  for (auto &r : reqs) {
    if (r.loaded) continue;
    FirmwareFinding f;
    f.request = r;
    f.description = net.description(r.device);
    std::string pkg = firmware_package(r.image);
    std::string place = p_.firmware_dirs + "/" + r.image;
    if (nonempty_file(place)) {
      f.state = FirmwareFinding::Present;
      f.where = place;
      f.message = "The firmware " + r.image + " for " + r.device + " (" + f.description + ") is in place; the driver will be started again.";
    } else if (nonempty_file(p_.extra_firmware_dirs + "/" + r.image)) {
      f.state = FirmwareFinding::FoundElsewhere;
      f.where = p_.extra_firmware_dirs + "/" + r.image;
      f.message = "The firmware " + r.image + " for " + r.device + " (" + f.description + ") is on the installer media (" + f.where + ") and will be put in " + p_.firmware_dirs + ".";
    } else {
      f.state = FirmwareFinding::Missing;
      f.message = "The Wi-Fi chip " + r.device + " (" + f.description + ") needs the firmware file " + r.image + ", which is not on this system (looked in " + p_.firmware_dirs +
                  (p_.extra_firmware_dirs.empty() ? "" : " and " + p_.extra_firmware_dirs) + ")." +
                  (pkg.empty() ? "" : " It is part of the package " + pkg + ".") +
                  " Until it is installed this chip cannot be used: use Ethernet or USB tethering to install, then the system's own Wi-Fi works.";
    }
    log_.line("firmware: " + f.message);
    out.push_back(f);
  }
  return out;
}

bool Firmware::retry(const FirmwareFinding &f) {
  // pciconf -l DEV prints "DEV@pci0:3:0:0:  class=..."; the selector attaches the device again after a detach.
  std::string sel;
  for (auto &l : split(h_.run({"pciconf", "-l", f.request.device}, 10).out, '\n')) {
    size_t at = l.find('@');
    if (at == std::string::npos) continue;
    size_t e = l.find_first_of(" \t", at);
    sel = l.substr(at + 1, (e == std::string::npos ? l.size() : e) - at - 1);
    while (!sel.empty() && sel.back() == ':') sel.pop_back();
    break;
  }
  if (sel.empty()) { log_.line("firmware: no PCI selector for " + f.request.device + "; the device may be on USB"); sel = f.request.device; }
  h_.run({"devctl", "detach", f.request.device}, 20);
  bool ok = h_.run({"devctl", "attach", sel}, 60).ok();
  log_.line(std::string("firmware: re-attached ") + f.request.device + (ok ? "" : " (failed)"));
  return ok;
}

std::vector<std::string> Firmware::load(bool *all_ok) {
  std::vector<std::string> msgs;
  bool ok = true;
  for (auto &f : check()) {
    if (f.state == FirmwareFinding::Missing) { msgs.push_back(f.message); ok = false; continue; }
    if (f.state == FirmwareFinding::FoundElsewhere) {
      std::string blob, dest = p_.firmware_dirs + "/" + f.request.image;
      size_t slash = dest.find_last_of('/');
      if (!read_file(f.where, &blob) || !mkdirs(dest.substr(0, slash)) || !write_atomic(dest, blob, 0444, true)) {
        msgs.push_back("The firmware " + f.request.image + " is on the installer media (" + f.where + ") but could not be copied to " + dest + " (is the root file system read-only?).");
        ok = false;
        continue;
      }
    }
    if (retry(f)) msgs.push_back("Firmware " + f.request.image + " is in place; " + f.request.device + " (" + f.description + ") was started again.");
    else { msgs.push_back("Firmware " + f.request.image + " is in place, but " + f.request.device + " did not attach again; reboot or unplug and replug it."); ok = false; }
  }
  if (all_ok) *all_ok = ok;
  return msgs;
}

}  // namespace dnet
