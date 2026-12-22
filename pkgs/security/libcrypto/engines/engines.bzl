"""An OpenSSL engine of secure/lib/libcrypto/engines (see BUILD.bazel for the Makefiles it follows)."""

load("@rules_cc//cc:defs.bzl", "cc_binary", "cc_library")

_HDRS = [
    "//pkgs/security/openssl-src:headers",
    "//pkgs/kernel/core/crypto/openssl:headers",
    "//pkgs/security/libcrypto:buildinf",
    "//pkgs/security/openssl-src:engines/e_loader_attic_err.c",  # included as text by e_loader_attic.c
    "//pkgs/security/openssl-src:crypto/aes/aes_core.c",  # included as text by e_padlock.c
]

_COPTS = [
    "-w",
    "-Ipkgs/security/openssl-src/engines",
    "-Ipkgs/security/openssl-src/include",
    "-I$(BINDIR)/pkgs/security/libcrypto",
    "-DL_ENDIAN",
    "-DNDEBUG",
    "-fPIC",
]

def engine(name, srcs, copts = [], linkopts = [], compatible = []):
    cc_library(
        name = name + "_objs",
        srcs = srcs,
        textual_hdrs = _HDRS,
        copts = _COPTS + copts,
        alwayslink = True,
        target_compatible_with = compatible,
    )
    cc_binary(
        name = name + ".so",
        linkshared = True,
        linkopts = [
            "-Wl,-soname," + name + ".so",
            "-Wl,--version-script=$(location //pkgs/security/libcrypto/engines:Version.map)",
            "-Wl,$(location //pkgs/security/libcrypto:libcrypto.so.35)",
        ] + linkopts,
        additional_linker_inputs = ["//pkgs/security/libcrypto/engines:Version.map", "//pkgs/security/libcrypto:libcrypto.so.35"],
        deps = [":" + name + "_objs"],
        target_compatible_with = compatible,
        visibility = ["//visibility:public"],
    )

