// SPDX-License-Identifier: BSD-2-Clause
// Stage and install a bounded, explicit Raspberry Pi UEFI first-stage firmware payload. C++ port of platform-boot.py.
//
// The input is the SHA-256-pinned upstream release ZIP, not a prepared ESP image. One board per image: pi4 (the pftf RPi4
// UEFI release: Pi 4, Pi 400, CM4) or pi5 (the worproject rpi5-uefi release). The two cannot share an ESP: both firmwares
// write their UEFI variables back into RPI_EFI.FD on the boot volume. Every refusal throws Error and leaves the
// destination as it was.
#pragma once

#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace platform_boot {

struct Error : std::runtime_error { using std::runtime_error::runtime_error; };

extern const char *const SCHEMA;  // daemonarchy/platform-boot-payload@2
extern const char *const ABI;     // FreeBSD:16:aarch64
extern const char *const RELATIVE;
extern const char *const LIBEXEC;
constexpr size_t MAX_BYTES = 32u * 1024 * 1024;
constexpr size_t MAX_HELPER = 64u * 1024 * 1024;  // the helper and installer digests bind whole programs

using Files = std::map<std::string, std::string>;  // path -> bytes

struct Board {
  std::string key, platform, name;
  std::vector<std::string> required, optional, directories, directives, products;
  std::vector<std::pair<std::string, std::string>> selects, overrides;
};
const Board &board_spec(const std::string &board);  // throws Error for an unsupported board
std::optional<std::string> product_board(const std::string &product);

std::string digest(const std::string &data);
void arm_loader(const std::string &data);
std::string relative(const std::string &name, const std::string &board);
std::string checked(const std::string &root, const std::string &name = "");
std::string read_file(const std::string &path, size_t limit = MAX_BYTES);
void config_files(const Files &files, const std::string &board);
Files override_config(Files files, const std::string &board);
// Reads the pinned ZIP from memory: regular members only, bounded, no aliases.
Files firmware_members(const std::string &raw, const std::string &board);

struct SourceInfo { std::string name; int64_t bytes = 0; std::string sha256; };
struct Manifest {
  std::string platform;
  SourceInfo source;
  std::string helper_sha256, installer_sha256;
  std::map<std::string, std::pair<int64_t, std::string>> files;  // bytes, SHA256
};
// The programs the manifest binds: the helper (this program) and the installer script beside it.
struct Bound { std::string helper, installer; };
std::string manifest_json(const Manifest &m, bool indent);

// Admit a staged payload. With an SMBIOS product, it must be that board's.
Manifest load(const std::string &bundle, const std::string &abi, bool shared, const std::optional<std::string> &product,
              const Bound &bound, Files *files_out = nullptr);
// Stage the pinned firmware into an owned live root; `firmware` is the ZIP's path, `expected` its SHA-256 pin.
Manifest stage(const std::string &root, const std::string &firmware, const std::string &expected, const std::string &board);
// Copy a loaded payload to a fresh target ESP. Returns the install report as JSON.
std::string install(const std::string &bundle, const std::string &target, const std::string &abi, bool shared,
                    const std::optional<std::string> &product, const Bound &bound);

std::string self_path();  // this program, for the helper digest
int main_cli(int argc, char **argv);

}  // namespace platform_boot
