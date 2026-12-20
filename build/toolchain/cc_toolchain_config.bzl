"""FreeBSD-derived C toolchain configuration for Daemonarchy 1.7 (BAZEL-001, MONO-001).

Ported from daemonarchy-src/toolchain/cc_toolchain_config.bzl. Drives clang as C compiler and linker,
links only libc by default (no libc++, no libcxxrt), enables PIE/relro/now hardening, and supports
switching seamlessly to hermetic sysroot headers, hermetic linking and stage-1 native clang as Phases
2 and 3 populate //kernel and //pkgs/core.
"""

load("@rules_cc//cc:cc_toolchain_config_lib.bzl", "feature", "flag_group", "flag_set", "tool_path")
load("@rules_cc//cc/common:cc_common.bzl", "cc_common")
load("@rules_cc//cc/toolchains:cc_toolchain_config_info.bzl", "CcToolchainConfigInfo")

_ALL_COMPILE = [
    "assemble",
    "preprocess-assemble",
    "c-compile",
    "c++-compile",
    "c++-header-parsing",
    "c++-module-compile",
    "c++-module-codegen",
]
_CXX_COMPILE = ["c++-compile", "c++-header-parsing", "c++-module-compile", "c++-module-codegen"]
_ALL_LINK = ["c++-link-executable", "c++-link-dynamic-library", "c++-link-nodeps-dynamic-library"]

def _impl(ctx):
    cc = ctx.attr.cc
    tool_paths = [
        tool_path(name = "gcc", path = cc),
        tool_path(name = "ld", path = cc),
        tool_path(name = "ar", path = ctx.attr.ar),
        tool_path(name = "cpp", path = cc),
        tool_path(name = "gcov", path = "/bin/false"),
        tool_path(name = "nm", path = ctx.attr.nm),
        tool_path(name = "objdump", path = ctx.attr.objdump),
        tool_path(name = "strip", path = ctx.attr.strip),
    ]
    hermetic_flags = []
    hermetic_cxx_flags = []
    if ctx.attr.hermetic and ctx.file.sysroot_root and ctx.file.compiler_root:
        hermetic_cxx_flags = ["-isystem", ctx.file.sysroot_root.dirname + "/include/c++/v1"]
        hermetic_flags = [
            "-nostdinc",
            "-isystem",
            ctx.file.compiler_root.dirname + "/include",
            "-isystem",
            ctx.file.sysroot_root.dirname + "/include",
        ]
    link_sysroot_flags = []
    if ctx.file.lib_sysroot:
        link_sysroot_flags = ["--sysroot=" + ctx.file.lib_sysroot.path]

    features = [
        feature(
            name = "freebsd_hermetic_link",
            enabled = bool(link_sysroot_flags),
            flag_sets = [flag_set(
                actions = _ALL_LINK,
                flag_groups = [flag_group(flags = link_sysroot_flags)] if link_sysroot_flags else [],
            )],
        ),
        feature(
            name = "freebsd_hermetic_sysroot_cxx",
            enabled = bool(hermetic_cxx_flags),
            flag_sets = [flag_set(
                actions = _CXX_COMPILE,
                flag_groups = [flag_group(flags = hermetic_cxx_flags)] if hermetic_cxx_flags else [],
            )],
        ),
        feature(
            name = "freebsd_hermetic_sysroot",
            enabled = bool(hermetic_flags),
            flag_sets = [flag_set(
                actions = _ALL_COMPILE,
                flag_groups = [flag_group(flags = hermetic_flags)] if hermetic_flags else [],
            )],
        ),
        feature(
            name = "freebsd_compile_flags",
            enabled = True,
            flag_sets = [flag_set(
                actions = _ALL_COMPILE,
                flag_groups = [flag_group(flags = ctx.attr.copts)],
            )],
        ),
        feature(name = "supports_pic", enabled = True),
        feature(
            name = "pic",
            enabled = True,
            flag_sets = [flag_set(
                actions = _ALL_COMPILE,
                flag_groups = [flag_group(flags = ["-fPIC"], expand_if_available = "pic")],
            )],
        ),
        feature(
            name = "freebsd_exe_link_flags",
            enabled = True,
            flag_sets = [flag_set(
                actions = ["c++-link-executable"],
                flag_groups = [flag_group(flags = ctx.attr.exe_linkopts)],
            )],
        ),
        feature(
            name = "freebsd_link_flags",
            enabled = True,
            flag_sets = [flag_set(
                actions = _ALL_LINK,
                flag_groups = [flag_group(flags = ctx.attr.linkopts)],
            )],
        ),
    ]
    return cc_common.create_cc_toolchain_config_info(
        ctx = ctx,
        features = features,
        toolchain_identifier = "daemonarchy-freebsd-c-" + ctx.attr.cpu,
        host_system_name = "freebsd",
        target_system_name = "freebsd",
        target_cpu = ctx.attr.cpu,
        target_libc = "freebsd",
        compiler = "clang",
        abi_version = "1.7",
        abi_libc_version = "1.7",
        tool_paths = tool_paths,
        cxx_builtin_include_directories = [] if ctx.attr.hermetic else ctx.attr.include_dirs,
    )

freebsd_cc_toolchain_config = rule(
    implementation = _impl,
    attrs = {
        "cc": attr.string(default = "/usr/bin/cc"),
        "ar": attr.string(default = "/usr/bin/ar"),
        "nm": attr.string(default = "/usr/bin/nm"),
        "objdump": attr.string(default = "/usr/bin/objdump"),
        "strip": attr.string(default = "/usr/bin/strip"),
        "cpu": attr.string(default = "x86_64"),
        "copts": attr.string_list(),
        "linkopts": attr.string_list(),
        "exe_linkopts": attr.string_list(),
        "include_dirs": attr.string_list(),
        "hermetic": attr.bool(default = False),
        "sysroot_root": attr.label(allow_single_file = True),
        "compiler_root": attr.label(allow_single_file = True),
        "lib_sysroot": attr.label(allow_single_file = True),
    },
    provides = [CcToolchainConfigInfo],
)
