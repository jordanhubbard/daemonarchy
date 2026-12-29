// Tests of the hardware preflight (Secure Boot decisions, the Apple firmware stage and its install) and of the disk scan's effect on the installer's inventory.
#include "preflight.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "inventory.h"

using namespace dinst;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)
static bool has(const std::vector<std::string> &v, const std::string &sub) {
  for (auto &s : v) if (s.find(sub) != std::string::npos) return true;
  return false;
}
static void spit(const std::string &p, const std::string &t) { std::ofstream(p, std::ios::binary) << t; }
static std::string slurp(const std::string &p) { std::ifstream f(p, std::ios::binary); std::ostringstream s; s << f.rdbuf(); return s.str(); }
static std::string tmpdir() { char t[] = "/tmp/preflight-test-XXXXXX"; if (!mkdtemp(t)) abort(); return t; }

static PreflightInputs inputs(hwprobe::Tri sb, const std::string &product = "") {
  PreflightInputs in;
  in.firmware.method = "UEFI";
  in.firmware.secure_boot = sb;
  in.product = product;
  return in;
}

static std::string make_stage() {
  std::string d = tmpdir();
  for (auto &n : apple_firmware_names()) spit(d + "/" + n, "firmware " + n);
  spit(d + "/provenance.json", "{\"source\":\"test\"}");
  return d;
}

static void test_secure_boot() {
  using hwprobe::Tri;
  auto r = evaluate_preflight(inputs(Tri::Unknown));
  CHECK(has(r.errors, "Cannot determine firmware Secure Boot state"));
  r = evaluate_preflight(inputs(Tri::No));   // off, no payload: plain install
  CHECK(r.errors.empty() && !r.secure_boot_enforced && !r.signed_profile);
  r = evaluate_preflight(inputs(Tri::Yes));  // on, no payload: refuse
  CHECK(has(r.errors, "signed installer payload is missing") && r.secure_boot_enforced);
  auto in = inputs(Tri::Yes);
  in.payload_present = true;
  r = evaluate_preflight(in);                // on, payload that does not verify
  CHECK(has(r.errors, "does not verify"));
  in.payload_verified = true;
  r = evaluate_preflight(in);
  CHECK(r.errors.empty() && r.signed_profile);
  in = inputs(Tri::No);
  in.payload_present = in.payload_verified = true;
  CHECK(evaluate_preflight(in).signed_profile);   // the payload is used when it is there, enforced or not
}

static void test_apple() {
  using hwprobe::Tri;
  auto in = inputs(Tri::No, "MacBookPro16,1");
  CHECK(has(evaluate_preflight(in).errors, "requires a signed boot profile"));
  in.payload_present = in.payload_verified = true;
  CHECK(has(evaluate_preflight(in).errors, "firmware stage is missing"));
  std::string stage = make_stage();
  in.apple_stage = stage;
  auto r = evaluate_preflight(in);
  CHECK(r.errors.empty() && r.apple_firmware_required && r.signed_profile);
  unlink((stage + "/brcmfmac4364b3-pcie.txt").c_str());
  CHECK(has(evaluate_preflight(in).errors, "lacks brcmfmac4364b3-pcie.txt"));
  spit(stage + "/brcmfmac4364b3-pcie.txt", "");
  CHECK(has(evaluate_preflight(in).errors, "is empty"));
  spit(stage + "/brcmfmac4364b3-pcie.txt", "x");
  unlink((stage + "/provenance.json").c_str());
  symlink("/etc/passwd", (stage + "/provenance.json").c_str());
  CHECK(has(evaluate_preflight(in).errors, "not a regular file"));
  // other models do not need it
  in.product = "MacBookPro15,2";
  in.apple_stage = "";
  CHECK(evaluate_preflight(in).errors.empty());
}

static void test_install() {
  std::string stage = make_stage(), target = tmpdir();
  apple_firmware_install(stage, target);
  struct stat st;
  CHECK(stat((target + "/boot/firmware/brcmfmac4364b3-pcie.bin").c_str(), &st) == 0 && (st.st_mode & 0777) == 0444);
  CHECK(slurp(target + "/boot/firmware/brcmfmac4364b3-pcie.clm_blob") == "firmware brcmfmac4364b3-pcie.clm_blob");
  CHECK(stat((target + "/var/db/daemonarchy/firmware/provenance.json").c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);
  CHECK(stat((target + "/var/db/daemonarchy").c_str(), &st) == 0 && (st.st_mode & 0777) == 0700);
  apple_firmware_install(stage, target);   // again: replaces, no error
  // a symlinked firmware directory in the target is refused
  std::string t2 = tmpdir(), elsewhere = tmpdir();
  mkdir((t2 + "/boot").c_str(), 0755);
  symlink(elsewhere.c_str(), (t2 + "/boot/firmware").c_str());
  bool threw = false;
  try { apple_firmware_install(stage, t2); } catch (const std::runtime_error &) { threw = true; }
  CHECK(threw);
  // a symlinked file is refused
  std::string t3 = tmpdir();
  mkdir((t3 + "/boot").c_str(), 0755);
  mkdir((t3 + "/boot/firmware").c_str(), 0755);
  symlink("/etc/hosts", (t3 + "/boot/firmware/brcmfmac4364b3-pcie.bin").c_str());
  threw = false;
  try { apple_firmware_install(stage, t3); } catch (const std::runtime_error &) { threw = true; }
  CHECK(threw);
  // a bad stage is refused
  unlink((stage + "/provenance.json").c_str());
  threw = false;
  try { apple_firmware_install(stage, tmpdir()); } catch (const std::runtime_error &) { threw = true; }
  CHECK(threw);
}

static void test_attach() {
  std::string stage = make_stage();
  std::vector<std::string> log;
  auto ok = [&](const std::vector<std::string> &a) { log.push_back(a[0]); return a[0] == "kldstat" ? 1 : 0; };
  CHECK(apple_firmware_attach_live(stage, ok).empty());
  CHECK(log.size() >= 8 && log[0] == "sh");
  bool saw_load = false;
  for (auto &l : log) if (l == "kldload") saw_load = true;
  CHECK(saw_load);
  auto no_attach = [&](const std::vector<std::string> &a) { return a[0] == "sh" && a.size() > 2 && a[2].find("net.wlan") != std::string::npos ? 1 : a[0] == "kldstat" ? 1 : 0; };
  CHECK(apple_firmware_attach_live(stage, no_attach).find("did not attach") != std::string::npos);
  auto bad_load = [&](const std::vector<std::string> &a) { return a[0] == "kldload" ? 1 : a[0] == "kldstat" ? 1 : 0; };
  CHECK(apple_firmware_attach_live(stage, bad_load).find("cannot load") != std::string::npos);
}

static void test_inventory_scan() {
  // a disk image with a Windows layout seen through the installer's inventory
  std::string dir = tmpdir();
  std::string path = dir + "/nda0";
  int fd = open(path.c_str(), O_RDWR | O_CREAT, 0600);
  if (ftruncate(fd, 48 << 20) != 0) abort();
  auto put = [&](uint64_t off, const std::string &s) { if (pwrite(fd, s.data(), s.size(), (off_t)off) != (ssize_t)s.size()) abort(); };
  std::string mbr(512, '\0');
  mbr[446 + 4] = (char)0xee; mbr[510] = 0x55; mbr[511] = (char)0xaa;
  put(0, mbr);
  std::string h(92, '\0');
  h.replace(0, 8, "EFI PART");
  h[72] = 2; h[80] = 128; h[84] = (char)128; h[32] = 0;
  put(512, h);
  std::string ents(128 * 128, '\0');
  auto guid = [&](size_t slot, const unsigned char g[16], uint64_t first, uint64_t last) {
    for (int i = 0; i < 16; i++) ents[slot * 128 + (size_t)i] = (char)g[i];
    for (int b = 0; b < 8; b++) { ents[slot * 128 + 32 + (size_t)b] = (char)(first >> (8 * b)); ents[slot * 128 + 40 + (size_t)b] = (char)(last >> (8 * b)); }
  };
  static const unsigned char msr[16] = {0x16, 0xe3, 0xc9, 0xe3, 0x5c, 0x0b, 0xb8, 0x4d, 0x81, 0x7d, 0xf9, 0x2d, 0xf0, 0x02, 0x15, 0xae};
  static const unsigned char basic[16] = {0xa2, 0xa0, 0xd0, 0xeb, 0xe5, 0xb9, 0x33, 0x44, 0x87, 0xc0, 0x68, 0xb6, 0xb7, 0x26, 0x99, 0xc7};
  guid(0, msr, 4096, 8191);
  guid(1, basic, 8192, 60000);
  put(1024, ents);
  put(8192ULL * 512 + 3, "-FVE-FS-");
  close(fd);

  Disk d;
  d.name = "nda0";
  d.size = 48 << 20;
  d.model = "KIOXIA KBG40ZNS512G NVMe 512GB";
  d.partitions.push_back({"nda0p2", 0, "", "/mnt"});   // a mounted partition keeps its mount point and gains its size
  apply_scan(d, hwprobe::scan_disk(path), false);
  CHECK(d.model.find("[has Windows, BitLocker]") != std::string::npos);
  CHECK(disk_notices().count("nda0") && disk_notices()["nda0"].find("has Windows on it") != std::string::npos);
  CHECK(d.partitions.size() == 2 && d.partitions[0].mountpoint == "/mnt" && d.partitions[0].size > 0 && d.partitions[0].kind == "bitlocker");
  CHECK(d.partitions[1].name == "nda0p1" && d.partitions[1].kind == "ms-reserved");
  CHECK(d.in_use());   // the mount, not the table, makes it busy
  Disk plain;
  plain.name = "ada0";
  plain.model = "WDC";
  apply_scan(plain, hwprobe::scan_disk(dir + "/nonexistent"), true);
  CHECK(plain.removable && plain.model == "WDC" && !plain.in_use());
}

int main() {
  test_secure_boot();
  test_apple();
  test_install();
  test_attach();
  test_inventory_scan();
  if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
  printf("preflight_test: all checks passed\n");
  return 0;
}
