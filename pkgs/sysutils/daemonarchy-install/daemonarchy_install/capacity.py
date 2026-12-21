"""Counterfeit-capacity check (ported from the 1.6 installer's ``check_disk_capacity``).

A counterfeit card or stick reports more space than it has, and what is written past its real size is lost; the install
then fails hours later with ZFS checksum errors. Before the whole-disk layout, which erases the disk anyway, write a distinct
1 MiB marker at 16 points spread over the disk, the last whole MiB included, and read every one back. This catches media
that drop such writes; one that silently wraps them onto lower addresses passes unless two markers collide.

DESTRUCTIVE: it overwrites those 16 MiB of ``path``. ``path`` is a device node, or a plain file in tests."""
import os

POINTS = 16
MIB = 1 << 20


class CapacityError(Exception):
    pass


def offsets(size):
    mib = size // MIB
    if mib < 2:
        raise CapacityError("cannot use a disk of %d bytes" % size)
    return [(mib - 1) * i // (POINTS - 1) for i in range(POINTS)]


def marker(offset, index):
    head = ("daemonarchy capacity check %d %d\n" % (offset, index)).encode()
    return (head + os.urandom(MIB))[:MIB]


def check(path, size):
    """Raise CapacityError if the medium does not hold what was written; ``size`` is the size it reports, in bytes."""
    offs = offsets(size)
    marks = [marker(o, i) for i, o in enumerate(offs)]
    fd = os.open(path, os.O_RDWR)
    try:
        for o, m in zip(offs, marks):
            if os.pwrite(fd, m, o * MIB) != MIB:
                raise CapacityError("a write at %d GiB was short" % (o // 1024))
        os.fsync(fd)
        for o, m in zip(offs, marks):
            if os.pread(fd, MIB, o * MIB) != m:
                raise CapacityError("%s reports %d GB, but data written %d GiB into it did not read back; it is probably "
                                    "counterfeit or failing" % (os.path.basename(path), size // 10 ** 9, o // 1024))
    finally:
        os.close(fd)
