"""The native stage-1 compiler: clang and lld built from this tree, laid out as a tool directory the C toolchain runs.

native_cc_tools(name, clang, lld, libs, tools) makes the files
  <name>/bin/clang  <name>/bin/ld.lld  <name>/bin/<llvm tool>  <name>/lib/<shared libraries>
build/toolchain/native_cc.cc (wrapper.bzl) runs bin/clang with LD_LIBRARY_PATH pointing at lib/ and the linker pinned to bin/ld.lld; the same
file, under the names native_ar, native_nm, native_objdump and native_strip, runs the matching llvm tool of bin/. With
--//build/sysroot:native_cc (the default) the toolchain's compiler, linker, archiver, nm, objdump and strip are those
wrappers, so the binaries (and every library they load from the tree) are inputs of each compile, link and archive
action and part of the tree digest.

`tools` maps a name in bin/ to the target that builds it, for the multi-call llvm tools: llvm-objcopy is also bin/llvm-strip
and llvm-ar is also bin/llvm-ranlib when two names point at one target.

The tools themselves are built by the bootstrap stage: the transition below turns native_cc off for them (the same way
overlay.bzl and libs.bzl break their cycles), so clang is compiled by the host compiler and everything else by clang.
"""

def _boot_impl(settings, attr):
    # The default configuration: the same graph as a build without native_cc, whatever stage asked for the tools.
    return {"//build/sysroot:native_cc": False, "//build/sysroot:gen_headers": True, "//build/sysroot:link_sysroot": True}

_boot = transition(
    implementation = _boot_impl,
    inputs = [],
    outputs = ["//build/sysroot:native_cc", "//build/sysroot:gen_headers", "//build/sysroot:link_sysroot"],
)


def _one(t):
    # A 1:1 outgoing transition gives a target, a split one a list of them.
    return t[0] if type(t) == "list" else t

def _impl(ctx):
    clang = ctx.actions.declare_file(ctx.label.name + "/bin/clang")
    lld = ctx.actions.declare_file(ctx.label.name + "/bin/ld.lld")
    srcs_clang = _one(ctx.attr.clang)[DefaultInfo].files.to_list()[0]
    srcs_lld = _one(ctx.attr.lld)[DefaultInfo].files.to_list()[0]
    # Symlinks, not copies (no host cp): the driver is told its linker with --ld-path, and -nostdinc keeps it off a resource directory.
    ctx.actions.symlink(output = clang, target_file = srcs_clang)
    ctx.actions.symlink(output = lld, target_file = srcs_lld)
    outs = [clang, lld]
    for name, t in ctx.attr.tools.items():
        # One symlink per name: the llvm tools that are one binary (llvm-objcopy, llvm-strip) pick their mode from argv[0].
        o = ctx.actions.declare_file("%s/bin/%s" % (ctx.label.name, name))
        ctx.actions.symlink(output = o, target_file = _one(t)[DefaultInfo].files.to_list()[0])
        outs.append(o)
    # The compiler's resource directory (the driver is run with -resource-dir=<name>/lib/clang/21): the builtin headers that
    # the kernel finds even under -nostdinc (immintrin.h, wmmintrin.h ...).
    for t in ctx.attr.headers:
        for f in t[DefaultInfo].files.to_list():
            o = ctx.actions.declare_file("%s/lib/clang/21/include/%s" % (ctx.label.name, f.basename))
            ctx.actions.symlink(output = o, target_file = f)
            outs.append(o)
    for t in ctx.attr.libs:
        for f in _one(t)[DefaultInfo].files.to_list():
            o = ctx.actions.declare_file("%s/lib/%s" % (ctx.label.name, f.basename))
            ctx.actions.symlink(output = o, target_file = f)
            outs.append(o)
    return [DefaultInfo(files = depset(outs))]

native_cc_tools = rule(
    implementation = _impl,
    attrs = {
        "clang": attr.label(allow_single_file = True, cfg = _boot),
        "lld": attr.label(allow_single_file = True, cfg = _boot),
        "libs": attr.label_list(allow_files = True, cfg = _boot),
        "headers": attr.label_list(allow_files = True),
        "tools": attr.string_keyed_label_dict(allow_files = True, cfg = _boot),
    },
)
