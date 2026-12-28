// daemonarchy-hwprobe: what hardware this machine has and what is on its disks, as one JSON document (schema daemonarchy/hwprobe@1).
// The installer, the live session and daemonarchy-debug consume it. Everything that reads text (pciconf, kenv, nvmecontrol, camcontrol, geom,
// efivar) is a pure parser so that it is tested on fixtures; the disk scan reads the device (or an image file) itself, read-only.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace hwprobe {

// ------------------------------------------------------------------ JSON output (a writer only; the consumers have their own parsers)
struct Json {
  enum Type { Null, Bool, Int, Str, Arr, Obj } type = Null;
  bool b = false;
  int64_t i = 0;
  std::string s;
  std::vector<Json> a;
  std::vector<std::pair<std::string, Json>> o;
  static Json object() { Json j; j.type = Obj; return j; }
  static Json array() { Json j; j.type = Arr; return j; }
  static Json str(const std::string &v) { Json j; j.type = Str; j.s = v; return j; }
  static Json num(int64_t v) { Json j; j.type = Int; j.i = v; return j; }
  static Json boolean(bool v) { Json j; j.type = Bool; j.b = v; return j; }
  Json &set(const std::string &k, Json v) { o.emplace_back(k, std::move(v)); return *this; }
  Json &push(Json v) { a.push_back(std::move(v)); return *this; }
  std::string dump(bool pretty = false) const;
};

// ------------------------------------------------------------------ PCI
struct PciDevice {
  std::string name;          // vgapci0
  std::string location;      // pci0:0:2:0
  uint32_t cls = 0;          // 0x030000
  uint16_t vendor = 0, device = 0, subvendor = 0, subdevice = 0;
  bool has_subsystem = false;
  std::string vendor_name, device_name, class_name, subclass_name;
  std::string role;          // gpu, ethernet, wifi, nvme, sata, usb, audio, apple-t2, bridge, other
};
std::vector<PciDevice> parse_pciconf(const std::string &text);     // pciconf -lv (also tolerates -l without names)
std::string pci_role(const PciDevice &d);
std::string hex4(unsigned v);

// ------------------------------------------------------------------ storage text sources
struct GeomDisk { std::string name; uint64_t size = 0; uint32_t sector = 512; std::string descr, ident, rotation; };
std::vector<GeomDisk> parse_geom_disks(const std::string &text);   // geom disk list
struct CamDevice { std::string name, model, bus; bool usb = false; };
std::vector<CamDevice> parse_camcontrol_devlist(const std::string &text);   // camcontrol devlist -v: da0 / ada0 with the bus (umass-sim = USB)
struct NvmeController { std::string name, model; std::vector<std::pair<std::string, uint64_t>> namespaces; };   // namespaces: (nvme0ns1, bytes)
std::vector<NvmeController> parse_nvmecontrol_devlist(const std::string &text);

// ------------------------------------------------------------------ disk contents
struct Partition {
  int index = 0;
  uint64_t offset = 0, size = 0;     // bytes
  std::string type;                  // efi, ms-basic-data, ms-reserved, ms-recovery, freebsd-zfs, linux-data, apple-apfs, ... or the GUID / MBR type byte
  std::string label;                 // GPT name
  bool boot_flag = false;            // MBR active flag
  std::string fs;                    // ntfs, bitlocker, fat32, exfat, ext, ufs2, apfs, hfs+, luks, swap, linux-raid, zfs, unknown, ""
  std::vector<std::string> boot_dirs;   // vendor directories of an EFI system partition (Microsoft, ubuntu, ...)
};
struct DiskScan {
  std::string scheme;                // gpt, mbr, none
  bool corrupt_backup = false;
  std::vector<Partition> partitions;
  std::string whole_fs;              // a filesystem or volume with no partition table
  std::vector<std::string> raid;     // mdraid, imsm, ddf, gmirror metadata found on the disk
  std::vector<std::string> systems;  // Windows, Linux, macOS, FreeBSD, ... what the partitions say is installed
  bool windows = false, bitlocker = false;
  std::string windows_note;
};
// Reads the table and the first sectors of each partition from `path` (a device or an image file). Read-only. `sector` 0 = ask the device, else the given size.
DiskScan scan_disk(const std::string &path, uint32_t sector = 0);

// ------------------------------------------------------------------ GPU choice (the base-image half of gpu-config)
struct GpuChoice {
  std::vector<std::string> modules;  // kernel modules to load, in order (linux linux64 for NVIDIA first)
  bool nvidia = false, other = false, vulkan = false, virtio = false, intel_guc = false, navi14 = false, firmware_framebuffer = false;
  std::vector<std::string> notes;    // what to tell the user (no supported driver, legacy Radeon, ...)
};
struct GpuId { std::string vendor, device, subvendor, subdevice, module, family; };
std::vector<GpuId> parse_gpu_ids(const std::string &text);
// arch is amd64 or aarch64; product is smbios.system.product (the Raspberry Pi UEFI firmware has no PCI display)
GpuChoice gpu_select(const std::vector<PciDevice> &pci, const std::vector<GpuId> &ids, const std::string &arch, const std::string &product);

// ------------------------------------------------------------------ firmware
enum class Tri { No, Yes, Unknown };
struct Firmware {
  std::string method;                // UEFI, BIOS or "" when unknown
  Tri secure_boot = Tri::Unknown;    // enforcing
  bool secure_boot_variable = false; // the firmware exposes a SecureBoot variable at all
  Tri setup_mode = Tri::Unknown;
  std::string note;
};
// efivar -p -N -b output for the SecureBoot and SetupMode variables ("" when absent), the machdep.bootmethod value and the daemonarchy_secureboot loader tunable.
Firmware firmware_state(const std::string &bootmethod, const std::string &tunable, const std::string &secureboot_var, bool secureboot_var_present,
                        const std::string &setupmode_var, bool setupmode_var_present);
Tri parse_efivar_byte(const std::string &text);   // "1" -> Yes, "0" -> No, else Unknown; accepts od-style or plain numbers

// ------------------------------------------------------------------ the inventory
struct Inputs {
  std::string arch, cpu_model, bootmethod, secureboot_tunable;
  int ncpu = 0;
  uint64_t ram = 0;
  std::map<std::string, std::string> smbios;     // kenv smbios.* without the prefix: system.maker, system.product, ...
  std::string pciconf, geom_disks, camcontrol, nvmecontrol;
  std::string secureboot_var, setupmode_var;
  bool secureboot_var_present = false, setupmode_var_present = false;
  bool tpm_present = false;
  std::string tpm_desc;
  std::vector<std::string> disk_names;           // kern.disks
  std::string dev_dir = "/dev";
  std::string gpu_ids;                           // text of the gpu-ids table
  std::vector<std::string> image_files;          // extra disks given as image files
};
Inputs collect_live();
Json build_inventory(const Inputs &in);
std::string describe_windows(const std::string &disk, const std::string &model, uint64_t size, const DiskScan &scan);   // the notice shown before the user chooses a disk
std::string human_size(uint64_t bytes);

std::string run_capture(const std::vector<std::string> &argv, int *status = nullptr);   // stdout of a command; its failure is an empty answer (status: exit code, -1 when it did not run)
std::string read_file(const std::string &path);

}  // namespace hwprobe
