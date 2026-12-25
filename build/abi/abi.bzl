"""Unified ABI fingerprint rule for shared Bazel and Nix caches (CACHE-001, MONO-001).

Combines kernel KBI digests, sysroot header inputs and toolchain identity into one deterministic
<os>-<cpu>-<12hex> partition ID so any ABI/KBI change automatically isolates cache partitions.
"""

load("//build/rules:providers.bzl", "KernelKbiInfo")

def _abi_fingerprint_impl(ctx):
    out = ctx.actions.declare_file(ctx.label.name + ".abi")
    inputs = list(ctx.files.extra_inputs)
    args = ctx.actions.args()
    args.add("abi")
    args.add(out.path)
    args.add(ctx.attr.os_label)
    args.add(ctx.attr.cpu_label)
    for k in ctx.attr.kbis:
        info = k[KernelKbiInfo]
        inputs.append(info.digest_file)
        args.add("kbi:" + info.kind + "=" + info.digest_file.path)
    for f in sorted(ctx.files.extra_inputs, key = lambda x: x.short_path):
        args.add("file:" + f.short_path + "=" + f.path)
    ctx.actions.run(
        executable = ctx.executable._nixtool,
        inputs = inputs,
        outputs = [out],
        mnemonic = "AbiFingerprint",
        progress_message = "Computing unified ABI fingerprint %s" % ctx.label,
        arguments = [args],
    )
    return [DefaultInfo(files = depset([out]))]

abi_fingerprint = rule(
    implementation = _abi_fingerprint_impl,
    attrs = {
        "os_label": attr.string(default = "daemonarchy1.7"),
        "cpu_label": attr.string(default = "amd64"),
        "kbis": attr.label_list(providers = [KernelKbiInfo]),
        "extra_inputs": attr.label_list(allow_files = True),
        "_nixtool": attr.label(default = "//build/tools:nixtool", executable = True, cfg = "exec"),
    },
)
