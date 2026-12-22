// Validate and stage Daemonarchy's signed, same-snapshot boot maintenance bundles (secureboot/bundle.py makes them).
// Development tool: installer integration and native transaction qualification are required before this can be exposed as
// a supported update command. Every failure leaves the boot selection unchanged.
#pragma once
#include <filesystem>
#include <map>
#include <set>
#include <stdexcept>
#include <string>

namespace maint {

struct Fail : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct Metadata {
  std::string base_source, stock_kernel_sha256;
  int64_t osversion = 0;
  std::map<std::string, std::string> files;  // managed path -> sha256
};

extern const std::map<std::string, int64_t> kSourceOsversions;
extern const std::string kBase;                 // historical 1.1.1 pin
extern const std::set<std::string> kManaged;
extern const std::set<std::string> kAppleBcm4364;

std::string digest(const std::filesystem::path &file);  // sha256 hex

// Verifies the signature over the whole archive first, then parses it; extracts into DESTINATION. Inputs are snapshotted
// into a private directory so a mutable download path cannot change between verification and parsing.
Metadata unpack(const std::filesystem::path &bundle, const std::filesystem::path &signature,
                const std::filesystem::path &certificate, const std::filesystem::path &destination);

void verify_tree(const std::filesystem::path &root, const Metadata &m, bool require_apple_bcm4364 = false);
void install(const std::filesystem::path &root, const std::filesystem::path &staged, const Metadata &m,
             bool require_apple_bcm4364 = false);
// Private Apple bytes against the authenticated boot inventory.
void verify_firmware_stage(const std::filesystem::path &staged, const std::filesystem::path &directory);

struct Args {
  std::string command, environment;
  std::filesystem::path bundle, signature, certificate, root = "/", firmware_stage;
  bool require_apple_bcm4364 = false;
};
bool parse_args(int argc, char **argv, Args *a, std::string *error);
int run(const Args &a);  // prints PASS lines; returns the exit status (1 with "Maintenance failed; ..." on stderr)

}  // namespace maint
