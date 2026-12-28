"""Local helpers for the native stand/ rules (Daemonarchy 1.7): the amd64 UEFI boot loader and the freestanding libraries it links.

stand/ is built with its own flags (-nostdinc, -ffreestanding, no SIMD, -Oz, no libc), a private include directory that
stand/libsa/Makefile and stand/defs.mk assemble out of symbolic links, and a final objcopy to PE for EFI. Nothing here
changes build/lib.bzl; these macros only exist for stand/.
"""

load("@rules_cc//cc:defs.bzl", "cc_library")

def _stage_impl(ctx):
    """Lay out the include directory stand/defs.mk and stand/libsa/Makefile build with ln -s, as symlinks."""
    placed = {}
    outs = []

    def put(dest, src):
        if dest in placed:
            return
        out = ctx.actions.declare_file(ctx.attr.root + "/" + dest)
        placed[dest] = out
        outs.append(out)
        if src == None:
            ctx.actions.write(out, "")
        else:
            ctx.actions.symlink(output = out, target_file = src)

    # dirs: every file under a package, placed below a prefix (include/machine -> sys/<arch>/include).
    for target, dest in ctx.attr.dirs.items():
        pkg = target.label.package
        for f in target.files.to_list():
            put(dest + "/" + f.short_path[len(pkg) + 1:], f)

    # files: one source under one or more names (stand.h is ctype.h, stdio.h ...).
    for target, names in ctx.attr.files.items():
        for f in target.files.to_list():
            for n in names.split(","):
                put(n, f)
    for dest in ctx.attr.empty:
        put(dest, None)
    return [DefaultInfo(files = depset(outs))]

stage_include = rule(
    implementation = _stage_impl,
    attrs = {
        "root": attr.string(default = "inc"),
        "dirs": attr.label_keyed_string_dict(allow_files = True),
        "files": attr.label_keyed_string_dict(allow_files = True),
        "empty": attr.string_list(),
    },
)

# What every stand/ object is compiled with, from stand/defs.mk and nothing else; the Makefiles add their own on top.
# Order follows make: -nostdinc, then CFLAGS_EARLY, then the include paths, then the CPU flags.
# The private include directory (stage_include in BUILD.bazel): machine is sys/<arch>/include.
INC_COPTS = select({
    "@platforms//cpu:aarch64": ["-I$(BINDIR)/pkgs/boot/stand/inc_aarch64"],
    "//conditions:default": ["-I$(BINDIR)/pkgs/boot/stand/inc"],
})

def common_copts(early = []):
    return [
        "-w",
        "-std=gnu17",
        "-nostdinc",
        "-nobuiltininc",
        "-idirafter",
        "/usr/lib/clang/21/include",
        # The toolchain puts -fno-strict-aliasing on every compile; make does not (sys.mk only with NO_STRICT_ALIASING).
        "-fstrict-aliasing",
    ] + early + [
        "-fno-stack-protector",
        "-fno-pie",
    ] + INC_COPTS + [
        "-Ipkgs/boot/stand/libsa",
        "-D_STANDALONE",
        "-Ipkgs/kernel/core",
        # the linuxkpi headers openzfs/include/os/freebsd/linux/compiler.h names (compat/linuxkpi is not imported as a tree; see compat/)
        "-Ipkgs/boot/stand",
        "-Ddouble=jagged-little-pill",
        "-Dfloat=floaty-mcfloatface",
        "-DLOADER_GELI_SUPPORT",
        "-Ipkgs/boot/stand/libsa/geli",
        "-DLOADER_DISK_SUPPORT",
        "-ffreestanding",
    ]

AMD64_COPTS = [
    "-Oz",
    "-ffunction-sections",
    "-fdata-sections",
    "-mno-mmx",
    "-mno-sse",
    "-mno-avx",
    "-mno-avx2",
    "-msoft-float",
    "-fPIC",
    "-mno-red-zone",
]

# aarch64 (stand/defs.mk): -mgeneral-regs-only -ffixed-x18 -fPIC; stand/efi/Makefile.inc adds -fshort-wchar and -fPIC.
AARCH64_COPTS = [
    "-Oz",
    "-ffunction-sections",
    "-fdata-sections",
    "-mgeneral-regs-only",
    "-ffixed-x18",
    "-fPIC",
]

# The loader is built for amd64 and aarch64 UEFI machines.
TARGET_CPUS = select({
    "@platforms//cpu:x86_64": [],
    "@platforms//cpu:aarch64": [],
    "//conditions:default": ["@platforms//:incompatible"],
})

# The flags of the architecture the target is built for.
CPU_COPTS = select({
    "@platforms//cpu:aarch64": AARCH64_COPTS,
    "//conditions:default": AMD64_COPTS,
})

# stand/efi/Makefile.inc (-fshort-wchar; -mno-red-zone and -fPIC are already in the CPU flags above).
EFI_COPTS = ["-fshort-wchar"]

def stand_grp(name, srcs, copts = [], early = [], hdrs = [], deps = [], alwayslink = False, target_compatible_with = TARGET_CPUS, **kwargs):
    """One group of objects compiled with the flags of stand/defs.mk plus copts (a Makefile's own, or CFLAGS.<file>)."""
    cc_library(
        name = name,
        srcs = srcs,
        textual_hdrs = ["//pkgs/boot/stand:hdrs"] + hdrs,
        copts = common_copts(early) + CPU_COPTS + copts,
        deps = ["//pkgs/boot/stand/efi/include:efi_include", "//pkgs/kernel/core/contrib/edk2/Include:edk2_include"] + deps,
        alwayslink = alwayslink,
        target_compatible_with = target_compatible_with,
        visibility = ["//visibility:public"],
        **kwargs
    )
