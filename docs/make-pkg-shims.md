# The `/usr/src`, `/usr/ports`, `make` and `pkg` compatibility shims

Release status: this is unreleased Daemonarchy 1.7; this document describes the finished system.

Daemonarchy 1.7 builds the entire operating system, kernel and third-party package tree from one monorepo (`/opt/daemonarchy`) with **Bazel**, distributes content-addressed Nix closures (`DIST-001`) unpacked by **`dnix`**, and executes builds and system mutations as supervised jobs on **`farmd`**.

For people arriving with decades of `/usr/src`, `/usr/ports`, `make` and `pkg(8)` habits, Daemonarchy 1.7 ships **thin, single-implementation C++ experience shims** (`//pkgs/core/shims` and `//pkgs/sysutils/daemonarchy-pkg/dnix`). Nothing in Daemonarchy's own build, installer or release pipeline invokes these shims. They exist as zero-duplication onboarding glue until you are comfortable with `bazel`, `daemonarchy-pkg` and `farmctl`. The handbook chapter [Building software, components and releases](handbook/building.md) and [Packages, upgrades and rollback](handbook/packages.md) describe the native commands.

---

## Design rules (no parallel implementations)

1. **One implementation per tool, in C++.**
   - `/usr/bin/make` ([`system/farmd-cpp/make_shim.cpp`](../system/farmd-cpp/make_shim.cpp)) is a small C++17 binary linked against `farmd`'s client library. The upstream BSD make is installed separately as `/usr/bin/bmake`, for port recipes that call `bmake` explicitly, so `/usr/bin/make` is never shadowed.
   - `/usr/bin/pkg` ([`pkgs/sysutils/daemonarchy-pkg/dnix/pkgmain.cc`](../pkgs/sysutils/daemonarchy-pkg/dnix/pkgmain.cc)) is a symlink to `/usr/bin/daemonarchy-pkg` (C++20) that switches into `pkg(8)` CLI mode when `argv[0]` is `pkg`.
   - `/usr/libexec/daemonarchy/mkviews` ([`tools/mkviews/mkviews.cc`](../tools/mkviews/mkviews.cc)) is a C++17 tool that populates `/usr/src` and `/usr/ports` as pure symlink views of `/opt/daemonarchy` from import provenance and port origins.
2. **Views carry zero duplicated build logic.** Each view root (`/usr/src/.daemonarchy-view`, `/usr/ports/.daemonarchy-view`) records the monorepo root (`/opt/daemonarchy`) and a flat `view_rel -> monorepo_pkg` table. `/usr/bin/make` resolves `.daemonarchy-view` directly in C++; stub `Makefile`s in the views only forward explicit `bmake` invocations back to `/usr/bin/make`.
3. **Interactive transparency.** When run on a terminal (unless `-s` is passed), `make` prints a one-line note on stderr showing the exact `bazel` command and workspace directory it is running, so users learn the native workflow as they go.
4. **Supervised by `farmd`, resilient without it.** On a running 1.7 system, `make` and mutating `pkg` commands submit jobs to local `farmd` (`/var/run/farmd/farmd.sock`): Ctrl-C cancels cleanly, Ctrl-] detaches while the build continues in the background, and `make attach` rejoins the live log stream. In single-user rescue shells or chroots where `farmd` is not running, `make` falls back to direct execution.

---

## `/usr/src`, `/usr/ports` and `/usr/bin/make`

`/usr/bin/make` works identically whether your current directory is inside `/opt/daemonarchy`, `/usr/src`, or `/usr/ports` (or targeted via `make -C <dir>`):

| Familiar command | What `/usr/bin/make` runs | Native command |
| --- | --- | --- |
| `cd /usr/src && make buildworld` (or `make world`) | `farmctl build world`: the base manifest on every worker of your farm (a farm of one without a fleet), with back-pressure and a report; `-j`, `-k` and `MAKEOBJDIRPREFIX` do not apply to it (the farm sizes the jobs and always keeps going). See [release builds](release-builds.md) | `farmctl build world`; one host: `bazel build --config=freebsd-amd64 //:world` |
| `cd /usr/src && make` (the top, no target) | `bazel build //:world` in `/opt/daemonarchy`, on this host | `bazel build --config=freebsd-amd64 //:world` |
| `cd /usr/ports && make build-all` (or `make all` at the top of `/usr/ports`) | `farmctl build ports`: the `everything` manifest, every buildable package, on the farm. The closest poudriere equivalent is `poudriere bulk -a`; `build-all` is named for the one thing it does and `make all` at the top follows it. See [release builds](release-builds.md) | `farmctl build ports` |
| `cd /usr/src && make buildkernel` | `bazel query //pkgs/kernel/core:kernel` then `bazel build //pkgs/kernel/core:kernel` | `bazel build --config=freebsd-amd64 //pkgs/kernel/core:kernel` |
| `cd /usr/src && make kernel DESTDIR=/mnt` | Builds `//pkgs/kernel/core:kernel` and copies staged kernel + modules to `/mnt/boot/kernel/` | `bazel build //pkgs/kernel/core:kernel` |
| `cd /usr/src && make installworld DESTDIR=/mnt` | Copies `<bindir>/world/.` to `/mnt/` | `bazel build //build/nix/world:base_set` + `dnix` / `daemonarchy-install` |
| `cd /usr/src && make installkernel DESTDIR=/mnt` | Copies `<bindir>/pkgs/kernel/core/kernel/.` to `/mnt/boot/kernel/` | Same |
| `cd /usr/src/bin/ls && make` (or `make all`, `make build`) | `bazel build :all` in `/opt/daemonarchy/pkgs/core/ls` | `bazel build //pkgs/core/ls:all` |
| `cd /usr/src/bin/ls && make test` (or `make check`) | `bazel test :all` in `/opt/daemonarchy/pkgs/core/ls` | `bazel test //pkgs/core/ls:all` |
| `cd /usr/src/bin && make` (intermediate directory) | `bazel build //pkgs/core/cat:all //pkgs/core/ls:all ...` for every mapped child | `bazel build //pkgs/core/...` |
| `cd /usr/src/bin/ls && make install DESTDIR=/mnt` | `bazel build //build/nix/world:bin_ls` then `cp -R .../files/. /mnt/` | `bazel build //build/nix/world:bin_ls` |
| `cd /usr/ports/ftp/curl && make` (or `make package`, `make stage`) | `bazel build :curl` (or `:pkg` for `port()` rules) in `/opt/daemonarchy/pkgs/ftp/curl` | `bazel build //pkgs/ftp/curl:curl` |
| `cd /usr/ports/ftp/curl && make install DESTDIR=/mnt` (or `reinstall`) | Builds `:curl` (or `:pkg`) and copies the staged tree to `/mnt/` | `daemonarchy-pkg install curl` |
| `cd /usr/ports && make search key=curl` | Searches `.daemonarchy-view` port mappings and points to `pkg search curl` | `daemonarchy-pkg search curl` |
| `make clean` / `make cleandir` (`distclean`) | `bazel clean` / `bazel clean --expunge` | `bazel clean` |
| `make -j8` / `make -k` / `make -n` | Adds `--jobs=8` / `--keep_going` / prints commands without running | `bazel build --jobs=8 --keep_going ...` |
| `make MAKEOBJDIRPREFIX=/obj ...` | Passes `--symlink_prefix=/obj/bazel-` (defaults to `/opt/daemonarchy/_build/bazel-` when `.bazelrc` sets `--symlink_prefix=/`) | `bazel build ...` |
| `make attach [ID]` | Rejoins a detached or running `make` job on local `farmd` | `farmctl task logs -f <ID>` |

### Unsupported `make` flags and targets

- **`-f <file>` and `-V <var>`:** Makefiles are not evaluated and make variables do not exist; query the build graph with `bazel query` or `bazel cquery`.
- **`make deinstall`:** Source directories do not mutate the system package database; remove installed packages with `pkg delete <name>` or `daemonarchy-pkg remove <name>`.
- **Legacy release targets (`universe`, `tinderbox`, `buildenv`, `distribution`):** Replaced by `farmctl build release` (base and desktop as release blockers, everything advisory; see [release builds](release-builds.md)), the multi-worker `farmctl farm` and `bazel build //build/nix/world:base_set //build/nix/world:desktop_set`.

Rebuilding or refreshing the `/usr/src` and `/usr/ports` views at any time:

```sh
/usr/libexec/daemonarchy/mkviews --root /opt/daemonarchy --src /usr/src --ports /usr/ports
```

---

## `/usr/bin/pkg` (backed by `daemonarchy-pkg` / `dnix`)

Every system generation lives under `/nix/var/nix/profiles/system-N-link`, referencing immutable store paths in `/nix/store` unpacked from Ed25519-signed `DIST-001` chunked sets. There is no SQLite `/var/db/pkg/local.sqlite` database to lock or corrupt. Installing, upgrading or removing a package creates a **new atomic generation** as a root `dinst-pkg` job on `farmd`.

| `pkg(8)` command | What `/usr/bin/pkg` does | `daemonarchy-pkg` command |
| --- | --- | --- |
| `pkg install [-y] [-n] <name>...` | Computes signed closure plan, prompts (unless `-y`), submits `dinst-pkg install` job creating a new generation | `daemonarchy-pkg install <name>...` |
| `pkg delete [-y] [-n] <name>...` (`remove`) | Computes removal plan, checks reverse requirements, creates a new generation without `<name>` | `daemonarchy-pkg remove <name>...` |
| `pkg upgrade [-y] [-n] [<name>...]` | Upgrades installed sets against the current signed catalog in one new generation | `daemonarchy-pkg upgrade [<name>...]` |
| `pkg search <words>...` | Searches the signed catalog (`apps.json`), ranked by relevance | `daemonarchy-pkg search <words>...` |
| `pkg info` / `pkg list` | Lists installed applications and versions in the current generation | `daemonarchy-pkg list --installed` |
| `pkg info <name>` | Shows version, dependencies, download/installed size and status | `daemonarchy-pkg info <name>` |
| `pkg info -e <name>` | Exits `0` if `<name>` is installed in the current generation, `1` otherwise | `daemonarchy-pkg list --installed --json` |
| `pkg info -l [-q] <name>` | Lists every file path installed by `<name>` from its `install-manifest` | — |
| `pkg which [-q] </path/to/file>` | Reports which installed package or base component owns `/path/to/file` | — |
| `pkg query '%n-%v' <name>` | Formats `%n` (name) and `%v` (version) for scripts | `daemonarchy-pkg info <name> --json` |
| `pkg check` | Verifies every tracked file's presence, mode, owner and `/nix/store` path | `daemonarchy-pkg verify` |
| `pkg autoremove` / `pkg clean` | Runs garbage collection on old generations and unreferenced `/nix/store` paths | `daemonarchy-pkg gc [--keep N]` |
| `pkg repos` / `pkg -vv` | Displays configured `DIST-001` sources, TLS CA bundle and trusted Ed25519 keys (`/etc/daemonarchy/repos.json`) | `daemonarchy-pkg repos` |
| `pkg stats` | Summarizes active generation, `/nix/store` path count, installed apps and tracked files | `daemonarchy-pkg generations` |
| `pkg update` | Prints a no-op note (`dnix` reads signed catalogs directly from sources on demand) | — |
| `pkg generations` / `pkg rollback [--to N]` | Lists system generations or atomically rolls back to an earlier generation | `daemonarchy-pkg generations` / `rollback` |

Global flags `-r <root>`, `-y`, `-n`, `-q`, `-v`, `-vv`, `--arch <arch>`, and compatibility no-op flags (`-o K=V`, `-N`, `-4`, `-6`, `-f`, `-U`) are accepted.

### Tests covering the shims

- `//system/farmd-cpp:make_shim_test`: C++ test suite covering target translation, `/usr/src` and `/usr/ports` `.daemonarchy-view` resolution, `//pkgs/kernel/core:kernel`, `upstream_build` and `//build/nix/world` install staging, `.bazelrc` `_build/` symlink prefixes, Ctrl-C cancellation, Ctrl-] detach and `make attach`.
- `//pkgs/sysutils/daemonarchy-pkg/dnix:pkg_test`: C++ test suite covering `daemonarchy-pkg`, `daemonarchy-pkg-helper`, Ed25519 verification, generation upgrades/rollbacks/GC, and the `pkg(8)` compatibility CLI (`info`, `list`, `info -e`, `info -l`, `which`, `query`, `check`, `stats`, `repos`, `autoremove`, `clean`, `delete`, `update`, `version`).
- `//tools/mkviews:mkviews_test`: end-to-end fixture and real-monorepo smoke test of C++ `mkviews` and the C++ `make` shim across `/usr/src` and `/usr/ports`.
