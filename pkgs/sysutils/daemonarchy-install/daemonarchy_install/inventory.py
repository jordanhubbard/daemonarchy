"""What disks the installer's environment has, and which of them are in use.

Parsers for FreeBSD's ``geom disk list``, ``geom label status``, ``mount`` and ``zpool status``, and ``from_system`` which runs
them. A disk is *in use* when a mounted file system or an imported pool lives on it; it is the *install medium* when the
running system's root does (``/`` or ``/cdrom``). Device names that are labels (``gptid/..``, ``gpt/..``, ``diskid/..``) are
mapped through ``geom label status``; a mounted device that cannot be mapped to a disk makes the answer unsafe, so the
caller is told (``unknown``) and the interactive flow refuses to offer every disk as free. ``removable`` is not known here.
"""
import re
import subprocess

from .model import Disk, Partition

PART = re.compile(r"^(?P<disk>[a-z]+[0-9]+)(?:(?:p|s)[0-9]+[a-z]?)?$")


def parse_geom_disks(text):
    """``[(name, size bytes, description)]`` from ``geom disk list``."""
    out, name, size, descr = [], None, 0, ""
    for line in text.splitlines():
        s = line.strip()
        if s.startswith("Geom name:"):
            if name:
                out.append((name, size, descr))
            name, size, descr = s.split(":", 1)[1].strip(), 0, ""
        elif s.startswith("Mediasize:"):
            m = re.match(r"Mediasize:\s*(\d+)", s)
            size = int(m.group(1)) if m else 0
        elif s.startswith("descr:"):
            descr = s.split(":", 1)[1].strip()
    if name:
        out.append((name, size, descr))
    return out


def parse_label_status(text):
    """``{label path: device}`` from ``geom label status``: ``gptid/x`` and ``gpt/y`` to ``nda0p1``."""
    out = {}
    for line in text.splitlines()[1:]:
        f = line.split()
        if len(f) >= 3:
            out[f[0]] = f[2]
    return out


def parse_mounts(text):
    """``[(device, mountpoint)]`` for devices under /dev from ``mount``, and ZFS datasets as ``("zfs:<dataset>", mp)``."""
    out = []
    for line in text.splitlines():
        m = re.match(r"^(\S+) on (\S+) \((\S+?)[,)]", line)
        if not m:
            continue
        dev, mp, fs = m.groups()
        if dev.startswith("/dev/") and not dev.startswith(("/dev/fd", "/dev/md")):
            out.append((dev[5:], mp))
        elif fs == "zfs":
            out.append(("zfs:" + dev, mp))
    return out


def parse_zpool_devices(text):
    """Device names in the ``config:`` section of ``zpool status`` (``nda0p3``, ``gpt/label``), pools excluded."""
    devs, inside = [], False
    for line in text.splitlines():
        if line.strip().startswith("config:"):
            inside = True
            continue
        if line.strip().startswith("errors:"):
            inside = False
        if inside and line.startswith(("\t ", "\t\t")):
            name = line.split()[0] if line.split() else ""
            if name and name not in ("NAME", "mirror", "raidz1", "raidz2", "raidz3", "spares", "logs", "cache") and not name.startswith(("mirror-", "raidz")):
                devs.append(name.replace("/dev/", ""))
    return devs


def disk_of(device, labels):
    device = labels.get(device, device)
    m = PART.match(device)
    return m.group("disk") if m else None


def build(geom_disks, labels, mounts, pool_devices):
    """``(disks, unknown)``: Disk models with mounted partitions marked, and the mounted devices that map to no disk."""
    mounted, root_disks, unknown = {}, set(), []
    for dev, mp in mounts:
        if dev.startswith("zfs:"):
            continue
        disk = disk_of(dev, labels)
        if disk is None:
            unknown.append(dev)
            continue
        mounted.setdefault(disk, []).append((labels.get(dev, dev), mp))
        if mp in ("/", "/cdrom"):
            root_disks.add(disk)
    pooled = {disk_of(d, labels) for d in pool_devices}
    disks = []
    for name, size, descr in geom_disks:
        parts = tuple(Partition(p, 0, "", mp) for p, mp in mounted.get(name, []))
        if name in pooled and not parts:
            parts = (Partition(name, 0, "freebsd-zfs", "(imported pool)"),)
        disks.append(Disk(name, size, descr, False, name in root_disks, parts))
    return disks, unknown


def from_system(run=None):
    """The disks of this machine. ``run(argv) -> str`` defaults to ``subprocess``; tests give a fake."""
    def default(argv):
        r = subprocess.run(argv, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        return r.stdout
    run = run or default
    return build(parse_geom_disks(run(["geom", "disk", "list"])), parse_label_status(run(["geom", "label", "status"])),
                 parse_mounts(run(["mount"])), parse_zpool_devices(run(["zpool", "status"])))
