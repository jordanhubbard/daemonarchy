"""Disk layout for a whole-disk install: GPT with an ESP, optional swap and one ZFS partition; a pool with a boot
environment and the datasets outside it.

Partition numbers are stable (1 ESP, 2 swap, 3 ZFS) whether or not swap is present, as in the 1.6 installer. There
is no BIOS boot partition: 1.7 boots by UEFI only (BOOT-001). The ESP carries the loader, and one entry plus kernel
and modules per Nix generation, so it is larger than the 1.6 ESP.
"""
from dataclasses import dataclass, field
from .model import GIB, MIB

ZFS_FLOOR = 8 * GIB       # the pool needs at least this much after the ESP and swap
ESP_LABEL, SWAP_LABEL, ZFS_LABEL = "daemonarchy-efi", "daemonarchy-swap", "daemonarchy-zfs"
ALTROOT = "/mnt"
SOURCE_DATASET, SOURCE_MOUNT = "monorepo", "/usr/src"


class LayoutError(ValueError):
    """The disk or the choices cannot give a layout; the message says why, in words for the person installing."""


@dataclass(frozen=True)
class PartitionSpec:
    index: int
    type: str
    label: str
    size: int      # bytes; 0 means "the rest of the disk"


@dataclass(frozen=True)
class Dataset:
    name: str               # relative to the pool, for example "ROOT/default"
    mountpoint: str         # "none" for containers
    canmount: str = "on"    # "on", "off" or "noauto"
    options: tuple = ()     # extra "-o key=value" pairs, as ("key=value", ...)
    in_boot_environment: bool = True   # False: shared by every boot environment and kept across rollbacks


@dataclass
class Layout:
    disk: str
    partitions: list
    pool: str
    datasets: list
    warnings: list = field(default_factory=list)


def partitions(esp_mib, swap_mib):
    parts = [PartitionSpec(1, "efi", ESP_LABEL, esp_mib * MIB)]
    if swap_mib:
        parts.append(PartitionSpec(2, "freebsd-swap", SWAP_LABEL, swap_mib * MIB))
    parts.append(PartitionSpec(3, "freebsd-zfs", ZFS_LABEL, 0))
    return parts


def datasets(be, source=False):
    out = [
        Dataset("ROOT", "none", "off", in_boot_environment=False),
        Dataset("ROOT/%s" % be, "/", "noauto"),
        # The store only grows and every boot environment shares it, so it lives outside them.
        Dataset("nix", "/nix", in_boot_environment=False),
        Dataset("home", "/home", in_boot_environment=False),
        Dataset("tmp", "/tmp", options=("setuid=off",), in_boot_environment=False),
        Dataset("var", "/var", "off", in_boot_environment=False),
        Dataset("var/log", "/var/log", options=("exec=off", "setuid=off"), in_boot_environment=False),
        Dataset("var/tmp", "/var/tmp", options=("setuid=off",), in_boot_environment=False),
    ]
    if source:
        # The monorepo is the single source view (the old src and ports datasets are one tree now). Shared by every boot environment,
        # created with -u and mounted in order like the others. Builds never write here: outputs go to /usr/obj and the Bazel output root.
        out.append(Dataset(SOURCE_DATASET, SOURCE_MOUNT, options=("setuid=off",), in_boot_environment=False))
    return out


def plan_layout(config, disk, min_disk):
    """Check the disk against the configuration and return the Layout, or raise LayoutError.

    ``min_disk`` is the profile's minimum disk size in bytes."""
    if disk.name != config.disk:
        raise LayoutError("the configuration names %s but the disk given is %s" % (config.disk, disk.name))
    if disk.is_install_medium:
        raise LayoutError("%s is the medium the installer started from; choose another disk" % disk.name)
    if disk.in_use:
        raise LayoutError("%s has mounted partitions (%s); unmount them or choose another disk" % (
            disk.name, ", ".join(p.mountpoint for p in disk.partitions if p.mountpoint)))
    if config.confirm_erase != disk.name:
        raise LayoutError("a whole-disk install erases %s: set confirm_erase to \"%s\" to agree" % (disk.name, disk.name))
    esp, swap = config.esp_mib * MIB, config.swap_mib * MIB
    if disk.size < min_disk:
        raise LayoutError("%s is %.1f GiB; the profile needs at least %.0f GiB" % (disk.name, disk.size / GIB, min_disk / GIB))
    left = disk.size - esp - swap - 2 * MIB      # 1 MiB alignment at each end, GPT headers
    if left < ZFS_FLOOR:
        raise LayoutError("%s leaves %.1f GiB for the pool after a %d MiB ESP and %d MiB swap; at least %.0f GiB is needed"
                          % (disk.name, max(left, 0) / GIB, config.esp_mib, config.swap_mib, ZFS_FLOOR / GIB))
    warnings = []
    if swap > disk.size // 4:
        warnings.append("swap is more than a quarter of the disk")
    if disk.removable:
        warnings.append("%s is removable: the system will not boot if it is unplugged" % disk.name)
    return Layout(disk.name, partitions(config.esp_mib, config.swap_mib), config.pool, datasets(config.boot_environment, config.source != "none"), warnings)


def part_dev(disk, index):
    return "/dev/%sp%d" % (disk, index)
