// Hardware preflight of daemonarchy-install (the secureboot-options and apple-firmware helpers of 1.6.x): what the firmware and the machine require
// before any partition is written, and the Apple recovery firmware that a MacBookPro16,1 needs for its radio. The decisions are pure functions of
// facts that daemonarchy-hwprobe gathers; nothing here writes to a disk.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "hwprobe.h"

namespace dinst {

// The four files of the Broadcom BCM4364 firmware and the record of where they came from, as the importer leaves them in its private stage.
const std::vector<std::string> &apple_firmware_names();
constexpr const char *kAppleProduct = "MacBookPro16,1";

struct PreflightInputs {
  hwprobe::Firmware firmware;
  std::string product;                 // smbios.system.product
  bool apple_bcm4364 = false;          // the BCM4364 radio with the MacBookPro16,1 subsystem id is present
  bool payload_present = false;        // the signed Secure Boot payload (//secureboot) is on the medium
  bool payload_verified = false;       // and its signature and boot files verified (by the verified-boot component)
  std::string apple_stage;             // private directory with the verified firmware; "" = none given
};

struct PreflightResult {
  std::vector<std::string> errors;     // refuse the install; nothing has been changed
  std::vector<std::string> notes;
  bool secure_boot_enforced = false;
  bool apple_firmware_required = false;
  bool signed_profile = false;         // the target gets the signed boot profile (the payload is there and checked)
};

PreflightResult evaluate_preflight(const PreflightInputs &in);

// The stage is a directory of regular files (no symlinks), each non-empty: the four firmware files and provenance.json. Returns the problems.
std::vector<std::string> apple_stage_problems(const std::string &dir);

// Copies the staged firmware into <target>/boot/firmware (0444) and the provenance into <target>/var/db/daemonarchy/firmware (0600); refuses a symlink anywhere
// on the way and a stage that fails apple_stage_problems. Throws std::runtime_error.
void apple_firmware_install(const std::string &stage, const std::string &target);

// Live system: makes the staged firmware visible to the kernel (a union tmpfs on /boot/firmware), reloads if_brcmfmac and waits for the radio. FreeBSD only.
// Returns an error text, "" on success. `run` executes a command and returns its exit status (injectable for tests).
std::string apple_firmware_attach_live(const std::string &stage, const std::function<int(const std::vector<std::string> &)> &run = nullptr);

// Gathers the facts from the running machine (through hwprobe) and evaluates them. `verify_payload` is the verified-boot component's check of the payload.
PreflightResult hardware_preflight(const std::string &payload_dir, const std::string &apple_stage, const std::function<bool(const std::string &dir)> &verify_payload = nullptr);

}  // namespace dinst
