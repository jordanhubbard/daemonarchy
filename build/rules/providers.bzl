"""Unified providers for Daemonarchy 1.7's modular monorepo (MONO-001).

Every package in the monorepo — whether built from in-tree C/assembly, kernel modules, Linux-ABI drivers,
or fetched upstream tarballs — emits PkgOutputInfo. There is no separate base/src vs. ports provider.
"""

STRATA = ["bootstrap", "kernel", "core", "system", "app"]

PkgOutputInfo = provider(
    doc = "Unified staged package specification consumed by //build/nix:nix_pkg.",
    fields = {
        "pname": "Canonical unique Nix package name (e.g. 'system-shims', 'core-echo').",
        "version": "Package version string.",
        "origin": "Canonical monorepo package path (e.g. 'pkgs/core/shims', 'pkgs/core/echo').",
        "owner": "Owning Literate AI Component ID under components/.",
        "stratum": "Dependency stratum: bootstrap | kernel | core | system | app.",
        "root": "Optional tree artifact directory containing DESTDIR-relative files (e.g. from upstream_build).",
        "stage_spec": "Optional tab-separated spec file (kind\\tsrc\\tdest\\treal_mode) for explicit file staging.",
        "file_inputs": "depset of input Files referenced by stage_spec (empty when root is used).",
        "links": "List of 'dest:target' hardlink specifications (DESTDIR-relative).",
        "symlinks": "List of 'dest:target' symlink specifications.",
        "rdeps": "List of explicit runtime dependency pnames.",
        "compiled_deps": "depset of compile-time SBOM records '<ecosystem>:<name>@<version>[:<license>[:<sha256>]]'.",
        "kbi_requires": "List of (kind, digest_file) tuples pinning kernel/driver KBI dependencies.",
        "kbi_provides": "List of (kind, digest_file) tuples advertising kernel/driver KBI capabilities.",
        "modes": "List of 'dest:mode[:owner:group]' (DESTDIR-relative file): the real mode (e.g. 4111) and owner a package installs with; the store keeps neither. Empty mode keeps the staged one.",
        "aliases": "List of short user-facing names for pkg-names.tsv.",
        "license_perms": "List of the port's LICENSE_PERMS words (e.g. no-pkg-sell, no-pkg-mirror) limiting redistribution of the built package; empty or None when unrestricted.",
    },
)

BuildDepsInfo = provider(
    doc = "The staged roots of a package's whole dependency closure, so that a dependent's pkg-config finds the Requires of its dependencies (freetype2.pc requires zlib.pc).",
    fields = {
        "roots": "depset of the tree artifacts of every package this one was built with, direct and transitive.",
    },
)

SbomInfo = provider(
    doc = "Transitive compile-time SBOM provenance for crates, Go modules, Python wheels and static libs.",
    fields = {
        "entries": "depset of '<ecosystem>:<name>@<version>[:<license>[:<sha256>]]' strings.",
    },
)

KernelKbiInfo = provider(
    doc = "Versioned Kernel Binary Interface contract (native FreeBSD KPI or Linux driver loader KBI).",
    fields = {
        "kind": "Interface kind: 'freebsd' or 'linuxdrv'.",
        "headers": "depset of exported KBI header files.",
        "symbols": "File listing exported kernel symbols for this KBI.",
        "digest_file": "File containing the canonical SHA-256 hex digest of headers + symbols.",
    },
)
