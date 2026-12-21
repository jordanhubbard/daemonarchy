"""Install layouts of the cddl/ components, drafted by nix/gen-components.py from their Makefiles and settled by hand."""
COMPONENTS = [
    {
        "dir": "cddl/lib/libavl",
        "files": {
            "//pkgs/filesystems/libavl:libavl.so.2": "lib:444",
        },
        "symlinks": [
            "usr/lib/libavl.so:../../lib/libavl.so.2",
        ],
    },
    {
        "dir": "cddl/lib/libctf",
        "files": {
            "//pkgs/sysutils/libctf:libctf.so.2": "lib:444",
        },
        "man": [
            "//pkgs/misc/opensolaris/opensolaris:lib/libctf/common/ctf.5",
        ],
        "symlinks": [
            "usr/lib/libctf.so:../../lib/libctf.so.2",
        ],
    },
    # review: INCS libnvpair.h not found (generated?)
    {
        "dir": "cddl/lib/libnvpair",
        "files": {
            "//pkgs/filesystems/libnvpair:libnvpair.so.2": "lib:444",
        },
        "symlinks": [
            "usr/lib/libnvpair.so:../../lib/libnvpair.so.2",
        ],
    },
    {
        "dir": "cddl/lib/libspl",
        "files": {
            "//pkgs/filesystems/libspl:libspl.so.2": "lib:444",
        },
        "symlinks": [
            "usr/lib/libspl.so:../../lib/libspl.so.2",
        ],
    },
    {
        "dir": "cddl/lib/libumem",
        "files": {
            "//pkgs/filesystems/libumem:libumem.so.2": "lib:444",
        },
        "symlinks": [
            "usr/lib/libumem.so:../../lib/libumem.so.2",
        ],
    },
    # review: INCS libzfs.h not found (generated?)
    {
        "dir": "cddl/lib/libzfs",
        "files": {
            "//pkgs/filesystems/libzfs:libzfs.so.4": "lib:444",
        },
        "symlinks": [
            "usr/lib/libzfs.so:../../lib/libzfs.so.4",
        ],
    },
    # review: INCS libzfs_core.h not found (generated?)
    {
        "dir": "cddl/lib/libzfs_core",
        "files": {
            "//pkgs/filesystems/libzfs_core:libzfs_core.so.2": "lib:444",
        },
        "symlinks": [
            "usr/lib/libzfs_core.so:../../lib/libzfs_core.so.2",
        ],
    },
    # review: INCS libzfsbootenv.h not found (generated?)
    {
        "dir": "cddl/lib/libzfsbootenv",
        "files": {
            "//pkgs/filesystems/libzfsbootenv:libzfsbootenv.so.1": "lib:444",
        },
        "symlinks": [
            "usr/lib/libzfsbootenv.so:../../lib/libzfsbootenv.so.1",
        ],
    },
    # review: INCS zutil_import.h not found (generated?)
    {
        "dir": "cddl/lib/libzutil",
        "files": {
            "//pkgs/filesystems/libzutil:libzutil.so.2": "lib:444",
        },
        "symlinks": [
            "usr/lib/libzutil.so:../../lib/libzutil.so.2",
        ],
    },
    {
        "dir": "cddl/usr.bin/ctfconvert",
        "files": {
            "//pkgs/sysutils/ctfconvert:ctfconvert": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/ctfconvert:ctfconvert.1",
        ],
    },
    {
        "dir": "cddl/usr.bin/ctfdump",
        "files": {
            "//pkgs/sysutils/ctfdump:ctfdump": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/ctfdump:ctfdump.1",
        ],
    },
    {
        "dir": "cddl/usr.bin/ctfmerge",
        "files": {
            "//pkgs/sysutils/ctfmerge:ctfmerge": "usr/bin:555",
        },
        "man": [
            "//pkgs/sysutils/ctfmerge:ctfmerge.1",
        ],
    },
    {
        "dir": "cddl/share/zfs/compatibility.d",
        "files": {
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/compat-2018": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/compat-2019": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/compat-2020": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/compat-2021": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/freebsd-11.0": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/freebsd-11.2": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/freebsd-11.3": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/freenas-9.10.2": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/grub2-2.06": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/grub2-2.12": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/openzfsonosx-1.7.0": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/openzfsonosx-1.8.1": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/openzfsonosx-1.9.3": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/openzfs-2.0-freebsd": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/openzfs-2.0-linux": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/openzfs-2.1-freebsd": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/openzfs-2.1-linux": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/openzfs-2.2": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/openzfs-2.3": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/openzfs-2.4": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/zol-0.6.1": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/zol-0.6.4": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/zol-0.6.5": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/zol-0.7": "usr/share/zfs/compatibility.d:444",
            "//pkgs/kernel/core/contrib/openzfs:cmd/zpool/compatibility.d/zol-0.8": "usr/share/zfs/compatibility.d:444",
        },
        "links": [
            "usr/share/zfs/compatibility.d/2018:usr/share/zfs/compatibility.d/compat-2018",
            "usr/share/zfs/compatibility.d/2019:usr/share/zfs/compatibility.d/compat-2019",
            "usr/share/zfs/compatibility.d/2020:usr/share/zfs/compatibility.d/compat-2020",
            "usr/share/zfs/compatibility.d/2021:usr/share/zfs/compatibility.d/compat-2021",
            "usr/share/zfs/compatibility.d/freebsd-11.1:usr/share/zfs/compatibility.d/freebsd-11.0",
            "usr/share/zfs/compatibility.d/freenas-11.0:usr/share/zfs/compatibility.d/freebsd-11.0",
            "usr/share/zfs/compatibility.d/freenas-11.2:usr/share/zfs/compatibility.d/freebsd-11.2",
            "usr/share/zfs/compatibility.d/freebsd-11.4:usr/share/zfs/compatibility.d/freebsd-11.3",
            "usr/share/zfs/compatibility.d/freebsd-12.0:usr/share/zfs/compatibility.d/freebsd-11.3",
            "usr/share/zfs/compatibility.d/freebsd-12.1:usr/share/zfs/compatibility.d/freebsd-11.3",
            "usr/share/zfs/compatibility.d/freebsd-12.2:usr/share/zfs/compatibility.d/freebsd-11.3",
            "usr/share/zfs/compatibility.d/freebsd-12.3:usr/share/zfs/compatibility.d/freebsd-11.3",
            "usr/share/zfs/compatibility.d/freebsd-12.4:usr/share/zfs/compatibility.d/freebsd-11.3",
            "usr/share/zfs/compatibility.d/freenas-11.3:usr/share/zfs/compatibility.d/freebsd-11.3",
            "usr/share/zfs/compatibility.d/freenas-11.1:usr/share/zfs/compatibility.d/freenas-11.0",
            "usr/share/zfs/compatibility.d/grub2:usr/share/zfs/compatibility.d/grub2-2.12",
            "usr/share/zfs/compatibility.d/openzfsonosx-1.9.4:usr/share/zfs/compatibility.d/openzfsonosx-1.9.3",
            "usr/share/zfs/compatibility.d/truenas-12.0:usr/share/zfs/compatibility.d/openzfs-2.0-freebsd",
            "usr/share/zfs/compatibility.d/freebsd-13.0:usr/share/zfs/compatibility.d/openzfs-2.1-freebsd",
            "usr/share/zfs/compatibility.d/freebsd-13.1:usr/share/zfs/compatibility.d/openzfs-2.1-freebsd",
            "usr/share/zfs/compatibility.d/freebsd-13.2:usr/share/zfs/compatibility.d/openzfs-2.1-freebsd",
            "usr/share/zfs/compatibility.d/ubuntu-18.04:usr/share/zfs/compatibility.d/zol-0.7",
            "usr/share/zfs/compatibility.d/ubuntu-20.04:usr/share/zfs/compatibility.d/zol-0.8",
            "usr/share/zfs/compatibility.d/ubuntu-22.04:usr/share/zfs/compatibility.d/openzfs-2.1-linux",
            "usr/share/zfs/compatibility.d/openzfs-2.2-linux:usr/share/zfs/compatibility.d/openzfs-2.2",
            "usr/share/zfs/compatibility.d/openzfs-2.2-freebsd:usr/share/zfs/compatibility.d/openzfs-2.2",
            "usr/share/zfs/compatibility.d/openzfs-2.3-linux:usr/share/zfs/compatibility.d/openzfs-2.3",
            "usr/share/zfs/compatibility.d/openzfs-2.3-freebsd:usr/share/zfs/compatibility.d/openzfs-2.3",
            "usr/share/zfs/compatibility.d/openzfs-2.4-linux:usr/share/zfs/compatibility.d/openzfs-2.4",
            "usr/share/zfs/compatibility.d/openzfs-2.4-freebsd:usr/share/zfs/compatibility.d/openzfs-2.4",
        ],
    },
]
