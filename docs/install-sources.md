# Installing the sources: the "Install daemonarchy sources" dialog and the views

The installer of the unreleased 1.7 series (C++ `daemonarchy-install`, `pkgs/sysutils/daemonarchy-install`) asks one question about sources and nothing after it. Design record: [the installer's Nix backend](roadmap/nix-installer.md#revised-operator-2026-12-23-the-monorepo-is-optdaemonarchy-usrsrc-and-usrports-are-views) and [the `/usr/src` and `/usr/ports` views](roadmap/usr-src-ports-views.md). The 1.6.x installers instead offered separate `/usr/src` and `/usr/ports` checkouts; see the [installer reference](installer-reference.md).

## What the dialog does

Answer **yes** to "Install daemonarchy sources" (default **no**) and the installer:

1. puts the monorepo at **`/opt/daemonarchy`**, in a ZFS dataset it creates (`<pool>/opt/daemonarchy`, `setuid=off`, shared by every boot environment);
2. builds **`/usr/src`** and **`/usr/ports`** as optional *views*: trees of symlinks into `/opt/daemonarchy` laid out like the old FreeBSD trees, with a small generated delegation `Makefile` in each component directory that forwards `bmake` to the `make` shim;
3. takes the source from the signed source set of the chosen profile when it has one; otherwise it clones the public repository over https (`DEFAULT_SOURCE_GIT`), which is not signature-checked, and the plan says so.

The monorepo itself carries no compatibility Makefiles; they exist only in the views, and the views are disposable. `make` there is the C++ shim ([make-pkg-shims.md](make-pkg-shims.md)).

## Unattended installs

The configuration keys are `source` (`none`, `set` or `git`), `source_set` (a SHA-256 hex digest, only with `set`) and `source_git` (an https URL, only with `git`), validated in `pkgs/sysutils/daemonarchy-install/cc/config.cc`. How `source_set` is chosen when omitted: it falls back to the profile's source set; if neither names one, the installer stops with "source set requested". The unattended file format itself (name, location) for the `main` installer is not documented here; check `config.cc` and the installer's tests.

## Rebuild or build the views by hand

```sh
tools/mkviews/mkviews.sh --root /opt/daemonarchy --src /usr/src --ports /usr/ports
tools/mkviews/mkviews.sh --root DIR --as /opt/daemonarchy --src DIR/usr/src --ports DIR/usr/ports   # an installer building in a target root
```

`mkviews.sh` is a thin launcher for the C++ `mkviews` tool (`//tools/mkviews:mkviews`, installed at `/usr/libexec/daemonarchy/mkviews`); no Lua or other interpreter is needed. On a bare checkout with neither built, the launcher compiles `tools/mkviews/mkviews.cc` once with `c++` (C++17). At least one of `--src` and `--ports` is required and neither is ever defaulted. A destination must be absent, empty, or a view made earlier (it carries a `.daemonarchy-view` marker); anything else is refused, and the new view is built beside it and swapped in. `--as` is the path the monorepo will have when the views are used. See [tools/mkviews](../tools/mkviews/README.md).

## Using the views

In a component directory (for example `/usr/src/bin/ls`), `make` is the C++ shim, which finds the monorepo through the view's `.daemonarchy-view` marker and runs Bazel there (the delegation Makefile accepts `MONOREPO` and `BAZEL` overrides). Targets include `all`, `check` or `test`, `clean`, `cleandir` and `install`; `obj` and `depend` do nothing. The mapping is in [the shim reference](make-pkg-shims.md). The top of `/usr/src` has `buildworld`, `installworld`, `buildkernel` and `installkernel`. See [building with Bazel](build-with-bazel.md) and [the `make` shim](make-pkg-shims.md).

## Troubleshooting

- **Dangling links after moving the tree**: rebuild the views with `mkviews.sh`.
- **"refused" from mkviews**: the destination is a real, non-empty directory without the marker. Move it aside.
- **`install` fails in a component**: check that its staged/Nix target exists; the kernel target is `//pkgs/kernel/core:kernel`. The [shim reference](make-pkg-shims.md) lists the supported mappings.
- **Intermediate directories** such as `/usr/src/bin` use the C++ shim to select mapped children. They do not restore an upstream Makefile build.
- A signed source set must carry the tree under `opt/daemonarchy`; the installer lays out whatever the set holds. Whether one is built yet: not as of the views record.
