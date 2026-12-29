#include "preflight.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <stdexcept>

namespace dinst {

const std::vector<std::string> &apple_firmware_names() {
  static const std::vector<std::string> n{"brcmfmac4364b3-pcie.bin", "brcmfmac4364b3-pcie.txt", "brcmfmac4364b3-pcie.clm_blob", "brcmfmac4364b3-pcie.txcap_blob"};
  return n;
}

PreflightResult evaluate_preflight(const PreflightInputs &in) {
  PreflightResult r;
  using hwprobe::Tri;
  if (in.firmware.secure_boot == Tri::Unknown) {
    r.errors.push_back("Cannot determine firmware Secure Boot state; installation has not changed any disks.");
    return r;
  }
  r.secure_boot_enforced = in.firmware.secure_boot == Tri::Yes;
  if (!in.firmware.note.empty()) r.notes.push_back(in.firmware.note);
  r.apple_firmware_required = in.product == kAppleProduct;
  if (!in.payload_present) {
    if (r.apple_firmware_required) r.errors.push_back("MacBook firmware installation requires a signed boot profile; this image has none.");
    if (r.secure_boot_enforced) r.errors.push_back("Firmware Secure Boot is enabled but the signed installer payload is missing.");
    return r;
  }
  if (!in.payload_verified) {
    r.errors.push_back("The signed Secure Boot payload on this medium does not verify.");
    return r;
  }
  if (r.apple_firmware_required) {
    if (in.apple_stage.empty()) {
      r.errors.push_back("MacBook firmware stage is missing. Import the verified Apple recovery firmware before installing and give the installer its private stage directory (DAEMONARCHY_APPLE_FIRMWARE_STAGE).");
      return r;
    }
    for (auto &p : apple_stage_problems(in.apple_stage)) r.errors.push_back(p);
    if (!r.errors.empty()) return r;
  }
  r.signed_profile = true;
  return r;
}

std::vector<std::string> apple_stage_problems(const std::string &dir) {
  std::vector<std::string> out;
  struct stat st;
  if (lstat(dir.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) { out.push_back("The Apple firmware stage " + dir + " is not a directory."); return out; }
  std::vector<std::string> names = apple_firmware_names();
  names.push_back("provenance.json");
  for (auto &n : names) {
    std::string p = dir + "/" + n;
    if (lstat(p.c_str(), &st) != 0) out.push_back("The Apple firmware stage lacks " + n + ".");
    else if (!S_ISREG(st.st_mode)) out.push_back("The Apple firmware stage entry " + n + " is not a regular file.");
    else if (st.st_size == 0) out.push_back("The Apple firmware stage file " + n + " is empty.");
  }
  return out;
}

namespace {

std::string slurp_nofollow(const std::string &path) {
  int fd = open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0) throw std::runtime_error("cannot read " + path + ": " + strerror(errno));
  std::string out;
  char b[8192];
  ssize_t n;
  while ((n = read(fd, b, sizeof b)) != 0) { if (n < 0) { if (errno == EINTR) continue; close(fd); throw std::runtime_error("cannot read " + path); } out.append(b, (size_t)n); }
  close(fd);
  return out;
}

void make_dirs_nofollow(const std::string &root, const std::string &rel, mode_t mode) {
  std::string cur = root;
  size_t pos = 0;
  while (pos < rel.size()) {
    size_t e = rel.find('/', pos);
    std::string part = rel.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
    pos = e == std::string::npos ? rel.size() : e + 1;
    if (part.empty()) continue;
    cur += "/" + part;
    struct stat st;
    if (lstat(cur.c_str(), &st) == 0) {
      if (S_ISLNK(st.st_mode) || !S_ISDIR(st.st_mode)) throw std::runtime_error("Target path " + cur + " must be a directory, not a symlink or file.");
      continue;
    }
    if (mkdir(cur.c_str(), mode) != 0) throw std::runtime_error("cannot create " + cur + ": " + strerror(errno));
  }
}

void write_new(const std::string &path, const std::string &data, mode_t mode) {
  struct stat st;
  if (lstat(path.c_str(), &st) == 0 && S_ISLNK(st.st_mode)) throw std::runtime_error("Target file " + path + " must not be a symlink.");
  std::string tmp = path + ".new";
  unlink(tmp.c_str());
  int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, mode);
  if (fd < 0) throw std::runtime_error("cannot write " + tmp + ": " + strerror(errno));
  size_t off = 0;
  while (off < data.size()) {
    ssize_t n = write(fd, data.data() + off, data.size() - off);
    if (n < 0) { if (errno == EINTR) continue; close(fd); unlink(tmp.c_str()); throw std::runtime_error("cannot write " + tmp); }
    off += (size_t)n;
  }
  fchmod(fd, mode);
  fsync(fd);
  close(fd);
  if (rename(tmp.c_str(), path.c_str()) != 0) { unlink(tmp.c_str()); throw std::runtime_error("cannot install " + path); }
}

}  // namespace

void apple_firmware_install(const std::string &stage, const std::string &target) {
  auto problems = apple_stage_problems(stage);
  if (!problems.empty()) throw std::runtime_error(problems[0]);
  make_dirs_nofollow(target, "boot/firmware", 0755);
  for (auto &n : apple_firmware_names()) write_new(target + "/boot/firmware/" + n, slurp_nofollow(stage + "/" + n), 0444);
  make_dirs_nofollow(target, "var/db/daemonarchy/firmware", 0700);
  chmod((target + "/var/db/daemonarchy").c_str(), 0700);
  write_new(target + "/var/db/daemonarchy/firmware/provenance.json", slurp_nofollow(stage + "/provenance.json"), 0600);
}

std::string apple_firmware_attach_live(const std::string &stage, const std::function<int(const std::vector<std::string> &)> &run) {
  std::function<int(const std::vector<std::string> &)> exec = run;
  if (!exec) exec = [](const std::vector<std::string> &argv) {
    int st = -1;
    hwprobe::run_capture(argv, &st);
    return st;
  };
  auto problems = apple_stage_problems(stage);
  if (!problems.empty()) return problems[0];
  // The medium's root is read-only: union-mount a small live filesystem at the kernel's fixed firmware path, so the medium's own firmware stays visible.
  struct stat st;
  if (stat("/boot/firmware", &st) != 0 && !run) return "/boot/firmware is absent from the live system";
  if (exec({"sh", "-c", "mount | grep -q ' on /boot/firmware (tmpfs' "}) != 0 && exec({"mount", "-t", "tmpfs", "-o", "union,size=8m", "tmpfs", "/boot/firmware"}) != 0)
    return "Could not make live firmware available to the kernel";
  for (auto &n : apple_firmware_names())
    if (exec({"install", "-m", "0444", stage + "/" + n, "/boot/firmware/" + n}) != 0) return "cannot copy " + n + " to /boot/firmware";
  if (exec({"kldstat", "-q", "-n", "if_brcmfmac"}) == 0 && exec({"kldunload", "if_brcmfmac"}) != 0) return "cannot unload if_brcmfmac";
  if (exec({"kldload", "/boot/modules/if_brcmfmac.ko"}) != 0) return "cannot load if_brcmfmac";
  for (int attempt = 0; attempt < 10; attempt++) {
    if (exec({"sh", "-c", "sysctl -n net.wlan.devices | grep -qw brcmfmac0"}) == 0) return "";
    if (!run) sleep(1);
  }
  return "BCM4364 driver loaded, but its wireless interface did not attach";
}

PreflightResult hardware_preflight(const std::string &payload_dir, const std::string &apple_stage, const std::function<bool(const std::string &)> &verify_payload) {
  hwprobe::Inputs in = hwprobe::collect_live();
  PreflightInputs p;
  p.firmware = hwprobe::firmware_state(in.bootmethod, in.secureboot_tunable, in.secureboot_var, in.secureboot_var_present, in.setupmode_var, in.setupmode_var_present);
  auto it = in.smbios.find("system.product");
  p.product = it == in.smbios.end() ? "" : it->second;
  for (auto &d : hwprobe::parse_pciconf(in.pciconf))
    if (d.vendor == 0x14e4 && d.device == 0x4464 && d.has_subsystem && d.subvendor == 0x106b && d.subdevice == 0x07bf) p.apple_bcm4364 = true;
  struct stat st;
  p.payload_present = !payload_dir.empty() && stat(payload_dir.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
  p.payload_verified = p.payload_present && verify_payload && verify_payload(payload_dir);
  const char *env = getenv("DAEMONARCHY_APPLE_FIRMWARE_STAGE");
  p.apple_stage = !apple_stage.empty() ? apple_stage : env ? env : "";
  return evaluate_preflight(p);
}

}  // namespace dinst
