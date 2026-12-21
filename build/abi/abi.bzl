"""Unified ABI fingerprint rule for shared Bazel and Nix caches (CACHE-001, MONO-001).

Combines kernel KBI digests, sysroot header inputs and toolchain identity into one deterministic
<os>-<cpu>-<12hex> partition ID so any ABI/KBI change automatically isolates cache partitions.
"""

load("//build/rules:providers.bzl", "KernelKbiInfo")

def _abi_fingerprint_impl(ctx):
    out = ctx.actions.declare_file(ctx.label.name + ".abi")
    inputs = list(ctx.files.extra_inputs)
    args = ctx.actions.args()
    args.add(out.path)
    args.add(ctx.attr.os_label)
    args.add(ctx.attr.cpu_label)
    for k in ctx.attr.kbis:
        info = k[KernelKbiInfo]
        inputs.append(info.digest_file)
        args.add("kbi:" + info.kind + "=" + info.digest_file.path)
    for f in sorted(ctx.files.extra_inputs, key = lambda x: x.short_path):
        args.add("file:" + f.short_path + "=" + f.path)
    ctx.actions.run_shell(
        inputs = inputs,
        outputs = [out],
        mnemonic = "AbiFingerprint",
        use_default_shell_env = True,
        progress_message = "Computing unified ABI fingerprint %s" % ctx.label,
        command = """python3 - "$@" <<'PY'
import hashlib, sys
out_path, os_lbl, cpu_lbl = sys.argv[1], sys.argv[2], sys.argv[3]
h = hashlib.sha256()
h.update(f"{os_lbl}\\n{cpu_lbl}\\n".encode("utf-8"))
for item in sorted(sys.argv[4:]):
    tag, path = item.split("=", 1)
    h.update((tag + "\\n").encode("utf-8"))
    with open(path, "rb") as fh:
        h.update(fh.read())
with open(out_path, "w", encoding="utf-8") as fh:
    fh.write(f"{os_lbl}-{cpu_lbl}-{h.hexdigest()[:12]}\\n")
PY""",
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
    },
)
