# Adding a component or package

A component is one directory under `pkgs/<category>/<name>/`. Its `BUILD.bazel`
says how the component is built and what it installs; `SOURCE.json`, when the
source is not committed, says where the pinned source comes from. Bazel builds
the component, stages its files under `/usr`, and the same target feeds the
world base system, the Nix packages, the distribution sets and the installer.
This chapter is for a developer who already writes FreeBSD ports and wants to
add one component to Daemonarchy 1.7.

## Where components live

- `pkgs/<category>/<name>/` is the only home for a package. Categories follow
  the ports names (`devel`, `net`, `archivers`); drivers use hyphenated classes
  (`pkgs/drivers-gpu/<name>`); base-system components sit in `core`, `kernel`,
  `libc`, `sysutils` and `toolchain`. See `pkgs/README.md`.
- `pkgs/INDEX` and `build/world_members.bzl` are generated. Do not edit them.
- `pname` is the name in the Nix store and `pkg-names.tsv`. `origin` is the
  ports origin (`archivers/liblz4`) or the tree path when there is no port.

## Choosing a rule

| You have | Use | Example |
| --- | --- | --- |
| A native program or library from the FreeBSD tree, or a small in-tree C file | `cc_binary`, `cc_library` (`@rules_cc`) | `pkgs/core/dirname/BUILD.bazel` |
| An upstream project with its own build system (make, configure, CMake, Meson, Cargo, Go) | `upstream_build` from `build/rules/pkg.bzl` | `pkgs/archivers/lz4/BUILD.bazel` |
| A FreeBSD kernel module (`sys/modules/...`) | `kmod` from `pkgs/drivers/kmod.bzl` | `pkgs/archivers/xz-kmod/BUILD.bazel` |
| Files you already have as Bazel outputs (a genrule, a native program, data) | `daemonarchy_pkg` from `build/rules/pkg.bzl` | `pkgs/core/shims/BUILD.bazel` |
| A Nix package made from any of the above | `nix_pkg` from `build/nix/defs.bzl` | `pkgs/archivers/unlzx/BUILD.bazel` |

`upstream_build` and `daemonarchy_pkg` both emit the same `PkgOutputInfo`
provider, so either can be a dependency of the other (`deps`, `files`). A
plain `cc_binary` emits no such provider: it becomes part of the base system
through `build/world_members.bzl`, and it reaches a manifest only when it is
wrapped in a `daemonarchy_pkg`.

## Sources

There are two ways to hold a source.

1. **Committed source.** The unpacked tree sits in `src/` and is checked in
   with the component. The `SOURCE.json` records the upstream URL, `sha256`,
   patches and a `result_digest`, and names the tree with `"vendored": "src"`.
   `pkgs/archivers/lz4` is this case: `src/**` is a glob in `srcs`.
2. **Reference component.** Nothing upstream is committed. `SOURCE.json` alone
   pins the source, and `build/fetch/source_refs.json` lists the package path.
   Bazel fetches the archive in a repository rule, applies `patches/` and checks
   the result. The tree is then a label `@source_refs//:<path_with_underscores>`.
   `pkgs/archivers/zip` and `pkgs/archivers/unlzx` are this case.

`SOURCE.json` is read by `build/fetch/source_ref.bzl` (kinds `tarball`, `file`,
`files`, `git`) and validated by `srcref check`. A missing `sha256`, commit or
`result_digest` is a hard error, so a malformed file never builds. Patches are
listed in `"patches"` as paths relative to the package, with `"patch_strip"`
(`srcref finish` applies them). `"license"`, `"origin"` and `"version"` are
recorded with the source and feed the SBOM. Add a component to
`build/fetch/source_refs.json` when it is a reference component; `srcref import`
(`--dest`, `--url`, `--sha256`, `--patch`) writes a committed import with its
provenance.

## Dependencies and build tools

- `deps` are other packages (`upstream_build` or `daemonarchy_pkg` labels). The
  rule stages each dependency's tree and `dep_env.sh` points `PKG_CONFIG_PATH`,
  `CPPFLAGS`, `LDFLAGS`, `CMAKE_PREFIX_PATH`, `LD_LIBRARY_PATH` and `PYTHONPATH`
  at those trees only. The host's `/usr/local` and `pkg-config` database are not
  read for dependencies.
- `tools` are packages that run on the build worker (`cfg = "exec"`). Use them
  for a generator that is not in the base set.
- The build tools every `upstream_build` gets are `BUILDTOOLS` in
  `build/rules/pkg.bzl`: cmake, gmake, ninja, meson, pkgconf, patchelf, python312
  and its libraries, libffi and openssl. You do not declare them. They replace
  `USES=cmake`, `USES=gmake`, `USES=ninja`, `USES=meson` and `USES=pkgconfig`.
- A recipe that regenerates a configure script takes `tools = AUTOTOOLS`
  (autoconf, automake, libtool, gm4, perl542). Without it, autotools run as
  `:` and the recipe builds from the committed `configure`.

## A complete upstream example: lz4

`pkgs/archivers/lz4/BUILD.bazel` in full, with its `SOURCE.json` beside it:

```python
load("//build/rules:pkg.bzl", "upstream_build")

package(default_visibility = ["//visibility:public"])

upstream_build(
    name = "lz4",
    aliases = ["lz4"],
    build_system = "make",
    cmd = """
set -eu
OUT="$(cd "$STAGE_OUT" && pwd)"
W="$(mktemp -d "${TMPDIR:-/tmp}/lz4-build.XXXXXX")"
trap 'rm -rf "$W"' EXIT
export TMPDIR="$W"
. build/rules/dep_env.sh
cp -R pkgs/archivers/lz4/src "$W/src"
cd "$W/src"
GM=gmake
export CFLAGS="-O2 -pipe -DLZ4IO_MULTITHREAD -pthread" LDFLAGS="-pthread"
"$GM" -j"${JOBS:-4}" PREFIX=/usr TARGET_ARCH= >make.log 2>&1 || { tail -40 make.log; exit 1; }
"$GM" install PREFIX=/usr DESTDIR="$OUT" TARGET_ARCH= >install.log 2>&1 || { tail -40 install.log; exit 1; }
strip "$OUT/usr/bin/lz4"
strip "$OUT"/usr/lib/liblz4.so.*.*.*
""",
    origin = "archivers/liblz4",
    owner = "lz4",
    pname = "lz4",
    srcs = glob(["src/**"]) + ["//build/rules:dep_env.sh"],
    stratum = "system",
    version = "1.11.1",
)
```

What each part does:

- `cmd` is the recipe. It runs under `set -eu` with the tool prologue and
  `build/rules/steps.sh` already sourced. It writes the installed tree under
  `$STAGE_OUT`, which is `/usr` below that root. Build in a scratch directory
  from `mktemp` (`$TMPDIR`), not in the source tree.
- `GM=gmake` names the make program. `build/rules/steps.sh` recognises `$GM`
  as make, so the build and install steps appear in `farmctl build` output.
- `. build/rules/dep_env.sh` sets up the dependency roots. `lz4` has no
  dependencies, so the sourcing is a no-op for it; a component with `deps`
  relies on it for `PKG_CONFIG_PATH`, `CPPFLAGS` and `LDFLAGS`.
- `srcs` lists every file the recipe reads. Anything not listed is not
  visible in the action.
- `origin` and `owner` feed the package metadata. `owner` is the component ID
  that `daemonarchy_pkg` also requires.
- `aliases` are the short names shown in `pkg-names.tsv`.

The `SOURCE.json` for the same package:

```json
{
 "kind": "tarball",
 "url": "https://github.com/lz4/lz4/releases/download/v1.11.1/lz4-1.11.1.tar.gz",
 "sha256": "683fed08a844ad012196381e40badf80c0bbe4962959761416d41c9e67d77ec7",
 "strip_prefix": "lz4-1.11.1",
 "version": "1.11.1",
 "license": "BSD-2-Clause",
 "origin": "archivers/liblz4",
 "vendored": "src",
 "patch_strip": 0,
 "patches": [],
 "result_digest": "693fb2e01868852e84898f69c23914e5b76db8cfa9dbdd673b73eb4f9fa77d44"
}
```

A reference component replaces `srcs` with the label of its fetched archive
and unpacks it in the recipe, as `pkgs/archivers/zip/BUILD.bazel` does:
`srcs = ["@source_refs//:pkgs_archivers_zip_archive", "//build/rules:dep_env.sh"]`,
then `for f in $SRCS; do case $f in */archive.tar.gz) T="$here/$f" ;; esac; done`.

## A complete native example: dirname

`pkgs/core/dirname/BUILD.bazel`, copied in full:

```python
load("@rules_cc//cc:defs.bzl", "cc_binary")

# Sources from usr.bin/dirname/Makefile (make -V SRCS).
cc_binary(
    name = "dirname",
    srcs = ["dirname.c"],
    visibility = ["//visibility:public"],
)
```

The source `dirname.c` is committed next to it, and its tests are in
`pkgs/core/dirname/tests/BUILD.bazel` (`atf_tests`, whose `sh` key
`dirname_test` is the test target). Because the target is a `cc_binary`,
`gen_world_members.lua` lists it in `WORLD_MEMBERS`, and the base world stages
it in the object-tree layout of `build/world.bzl` (`usr/src/<machine>/<package>/`).

To put a native program in a manifest by name, wrap it, as
`pkgs/core/shims/BUILD.bazel` does for two programs:

```python
load("//build/nix:defs.bzl", "nix_pkg")
load("//build/rules:pkg.bzl", "daemonarchy_pkg")

daemonarchy_pkg(
    name = "shims_pkg",
    aliases = ["make", "mkviews"],
    files = {
        "//system/farmd-cpp:make": "usr/bin:0555",
        "//tools/mkviews:mkviews": "usr/libexec/daemonarchy:0555",
    },
    origin = "pkgs/core/shims",
    owner = "package-engine",
    pname = "system-shims",
    stratum = "system",
    version = "1.7.0-dev",
)

nix_pkg(
    name = "shims_nix",
    pkg = ":shims_pkg",
    system = select({
        "@platforms//cpu:aarch64": "aarch64-freebsd",
        "//conditions:default": "x86_64-freebsd",
    }),
)
```

The `files` value is `destdir[:octal_mode]`, relative to the unified `/usr`
root. Executables take `0555`; the default `0444` is for data. A kernel module
uses `kmod` (see `pkgs/archivers/xz-kmod/BUILD.bazel`, which lists `s:` sources
under `sys/` and `export_syms_kind`) and is staged as a kernel module, not
under `/usr/bin`.

## Build and test

```sh
farmctl build -v //pkgs/archivers/lz4:lz4     # build here with Bazel, showing each step
farmctl build --json //pkgs/archivers/lz4:lz4 # one record per line
bazel build //pkgs/archivers/lz4/...
bazel test //pkgs/core/dirname/tests:dirname_test  # the tests the package defines
bazel build --config=freebsd-amd64 //pkgs/archivers/lz4:lz4
```

`farmctl build [-v] //label` runs Bazel on this host and prints the steps
(`prepare`, `configure`, `build`, `install`, `package`, `done`) as the recipe
reaches them; `-v` adds all output and log files. `--farm` runs the same labels
on the farm. FreeBSD results come from a native worker (`--config=freebsd-amd64`
or `freebsd-aarch64`).

Then regenerate the catalogues and check them, in the same change:

```sh
lua5.4 build/fetch/genindex.lua
lua5.4 build/gen_world_members.lua --check
lua5.4 build/closure/check_labels.lua
```

## Adding the component to a manifest

A component ships when a manifest in `profiles/` names it:

- `profiles/base.manifest.json` has `"ref": "world:members"`, which is every
  native target of `//:world`. A new `cc_binary`, `kmod`, `kernel_link`,
  `data_install` or `man_db` target is in the base system after
  `gen_world_members.lua` is run. It needs no manifest entry.
- Other packages are named by `bazel://<package>:<target>`, where the target is
  the `nix_pkg` wrapper (for example `bazel://pkgs/core/farmd:farmd_nix`). For
  lz4, add the wrapper beside the package:

```python
nix_pkg(
    name = "lz4_nix",
    pkg = ":lz4",
)
```

  and then the root, with a note:

```json
{
  "ref": "bazel://pkgs/archivers/lz4:lz4_nix",
  "note": "lz4 1.11.1, the rsync dependency",
  "default": true
}
```

- `"default": true` makes the root part of the distribution by default. The
  `optional` list holds selectable entries, which are `"default": false` until
  the user picks them.
- `profiles/everything.manifest.json` lists every buildable package and is
  advisory. `base` and `desktop` are the blocking manifests.
- Ports you do not convert yet appear as `"ref": "port:<origin>"`, with a note.

Run `farmctl build everything-manifest --write` after changing a manifest.

## Licences and the SBOM

- `license` in `SOURCE.json` is the SPDX identifier (`BSD-2-Clause`) or
  `LicenseRef-<name>` for a licence without one. It travels with the source.
- `license_perms` on the rule carries the port's `LICENSE_PERMS` words
  (`no-pkg-sell`, `no-pkg-mirror`, `no-dist-mirror`, `no-dist-sell`). They are
  recorded in the package metadata and the index, and `mkdist` splits
  restricted and no-sell items out of the release sets.
- `origin`, `owner`, `version` and `pname` identify the package in
  `packages.report.json`.
- Compile-time dependencies that static linking hides from ELF are declared
  with `compiled_deps` (`<eco>:<name>@<ver>[:<lic>[:<sha>]]`) or an `sbom_dep`
  target, and propagate into the report.

## Common failures

- `upstream_build: cmake resolves to '/usr/local/bin/cmake', not to a declared
  tool root`: a build tool is not in `BUILDTOOLS`; the prologue refuses the
  host copy. Declare it as a `tools` package.
- `source archive not found`: the recipe looks for `*/archive.tar.gz` in
  `$SRCS`, and `srcs` does not list `@source_refs//:<path>_archive`. Add it.
- `source_ref ... SOURCE.json is not valid`: run `srcref check SOURCE.json`;
  it names the missing field (`sha256`, `result_digest`, `commit`).
- `source_ref ... git HEAD ... != ...`: the pinned commit is not the one the
  tag names. Pin the commit that was checked.
- `duplicate destination path` / `duplicate man page destination`: two `files`
  entries or a `man` entry install to the same place. Use `renames` or drop one.
- `man page ... has no section suffix`: the man file name must end in `.<N>`.
- `result_digest map: a sha256 per architecture required`: an arch-specific
  source needs one digest per architecture, not a single string.
- `gen_world_members.lua --check` fails: a native target is neither in
  `WORLD_MEMBERS` nor in `build/world_exclusions.txt`. Run the script without
  `--check` and commit the result.
- A manifest build reports a root as missing: the `bazel://` label names no
  target, or the target does not provide a `nix_pkg` package.
- An autotools recipe reruns `aclocal` or `automake` and fails: the source
  was not declared `tools = AUTOTOOLS`, so the maintainer-mode guard applies.
  Either declare the tools or ship the generated `configure`.

## Ports habit to here

| Port | Here |
| --- | --- |
| `PORTNAME`, `PORTVERSION` | `pname`, `version` |
| `PORTDIR`, category/name | `pkgs/<category>/<name>/`, `origin` |
| `MASTER_SITES`, `DISTFILES`, `SHA256` | `SOURCE.json` `url`, `sha256` |
| `files/patch-*` | `patches/` and `"patches"` in `SOURCE.json` |
| `LICENSE`, `LICENSE_PERMS` | `license` in `SOURCE.json`, `license_perms` on the rule |
| `USES=gmake`, `USES=cmake`, `USES=meson`, `USES=ninja`, `USES=pkgconfig` | built in (`BUILDTOOLS`); nothing to declare |
| `USES=autoreconf` | `tools = AUTOTOOLS` |
| `BUILD_DEPENDS`, `LIB_DEPENDS` | `deps` (packages), `tools` (exec-platform tools) |
| `WRKSRC`, `CONFIGURE_WRKSRC` | the `cd` in `cmd` into the `mktemp` copy |
| `CONFIGURE_ARGS`, `MAKE_ARGS`, `MAKE_ENV` | the command line in `cmd`; `env` for exported variables |
| `CFLAGS`, `CPPFLAGS`, `LDFLAGS` | `export` in `cmd` (`dep_env.sh` appends `-I`/`-L` of the deps) |
| `PREFIX` | `prefix` (default `usr`), or `PREFIX=/usr` in `cmd` |
| `PLIST_FILES`, `pkg-plist` | what `cmd` installs under `$STAGE_OUT`; `links`, `symlinks` for the rest |
| setuid or owned files in `PLIST_FILES` | `modes = ["usr/bin/sudo:4111:root:wheel"]` |
| `MAN1`, `MANn` | `man` targets with the section suffix in the file name |
| `PROG`, `SRCS` (BSD Makefile) | `cc_binary(name, srcs)` |
| `LIBADD`, `CFLAGS` in BSD Makefile | `deps`, `copts` / `extra_copts` on the `cc_*` rule |
| `KMOD`, `SRCS` in `sys/modules` | `kmod(name, srcs = ["s:..."])` |
| `NO_BUILD`, single file | `cmd` that only installs; `build_system = "custom"` |
