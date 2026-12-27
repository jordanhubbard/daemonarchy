"""liblua (stand/liblua/Makefile, LIB=lua), by hand from the Makefile."""

load("@rules_cc//cc:defs.bzl", "cc_library")
load("//pkgs/boot/stand:stand.bzl", "stand_grp")

# The Lua interpreter of the loader: contrib/lua/src, stand/liblua's own glue, and flua's lfs and libhash.
_LUA_F = [
    "-Ipkgs/lang/lua/src",
    "-Ipkgs/boot/stand/common",
    "-Ipkgs/boot/stand/liblua",
    "-DLUA_PATH=\\\"/boot/lua\\\"",
    "-DLUA_PATH_DEFAULT=\\\"/boot/lua/?.lua\\\"",
    "-nostdlib",
    "-DLUA_USE_POSIX",
    "-D__BSD_VISIBLE",
    "-Ipkgs/boot/stand/include",
]

_LUA_HDRS = ["//pkgs/lang/lua:headers", "//pkgs/devel/flua:lfs/lfs.h", "//pkgs/devel/flua:libhash/lhash.h"]


def liblua():
    """liblua (stand/liblua/Makefile)."""
    stand_grp(
        name = "lua_core",
        srcs = ["//pkgs/lang/lua:src/" + f + ".c" for f in [
            "lapi", "lcode", "lctype", "ldebug", "ldo", "ldump", "lfunc", "lgc", "llex", "lmem", "lobject", "lopcodes",
            "lparser", "lstate", "lstring", "ltable", "ltm", "lundump", "lvm", "lzio",
            "lauxlib", "lbaselib", "lstrlib", "loadlib",
        ]] + [":liblua/" + f for f in ["lerrno.c", "lpager.c", "lstd.c", "lutils.c"]] + ["//pkgs/devel/flua:lfs/lfs.c"],
        hdrs = _LUA_HDRS,
        copts = _LUA_F,
    )

    stand_grp(
        name = "lua_gfx",
        srcs = [":liblua/gfx_utils.c"],
        hdrs = _LUA_HDRS,
        copts = _LUA_F + ["-Ipkgs/kernel/core/teken", "-Ipkgs/boot/pnglite"],
    )

    stand_grp(
        name = "lua_hash",
        srcs = ["//pkgs/devel/flua:libhash/lhash.c"],
        hdrs = _LUA_HDRS,
        copts = _LUA_F + ["-Ipkgs/devel/flua/libhash", "-Ipkgs/kernel/core/crypto/sha2"],
    )

    cc_library(name = "liblua", deps = [":lua_core", ":lua_gfx", ":lua_hash"])
