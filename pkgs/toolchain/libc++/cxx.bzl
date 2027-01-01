"""How C++ programs and libraries of the tree link the C++ runtime (BAZEL-001).

The Makefiles link them with ${CXX}, which adds -lc++ (the libc++.so linker script: libc++.so.1 and libcxxrt.so.1), -lm and
the compiler runtime; installed programs show NEEDED libc++.so.1 libcxxrt.so.1 libm.so.5 libgcc_s.so.1 and libc.so.7.
Here those are linked by file path, so each is NEEDED under its soname and no RUNPATH is added:

    load("//pkgs/toolchain/libc++:cxx.bzl", "OPENSSL_SHARED", "cxx_link", "cxx_select_link")
    _LINKOPTS, _LINK_INPUTS = cxx_select_link(OPENSSL_SHARED, default_linkopts = ["-lpthread"])

cxx_link(extra, gcc_s) takes more shared libraries (their :lib*.so.N labels) the program links, as build/lib.bzl's shared_link does.
"""

load("//build:lib.bzl", "shared_link")

CXX_SHARED = [
    "//pkgs/toolchain/libc++:libc++.so.1",
    "//pkgs/toolchain/libcxxrt:libcxxrt.so.1",
    "//pkgs/libc/msun:libm.so.5",
]

GCC_S = "//pkgs/toolchain/libgcc_s:libgcc_s.so.1"

LIBTHR_SHARED = [
    "//pkgs/libc/libthr:libthr.so.3",
]

OPENSSL_SHARED = [
    "//pkgs/security/libssl:libssl.so.35",
    "//pkgs/security/libcrypto:libcrypto.so.35",
    "//pkgs/libc/libthr:libthr.so.3",
]

LIBARCHIVE_SHARED = [
    "//pkgs/devel/libarchive:libarchive.so.7",
]

def cxx_link(extra = [], gcc_s = True):
    """(linkopts, additional_linker_inputs) that link the given shared objects and the C++ runtime by path.

    gcc_s = False leaves libgcc_s.so.1 out, for programs the installed system has without it (the driver links
    it --as-needed, and pmccontrol and pmcstat use no unwinder symbol).
    """
    libs = extra + [l for l in CXX_SHARED + ([GCC_S] if gcc_s else []) if l not in extra]
    return shared_link(libs)

def cxx_select_link(extra = [], default_linkopts = [], gcc_s = True):
    """(linkopts, additional_linker_inputs) selects for FreeBSD (by path) vs non-FreeBSD host builds."""
    freebsd_opts, freebsd_inputs = cxx_link(extra, gcc_s = gcc_s)
    return (
        select({
            "@platforms//os:freebsd": freebsd_opts,
            "//conditions:default": list(default_linkopts),
        }),
        select({
            "@platforms//os:freebsd": freebsd_inputs,
            "//conditions:default": [],
        }),
    )
