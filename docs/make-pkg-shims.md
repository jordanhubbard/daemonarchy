# The planned 1.7 `make` and `pkg` shims

Daemonarchy 1.7 has no `make` and no FreeBSD `pkg` internally: the build is Bazel and packages are Nix packages.
Two small shims keep muscle memory working. They are for users at a terminal; nothing in the product,
its tests or its release process calls them.

- `/usr/bin/make` ([`system/farmd-cpp/make_shim.cpp`](../system/farmd-cpp/make_shim.cpp), a C++ binary) turns a
  conventional target into one `bazel` job (or a `cp`/`mkdir` job for the install copies) on this host's farmd: it blocks and
  streams the output, Ctrl-C cancels the job and waits for farmd, the detach key (Ctrl-]) leaves it running and `make attach [ID]`
  rejoins it (see [farm-service](roadmap/farm-service.md#the-make-shim)). It replaces the earlier shell script. A host whose farmd is
  not running gets "unreachable" and exit 4.
- `/usr/sbin/pkg` ([`overlay-1.7/usr/sbin/pkg`](../overlay-1.7/usr/sbin/pkg)) turns a `pkg` verb into one Nix
  command on the system profile.

The `make` table below is tested by `//system/farmd-cpp:make_shim_test` (the commands through `make -n` and through real jobs
with a stand-in `bazel`); the `pkg` shim is tested without network or root by `tests/make-pkg-shims.sh`, which puts recording mocks
of the Nix commands on `PATH`. The 1.6 series keeps FreeBSD's `make` and `pkg` and is untouched.

## Rules

1. One command line maps to one Bazel or Nix operation (a command that lists several targets runs them in order and
   stops at the first failure; `install` and `installworld` add a plain `cp -R`).
2. No Makefile is read and no make variable is evaluated. `-f` and `-V` are refused. Only `DESTDIR` and
   `MAKEOBJDIRPREFIX` are understood; any other `VAR=value` is ignored with a one-line notice.
3. Anything with no equivalent prints one line saying so and exits non-zero (`make`: 2, `pkg`: 1).
4. `make -n` prints the command and runs nothing.

## `make`

The shim works in the directory it is run in (or `-C dir`) and lets Bazel find the workspace. Targets given as `:name`
are relative to that directory's package.

| Command | Runs |
| --- | --- |
| `make buildworld`, `make world` | `bazel build //:world` |
| `make installworld DESTDIR=d` | `cp -R <workspace>/bazel-bin/world/. d/` (see below) |
| `make buildkernel` | `bazel query //sys:kernel`, then `bazel build //sys:kernel`; if the query fails, prints `no kernel target (//sys:kernel) in this tree yet` and exits 1 |
| `make installkernel DESTDIR=d` | the same query, then `cp -R <workspace>/bazel-bin/sys/kernel/. d/boot/kernel/` |
| `make`, `make all` (in a component or port directory) | `bazel build :all` |
| `make check`, `make test` | `bazel test :all` |
| `make package` (in a port directory) | `bazel build :pkg` (the port's package contents) |
| `make install DESTDIR=d` in a src component directory such as `bin/ls` | `bazel build //nix:bin_ls`, then `cp -R <workspace>/bazel-bin/nix/bin_ls/. d/` of its `files/` tree |
| `make install DESTDIR=d` in a port directory (workspace has `bazel/ports.list`) | `bazel build :pkg`, then `cp -R <workspace>/bazel-bin/<cat>/<port>/pkg.root/. d/` |
| `make clean` | `bazel clean` |
| `make cleandir`, `make distclean` | `bazel clean --expunge` |
| `make obj`, `make depend`, `make cleandepend` | nothing; prints that there is nothing to do |
| `make -C dir TARGET` | the same, run in `dir` |
| `make -jN`, `make -j N` | adds `--jobs=N` to a `bazel build` or `bazel test` |
| `make -k` | adds `--keep_going` |
| `make MAKEOBJDIRPREFIX=p` | adds `--symlink_prefix=p/bazel-`, so `bazel-bin` is `p/bazel-bin`; the install copies read it from there |
| `make DESTDIR=d` | the destination of the copying targets (default: `/`) |
| `make -n` | prints the command instead of running it |
| `make -s`, `-B`, `-i` | accepted and ignored |

### What the copies do and do not do

`installworld` copies the `//:world` tree, which is shaped like `/usr/obj` (`usr/src/<machine>/<dir>/<file>`), onto
`DESTDIR` as it is. It does not lay out an installed system. To install a system layout with the real modes and the
links of every package, use `bazel build //nix:world` and then `sh nix/install-world.sh bazel-bin/nix/world.nix DESTDIR`
from the src tree (with `NO_NIX=1` on a host without Nix).

`make install` for a component copies the `files/` tree of its `nix_install` package. Those files carry the Nix store
modes (setuid and write bits off), and the hard and symbolic links listed in `install.list` are not made. The same
package installed through Nix (`pkg install`) or through `install-world.sh` has both.

### No equivalent

`make -V` and `make -f` (Makefiles are not read and make variables are not evaluated), `make buildenv`, `make
universe`, `make tinderbox`, `make toolchain`, `make distribution`, `make reinstall`, `make fetch`, `make
config`, port variables such as `make PKG_VERSION`, `make deinstall`, and any other target. In a port directory
`make clean` cleans the whole Bazel output, not that port. Anything beyond the table is `bazel query`,
`bazel build` or `bazel run` typed directly.

## `pkg`

The shim operates on the system profile, `/nix/var/nix/profiles/default` (override with `DAEMONARCHY_PROFILE`).
Package names are resolved by the name map `/usr/share/daemonarchy/pkg-names.tsv` (`DAEMONARCHY_PKG_NAMES`) against
the package set `/usr/share/daemonarchy/packages.nix` (`DAEMONARCHY_PKG_SET`, the `world.nix` the build emits). The
map is generated, not written by hand:

```
scripts/gen-pkg-names.py --src <daemonarchy-src checkout> --ports <daemonarchy-ports checkout> > pkg-names.tsv
```

Each row is a name, a Nix attribute, a package name and a version. A src component `bin/ls` is `bin-ls`, `bin/ls` and
(if no port claims it) `ls`, attribute `bin_ls`; a port `devel/libffi` is `devel/libffi` and `libffi`, attribute
`devel_libffi`. The attribute convention (directory with `/` replaced by `_`) is the one `//nix:components.bzl` uses
for src; ports are assumed to follow it, and the map is regenerated when they gain their own Nix packages.

| Command | Runs (P is `-p <profile>`, S is `-f <package set>`) |
| --- | --- |
| `pkg install [-y] name...` | `nix-env P S -iA attr...` |
| `pkg install -n name...` | `nix-env P S --dry-run -iA attr...` |
| `pkg add path` (a store path or directory) | `nix-env P -i path` |
| `pkg add file` (a closure export) | `nix-store --import < file` (imports; `pkg install` then activates) |
| `pkg remove [-y] name...`, `pkg delete name...` | `nix-env P -e pname...` |
| `pkg list` | `nix-env P -q` |
| `pkg info` | `nix-env P -q` |
| `pkg info name`, `pkg info -e name` | `nix-env P -q --out-path pname`; non-zero exit if it is not installed, `-e` prints nothing |
| `pkg info -l name` | reads the package's `nix-support/install-manifest` and prints the installed paths |
| `pkg search term` | `nix-env S -qa --description '*term*'` |
| `pkg which /path` | lists `nix-env P -q --out-path` and finds the package whose `install-manifest` (or Bazel's `install.list`) holds the path; prints `/path was installed by package name`, exit 1 if none |
| `pkg update` | `nix-channel --update` |
| `pkg upgrade [-n]` | `nix-env P S [--dry-run] -u` |
| `pkg autoremove` | `nix-collect-garbage` |
| `pkg check` | `nix-store --verify --check-contents` |
| `pkg clean` | `nix-env P --delete-generations old` |
| `pkg version` | `nix-env P S -qc` |

`-y`, `-q`, `-f`, `-U`, `-a`, `-A`, `-x`, `-g` and `-s` are accepted and ignored (Nix does not prompt, and there is no
catalogue to force). Any other option, such as `-r rootdir`, is refused.

### Differences users will notice

- There is no ABI, origin or `FreeBSD_version` annotation, so `pkg query` has no equivalent (`pkg info` shows Nix
  names). The installer's `pkg -r target fetch`, `repo`, `rquery`, `bootstrap`, `lock`, `audit`, `stats` and `create`
  are not provided; see the [shim contract](roadmap/pkg-shim-contract.md) for what the installer needs from them.
- Installing a package does not install FreeBSD dependencies; Nix closures are computed from the ELF files
  (`//nix:world`), so a package brings its closure.
- `autoremove` is a garbage collection of every store path no profile or generation uses, not a dependency walk, and
  `clean` drops old profile generations; run `autoremove` after it to free the space.
- `pkg update` refreshes Nix channels; the package set itself is a file shipped with the image.
- The 1.6 series keeps its own `pkg`; these shims exist only in the planned 1.7 images.
