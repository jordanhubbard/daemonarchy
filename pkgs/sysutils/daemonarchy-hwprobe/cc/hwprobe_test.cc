// Unit tests of daemonarchy-hwprobe: text parsers on fixtures, and the disk scan on disk images built here (GPT with a Windows layout, BitLocker, MBR, mdraid, ...).
#include "hwprobe.h"

#include <fcntl.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace hwprobe;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)
#define CHECK_EQ(a, b) do { auto _a = (a); auto _b = (b); if (!(_a == _b)) { fprintf(stderr, "%s:%d: %s != %s\n", __FILE__, __LINE__, #a, #b); failures++; } } while (0)

static std::string data_dir() {
  const char *t = getenv("TEST_SRCDIR"), *w = getenv("TEST_WORKSPACE");
  return t ? std::string(t) + "/" + (w ? w : "_main") + "/pkgs/sysutils/daemonarchy-hwprobe/" : "";
}
static std::string fixture(const std::string &n) {
  std::string t = read_file(data_dir() + "cc/testdata/" + n);
  if (t.empty()) t = read_file("pkgs/sysutils/daemonarchy-hwprobe/cc/testdata/" + n);
  return t;
}
static std::string gpu_ids() {
  std::string t = read_file(data_dir() + "data/gpu-ids");
  if (t.empty()) t = read_file("pkgs/sysutils/daemonarchy-hwprobe/data/gpu-ids");
  return t;
}
static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }

// ------------------------------------------------------------------ image builder
struct Image {
  std::string path;
  uint32_t S;
  uint64_t size;
  int fd;
  Image(uint64_t sz, uint32_t sector = 512) : S(sector), size(sz) {
    char tmpl[] = "/tmp/hwprobe-test-XXXXXX";
    fd = mkstemp(tmpl);
    path = tmpl;
    if (ftruncate(fd, (off_t)sz) != 0) abort();
  }
  ~Image() { close(fd); unlink(path.c_str()); }
  void put(uint64_t off, const void *p, size_t n) { if (pwrite(fd, p, n, (off_t)off) != (ssize_t)n) abort(); }
  void put(uint64_t off, const std::string &s) { put(off, s.data(), s.size()); }
  void le(uint64_t off, uint64_t v, int bytes) { unsigned char b[8]; for (int i = 0; i < bytes; i++) b[i] = (unsigned char)(v >> (8 * i)); put(off, b, (size_t)bytes); }
};

static void guid_bytes(const std::string &text, unsigned char *out) {
  unsigned char raw[16];
  std::string h;
  for (char c : text) if (c != '-') h += c;
  for (int i = 0; i < 16; i++) raw[i] = (unsigned char)std::stoul(h.substr((size_t)i * 2, 2), nullptr, 16);
  static const int order[16] = {3, 2, 1, 0, 5, 4, 7, 6, 8, 9, 10, 11, 12, 13, 14, 15};
  for (int i = 0; i < 16; i++) out[i] = raw[order[i]];
}

struct GptPart { const char *type; uint64_t first_lba, sectors; const char *name; };

static void write_gpt(Image &im, const std::vector<GptPart> &parts, bool backup = true) {
  const uint64_t S = im.S, total = im.size / S;
  unsigned char mbr[512] = {0};
  mbr[446 + 4] = 0xee; mbr[510] = 0x55; mbr[511] = 0xaa;
  im.put(0, mbr, 512);
  std::string ents(128 * 128, '\0');
  for (size_t i = 0; i < parts.size(); i++) {
    unsigned char *e = (unsigned char *)&ents[i * 128];
    guid_bytes(parts[i].type, e);
    e[16] = (unsigned char)(i + 1);
    for (int b = 0; b < 8; b++) { e[32 + b] = (unsigned char)(parts[i].first_lba >> (8 * b)); e[40 + b] = (unsigned char)((parts[i].first_lba + parts[i].sectors - 1) >> (8 * b)); }
    for (size_t c = 0; parts[i].name[c]; c++) e[56 + c * 2] = (unsigned char)parts[i].name[c];
  }
  im.put(2 * S, ents);
  std::string h(92, '\0');
  memcpy(&h[0], "EFI PART", 8);
  auto w = [&](size_t o, uint64_t v, int n) { for (int i = 0; i < n; i++) h[o + (size_t)i] = (char)(v >> (8 * i)); };
  w(8, 0x00010000, 4); w(12, 92, 4); w(24, 1, 8); w(32, total - 1, 8); w(40, 34, 8); w(48, total - 34, 8); w(72, 2, 8); w(80, 128, 4); w(84, 128, 4);
  im.put(S, h);
  if (backup) im.put((total - 1) * S, h);
}

// a FAT32 volume at `off` whose /EFI holds the given vendor directories (one LFN entry for names longer than 8 characters)
static void write_esp(Image &im, uint64_t off, const std::vector<std::string> &dirs) {
  unsigned char bs[512] = {0};
  bs[11] = 0; bs[12] = 2; bs[13] = 1; bs[14] = 32; bs[16] = 2;
  bs[36] = 8;            // sectors per FAT
  bs[44] = 2;            // root cluster
  memcpy(bs + 82, "FAT32   ", 8);
  bs[510] = 0x55; bs[511] = 0xaa;
  im.put(off, bs, 512);
  const uint64_t fat = off + 32 * 512, data = off + (32 + 2 * 8) * 512;
  auto cluster = [&](uint32_t c) { return data + (uint64_t)(c - 2) * 512; };
  for (uint32_t c = 2; c < 3 + dirs.size() + 1; c++) im.le(fat + c * 4, 0x0fffffff, 4);
  auto short_entry = [&](std::string &blk, size_t slot, const char *name11, uint32_t cl) {
    unsigned char e[32] = {0};
    memcpy(e, name11, 11);
    e[11] = 0x10; e[26] = (unsigned char)cl; e[27] = (unsigned char)(cl >> 8);
    memcpy(&blk[slot * 32], e, 32);
  };
  std::string root(512, '\0'), efi(512, '\0');
  short_entry(root, 0, "EFI        ", 3);
  size_t slot = 0;
  for (size_t i = 0; i < dirs.size(); i++) {
    uint32_t cl = (uint32_t)(4 + i);
    const std::string &n = dirs[i];
    if (n.size() > 8) {
      unsigned char l[32] = {0};
      l[0] = 0x41; l[11] = 0x0f;
      static const int offs[] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
      for (size_t k = 0; k < 13; k++) {
        uint16_t ch = k < n.size() ? (uint16_t)n[k] : (k == n.size() ? 0 : 0xffff);
        l[offs[k]] = (unsigned char)ch; l[offs[k] + 1] = (unsigned char)(ch >> 8);
      }
      memcpy(&efi[slot++ * 32], l, 32);
      std::string s = n.substr(0, 6) + "~1";
      for (auto &c : s) c = (char)toupper((unsigned char)c);
      s.resize(8, ' ');
      short_entry(efi, slot++, (s + "   ").c_str(), cl);
    } else {
      std::string s = n;
      for (auto &c : s) c = (char)toupper((unsigned char)c);
      s.resize(11, ' ');
      short_entry(efi, slot++, s.c_str(), cl);
    }
  }
  im.put(cluster(2), root);
  im.put(cluster(3), efi);
}

static const char *ESP = "C12A7328-F81F-11D2-BA4B-00A0C93EC93B", *MSR = "E3C9E316-0B5C-4DB8-817D-F92DF00215AE", *BASIC = "EBD0A0A2-B9E5-4433-87C0-68B6B72699C7",
                  *REC = "DE94BBA4-06D1-4D40-A16A-BFD50179D6AC", *LINUX = "0FC63DAF-8483-4772-8E79-3D69D8477DE4";

static void windows_disk(Image &im, const char *volume_magic) {
  write_gpt(im, {{ESP, 2048, 8192, "EFI system partition"}, {MSR, 10240, 4096, "Microsoft reserved partition"}, {BASIC, 16384, 40000, "Basic data partition"},
                 {REC, 60000, 8192, "Windows RE tools"}});
  write_esp(im, 2048ULL * im.S, {"Microsoft", "Boot", "HP"});   // as on the HP: an OEM recovery directory next to Microsoft
  im.put(16384ULL * im.S + 3, volume_magic, 8);
  im.put(60000ULL * im.S + 3, "NTFS    ", 8);   // the recovery partition is NTFS too
}

static void test_parsers() {
  // fixtures: the output of the real tools on the HP All-in-One 24-cb1xxx (read-only probe, 2026-12-28)
  auto pci = parse_pciconf(fixture("pciconf-hp-aio.txt"));
  auto by_name = [&](const std::string &n) -> const PciDevice & {
    for (auto &d : pci) if (d.name == n) return d;
    static PciDevice none;
    failures++;
    return none;
  };
  CHECK(pci.size() > 30);
  const PciDevice &gpu = by_name("vgapci0");
  CHECK(gpu.vendor == 0x1002 && gpu.device == 0x15e7 && gpu.role == "gpu" && gpu.device_name == "Barcelo");
  CHECK(gpu.has_subsystem && gpu.subvendor == 0x103c && gpu.subdevice == 0x89dc);
  CHECK_EQ(by_name("re0").role, std::string("ethernet"));
  CHECK_EQ(by_name("none1").role, std::string("wifi"));   // RTL8821CE: class 0x0280, no driver attached
  CHECK_EQ(by_name("none1").device, 0xc821);
  CHECK_EQ(by_name("nvme0").role, std::string("nvme"));
  CHECK_EQ(by_name("ahci0").role, std::string("sata"));
  CHECK_EQ(by_name("xhci0").role, std::string("usb"));
  CHECK_EQ(by_name("hdac0").role, std::string("audio"));
  auto old = parse_pciconf("vgapci0@pci0:0:2:0:\tclass=0x030000 card=0x11001af4 chip=0x10501af4 rev=0x01 hdr=0x00\n");
  CHECK(old.size() == 1 && old[0].vendor == 0x1af4 && old[0].device == 0x1050 && old[0].subdevice == 0x1100);
  auto t2 = parse_pciconf("none1@pci0:1:0:1:\tclass=0x028000 rev=0x00 hdr=0x00 vendor=0x106b device=0x1801 subvendor=0x106b subdevice=0x1801\n");
  CHECK_EQ(t2[0].role, std::string("apple-t2"));

  auto g = parse_geom_disks(fixture("geom-disk-hp-aio.txt"));
  CHECK_EQ(g.size(), (size_t)2);
  CHECK_EQ(g[0].name, std::string("nda0"));
  CHECK_EQ(g[0].size, (uint64_t)256060514304ULL);
  CHECK_EQ(g[0].descr, std::string("KBG50ZNV256G KIOXIA"));
  CHECK_EQ(g[0].ident, std::string("92UC79D3EMNK"));
  CHECK_EQ(g[1].name, std::string("ada0"));
  CHECK_EQ(g[1].rotation, std::string("7200"));

  auto cam = parse_camcontrol_devlist(fixture("camcontrol-devlist.txt"));
  CHECK_EQ(cam.size(), (size_t)2);
  CHECK(cam[0].name == "ada0" && !cam[0].usb && cam[0].model == "WDC WD10SPSX-60A6WT0 01.01A01");
  CHECK(cam[1].name == "nda0" && !cam[1].usb && cam[1].bus == "nvme0");
  auto usb = parse_camcontrol_devlist("scbus3 on umass-sim0 bus 0:\n<SanDisk Ultra 1.00>               at scbus3 target 0 lun 0 (da0,pass1)\n");
  CHECK(usb.size() == 1 && usb[0].name == "da0" && usb[0].usb);

  auto nv = parse_nvmecontrol_devlist(fixture("nvmecontrol-devlist.txt"));
  CHECK(nv.size() == 1 && nv[0].model == "KBG50ZNV256G KIOXIA" && nv[0].namespaces.size() == 1);
  CHECK_EQ(nv[0].namespaces[0].second, (uint64_t)244198 * 1048576ULL);
}

static void test_firmware() {
  auto f = firmware_state("BIOS", "", "", false, "", false);
  CHECK(f.secure_boot == Tri::No);
  f = firmware_state("UEFI", "", "", false, "", false);
  CHECK(f.secure_boot == Tri::No && !f.note.empty());
  f = firmware_state("UEFI", "", std::string(1, '\1'), true, std::string(1, '\0'), true);
  CHECK(f.secure_boot == Tri::Yes && f.setup_mode == Tri::No && f.secure_boot_variable);
  f = firmware_state("UEFI", "", std::string(1, '\0'), true, "", false);
  CHECK(f.secure_boot == Tri::No);
  f = firmware_state("UEFI", "", "\x07", true, "", false);
  CHECK(f.secure_boot == Tri::Unknown);
  f = firmware_state("UEFI", "1", "", false, "", false);   // the loader tunable wins
  CHECK(f.secure_boot == Tri::Yes);
  CHECK(parse_efivar_byte("1\n") == Tri::Yes && parse_efivar_byte("0") == Tri::No && parse_efivar_byte("") == Tri::Unknown);
}

static void test_gpu() {
  auto ids = parse_gpu_ids(gpu_ids());
  CHECK(ids.size() > 1000);
  auto pci = parse_pciconf(fixture("pciconf-hp-aio.txt"));
  auto c = gpu_select(pci, ids, "amd64", "");
  CHECK(c.modules == std::vector<std::string>{"amdgpu"} && c.other && c.vulkan && !c.nvidia);   // 1002:15e7 is not in the legacy table: IP discovery driver
  auto nv = parse_pciconf("vgapci0@pci0:1:0:0:\tclass=0x030000 rev=0xa1 hdr=0x00 vendor=0x10de device=0x1e04 subvendor=0x10de subdevice=0x12ae\n");
  c = gpu_select(nv, ids, "amd64", "");
  CHECK(c.nvidia && c.modules == (std::vector<std::string>{"linux", "linux64", "nvidia-drm"}));
  auto legacy = parse_pciconf("vgapci0@pci0:1:0:0:\tclass=0x030000 rev=0x00 hdr=0x00 vendor=0x1002 device=0x1304 subvendor=0x1002 subdevice=0x1304\n");
  c = gpu_select(legacy, ids, "amd64", "");
  CHECK(c.modules == std::vector<std::string>{"radeonkms"} && !c.vulkan && !c.notes.empty());
  auto intel = parse_pciconf("vgapci0@pci0:0:2:0:\tclass=0x030000 rev=0x00 hdr=0x00 vendor=0x8086 device=0x7d55 subvendor=0x1462 subdevice=0x1111\n");
  c = gpu_select(intel, ids, "amd64", "");
  CHECK(c.modules == std::vector<std::string>{"i915kms"} && c.intel_guc);
  auto vio = parse_pciconf("vgapci0@pci0:0:1:0:\tclass=0x030000 rev=0x00 hdr=0x00 vendor=0x1af4 device=0x1050 subvendor=0x1af4 subdevice=0x1100\n");
  c = gpu_select(vio, ids, "aarch64", "");
  CHECK(c.virtio && c.modules == std::vector<std::string>{"virtio_gpu_drm"});
  c = gpu_select({}, ids, "aarch64", "Raspberry Pi 5 Model B");
  CHECK(c.firmware_framebuffer && c.modules == std::vector<std::string>{"efifb_drm"});
  c = gpu_select({}, ids, "aarch64", "Something Else");
  CHECK(c.modules.empty());
  c = gpu_select(pci, ids, "aarch64", "");   // an AMD GPU on aarch64 has no packaged driver
  CHECK(c.modules.empty() && !c.notes.empty());
}

static void test_windows_gpt() {
  for (uint32_t sector : {512u, 4096u}) {
    Image im(48ULL << 20, sector);
    // the layout is in 512-byte units; for 4096-byte sectors it is rebuilt in those units
    if (sector == 512) windows_disk(im, "NTFS    ");
    else {
      write_gpt(im, {{ESP, 64, 256, "EFI system partition"}, {MSR, 320, 128, "Microsoft reserved partition"}, {BASIC, 512, 4000, "Basic data partition"}});
      write_esp(im, 64ULL * 4096, {"Microsoft", "Boot"});
      im.put(512ULL * 4096 + 3, "NTFS    ", 8);
      // FAT with 4096-byte sectors: the test ESP above is a 512-byte-sector volume, so only the table and NTFS are asserted
    }
    DiskScan sc = scan_disk(im.path);
    CHECK_EQ(sc.scheme, std::string("gpt"));
    CHECK(!sc.corrupt_backup);
    CHECK(sc.windows);
    CHECK(!sc.bitlocker);
    if (sector == 512) {
      CHECK_EQ(sc.partitions.size(), (size_t)4);
      CHECK_EQ(sc.partitions[0].type, std::string("efi"));
      CHECK_EQ(sc.partitions[0].fs, std::string("fat32"));
      CHECK(sc.partitions[0].boot_dirs == (std::vector<std::string>{"Microsoft", "BOOT", "HP"}));
      CHECK_EQ(sc.partitions[2].fs, std::string("ntfs"));
      CHECK_EQ(sc.partitions[2].label, std::string("Basic data partition"));
      CHECK_EQ(sc.partitions[3].type, std::string("ms-recovery"));
      CHECK(sc.systems == std::vector<std::string>{"Windows"});
      std::string n = describe_windows("nda0", "KIOXIA KBG40ZNS512G NVMe 512GB", 512110190592ULL, sc);
      CHECK(has(n, "nda0 (KIOXIA KBG40ZNS512G NVMe 512GB, 476.9 GiB) has Windows on it"));
      CHECK(has(n, "nda0p1 EFI system partition with the Windows boot manager"));
      CHECK(has(n, "nda0p3 NTFS volume"));
      CHECK(has(n, "nda0p4 Windows recovery partition"));
      CHECK(!has(n, "nda0p4 NTFS"));
      CHECK(has(n, "erases Windows"));
    } else {
      CHECK_EQ(sc.partitions.size(), (size_t)3);
      CHECK_EQ(sc.partitions[2].fs, std::string("ntfs"));
    }
  }
}

static void test_bitlocker_and_backup() {
  Image im(48ULL << 20);
  windows_disk(im, "-FVE-FS-");
  DiskScan sc = scan_disk(im.path);
  CHECK(sc.windows && sc.bitlocker);
  CHECK_EQ(sc.partitions[2].fs, std::string("bitlocker"));
  CHECK(has(describe_windows("nda0", "", 1ULL << 30, sc), "BitLocker"));
  // a grown disk whose backup table is not at the end any more still reads
  Image grown(48ULL << 20);
  write_gpt(grown, {{ESP, 2048, 8192, "EFI"}, {BASIC, 16384, 40000, "x"}}, false);
  grown.put(16384ULL * 512 + 3, "NTFS    ", 8);
  DiskScan g = scan_disk(grown.path);
  CHECK(g.scheme == "gpt" && g.corrupt_backup && g.partitions.size() == 2);
}

static void test_not_windows() {
  // an external NTFS data disk is not "has Windows"
  Image data(48ULL << 20);
  write_gpt(data, {{BASIC, 2048, 40000, "Backup"}});
  data.put(2048ULL * 512 + 3, "NTFS    ", 8);
  DiskScan d = scan_disk(data.path);
  CHECK(!d.windows && d.partitions.size() == 1 && d.partitions[0].fs == "ntfs");
  CHECK_EQ(describe_windows("da0", "x", 1, d), std::string(""));
  // a Linux disk: ESP with ubuntu, ext4 root
  Image lin(48ULL << 20);
  write_gpt(lin, {{ESP, 2048, 8192, "EFI"}, {LINUX, 16384, 30000, "root"}});
  write_esp(lin, 2048ULL * 512, {"ubuntu", "BOOT"});
  lin.put(16384ULL * 512 + 1080, "\x53\xef", 2);
  DiskScan l = scan_disk(lin.path);
  CHECK(!l.windows);
  CHECK(l.systems.size() == 2);   // Linux, and the ubuntu boot entry
  CHECK(l.partitions[1].fs == "ext");
  // a blank disk
  Image blank(8ULL << 20);
  DiskScan b = scan_disk(blank.path);
  CHECK(b.scheme == "none" && b.partitions.empty() && !b.windows && b.raid.empty());
  DiskScan missing = scan_disk("/nonexistent/disk");
  CHECK_EQ(missing.scheme, std::string("unreadable"));
}

static void test_mbr() {
  Image im(48ULL << 20);
  unsigned char mbr[512] = {0};
  unsigned char *e = mbr + 446;
  e[0] = 0x80; e[4] = 0x07; e[8] = 0x00; e[9] = 0x08; e[12] = 0x00; e[13] = 0x40;   // active NTFS at LBA 2048, 16384 sectors
  e = mbr + 462;
  e[4] = 0x83; e[8] = 0x00; e[9] = 0x80; e[12] = 0x00; e[13] = 0x40;               // Linux at 32768
  mbr[510] = 0x55; mbr[511] = 0xaa;
  im.put(0, mbr, 512);
  im.put(2048ULL * 512 + 3, "NTFS    ", 8);
  DiskScan sc = scan_disk(im.path);
  CHECK_EQ(sc.scheme, std::string("mbr"));
  CHECK_EQ(sc.partitions.size(), (size_t)2);
  CHECK_EQ(sc.partitions[0].type, std::string("ntfs"));
  CHECK(sc.windows);   // the active NTFS partition of a BIOS-booted Windows
  CHECK_EQ(sc.partitions[1].type, std::string("linux-data"));
  CHECK(has(describe_windows("ada0", "", 1ULL << 30, sc), "ada0s1 NTFS volume"));
  // a bare NTFS volume (a boot sector also ends in 55 AA) is not an MBR
  Image vol(8ULL << 20);
  vol.put(3, "NTFS    ", 8);
  unsigned char sig[2] = {0x55, 0xaa};
  vol.put(510, sig, 2);
  DiskScan v = scan_disk(vol.path);
  CHECK(v.scheme == "none" && v.whole_fs == "ntfs");
}

static void test_raid() {
  Image md(8ULL << 20);
  unsigned char magic[4] = {0xfc, 0x4e, 0x2b, 0xa9};
  md.put(4096, magic, 4);
  CHECK(scan_disk(md.path).raid == std::vector<std::string>{"mdraid"});
  Image im(8ULL << 20);
  im.put(im.size - 1024, "Intel Raid ISM Cfg Sig. ", 24);
  CHECK(scan_disk(im.path).raid == std::vector<std::string>{"imsm"});
  Image dd(8ULL << 20);
  unsigned char ddf[4] = {0xde, 0x11, 0xde, 0x11};
  dd.put(dd.size - 512, ddf, 4);
  CHECK(scan_disk(dd.path).raid == std::vector<std::string>{"ddf"});
  Image gm(8ULL << 20);
  gm.put(gm.size - 512, "GEOM::MIRROR", 12);
  CHECK(scan_disk(gm.path).raid == std::vector<std::string>{"gmirror"});
}

static void test_inventory() {
  Image win(48ULL << 20);
  windows_disk(win, "NTFS    ");
  Inputs in;
  in.arch = "amd64";
  in.cpu_model = "AMD Ryzen 3 5425U with Radeon Graphics";
  in.ncpu = 8;
  in.ram = 8ULL << 30;
  in.bootmethod = "UEFI";
  in.secureboot_var = std::string(1, '\0');
  in.secureboot_var_present = true;
  in.smbios["system.maker"] = "HP";
  in.smbios["system.product"] = "HP All-in-One Desktop 24-cb1xxx";
  in.pciconf = fixture("pciconf-hp-aio.txt");
  in.geom_disks = fixture("geom-disk-hp-aio.txt");
  in.camcontrol = fixture("camcontrol-devlist.txt");
  in.nvmecontrol = fixture("nvmecontrol-devlist.txt");
  in.gpu_ids = gpu_ids();
  // the Windows layout lives in an image that stands in for /dev/nda0
  char dtmpl[] = "/tmp/hwprobe-dev-XXXXXX";
  std::string devdir = mkdtemp(dtmpl);
  CHECK(symlink(win.path.c_str(), (devdir + "/nda0").c_str()) == 0);
  in.dev_dir = devdir;
  in.disk_names = {"nda0"};
  std::string j = build_inventory(in).dump();
  CHECK(has(j, "\"schema\":\"daemonarchy/hwprobe@1\""));
  CHECK(has(j, "\"model\":\"AMD Ryzen 3 5425U with Radeon Graphics\""));
  CHECK(has(j, "\"secure_boot\":\"no\""));
  CHECK(has(j, "\"modules\":[\"amdgpu\"]"));
  CHECK(has(j, "\"ethernet\":[{"));
  CHECK(has(j, "RTL8821CE"));
  CHECK(has(j, "\"transport\":\"nvme\""));
  CHECK(has(j, "\"controller\":\"nvme0\",\"namespace\":\"nvme0ns1\""));
  CHECK(has(j, "\"windows\":true"));
  CHECK(has(j, "has Windows on it"));
  CHECK(has(j, "\"kind\":\"generic\""));
  CHECK(has(j, "\"table_loaded\":true"));
  std::string p = build_inventory(in).dump(true);
  CHECK(has(p, "\n  \"schema\": "));
  // Apple T2 MacBook and a Raspberry Pi
  Inputs mac;
  mac.arch = "amd64";
  mac.smbios["system.maker"] = "Apple Inc.";
  mac.smbios["system.product"] = "MacBookPro16,1";
  mac.pciconf = "none0@pci0:1:0:0:\tclass=0x028000 rev=0x07 hdr=0x00 vendor=0x14e4 device=0x4464 subvendor=0x106b subdevice=0x07bf\n"
                "none1@pci0:2:0:0:\tclass=0x108000 rev=0x00 hdr=0x00 vendor=0x106b device=0x1801 subvendor=0x106b subdevice=0x1801\n";
  std::string m = build_inventory(mac).dump();
  CHECK(has(m, "\"t2\":true") && has(m, "\"needs_wifi_firmware\":true") && has(m, "\"kind\":\"apple\""));
  Inputs pi;
  pi.arch = "aarch64";
  pi.smbios["system.product"] = "Raspberry Pi 5 Model B";
  std::string r = build_inventory(pi).dump();
  CHECK(has(r, "\"kind\":\"raspberry-pi\"") && has(r, "efifb_drm"));
  // strings from firmware are escaped
  Inputs odd;
  odd.cpu_model = "a\"b\\c\n\xff";
  CHECK(has(build_inventory(odd).dump(), "\"model\":\"a\\\"b\\\\c\\n?\""));
}

int main() {
  test_parsers();
  test_firmware();
  test_gpu();
  test_windows_gpt();
  test_bitlocker_and_backup();
  test_not_windows();
  test_mbr();
  test_raid();
  test_inventory();
  if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
  printf("hwprobe_test: all checks passed\n");
  return 0;
}
