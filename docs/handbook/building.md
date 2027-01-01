# Building software, components and releases

Daemonarchy 1.7 is one source tree. The operating system, the kernel, the
base system, the drivers, the desktop and the third-party packages are all
Bazel packages in that tree. You build a component with `bazel`, or with
`farmctl build`, which shows you each package's steps and can run the work on
a farm. You build a release by asking `farmctl` to build one of three
manifests. The `make` and `pkg` commands are a way in for people who arrive
with FreeBSD habits. They translate the old verbs into the native commands
below, and they do not run a separate build.

This chapter covers the tree, building one component, finding components,
reading the output, building a release, scripting the results, and a table
that maps the FreeBSD habits you already have to the Daemonarchy commands.

---

## 1. The source tree

| Path | What it is |
| --- | --- |
| `/opt/daemonarchy` | The monorepo on an installed system. It is the authority for every build. |
| `/opt/daemonarchy/pkgs/<category>/<name>` | One component: a Bazel package, labelled `//pkgs/<category>/<name>`. |
| `/opt/daemonarchy/system/` | Native services and tools, such as `farmd`, `farmctl` and the C++ build driver. |
| `/opt/daemonarchy/build/` | Bazel rules (`build/rules/pkg.bzl`), the sysroot, the world member list and the closure rules. |
| `/opt/daemonarchy/profiles/` | The three manifests: `base`, `desktop`, `everything`. |
| `/usr/src`, `/usr/ports` | Optional views of `/opt/daemonarchy`. They are symlink trees, and they hold no build logic of their own. |

`/usr/src` and `/usr/ports` are made by `mkviews` from the monorepo. Their
root records the monorepo location, and each view directory points at the
matching package:

```sh
/usr/libexec/daemonarchy/mkviews --root /opt/daemonarchy --src /usr/src --ports /usr/ports
```

You can run `make` in either view. It resolves the view to the monorepo
package, so `cd /usr/src/bin/ls && make` builds `//pkgs/core/ls`. The build
itself always happens in `/opt/daemonarchy`.

A developer checkout can live anywhere. Pass `--repo DIR` to `farmctl` to
point it at the checkout.

`pkgs/INDEX` is generated from the tree. It lists every component as
`category/name` with its label and origin. Do not edit it by hand.

---

## 2. Build one component

### With Bazel

Run Bazel from the checkout. On FreeBSD, select the host platform with a
`--config`, so that the results of the two CPU types do not share a cache
entry:

```sh
cd /opt/daemonarchy
bazel build --config=freebsd-amd64 //pkgs/core/ls        # one component
bazel build --config=freebsd-amd64 //pkgs/core/ls:all    # all targets in the package
bazel test  --config=freebsd-amd64 //pkgs/archivers/gzip/...   # its tests
bazel query //pkgs/...                                   # list the targets
```

Use `--config=freebsd-aarch64` on an arm64 worker. Without a `--config` the
default is the Linux CI configuration, which is for controllers and portable
tests.

`.bazelrc` sets `--symlink_prefix=/`, so a build makes no `bazel-bin` link in
the checkout. Find an output with:

```sh
bazel cquery --output=files //pkgs/core/ls
bazel info bazel-bin
```

Bazel needs a large output base. Put it on a big disk with a startup option,
before the command:

```sh
bazel --output_user_root=/big/bazel-output build --disk_cache=/big/bazel-disk-cache \
  --config=freebsd-amd64 //pkgs/core/ls
```

### With `farmctl build`

`farmctl build [-v] //label...` builds the named labels on this host and shows
each package's steps as they happen:

```sh
farmctl build //pkgs/core/ls
farmctl build -v //pkgs/core/ls                          # also every line of Bazel and of the recipes
farmctl build //pkgs/core/ls --config=freebsd-amd64      # flags after the labels go to Bazel
```

- Arguments that are not labels and not `-v`, `--json` or `--farm` are passed
  to Bazel for both the query and the build.
- On FreeBSD, when no `--config` is given, `farmctl` adds
  `--config=freebsd-amd64` or `--config=freebsd-aarch64` to match the host.
- Before it builds, `farmctl` prints `farmctl: reading what ... is made of`
  while Bazel queries the dependencies. The count of packages comes from that
  query.

To run the same labels on the farm instead of this host, add `--farm`:

```sh
farmctl build --farm //pkgs/core/ls //pkgs/core/cat
farmctl build --farm --abis amd64 --report ~/rel/ls //pkgs/core/ls
```

With `--farm` (or `--config FILE`), the other options are those of
`farmctl build release`: `--abis`, `--commit`, `--report`, and the rest of
section 5. The labels become a target list built in the base manifest, with
no graph and no cache cleanup.

---

## 3. Find components

```sh
farmctl list PATTERN...          # glob match
farmctl list --all               # every component
farmctl list --long '//pkgs/devel/*'
farmctl list --kind nix_pkg qt6* # kind filter, also matches names and packages
farmctl list --all --json        # for scripts, see section 7
```

- `farmctl list` asks `bazel query` for the targets (`$BAZEL` selects the
  binary), so the list includes targets made by macros. Allow a minute on a
  large tree.
- A pattern that starts with `//` is a glob on the label, as in
  `//pkgs/devel/*`. Any other pattern is a glob on the component name or on
  its package path, so `qt6*` matches `qt6-base`.
- By default the list holds components: rules of the kinds `upstream_build`,
  `upstream_seed`, `daemonarchy_pkg`, `kmod_rule`, `port_build`, `nix_pkg`,
  `nix_install` and `data_install`, and the programs of `//pkgs` and
  `//system` (`cc_binary`, not tests). `--every-target` lists every rule.
  `--kind` implies `--every-target`.
- Output is one label per line. With `--long` each line carries a tab and the
  rule kind.
- The exit status is `0` when something matched, and `5` when nothing did.

Bazel itself also lists the graph: `bazel query 'deps(//pkgs/core/ls)'`.

### Select with an expression

A component's path is its only namespace. Everything else about it is an
attribute or a relation in the dependency graph, and one expression selects on
any of them. `farmctl list`, `farmctl build --select` and the fleet page's
Components and Graph pages read the same language.

```sh
farmctl list 'manifest(desktop) and not built(amd64)'
farmctl list 'rdeps(name(openssl*)) and license(*GPL*)'
farmctl list --graph 'deps(//pkgs/www/chromium:*)'
farmctl build --farm --abis amd64 --select 'path(pkgs/devel/*) and kind(upstream_build)'
```

A condition compares a property with a value:

| Operator | Meaning |
| --- | --- |
| `=` | is exactly |
| `!=` | is not (a component that records no such property counts as "is not") |
| `~=` | matches: a glob when the value has `*`, `?` or `[`, otherwise any part of it, whatever the case. There are no regular expressions |

The properties are `any` (name or path), `name`, `category` (`pkgs/devel`),
`kind`, `license`, `version`, `origin`, `label`, `path`, `manifest`
(`base` or `desktop`), `built` and `packaged` (`amd64` or `aarch64`),
`depends_on` (has a dependency, direct or not, matching the value) and
`depended_by` (something matching the value depends on it). `manifest`,
`built` and `packaged` take only `=` and `!=`.

```sh
farmctl list 'manifest = desktop and (category = pkgs/www or category = pkgs/net) and not name ~= lib'
farmctl list 'depends_on = openssl and license != Apache-2.0'
```

The functions below are shorthand for the same comparisons.

| Term | Selects |
| --- | --- |
| a bare glob | as above: `//...` on the label, else on the name or the package path |
| `path(G)` | the package path (`pkgs/devel/qt6-base`), or the label when `G` starts with `//` |
| `name(G)` | the target name |
| `kind(G)` | the rule kind, with or without a trailing ` rule` |
| `license(G)`, `version(G)`, `origin(G)` | what the package's `SOURCE.json` records; a component that records none matches no pattern |
| `manifest(base)`, `manifest(desktop)` | the manifest's roots and everything they depend on; `desktop` includes `base` |
| `deps(E)` | `E` and everything it depends on, as in `bazel query` |
| `rdeps(E)` | `E` and everything that depends on it |
| `built(ABI)` | recorded built by a release run (`amd64` or `aarch64`) |
| `packaged(ABI)` | its Nix package target is recorded built |

Terms combine with `and`, `or`, `not` and parentheses. `not` binds tightest,
then `and`, then `or`; two terms side by side mean `or`. Quote a pattern that
holds spaces or parentheses. An expression is at most 2000 characters and 100
terms; anything else is refused with the column of the fault.

`built()` and `packaged()` answer from every release ledger of this host. The
answer says how many targets only runs of other commits recorded: those may
have changed since. With no record at all the expression is an error, not an
empty list. A record says a run built the target, not that the shared cache
still holds it.

The first expression for a commit reads the whole build graph and takes a few
minutes; for a clean tree the result is kept in `~/.cache/farmctl`.

---

## 4. Reading the step output

`farmctl build` and the release runs print the same step records. A step is
the recipe phase of an `upstream_build` package, or the kind of action a
native rule has completed.

```
farmctl: reading what //pkgs/core/ls //pkgs/core/cat is made of
===> [1/14] //pkgs/core/ls:ls: fetch (3s)
===> [2/14] //pkgs/core/ls:ls: configure (12s)
===> [3/14] //pkgs/core/cat:cat: compile (41s)
===> [4/14] //pkgs/core/ls:ls: fetched (1m02s)
===> [5/14] //pkgs/core/ls:ls: done (2m05s)
---- 5/14 done; 2 running: //pkgs/core/cat:cat link 18s (hostA), //pkgs/x/y:y build 1m30s (hostB)
===> [6/14] //pkgs/x/y:y: FAILED in build (hostB, 2m40s)
farmctl: build failed; 6 packages ran their recipes
```

Reading the lines:

| Line | Meaning |
| --- | --- |
| `===> [n/N] LABEL: STEP (ELAPSED)` | Package LABEL has reached STEP. `n` counts finished labels and `N` is the total. `N` is `?` when the count is unknown. |
| `STEP` for `upstream_build` | `fetch`, `patch`, `configure`, `build`, `install`, `package`, or `done` for a recipe. |
| `STEP` for a native rule | An action kind: `compile`, `archive`, `link`, `generate`. Each kind is reported once per label. |
| `fetched` | The sources are present and the recipe has not begun. |
| `done` | The label finished. A label that was cached (nothing ran) is counted but not announced. |
| `FAILED in STEP` | The label failed while in that step. Its log is the next thing to read. |
| `(WORKER, ELAPSED)` | The worker that ran the step, when the build is on a farm, and the time since the step began. Times read `45s`, `2m05s` or `1h02m`. |
| `---- d/N done; k running: ...` | A summary, printed every 30 seconds. It lists the longest-running labels first. It is the one to ask about when a build is slow. |
| `farmctl: built; R packages ran their recipes (the rest were cached)` | The end. `R` counts the packages that actually ran. |
| `farmctl: build failed; ...` | The end on failure, with `unfinished when the build stopped: ...` when something was still running. The exit status is Bazel's. |

With `-v`, Bazel's own messages and the full output of each recipe are
printed too. Without it, `farmctl` prints only the lines that matter.

Release runs print the same `===>` lines, with the worker, and a `----` line
for what is running. Each release progress line per manifest and ABI reads:

```
base       amd64  ready 12, running 3, built 2363/2383, failed 0, blocked 0, waiting 0
  parallelism [amd64]: 12 chunks running (480 nodes), 9 ready nodes for 3 free slots, 7410 waiting; cores busy 31 of 48
```

`ready` is the nodes whose dependencies are all built. `waiting` is the
nodes that are still waiting on a dependency. When the ready count is smaller
than the free slots, the build is limited by the dependency graph. When it is
larger, the farm is the limit.

---

## 5. Build a release

A release is the result of three manifests in `profiles/`:

| Manifest | Contents | Gate |
| --- | --- | --- |
| `base` (`profiles/base.manifest.json`) | The console system: every member of `//:world`, the kernel, Nix, the installer, `farmd`, the shims and the developer tools. | blocking |
| `desktop` (`profiles/desktop.manifest.json`) | `base` plus the Hyprland desktop. | blocking |
| `everything` (`profiles/everything.manifest.json`) | `base`, `desktop`, and every buildable package that `.bazelignore` does not prune: each `upstream_build`, `daemonarchy_pkg` and `nix_pkg` target, so each port and its `_nix` pair. | advisory |

`base` and `desktop` are the release blockers. A release does not ship until
both build. `everything` is validation: its failures are reported and never
block. The manifest is generated, not edited. Regenerate it in the change that
adds or removes a package:

```sh
farmctl build everything-manifest --write
```

### The three commands

```sh
farmctl build world       # the base manifest      (also: farmctl world)
farmctl build ports       # the everything manifest (also: farmctl ports)
farmctl build release     # base and desktop at normal priority, everything behind them
```

`farmctl build release` runs `base` and `desktop` together, with one
deduplicated target set per ABI. `everything` runs on the same farm at a lower
farmd priority. It takes a worker slot only while the blockers have nothing
queued for that ABI, so it never delays them.

Each run does the following:

1. **Finds the farm.** The first of these is used: `--config FILE`,
   `$FARMCTL_FARM`, `~/.config/farmd/farm.json`, `fleet/farm.local.json` in the
   checkout. With none of them, the local `farmd` is a farm of one worker,
   reached at `$FARMD_ENDPOINT`, `/var/run/farmd/farmd.sock` or `127.0.0.1:7391`.
   A single host needs no configuration.
2. **Picks the commit.** `HEAD`, or `--commit REF`. A tree with uncommitted
   changes is refused when the commit is `HEAD`. Use `--allow-dirty` to build
   the commit anyway; your changes are then not in the build. Nothing is
   committed for you. Each worker receives the tree through the source shards
   and is checked for it before it gets work.
3. **Enumerates the targets** from the manifests, without Bazel on your
   machine. `--list` prints them per manifest and ABI and exits. `--targets FILE`
   (one label per line) replaces the manifests.
4. **Fans out** over the workers of each ABI in chunks of `--chunk` labels
   (default 100). A failing package never stops the others, because Bazel runs
   with `--keep_going`. `--fail-fast` stops at the first failed chunk instead.
5. **Reports** progress on stderr, a table on stdout, and with `--report` the
   JSON report.

### Options

| Option | Meaning |
| --- | --- |
| `--manifest NAME\|FILE` | Select manifests (repeatable). A FILE may `include` the shipped ones. |
| `--gate NAME=blocking\|advisory` | Change a manifest's gate. A manifest you name yourself is advisory unless you make it blocking here. |
| `--only PATTERN` | Build only matching labels (repeatable), for example `--only '//pkgs/core/*'`. |
| `--targets FILE` | Build the labels of FILE instead of a manifest's closure. |
| `--abis amd64,aarch64` | Default: the ABIs of the farm that the manifest supports. |
| `--commit REF`, `--allow-dirty` | Which commit to build; see step 2 above. |
| `--report FILE\|DIR` | Where the report goes. Default `~/.local/state/farmctl/build-COMMAND-COMMIT12.json`. A DIR keeps `release.json`, `release.ledger.jsonl`, `release.out` and `release.err` together. |
| `--resume REPORT\|LEDGER\|DIR` | Continue a run. See "Resume" below. |
| `--detach` | Run the whole command as a job on the local `farmd` and print its task ID. |
| `--supervise` | Restart the driver with `--resume` after a crash. See "Supervision" below. |
| `--graph-from FILE`, `--no-graph` | Use a saved dependency graph, or the flat label list. |
| `--list-graph`, `--why LABEL` | Print the graph's size, levels, ready set and roots, or the chain that pulls LABEL in. Build nothing. |
| `--verify-graph [--sample N]` | Check the graph against `bazel cquery` on a sample. Build nothing. |
| `--abi-graph` | Read each ABI's graph from `cquery` under its platform. Slower, cached per ABI. |
| `--pool` | Use the shared task pool, with `--pool-home`, `--pool-overcommit`, `--pool-claim-ttl` and `--pool-lease-ttl`. |
| `--chunk N`, `--retries N` | Labels per job (default 100), and infrastructure retries per chunk (default 2). |
| `--progress-interval S` | Seconds between progress lines (default 15). |
| `--no-background-everything` | Do not build `everything` behind the blockers (`release` only). |
| `--no-gc`, `--no-sync` | Skip the worker disk cleanup, or do not distribute the tree. |
| `--fleet-url URL`, `--fleet-token-file FILE`, `--no-progress` | Publish progress to the farmd-fleet page, or turn the progress snapshot off. |
| `--json` | Print the JSON report instead of the table. `--json-events` prints one record per line (section 7). |
| `--verbose`, `-v` | Show each recipe's output as it is written. |
| `--repo DIR` | The checkout. |

### Gates and exit status

`0` every selected manifest built. `1` a blocking manifest failed, or the build
could not run: no workers, no tree, or an unknown manifest. `2` a usage error or
a dirty tree. `3` only advisory manifests failed, and the blockers passed
(`release_blockers_passed` is true in the JSON). `130` cancelled. If both a
blocker and `everything` fail, the status is `1` and both are in the report.

`farmctl build ports --gate everything=blocking` makes the all-ports build fail
the command. A `--targets` list is blocking for `world` and `release`, and
advisory for `ports`.

### Reading the result

```
MANIFEST     GATE      ABI      STATUS       TARGETS    BUILT  FAILED  PENDING
base         blocking  amd64    ok              2363     2363       0        0
desktop      blocking  amd64    ok              2383     2383       0        0
everything   advisory  amd64    FAILED          3126     3120       1        5
  FAILED everything/amd64 //pkgs/x/y:y  (worker builder-1, task 8f3a...)
```

- **FAILED** lists each failing label with its worker and farmd task. The log
  is `farmctl --endpoint <that worker's farmd> task logs ID`.
- **PENDING** are labels that were neither built nor named as failing. They are
  the rest of a failed chunk, or what a cancelled run left. `--resume` builds
  them again.
- A failing root lists what it blocks, as in
  `FAILED //pkgs/ftp/curl:curl (aarch64) blocks 143 labels`. Nodes above a
  failure are not started, so one root cause gives one failure, not hundreds.

### Reports

The JSON report (`--report`, schema `daemonarchy-release-build/1`) holds the
commit, the farm (the workers used, excluded and away), `cache.hit_rate` when
the cache serves metrics, `complete`, `release_blockers_passed`, and per
manifest its `name`, `gate`, `status`, `unbuilt_refs`, and per ABI the
`targets`, `built`, `failed` (label, worker, task, log), `pending` and
`blocked`.

`farmctl build world --resume report.json` rebuilds what failed.

### Resume

```sh
farmctl build release --report ~/rel/1.7.0-rc1 --detach      # first run
farmctl build release --resume ~/rel/1.7.0-rc1 --detach      # after a kill or a reboot
```

Every run keeps three things together: an append-only ledger
(`FILE.ledger.jsonl`, one JSON object per line, written as each event
happens), a report snapshot rewritten at each progress interval and when
SIGINT or SIGTERM arrives, and, with `--report DIR`, the logs. `--resume`
reads the ledger, marks the nodes it records as built on the same commit as
built, and appends to the same files. A node recorded as failed or blocked is
built again. If the commit differs, every node is scheduled again, and the
remote cache answers for what did not change.

A report with no ledger beside it rebuilds only what failed or was left
unfinished. `--resume` takes the manifests of the ledger's last `run_start`;
give `--targets FILE` again if the run used one.

### Detach and supervision

- `--detach` submits the build as a job on the local `farmd`, so it outlives
  your terminal. Follow it with `farmctl task attach ID`. Ctrl-C there cancels
  the job, and the detach key leaves it running. The job runs as the user of
  that `farmd`, so the checkout and the farm configuration must be readable
  by that user.
- Without `--detach`, Ctrl-C cancels every submitted task, writes the partial
  report, and exits `130`.
- `--supervise` runs the driver as a child and starts it again with
  `--resume DIR` after a crash, up to `--max-restarts N` (default 10) within an
  hour. A result is never retried. Put the supervisor in a user service with
  `Restart=on-failure` to survive a reboot of the control host. Its
  `supervisor.log` records each restart.

```sh
farmctl build release --supervise --report ~/rel/1.7.0-rc1/ --manifest base
```

### Progress and disk

- The progress snapshot is written to `$FARM_PROGRESS_DIR` (default
  `~/.local/state/farmd/progress`) as `RUN_ID.json`. With `--report DIR` it is
  also `DIR/release.progress.json`.
- A worker with disk use of 0.92 or more gets no chunk. Its output bases are
  cleaned in the background. `farmctl farm gc --dry-run` shows what a cleanup
  would remove, on every worker. `farmctl farm gc --max-age 7200 --keep-recent 2`
  removes output bases that nothing running names and that are older than the
  age.
- A warm world build with the shared cache populated takes about 9 minutes on
  amd64 and 13 minutes on aarch64 on the seven-worker farm. A cold build takes
  hours.

---

## 6. Using `make` and `pkg` as a way in

The `make` shim (`/usr/bin/make`) reads no Makefile. It maps the verb to the
native command and runs it as a `farmd` job on the host, with `make attach`
to rejoin it. `-f` and `-V` are not supported: use `bazel query` and
`bazel cquery`. The mapping is in [make and pkg shims](../make-pkg-shims.md).
The main rows are the ones in section 8.

`make installworld DESTDIR=/mnt` copies the staged world. It builds nothing.

---

## 7. Scripts and JSON

- `farmctl --json list ...` prints a single object:
  `{"count": N, "components": [{"label", "package", "name", "kind"}, ...]}`.
- `farmctl build --json //label...` prints one record per line on stdout, and
  Bazel's own messages go to stderr. The records are `step` (`label`, `step`,
  `worker`, `elapsed_s`, `done`, `total`), `fetched`, `done`, `failed`,
  `running` (with the running labels), and `output` when `-v` is given. The
  last line is `{"event":"result","ok":...,"exit_status":...,"ran":...,"done":...}`.
- `farmctl build release --json` prints only the final JSON report.
  `farmctl build release --json-events` prints the records instead.
```sh
farmctl build --json //pkgs/core/ls | jq -c 'select(.event=="failed")'
farmctl build release --json-events --report ~/rel/x | jq -c 'select(.event=="failed")'
```

Check the exit status before trusting a result. For a release it is the
table above; for `farmctl build //label` it is Bazel's.

---

## 8. FreeBSD habit to Daemonarchy command

| FreeBSD habit | Daemonarchy command |
| --- | --- |
| `cd /usr/src && make buildworld` | `farmctl build world` (one host: `bazel build --config=freebsd-amd64 //:world`) |
| `cd /usr/src && make` (no target) | `bazel build --config=freebsd-amd64 //:world` |
| `cd /usr/src && make buildkernel` | `bazel build --config=freebsd-amd64 //pkgs/kernel/core:kernel` |
| `cd /usr/src && make installkernel DESTDIR=/mnt` | copies the staged kernel and modules to `/mnt/boot/kernel/` |
| `cd /usr/src && make installworld DESTDIR=/mnt` | copies the staged world; builds nothing |
| `cd /usr/src/bin/ls && make` | `bazel build //pkgs/core/ls:all` |
| `cd /usr/src/bin/ls && make test` | `bazel test //pkgs/core/ls:all` |
| `cd /usr/src/bin && make` | `bazel build //pkgs/core/...` |
| `cd /usr/ports/ftp/curl && make` | `bazel build --config=freebsd-amd64 //pkgs/ftp/curl:curl` |
| `cd /usr/ports && make build-all` | `farmctl build ports` |
| `poudriere bulk -a` | `farmctl build ports` |
| `make universe`, `tinderbox`, `buildenv`, `distribution` | `farmctl build release` |
| `make -j8` / `make -k` | `bazel build --jobs=8 --keep_going ...` |
| `make MAKEOBJDIRPREFIX=/obj` | `bazel build --symlink_prefix=/obj/bazel- ...` |
| `make clean` / `make cleandir` | `bazel clean` / `bazel clean --expunge` |
| `make search key=curl` | `daemonarchy-pkg search curl` |
| `make deinstall` | `daemonarchy-pkg remove NAME` |
| `make -V VAR`, `make -f FILE` | `bazel query` / `bazel cquery` (not supported by the shim) |
| `make attach` | `farmctl task attach ID` |
| `make buildworld` on a farm of workers | `farmctl build world --report ~/rel/base` |
| one component, built on the farm | `farmctl build --farm //pkgs/ftp/curl:curl` |

---

## See also

- [Release builds on your farm](../release-builds.md): the full reference for
  options, ledger, exit statuses and scheduling.
- [Building with Bazel](../build-with-bazel.md): sysroot, platforms and
  troubleshooting.
- [Hacking on Daemonarchy](../../HACKING.md): development workflow and tests.
- [Make and pkg shims](../make-pkg-shims.md): every mapped verb.
