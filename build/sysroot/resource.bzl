"""The compiler's own headers (stddef.h, intrin.h, immintrin.h ...) staged from this tree.

resource_headers(name, srcs) links each file of srcs as <name>/include/<basename> and writes <name>/ROOT, the marker whose
dirname the toolchain and the header-reading generators use to find the include directory (the shape the host-compiler
staging of repo.bzl has). The sources are clang's lib/Headers of this tree, so the headers that a compile reads are those of
the clang that this tree builds and not those of /usr/lib/clang on the worker.
"""

def _impl(ctx):
    outs = []
    for t in ctx.attr.srcs:
        for f in t[DefaultInfo].files.to_list():
            o = ctx.actions.declare_file("%s/include/%s" % (ctx.label.name, f.basename))
            ctx.actions.symlink(output = o, target_file = f)
            outs.append(o)
    root = ctx.actions.declare_file(ctx.label.name + "/ROOT")
    ctx.actions.write(root, "")
    return [
        DefaultInfo(files = depset(outs + [root])),
        OutputGroupInfo(root = depset([root])),
    ]

resource_headers = rule(
    implementation = _impl,
    attrs = {"srcs": attr.label_list(allow_files = True)},
)
