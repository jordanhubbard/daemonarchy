"""stand/efi/libefi/Makefile (LIB=efi), by hand from the Makefile."""

load("//pkgs/boot/stand:stand.bzl", "EFI_COPTS", "stand_grp")
load("@rules_cc//cc:defs.bzl", "cc_library")

_COMMON = [
    "delay.c", "devicename.c", "devpath.c", "efi_console.c", "efi_driver_utils.c", "efichar.c", "eficom.c", "efienv.c",
    "efihttp.c", "efinet.c", "efipart.c", "efizfs.c", "env.c", "errno.c", "handles.c", "libefi.c", "tpm.c", "wchar.c",
]

def libefi():
    """libefi (stand/efi/libefi/Makefile, LIB=efi)."""

    # Flags of Makefile + efi/Makefile.inc + defs.mk for LOADER_NET_SUPPORT/LOADER_MD_SUPPORT yes (set before bsd.init.mk).
    # libefi/Makefile adds -fPIC and -mno-red-zone on amd64 whether or not DO32 is set.
    flags = EFI_COPTS + [
        "-I$(BINDIR)/pkgs/boot/stand/efi/libefi",
        "-Ipkgs/boot/stand/efi/include",
        "-Ipkgs/kernel/core/contrib/edk2/Include",
        "-Ipkgs/boot/stand/libsa/zfs",
        "-Ipkgs/kernel/core/cddl/boot/zfs",
        "-Ipkgs/kernel/core/cddl/contrib/opensolaris/uts/common",
        "-DEFI_ZFS_BOOT",
        "-Ipkgs/boot/stand/common",
        "-D__printf__=__freebsd_kprintf__",
        "-DTERM_EMU",
        "-DLOADER_NET_SUPPORT",
        "-DLOADER_MD_SUPPORT",
    ]
    flags = flags + select({
        "@platforms//cpu:aarch64": ["-mgeneral-regs-only"],
        "//conditions:default": ["-Ipkgs/boot/stand/efi/include/amd64"],
    })
    time = select({
        "@platforms//cpu:aarch64": ["time_arm64.c"],
        "//conditions:default": ["time.c"],
    })

    stand_grp(
        name = "efi_main",
        srcs = [f for f in _COMMON if f not in ["efi_console.c", "tpm.c"]] + time,
        copts = flags,
    )

    stand_grp(
        name = "efi_console",
        srcs = ["efi_console.c"],
        hdrs = [":teken_state.h"],
        copts = flags + ["-Ipkgs/kernel/core/teken", "-Ipkgs/boot/pnglite", "-Ipkgs/boot/stand/efi/loader"],
    )

    stand_grp(name = "efi_tpm", srcs = ["tpm.c"], copts = flags + ["-Ipkgs/boot/stand/efi/loader"])

    stand_grp(
        name = "efi_teken",
        srcs = ["//pkgs/kernel/core:teken/teken.c"],
        hdrs = [":teken_state.h"],
        copts = flags + ["-Ipkgs/kernel/core/teken"],
    )

    cc_library(
        name = "libefi",
        deps = [":efi_main", ":efi_console", ":efi_tpm", ":efi_teken"],
    )
