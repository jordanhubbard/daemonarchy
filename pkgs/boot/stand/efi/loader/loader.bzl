"""Flags of the EFI loader (stand/efi/loader/Makefile, stand/loader.mk, stand/lua.mk, stand/defs.mk)."""

load("//pkgs/boot/stand:stand.bzl", "EFI_COPTS", "stand_grp")

ZLIB = ["-DHAVE_MEMCPY", "-Ipkgs/kernel/core/contrib/zlib"]
BZIP2 = ["-Ipkgs/archivers/bzip2-src", "-DBZ_NO_STDIO", "-DBZ_NO_COMPRESS"]
ZSTD = ["-Ipkgs/kernel/core/contrib/openzfs/module/zstd/lib"]
XZ = ["-DXZ_USE_CRC64", "-Ipkgs/kernel/core/contrib/xz-embedded/freebsd", "-Ipkgs/kernel/core/contrib/xz-embedded/linux/include/linux"]
TEKEN = ["-Ipkgs/kernel/core/teken", "-Ipkgs/boot/pnglite"]

# CFLAGS of this Makefile, loader.mk, lua.mk, ficl.mk and defs.mk that every object of the loader gets
# (EFI_COPTS is stand/efi/Makefile.inc).
FLAGS = EFI_COPTS + [
    "-DLOADER_NET_SUPPORT",
    "-DLOADER_MD_SUPPORT",
    "-Ipkgs/boot/stand/efi/acpica/include",
    "-Ipkgs/boot/stand/efi/loader",
    "-Ipkgs/boot/stand/libsa/zfs",
    "-Ipkgs/kernel/core/contrib/openzfs/include",
    "-Ipkgs/kernel/core/contrib/openzfs/include/os/freebsd/zfs",
    "-DEFI_ZFS_BOOT",
    "-Ipkgs/boot/stand/common",
    "-DHELP_FILENAME=\\\"loader.help.efi\\\"",
    "-DLOADER_MSDOS_SUPPORT",
    "-DLOADER_UFS_SUPPORT",
    "-DLOADERBZIP2_SUPPORT",
    "-DLOADERXZ_SUPPORT",
    "-DLOADER_GPT_SUPPORT",
    "-DLOADER_MBR_SUPPORT",
    "-DLOADER_ZFS_SUPPORT",
    "-Ipkgs/kernel/core/cddl/boot/zfs",
    "-Ipkgs/kernel/core/cddl/contrib/opensolaris/uts/common",
    "-Wall",
    "-Ipkgs/boot/stand/efi/loader",
    "-Ipkgs/boot/stand/efi/include",
    "-Ipkgs/kernel/core/contrib/edk2/Include",
    "-Ipkgs/kernel/core/contrib/dev/acpica/include",
    "-Ipkgs/boot/stand/i386/libi386",
    "-DEFI",
    "-Ipkgs/lang/lua/src",
    "-Ipkgs/boot/stand/liblua",
]

# Per architecture: the arch directory and, on aarch64, the flags fdt.mk and arch/arm64/Makefile.inc add (the device tree commands, libarm64, no FP or SIMD).
CPU = select({
    "@platforms//cpu:aarch64": [
        "-Ipkgs/boot/stand/efi/loader/arch/arm64",
        "-Ipkgs/boot/stand/arm64/libarm64",
        "-Ipkgs/boot/stand/fdt",
        "-Ipkgs/kernel/core/contrib/libfdt",
        "-DLOADER_FDT_SUPPORT",
        "-mgeneral-regs-only",
    ],
    "//conditions:default": [
        "-Ipkgs/boot/stand/efi/loader/arch/amd64",
        "-Ipkgs/boot/stand/efi/include/amd64",
    ],
})

def loader_objs(entries, _unused = "", hdrs = []):
    """One alwayslink library per (source, extra copts), named after the source path; returns the labels in order.

    The loader's own objects are linked as objects (make lists them in the link line), not as an archive: COMMAND_SET and
    other linker-set members are never referenced, and an archive would drop them. One library per source keeps the
    order of the objects in the image the order make links them in.
    """
    out = []
    for src, copts in entries:
        name = "ld_" + src.replace("//pkgs/boot/stand:", "").replace("//pkgs/boot/pnglite:", "contrib_pnglite_").replace("/", "_").replace(".", "_").replace(":", "_")
        if not native.existing_rule(name):
            stand_grp(
                name = name,
                srcs = [src],
                copts = FLAGS + CPU + copts,
                hdrs = hdrs,
                alwayslink = True,
            )
        out.append(":" + name)
    return out

def vers_cmd(machine):
    """The command that writes vers.c (stand/loader.mk newvers.sh -r, the string names the machine)."""
    return "/usr/bin/awk -F: '/^[0-9]\\.[0-9]+:/ { split($$1, v, \".\"); printf \"char bootprog_info[] = \\\"Daemonarchy/" + machine + " EFI loader, Revision %s\\\\n\\\";\\nunsigned bootprog_rev = %d * 1000 + %d;\\n\", $$1, v[1], v[2]; exit }' $< > $@"

