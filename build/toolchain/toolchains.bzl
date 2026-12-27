"""The C toolchains of FreeBSD base-system programs (BAZEL-001), one per CPU, made in the package of the native driver repository.

One C toolchain per CPU. The flags follow bsd.prog.mk: -O2 -pipe, stack protector, PIE, relro and now, and no C++ runtime. Bazel
picks the one whose CPU matches the execution platform. Called from the BUILD file of @native_wrapper (wrapper.bzl), because a tool
path ("native_cc") must be inside the package of the cc_toolchain.
"""

load("@rules_cc//cc:defs.bzl", "cc_toolchain")
load(":cc_toolchain_config.bzl", "freebsd_cc_toolchain_config")

def _l(s):
    return str(Label(s))

def freebsd_c_toolchains():
    for cpu in ["x86_64", "aarch64"]:
        arch = "amd64" if cpu == "x86_64" else "arm64"
        freebsd_cc_toolchain_config(
            name = "freebsd_c_config_" + cpu,
            cpu = cpu,
            copts = [
                "-O2", "-pipe", "-fno-strict-aliasing", "-fstack-protector-strong", "-fPIE",
                "-Wall", "-Wno-format-zero-length", "-Wsystem-headers",
            ],
            exe_linkopts = ["-pie"],
            linkopts = ["-Wl,-z,relro", "-Wl,-z,now"],
            include_dirs = ["/usr/include", "/usr/lib/clang"],
            native_cc = select({
                _l("//build/sysroot:native_on"): True,
                "//conditions:default": False,
            }),
            hermetic = select({
                _l("//build/sysroot:hermetic_on"): True,
                "//conditions:default": False,
            }),
            sysroot_root = _l("@freebsd_sysroot//:%s/ROOT" % arch),
            compiler_root = _l("//build/sysroot:compiler_root_" + arch),
            lib_sysroot = select({
                _l("//build/sysroot:libs_on"): _l("//build/sysroot:libs"),
                "//conditions:default": None,
            }),
            gen_include = select({
                _l("//build/sysroot:overlay_on"): _l("//build/sysroot:overlay"),
                "//conditions:default": None,
            }),
        )
        cc_toolchain(
            name = "freebsd_c_cc_toolchain_" + cpu,
            all_files = _l("//build/toolchain:all_files_" + cpu),
            ar_files = _l("//build/toolchain:all_files_" + cpu),
            as_files = _l("//build/toolchain:all_files_" + cpu),
            compiler_files = _l("//build/toolchain:compile_files_" + cpu),
            dwp_files = _l("//build/toolchain:empty"),
            linker_files = _l("//build/toolchain:link_files"),
            objcopy_files = _l("//build/toolchain:native_files"),
            strip_files = _l("//build/toolchain:native_files"),
            toolchain_config = ":freebsd_c_config_" + cpu,
            toolchain_identifier = "freebsd-c-" + cpu,
        )
        native.toolchain(
            name = "freebsd_c_toolchain_" + cpu,
            exec_compatible_with = ["@platforms//os:freebsd", "@platforms//cpu:" + cpu],
            target_compatible_with = ["@platforms//os:freebsd", "@platforms//cpu:" + cpu],
            toolchain = ":freebsd_c_cc_toolchain_" + cpu,
            toolchain_type = "@rules_cc//cc:toolchain_type",
        )
