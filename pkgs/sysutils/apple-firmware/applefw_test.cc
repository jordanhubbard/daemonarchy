// Offline Apple BCM4364 sources with fixture bytes; no Apple firmware is used. The fixture replaces the pinned hashes with
// synthetic payloads and a fake 7-Zip (a shell script) that only lists and streams. Carried over from
// tests/apple-firmware-offline.py. Native APFS/7-Zip behaviour on the MacBook remains a separate hardware check.
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "applefw.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/hash.h"

namespace fs = std::filesystem;
using namespace applefw;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static const char *FAKE_7Z = R"SH(#!/bin/sh
echo "$@" >> "$FAKE7Z_LOG"
case "$1 $2" in
  "l -slt") mode=l; archive=$4 ;;
  "x -so") mode=x; archive=$3; member=$4 ;;
  *) exit 7 ;;
esac
if [ -f "$archive" ]; then KEY="content:$(head -c 64 "$archive")"; else KEY="$archive"; fi
export KEY
if [ $mode = l ]; then
  awk -F'\t' 'BEGIN{k=ENVIRON["KEY"]} $1==k {print "Path = " $2; print "Size = 1"; print ""}' "$FAKE7Z_TABLE"
  exit 0
fi
MEMBER=$member export MEMBER
src=$(awk -F'\t' 'BEGIN{k=ENVIRON["KEY"]; m=ENVIRON["MEMBER"]} $1==k && $2==m {print $3; exit}' "$FAKE7Z_TABLE")
[ -n "$src" ] || exit 2
cat "$src"
)SH";

static fs::path root;
static Profile profile;
static fs::path image_path;
static std::vector<std::pair<std::string, std::string>> payloads;

static void write(const fs::path &p, const std::string &data) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << data;
}
static std::string slurp(const fs::path &p) {
  std::ifstream in(p, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
static std::string sha(const std::string &d) { return dnix::hex(dnix::sha256(d.data(), d.size())); }
static bool has(const std::string &s, const std::string &n) { return s.find(n) != std::string::npos; }

static fs::path stage() { return root / "stage"; }

static int import_(const std::vector<std::string> &argv_extra, std::string *err = nullptr) {
  std::vector<std::string> v = {"import"};
  for (auto &a : argv_extra) v.push_back(a);
  v.insert(v.end(), {"--model", "MacBookPro16,1", "--destination", stage().string()});
  std::vector<char *> argv;
  for (auto &s : v) argv.push_back(s.data());
  Args a;
  std::ostringstream out, e;
  if (!parse_args(int(argv.size()), argv.data(), &a, e)) return 2;
  int rc = run(a, profile, out, e);
  if (err) *err = e.str();
  return rc;
}

static void reset_stage() { std::error_code ec; fs::remove_all(stage(), ec); }

// Table lines: KEY \t member \t path
static std::string table_;
static void table(const std::string &key, const std::string &member, const fs::path &src) {
  table_ += key + "\t" + member + "\t" + src.string() + "\n";
}
static void commit_table() {
  write(root / "table.tsv", table_);
  table_.clear();
}
static std::string content_key(const std::string &image_content) { return "content:" + image_content.substr(0, 64); }

static void firmware_members(const std::string &key, const std::string &prefix, const std::vector<std::pair<std::string, std::string>> &data,
                             const std::string &tag) {
  for (size_t i = 0; i < profile.files.size(); i++) {
    fs::path p = root / "members" / tag / profile.files[i].source;
    write(p, data[i].second);
    table(key, prefix + "/" + profile.files[i].source, p);
  }
}

static std::string provenance() {
  std::ostringstream o;
  verify_stage(stage(), "MacBookPro16,1", profile, o);
  for (auto &[name, data] : payloads) CHECK(slurp(stage() / name) == data);
  return slurp(stage() / "provenance.json");
}

static const std::string FW = "macOS Base System/usr/share/firmware/wifi/C-4364__s-B3";

int main() {
  char tmpl[] = "/tmp/applefw_test_XXXXXX";
  root = mkdtemp(tmpl);
  umask(022);
  const std::string pinned = "pinned recovery image fixture";
  image_path = root / "pinned.dmg";
  write(image_path, pinned);
  profile = production();
  profile.image_bytes = int64_t(pinned.size());
  profile.image_sha256 = sha(pinned);
  profile.internal_image_limit = 1024 * 1024;
  for (auto &f : profile.files) {
    std::string data = std::string("fixture " + f.dest);
    data = data + data + data;
    payloads.push_back({f.dest, data});
    f.size = int64_t(data.size());
    f.sha256 = sha(data);
  }
  write(root / "bin/7z", FAKE_7Z);
  chmod((root / "bin/7z").c_str(), 0755);
  setenv("PATH", ((root / "bin").string() + ":" + std::getenv("PATH")).c_str(), 1);
  setenv("FAKE7Z_TABLE", (root / "table.tsv").c_str(), 1);
  setenv("FAKE7Z_LOG", (root / "7z.log").c_str(), 1);
  setenv("TMPDIR", root.c_str(), 1);
  write(root / "7z.log", "");
  std::string err;

  {  // pre-extracted files from second media
    for (auto &[n, d] : payloads) write(root / "usb/firmware" / n, d);
    write(root / "usb/firmware/README", "extra files on the stick are ignored");
    CHECK(import_({"--files", (root / "usb/firmware").string()}, &err) == 0);
    std::string rec = provenance();
    CHECK(has(rec, "\"source_kind\": \"verified-files\""));
    CHECK(has(rec, "\"recovery_image_sha256\": \"" + profile.image_sha256 + "\""));
    CHECK(!has(rec, "source_image_sha256"));
  }
  {  // changed bytes or symlinks are refused and leave no stage
    reset_stage();
    for (auto &[n, d] : payloads) write(root / "usb2" / n, d);
    const std::string name = payloads[0].first;
    write(root / "usb2" / name, std::string(payloads[0].second.size(), 'x'));
    CHECK(import_({"--files", (root / "usb2").string()}, &err) == 1);
    CHECK(has(err, "hash changed"));
    CHECK(!fs::exists(stage()));
    fs::remove(root / "usb2" / name);
    write(root / "elsewhere", payloads[0].second);
    fs::create_symlink(root / "elsewhere", root / "usb2" / name);
    CHECK(import_({"--files", (root / "usb2").string()}) == 1);
    CHECK(!fs::exists(stage()));
  }
  {  // a recovery image matching the pin
    reset_stage();
    write(root / "7z.log", "");
    const std::string dmg = (root / "pinned.dmg").string();
    table("/dev/nda0p2", "Recovery/1234/BaseSystem.dmg", image_path);
    table("/dev/nda0p2", "Recovery/1234/BaseSystem.chunklist", image_path);
    firmware_members(content_key(pinned), FW, payloads, "pinned");
    commit_table();
    CHECK(import_({"--image", dmg}, &err) == 0);
    CHECK(has(provenance(), "\"source_kind\": \"recovery-image\""));
  }
  {  // the Mac's internal recovery image matching the pin; only list and stream ever touch the device
    reset_stage();
    write(root / "7z.log", "");
    table("/dev/null", "Recovery/1234/BaseSystem.dmg", image_path);
    table("/dev/null", "Recovery/1234/BaseSystem.chunklist", image_path);
    firmware_members(content_key(pinned), FW, payloads, "pinned");
    commit_table();
    CHECK(import_({"--internal-disk", "/dev/null"}, &err) == 0);
    std::string rec = provenance();
    CHECK(has(rec, "\"source_kind\": \"internal-apfs\""));
    CHECK(has(rec, "\"source_image_sha256\": \"" + profile.image_sha256 + "\""));
    CHECK(has(rec, "\"source_image_pinned\": true"));
    CHECK(has(rec, "Recovery/1234/BaseSystem.dmg"));
    std::istringstream log(slurp(root / "7z.log"));
    for (std::string l; std::getline(log, l);) CHECK(l.rfind("l -slt", 0) == 0 || l.rfind("x -so", 0) == 0);
  }
  {  // another build's recovery is accepted only by the file pins
    reset_stage();
    const std::string other = "newer macOS recovery image";
    write(root / "other.dmg", other);
    table("/dev/null", "Recovery/9/BaseSystem.dmg", root / "other.dmg");
    firmware_members(content_key(other), FW, payloads, "other");
    commit_table();
    CHECK(import_({"--internal-disk", "/dev/null"}, &err) == 0);
    std::string rec = provenance();
    CHECK(has(rec, "\"source_image_sha256\": \"" + sha(other) + "\""));
    CHECK(has(rec, "\"source_image_pinned\": false"));
    CHECK(has(rec, "\"recovery_image_sha256\": \"" + profile.image_sha256 + "\""));
  }
  {  // a changed recovery falls back to the system volume's files
    reset_stage();
    std::vector<std::pair<std::string, std::string>> changed;
    for (auto &[n, d] : payloads) changed.push_back({n, "different board files"});
    const std::string other = "recovery with other firmware";
    write(root / "other2.dmg", other);
    table("/dev/null", "Recovery/9/BaseSystem.dmg", root / "other2.dmg");
    firmware_members("/dev/null", "Macintosh HD/usr/share/firmware/wifi/C-4364__s-B3", payloads, "system");
    firmware_members(content_key(other), FW, changed, "changed");
    commit_table();
    CHECK(import_({"--internal-disk", "/dev/null"}, &err) == 0);
    std::string rec = provenance();
    CHECK(has(rec, "\"source\": \"internal APFS volume Macintosh HD/usr/share/firmware/wifi/C-4364__s-B3\""));
    CHECK(!has(rec, "source_image_sha256"));
  }
  {  // no matching files: refuses without a stage
    reset_stage();
    table("/dev/null", "Macintosh HD/Users/readme", image_path);
    commit_table();
    CHECK(import_({"--internal-disk", "/dev/null"}, &err) == 1);
    CHECK(has(err, "no macOS recovery image"));
    CHECK(!fs::exists(stage()));
    std::vector<std::pair<std::string, std::string>> changed;
    for (auto &[n, d] : payloads) changed.push_back({n, "different board files"});
    firmware_members("/dev/null", "Macintosh HD/usr/share/firmware/wifi/C-4364__s-B3", changed, "changed2");
    commit_table();
    CHECK(import_({"--internal-disk", "/dev/null"}, &err) == 1);
    CHECK(has(err, "no internal source matched"));
    CHECK(!fs::exists(stage()));
  }
  {  // the internal image copy is bounded
    write(root / "large.dmg", std::string(size_t(profile.internal_image_limit) + 1, 'x'));
    table("/dev/null", "Recovery/1/BaseSystem.dmg", root / "large.dmg");
    commit_table();
    CHECK(import_({"--internal-disk", "/dev/null"}, &err) == 1);
    CHECK(has(err, "size bound"));
    CHECK(!fs::exists(stage()));
  }
  {  // the internal source must be a device node
    read_only_device("/dev/null");
    for (const char *bad : {"relative/disk"}) {
      bool refused = false;
      try { read_only_device(bad); } catch (const Refused &) { refused = true; }
      CHECK(refused);
    }
    bool refused = false;
    try { read_only_device(image_path); } catch (const Refused &) { refused = true; }
    CHECK(refused);
    fs::create_symlink("/dev/null", root / "dev-link");
    refused = false;
    try { read_only_device(root / "dev-link"); } catch (const Refused &) { refused = true; }
    CHECK(refused);
  }
  {  // a stage with an unknown source kind or a malformed observed hash is rejected
    reset_stage();
    CHECK(import_({"--files", (root / "usb/firmware").string()}) == 0);
    std::string original = slurp(stage() / "provenance.json");
    auto patch = [&](const std::string &from, const std::string &to) {
      std::string t = original;
      size_t at = t.find(from);
      CHECK(at != std::string::npos);
      t.replace(at, from.size(), to);
      chmod((stage() / "provenance.json").c_str(), 0600);
      write(stage() / "provenance.json", t);
      bool refused = false;
      std::ostringstream o;
      try { verify_stage(stage(), "MacBookPro16,1", profile, o); } catch (const Refused &) { refused = true; }
      CHECK(refused);
    };
    patch("\"source_kind\": \"verified-files\"", "\"source_kind\": \"network-share\"");
    patch("\"source_kind\": \"verified-files\"", "\"source_image_sha256\": \"abc\",\n  \"source_kind\": \"verified-files\"");
    patch("\"source_kind\": \"verified-files\"", "\"source_image_pinned\": \"yes\",\n  \"source_kind\": \"verified-files\"");
  }
  {  // sources are mutually exclusive
    std::vector<std::string> v = {"import", "--files", "/a", "--download", "--model", "MacBookPro16,1", "--destination", "/x"};
    std::vector<char *> argv;
    for (auto &s : v) argv.push_back(s.data());
    Args a;
    std::ostringstream e;
    CHECK(!parse_args(int(argv.size()), argv.data(), &a, e));
  }
  std::error_code ec;
  fs::remove_all(root, ec);
  return failures ? 1 : 0;
}
