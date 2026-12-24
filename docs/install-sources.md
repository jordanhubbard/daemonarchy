# Installing the sources: the "Install daemonarchy sources" dialog and the views

The installer of the unreleased 1.7 series (C++ `daemonarchy-install`, `pkgs/sysutils/daemonarchy-install`) asks one question about sources and nothing after it. Design record: [the installer's Nix backend](roadmap/nix-installer.md#revised-operator-2026-12-23-the-monorepo-is-optdaemonarchy-usrsrc-and-usrports-are-views) and [the `/usr/src` and `/usr/ports` views](roadmap/usr-src-ports-views.md). The 1.6.x installers instead offered separate `/usr/src` and `/usr/ports` checkouts; see the [installer reference](installer-reference.md).

## What the dialog does

Answer **yes** to "Install daemonarchy sources" (default **no**) and the installer:

1. puts the monorepo at **`/opt/daemonarchy`**, in a ZFS dataset it creates (`<pool>/opt/daemonarchy`, `setuid=off`, shared by every boot environment);
2. builds **`/usr/src`** and **`/usr/ports`** as optional *views*: trees of symlinks into `/opt/daemonarchy` laid out like the old FreeBSD trees, with a generated shim `Makefile` in each component directory;
3. takes the source from the signed source set of the chosen profile when it has one; otherwise it clones the public repository over https (`DEFAULT_SOURCE_GIT`), which is not signature-checked, and the plan says so.

The monorepo itself carries no compatibility Makefiles; they exist only in the views, and the views are disposable.

## Unattended installs

The configuration keys are `source` (`none`, `set` or `git`), `source_set` (a SHA-256 hex digest, only with `set`) and `source_git` (an https URL, only with `git`), validated in `pkgs/sysutils/daemonarchy-install/cc/config.cc`. How `source_set` is chosen when omitted: it falls back to the profile's source set; if neither names one, the installer stops with "source set requested". The unattended file format itself (name, location) for the `main` installer is not documented here; check `config.cc` and the installer's tests.

## Rebuild or build the views by hand

```sh
tools/mkviews/mkviews.sh --root /opt/daemonarchy --src /usr/src --ports /usr/ports
tools/mkviews/mkviews.sh --root DIR --as /opt/daemonarchy --src DIR/usr/src --ports DIR/usr/ports   # an installer building in a target root
```

`--src` and `--ports` are never defaulted. A destination must be absent, empty, or a view made earlier (it carries a `.daemonarchy-view` marker); anything else is refused, and the new view is built beside it and swapped in. `--as` is the path the monorepo will have when the views are used. A Lua interpreter is required (`lua`, `lua5.4`, `lua54`, `flua`, or set `LUA`). The set of tools may change: a branch under review converts `mkviews` to C++ (`origin/review/1.7-architecture-shims-and-consolidation`), so check `tools/mkviews` on your checkout.

## Using the views

In a component directory (for example `/usr/src/bin/ls`), FreeBSD's `make` reads the generated Makefile. Its targets are `all`, `check` or `test`, `clean`, `cleandir`, `install` (a port also `package`), and `obj` and `depend` as no-ops; it runs Bazel in `/opt/daemonarchy` (override with `MONOREPO`, `BAZEL`, `BAZELFLAGS`). The top of `/usr/src` has `buildworld`, `installworld`, `buildkernel` and `installkernel`. See [building with Bazel](build-with-bazel.md) and [the `make` shim](make-pkg-shims.md).

## Troubleshooting

- **Dangling links after moving the tree**: rebuild the views with `mkviews.sh`.
- **"refused" from mkviews**: the destination is a real, non-empty directory without the marker. Move it aside.
- **`install` fails in a component**: the `//nix:<component>` target convention is not defined for every component yet, and kernel targets need `//sys:kernel` (see "Not done" in the views record).
- **Intermediate directories** (`/usr/src/bin`) have no Makefile that builds their children.
- A signed source set must carry the tree under `opt/daemonarchy`; the installer lays out whatever the set holds. Whether one is built yet: not as of the views record.
