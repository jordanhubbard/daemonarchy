"""lua_test: a Bazel test that runs a Lua 5.4 script (the tests of the Lua maintenance tools).

The script is run by lua_runner.cpp, which embeds the in-tree Lua 5.4, with the working directory at the runfiles root (the
repository), so `dofile("build/closure/check_labels.lua")` finds the tool. `data` lists what the test reads.
"""

load("@rules_cc//cc:defs.bzl", "cc_test")

def lua_test(name, script, data = [], args = []):
    cc_test(
        name = name,
        srcs = ["//build/closure:lua_runner.cpp"],
        copts = ["-std=c++17", "-Ipkgs/lang/lua/src", "-Ipkgs/lang/lua/lua54"],
        linkopts = select({
            "@platforms//os:freebsd": ["-lc++", "-lm"],
            "//conditions:default": ["-ldl", "-lm"],
        }),
        deps = [
            "//pkgs/lang/lua:lua54_a",
            "//pkgs/lang/lua:lua54_hdrs",
        ],
        args = ["$(location %s)" % script] + args,
        data = [script] + data,
    )
