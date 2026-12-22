// Import verified BCM4364 B3 firmware from an Apple Sonoma recovery image for the operator's own Mac. It never packages
// Apple firmware into the Daemonarchy tree or a redistributable image. Sources, all ending in the same four pinned file
// hashes and provenance record: Apple's recovery download, an operator-supplied BaseSystem.dmg, the Mac's own internal APFS
// disk (read through 7-Zip without mounting or writing), and pre-extracted files on separate media.
#pragma once
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <stdexcept>
#include <string>
#include <vector>

namespace applefw {

struct Refused : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct FileSpec {
  std::string dest, source;  // dest name in the stage; source member name in the image
  int64_t size;
  std::string sha256;
};

// The pins. production() is the shipped profile; tests build their own with fixture bytes.
struct Profile {
  std::string model = "MacBookPro16,1";
  int64_t image_bytes;
  std::string image_sha256;
  std::string firmware_root;    // inside BaseSystem.dmg
  std::string firmware_suffix;  // on an internal APFS volume
  int64_t internal_image_limit;
  std::vector<FileSpec> files;
};
const Profile &production();

struct Args {
  enum Source { None, Image, Download, InternalDisk, Files, VerifyStage, VerifyFiles } source = None;
  std::filesystem::path path;  // for Image, InternalDisk, Files
  std::string model;
  std::filesystem::path destination;
};

void verify_files(const std::filesystem::path &dir, const std::string &model, const Profile &p, std::ostream &out);
void verify_stage(const std::filesystem::path &dir, const std::string &model, const Profile &p, std::ostream &out);
void read_only_device(const std::filesystem::path &device);  // throws Refused

// Parses argv (argparse-compatible flags); returns false and writes usage to err on a bad command line.
bool parse_args(int argc, char **argv, Args *args, std::ostream &err);
// Runs one command; returns the exit status (0, or 1 with "Apple firmware import refused: ..." on err).
int run(const Args &args, const Profile &p, std::ostream &out, std::ostream &err);

}  // namespace applefw
