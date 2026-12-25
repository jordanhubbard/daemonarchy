"""Kernel Binary Interface (KBI) and driver packaging rules (MONO-001).

Both FreeBSD-native kernel modules (kmod_pkg) and Linux-ABI loadable device drivers (kmod_linux_pkg)
depend on an explicit KernelKbiInfo target (//pkgs/kernel/core:kbi or //pkgs/kernel/linuxdrv:kbi). Every driver
package stamps the exact KBI digest into its Nix metadata so kernel/driver ABI mismatches fail closed.
"""

load(":providers.bzl", "KernelKbiInfo", "PkgOutputInfo", "SbomInfo")

def _kernel_kbi_impl(ctx):
    headers = ctx.files.headers
    symbols = ctx.file.symbols
    digest_file = ctx.actions.declare_file(ctx.label.name + ".kbi.digest")
    inputs = sorted(headers, key = lambda f: f.short_path) + [symbols]
    args = ctx.actions.args()
    args.add(ctx.attr.kind)
    args.add(digest_file.path)
    args.add(symbols.path)
    for h in sorted(headers, key = lambda f: f.short_path):
        args.add(h.short_path + "=" + h.path)
    ctx.actions.run_shell(
        inputs = inputs,
        outputs = [digest_file],
        mnemonic = "KernelKbiDigest",
        use_default_shell_env = True,
        progress_message = "Computing %s KBI digest for %s" % (ctx.attr.kind, ctx.label),
        command = """python3 - "$@" <<'PY'
import hashlib, os, sys
kind, out_path, sym_path = sys.argv[1], sys.argv[2], sys.argv[3]
h = hashlib.sha256()
h.update(("kbi:" + kind + "\\n").encode("utf-8"))
h.update(b"symbols\\n")
with open(sym_path, "rb") as f:
    h.update(f.read())
for pair in sorted(sys.argv[4:]):
    rel, path = pair.split("=", 1)
    files = [(rel, path)]
    if os.path.isdir(path):
        files = sorted((rel + "/" + os.path.relpath(os.path.join(d, n), path), os.path.join(d, n))
                       for d, _, ns in os.walk(path) for n in ns)
    for r, pth in files:
        h.update(("hdr:" + r + "\\n").encode("utf-8"))
        with open(pth, "rb") as f:
            h.update(f.read())
with open(out_path, "w", encoding="utf-8") as out:
    out.write(h.hexdigest() + "\\n")
PY""",
        arguments = [args],
    )
    return [
        DefaultInfo(files = depset([digest_file] + headers + [symbols])),
        OutputGroupInfo(digest = depset([digest_file])),
        KernelKbiInfo(
            kind = ctx.attr.kind,
            headers = depset(headers),
            symbols = symbols,
            digest_file = digest_file,
        ),
    ]

kernel_kbi = rule(
    implementation = _kernel_kbi_impl,
    attrs = {
        "kind": attr.string(mandatory = True, values = ["freebsd", "linuxdrv"]),
        "headers": attr.label_list(allow_files = True, mandatory = True),
        "symbols": attr.label(allow_single_file = True, mandatory = True),
    },
    provides = [KernelKbiInfo],
)

def _kmod_pkg_impl(ctx):
    kbi = ctx.attr.kbi[KernelKbiInfo]
    if kbi.kind != ctx.attr.expected_kind:
        fail("%s requires a %s KBI, got %s from %s" % (
            ctx.label,
            ctx.attr.expected_kind,
            kbi.kind,
            ctx.attr.kbi.label,
        ))
    mod = ctx.file.module
    dest_dir = ctx.attr.install_dir.strip("/")
    mod_out_name = ctx.attr.module_name or mod.basename
    dest = dest_dir + "/" + mod_out_name
    spec = ctx.actions.declare_file(ctx.label.name + ".stage.spec")
    stage_inputs = [mod]
    spec_lines = ["cp\t%s\t%s\t0555\n" % (mod.path, dest)]
    if ctx.attr.expected_kind == "linuxdrv":
        # Emit a signed-package SHA-256 sidecar so userland driver selection can
        # register the verified .ko digest with compat.linuxdrv.allow_sha256
        # without hardcoding driver hashes in linuxdrv_loader.ko.
        sha_file = ctx.actions.declare_file(ctx.label.name + ".ko.sha256")
        ctx.actions.run_shell(
            inputs = [mod],
            outputs = [sha_file],
            mnemonic = "LinuxKmodSha256",
            use_default_shell_env = True,
            command = """python3 - "$1" "$2" "$3" <<'PY'
import hashlib, sys
mod_path, out_path, mod_name = sys.argv[1], sys.argv[2], sys.argv[3]
with open(mod_path, "rb") as f:
    digest = hashlib.sha256(f.read()).hexdigest()
with open(out_path, "w", encoding="utf-8") as out:
    out.write(f"{digest}  {mod_name}\\n")
PY""",
            arguments = [mod.path, sha_file.path, mod_out_name],
        )
        stage_inputs.append(sha_file)
        spec_lines.append("cp\t%s\t%s.sha256\t0444\n" % (sha_file.path, dest))
    ctx.actions.write(spec, "".join(spec_lines))
    origin = ctx.label.package or ctx.label.name
    compiled = depset(
        direct = ctx.attr.compiled_deps,
        transitive = [s[SbomInfo].entries for s in ctx.attr.sbom_deps],
    )
    return [
        DefaultInfo(files = depset(stage_inputs + [spec, kbi.digest_file])),
        PkgOutputInfo(
            pname = ctx.attr.pname,
            version = ctx.attr.version,
            origin = origin,
            owner = ctx.attr.owner,
            stratum = "kernel",
            root = None,
            stage_spec = spec,
            file_inputs = depset(stage_inputs),
            links = [],
            symlinks = [],
            rdeps = ctx.attr.rdeps,
            compiled_deps = compiled,
            kbi_requires = [(kbi.kind, kbi.digest_file)],
            kbi_provides = [],
            modes = [],
            aliases = ctx.attr.aliases,
            license_perms = ctx.attr.license_perms,
        ),
    ]

_KMOD_ATTRS = {
    "pname": attr.string(mandatory = True),
    "version": attr.string(default = "1.7.0-dev"),
    "owner": attr.string(mandatory = True),
    "module": attr.label(allow_single_file = True, mandatory = True),
    "module_name": attr.string(default = ""),
    "install_dir": attr.string(default = "boot/modules"),
    "kbi": attr.label(mandatory = True, providers = [KernelKbiInfo]),
    "rdeps": attr.string_list(),
    "compiled_deps": attr.string_list(),
    "sbom_deps": attr.label_list(providers = [SbomInfo]),
    "aliases": attr.string_list(),
    "license_perms": attr.string_list(),
}

kmod_pkg = rule(
    implementation = _kmod_pkg_impl,
    attrs = dict(_KMOD_ATTRS, expected_kind = attr.string(default = "freebsd")),
    provides = [PkgOutputInfo],
)

kmod_linux_pkg = rule(
    implementation = _kmod_pkg_impl,
    attrs = dict(_KMOD_ATTRS, expected_kind = attr.string(default = "linuxdrv")),
    provides = [PkgOutputInfo],
)
