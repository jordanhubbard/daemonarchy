// What disks the installer's environment has, and which of them are in use (inventory.py): parsers for geom disk list, geom label status,
// mount and zpool status, and from_system which runs them.
#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "hwprobe.h"
#include "model.h"

namespace dinst {

struct GeomDisk { std::string name; int64_t size; std::string descr; };
std::vector<GeomDisk> parse_geom_disks(const std::string &text);
std::map<std::string, std::string> parse_label_status(const std::string &text);
std::vector<std::pair<std::string, std::string>> parse_mounts(const std::string &text);   // (device, mountpoint); ZFS datasets as "zfs:<dataset>"
std::vector<std::string> parse_zpool_devices(const std::string &text);
// disks, and the mounted devices that map to no disk
std::pair<std::vector<Disk>, std::vector<std::string>> build_inventory(const std::vector<GeomDisk> &disks, const std::map<std::string, std::string> &labels,
                                                                     const std::vector<std::pair<std::string, std::string>> &mounts,
                                                                     const std::vector<std::string> &pool_devices);
std::pair<std::vector<Disk>, std::vector<std::string>> inventory_from_system();
int64_t machine_ram();   // hw.physmem

// What daemonarchy-hwprobe reads from the disk itself (partition table, filesystems, RAID metadata, Windows): fills the partitions' size and kind and
// marks removable disks. A Windows disk gets "  [has Windows]" appended to its model so the chooser shows it, and its full notice is recorded in disk_notices().
void apply_scan(Disk &disk, const hwprobe::DiskScan &scan, bool removable);
void enrich_from_disks(std::vector<Disk> &disks, const std::string &dev_root = "/dev");
// disk name -> the notice to show before the user chooses it ("nda0 (KIOXIA ..., 476.9 GiB) has Windows on it: ..."); filled by enrich_from_disks
std::map<std::string, std::string> &disk_notices();

}  // namespace dinst
