"""The native toolchain driver (native_cc.c) as an external repository: one binary, built when the repository is fetched.

A tool_path of the C toolchain has to be a file at a fixed path, and the tools of this tree are outputs whose configuration
directory is not fixed, so the toolchain runs this driver, which finds them (native_cc.c). The driver is freestanding C, compiled by the worker's
cc once at fetch time with fixed flags, so that its bytes are the same on every worker (cache portability, see native_cc.c); it is part of the
stage-0 bootstrap, like the compiler that builds clang. The repository has one link per
name the driver is run under, and it holds the C toolchains (toolchains.bzl), whose tool paths have to be inside their package; the driver chooses the tool by that name.
"""

_NAMES = ["native_cc", "native_ar", "native_ranlib", "native_nm", "native_objdump", "native_strip", "native_ld", "native_objcopy", "native_size", "native_cpp"]

def _impl(rctx):
    src = rctx.path(Label("//build/toolchain:native_cc.c"))
    rctx.watch(src)
    # Fixed flags, freestanding: the bytes depend on the compiler version only (see native_cc.c, CACHE PORTABILITY).
    r = rctx.execute([rctx.attr.cc, "-O1", "-fno-ident", "-ffreestanding", "-fno-builtin", "-fno-stack-protector", "-fno-asynchronous-unwind-tables", "-nostdlib", "-static", "-Wl,--build-id=none", "-Wl,-z,norelro", "-Wl,-s", "-o", "native_cc", str(src)])
    if r.return_code != 0:
        if rctx.os.name == "freebsd":
            # On a build host an empty driver would only fail later, far from the reason.
            fail("native_wrapper: %s cannot compile native_cc.c:\n%s%s" % (rctx.attr.cc, r.stdout, r.stderr))
        # A controller without that compiler (the Linux CI run) never runs the driver: leave an empty file, not a failed fetch.
        rctx.file("native_cc", "")
    for n in _NAMES[1:]:
        rctx.symlink("native_cc", n)
    rctx.file("REPO.bazel", "")
    rctx.file("BUILD.bazel", 'load("@@//build/toolchain:toolchains.bzl", "freebsd_c_toolchains")\n\npackage(default_visibility = ["//visibility:public"])\n\nexports_files(%r)\n\nfreebsd_c_toolchains()\n' % _NAMES)

native_wrapper = repository_rule(
    implementation = _impl,
    attrs = {"cc": attr.string(default = "/usr/bin/cc")},
    local = True,
)
