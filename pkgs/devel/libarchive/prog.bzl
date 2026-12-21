"""The programs built on libarchive (bsdtar, bsdcpio, bsdcat): lib/libarchive/Makefile.inc is included by their Makefiles,
so they share its CFLAGS, and each defines <PROG>_VERSION_STRING from ARCHIVE_VERSION_ONLY_STRING in archive.h."""

load("@rules_cc//cc:defs.bzl", "cc_binary")
load("//build:lib.bzl", "shared_link")

def archive_prog(name, version_macro, srcs, extra_copts):
    # LIBARCHIVE_VERSION_ONLY_STRING: sed -n '/define.*ARCHIVE_VERSION_ONLY_STRING/{s,[^0-9.],,gp;q;}' archive.h
    native.genrule(
        name = name + "_version_h",
        srcs = ["//pkgs/archivers/libarchive:libarchive/archive.h"],
        outs = [name + "_version.h"],
        cmd = "v=$$(sed -n '/define.*ARCHIVE_VERSION_ONLY_STRING/{s,[^0-9.],,gp;q;}' $<); " +
              "printf '#define " + version_macro + " \"%s\"\\n' \"$$v\" > $@",
    )
    libs = ["//pkgs/devel/libarchive:libarchive.so.7"]
    pkg = native.package_name()
    cc_binary(
        name = name,
        srcs = srcs + [":" + name + "_version_h"],
        copts = [
            "-include",
            pkg + "/" + name + "_version.h",
            "-DPLATFORM_CONFIG_H=\\\"config_freebsd.h\\\"",
            "-Ipkgs/devel/libarchive",
            "-Ipkgs/archivers/libarchive/libarchive",
            "-Ipkgs/archivers/libarchive/libarchive_fe",
            "-Ipkgs/kernel/core/contrib/zstd/lib",
            "-DWITH_OPENSSL",
            "-DOPENSSL_API_COMPAT=0x10100000L",
            "-DHAVE_ICONV=1",
            "-DHAVE_ICONV_H=1",
            "-DICONV_CONST=",
        ] + extra_copts,
        deps = ["//pkgs/devel/libarchive:archive_headers"],
        linkopts = shared_link(libs)[0],
        additional_linker_inputs = shared_link(libs)[1],
        visibility = ["//visibility:public"],
    )
