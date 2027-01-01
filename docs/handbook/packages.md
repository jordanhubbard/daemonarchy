# Packages, upgrades and rollback

Daemonarchy 1.7 replaces the FreeBSD package database with Nix store paths,
signed distribution sets and system generations. If you know `pkg(8)`, the
verbs will look familiar, but the things they act on are different: nothing is
recorded in `/var/db/pkg`, and every change to the system is a new, complete
generation that you can switch back to.

This chapter covers the model, the two front ends (`daemonarchy-pkg` and the
`pkg` shim), repositories and trusted keys, package sources, upgrades and
rollback, garbage collection, and troubleshooting. The design records behind it
are [dnix](../roadmap/dnix.md), [distribution format](../roadmap/distribution-format.md),
the [Nix installer](../roadmap/nix-installer.md) and the
[pkg shim contract](../roadmap/pkg-shim-contract.md). The `make` and `pkg`
compatibility layer is described in [make and pkg shims](../make-pkg-shims.md).

## The model

**Store paths.** Every package file lives once, under `/nix/store`, at a path
named by a hash of its contents and its name (`<hash>-<name>-<version>`). Store
paths are read-only: files are `0444` or `0555`, directories `0555`. Two
generations that share a package share its store path, so nothing is copied
twice.

**Signed sets.** Packages are distributed in sets in the DIST-001 format: a
path manifest per set, and the file data cut into zstd-compressed chunks, each
named by its SHA-256. A set's manifest is signed with Ed25519 over
`daemonarchy-dist-set/1 <digest>`, and every store path in it is covered by a
Nix-style signature over its fingerprint. A client unpacks a set only after every
chunk and every NAR hash matches, and after the signature verifies against a
trusted key. Nothing is written into `/nix/store` until then.

**Catalog.** A source offers installable applications in `apps.json`
(`daemonarchy-apps/1`): name, title, comment, category, version, size, the set
that carries it, and the applications it requires. The catalog is signed over
`daemonarchy-dist-apps/1 <digest>`. A catalog that is unsigned, signed by an
untrusted key, edited after signing, built for another architecture, or that
names a requirement it does not list is refused. A catalog only points at sets;
each set is still fetched by digest and must carry its own valid signature, so a
forged catalog can offer a signed set and nothing else.

**Generations.** The system's package state is a sequence of generations.
Generation `N` is the store directory `/nix/store/<hash>-daemonarchy-system-<profile>`,
linked from `nix/var/nix/profiles/system-N-link` under the root, with
`system` pointing at the current one. A generation directory holds:

- `nix-support/set-digest`, the digest of the first set;
- `nix-support/paths`, one store path per line;
- `nix-support/sets`, one line per set: its digest and the packages it brought;
- `nix-support/set-names`, the name and version of each application set.

An application is the set of that name added to the current generation. Install,
remove, upgrade and rollback are therefore operations on generations: each one
produces a complete new generation, or it produces nothing. The same sets and
profile always give the same generation number, so removing an application
returns you to the generation that had exactly the remaining sets.

**Records.** What is on disk is tracked under `var/db/daemonarchy/nix-install/`:
`closure` (the store paths of the current generation), `files` (one record per
installed file, with its store path and mode), and `owners` (the owner and group
that a package's `o` rows ask for). These follow the current generation.
`daemonarchy-pkg verify` checks them against the tree.

**The first set.** The set the installer laid down names the boot entry, so the
client refuses to remove or upgrade it. A package that would install below
`boot/` is refused unless the operator passes `--allow-boot` to the lower-level
`dnix` tool. Boot entries belong to the installer.

## daemonarchy-pkg and the pkg shim

`daemonarchy-pkg` is the command. `/usr/bin/pkg` is a link to the same binary;
when it is run as `pkg`, it answers the `pkg(8)` verbs described below and
refuses anything else with a message naming `daemonarchy-pkg`. A lower-level
`dnix_cli` (linked as `dnix`) exposes the generation verbs without the catalog
and the plan logic. Use `daemonarchy-pkg` in daily work.

Read-only verbs need no privilege. Changing the system needs root, for example
`doas daemonarchy-pkg install NAME`, or another root with `--root R`.

### Searching and inspecting

```sh
daemonarchy-pkg search editor            # ranked: exact name, prefix, substring, then comment and category
daemonarchy-pkg list                     # what the sources offer
daemonarchy-pkg list --installed         # what the current generation has
daemonarchy-pkg info NAME                # version, kind, requirements, download and installed size
daemonarchy-pkg info NAME --json
```

Every verb accepts `--json`.

### Planning, installing, removing, upgrading

Every change is first computed as a plan. A plan lists the items (install,
upgrade or remove, with requirements ahead of the packages that need them), their
sizes from the catalog, the generation and catalog digest it was made for, and an
identity: the SHA-256 of that description.

```sh
daemonarchy-pkg plan install NAME...     # the dry run, with its identity; changes nothing
daemonarchy-pkg install -n NAME...       # show the plan and stop
daemonarchy-pkg install NAME...          # show the plan, then ask on a terminal
daemonarchy-pkg install -y NAME...       # run without asking
daemonarchy-pkg remove NAME...
daemonarchy-pkg upgrade [NAME...]        # all installed applications when no name is given
```

A run is refused when a requirement of the target is missing, when removal would
break an installed application that requires it, when an application is already
installed at another version (use `upgrade`), and when a set would claim a file
the system already owns. A refused run leaves the system unchanged. Each run
produces exactly one new generation.

Without `-y`, a run needs a terminal to confirm; without one it stops with
"not a terminal: say -y to run the plan". Scripts pass `-y`.

### Integrity and lookup

```sh
doas daemonarchy-pkg verify              # prints each problem, or "ok: the install is whole"
```

`verify` checks every recorded file for presence, mode and (as root) owner, and
checks that each recorded store path exists.

### Generations and rollback

```sh
daemonarchy-pkg generations              # each generation, its current marker, and its sets
doas daemonarchy-pkg rollback            # make the generation before the current one current
doas daemonarchy-pkg rollback --to N     # make generation N current
```

A rollback is also a new switch, not an edit: the files that leave the system
and the files that arrive are the difference between the two generations. A
failed switch removes what it placed and leaves the current generation as it
was.

### Garbage collection

```sh
doas daemonarchy-pkg gc                  # keep the newest 3 generations, plus the current one
doas daemonarchy-pkg gc --keep N
```

`gc` drops every generation except the newest `N` and the current one, then
removes each store path that no kept generation needs. It refuses to run on a
root that has no generation. A generation removed by `gc` cannot be rolled back
to until its set is unpacked again; its packages return to the store from the
sources.

### Running through farmd

On a running system, a change to the system (install, remove, upgrade, rollback
and gc) is a job on the local `farmd` (`/var/run/farmd/farmd.sock`), run as root
by the fixed `dinst-pkg` task kind. The command blocks and streams the job's log.
Ctrl-C cancels the job and waits for it to settle. The detach key (Ctrl-] by
default, or `--detach-key ^X`) leaves the job running. `pkg attach [ID]` or
`daemonarchy-pkg attach [ID]` rejoins it, and with no ID the newest pkg job.
Read-only verbs never need farmd. A `--root` pointing elsewhere runs directly.

Exit status: `0` done, `1` failed, `2` usage, `3` refused (the plan changed or
there was nothing to do), `4` a signature is missing, `5` the sources could not
be read. For `3`, `4` and `5` nothing has changed.

## Repositories and trusted keys

Sources and keys live in `/etc/daemonarchy/repos.json` (`daemonarchy-repos/1`):

```json
{
  "sources": ["https://packages.example/daemonarchy/1.7/amd64"],
  "keys": ["release-1.7:BASE64-PUBLIC-KEY"],
  "allow_unsigned_dev": false,
  "cafile": "/etc/ssl/cert.pem"
}
```

The file holds public keys only. No private key is read or written on the
system. `keys` are named `name:base64` Ed25519 public keys. When the file is
absent, the keys are the `trusted-public-keys` line of `/etc/nix/nix.conf`, which
the installer writes, and there are no sources.

`--from SRC` (repeatable) replaces the configured sources, and `--key NAME:B64`
adds a key, both for one command. `--cafile F` names the trust anchors for https
sources. `--allow-unsigned-dev` accepts unsigned sets and catalogs, for
development only; the default refuses them.

```sh
daemonarchy-pkg repos                    # sources, trusted keys, cafile, unsigned policy
daemonarchy-pkg repos --json
pkg -vv                                  # the same, through the shim
```

The privileged side reads `repos.json` only when root owns it and neither group
nor others can write it or its directory. As root the helper never accepts
`--root`, `--config` or `--arch`; root never loads a file a user names.

### Adding or rotating a key

Add the new public key to `keys` before the source that it signs is used. Remove
the old key once nothing is signed with it. A key is checked by its name and its
bytes: a set signed by a key that is not listed is refused with exit `4`. Keys
are published through a trusted release channel; verify the key's fingerprint
there before adding it.

## Package sources and peer caches

A source is either a directory holding the DIST-001 layout, or an `http://` or
`https://` base URL serving the same layout. Sources are tried in order. For each
object, the client takes the first source that has it. A missing object (404 or
410) moves on to the next source. Any other failure counts as a strike against
that source. Every object is checked by its digest and every manifest by its
signature, so the transport is never trusted.

HTTP sources use HTTP/1.1 with a 30 second timeout and at most three redirects.
Redirects never go from https to http, and URLs carry no credentials. The client
verifies the server certificate and the host name (or address) against `cafile`
on every platform, with TLS 1.2 or later.

A **peer cache** is any host that serves the DIST-001 layout over http or https,
for example a machine that already has a set. Peers are either named by URL in
`sources`, or found with the `discover` entry. `discover` browses the local link
for `_daemonarchy-cache._tcp` services, keeps the nearest peers first, and
places them ahead of the origin. A peer that is slow past a short fixed timeout
is skipped, and the origin serves the object. A peer never changes what is
installed: one that returns wrong bytes fails the digest check, is dropped for
that run, and the client falls back to the next source.

```sh
doas daemonarchy-pkg install -y --from https://cache.example/daemonarchy/1.7/amd64 NAME
```

## Upgrades

Upgrading an application is one operation: `daemonarchy-pkg upgrade` reads the
current catalog, plans the newer versions of the installed applications and
their requirements, and makes one generation with them. Removing the old sets
does not delete their files until the new generation is current.

A system upgrade is a new generation of the system profile: its sets replace the
ones that changed and the rest carry over, with the same check and the same
switch as an application upgrade. The boot entry for the new generation is
written by the installer path. The client does not change the first set.

If an upgrade fails, the current generation is unchanged. Recover with
`rollback` only when a generation was made and then made current; a failed
switch needs nothing.

## Rolling back

Every generation kept by `gc` is a complete description of the system. To go
back:

```sh
daemonarchy-pkg generations              # find the generation you want
doas daemonarchy-pkg rollback --to 7
daemonarchy-pkg verify
```

The switch is atomic: the system is either at the old generation or the new one,
never between them. Rollback needs the store paths of the target generation.
Those are present while the generation is kept by `gc`; after `gc` removes
them, unpack the set again with `daemonarchy-pkg install` before rolling back.

## The pkg habit to Daemonarchy command

| `pkg(8)` habit | Daemonarchy command |
| --- | --- |
| `pkg install [-y] [-n] NAME...` | `daemonarchy-pkg install [-y] [-n] NAME...` (or the `pkg` shim, same flags) |
| `pkg delete [-y] [-n] NAME...` / `pkg remove` | `daemonarchy-pkg remove NAME...` (shim: `pkg delete`) |
| `pkg upgrade [-y] [-n] [NAME...]` | `daemonarchy-pkg upgrade [NAME...]` |
| `pkg search WORDS...` | `daemonarchy-pkg search WORDS...` |
| `pkg info NAME` | `daemonarchy-pkg info NAME` |
| `pkg info` (no name) / `pkg list` | `daemonarchy-pkg list --installed` |
| `pkg info -e NAME` | `pkg info -e NAME` (exit status only, shim) |
| `pkg info -l NAME` | `pkg info -l NAME` (shim: the files the package installed) |
| `pkg which PATH` | `pkg which PATH` (shim: the package that installed the file) |
| `pkg query '%n-%v' NAME` | `pkg query '%n-%v' NAME` (shim; `%n` and `%v` only) |
| `pkg check` | `daemonarchy-pkg verify` |
| `pkg autoremove` / `pkg clean` | `daemonarchy-pkg gc [--keep N]` |
| `pkg repos` / `pkg -vv` | `daemonarchy-pkg repos` |
| `pkg stats` | `pkg stats` (shim); `daemonarchy-pkg generations` |
| `pkg update` | nothing to do: the catalog is read from the sources on each run |
| `pkg generations` | `daemonarchy-pkg generations` |
| `pkg rollback [--to N]` | `daemonarchy-pkg rollback [--to N]` |
| `pkg -r ROOT ...` | `daemonarchy-pkg --root ROOT ...` |
| `pkg -n ...` | `daemonarchy-pkg ... -n` (plan only) |
| `pkg -o K=V`, `-N`, `-4`, `-6`, `-f`, `-U` | accepted by the shim, no effect |
| `pkg fetch`, `pkg repo`, `pkg query -F FILE` | not supported: the builder's verbs. The shim fails and names `daemonarchy-pkg` |

`pkg` accepts `-q` for quiet output. The shim's `pkg -h` lists the verbs it
answers.

## Troubleshooting

**`signature` refusal, exit 4.** The set or catalog is unsigned, signed by a key
that is not in `daemonarchy-pkg repos`, or altered since it was signed. Check
that the key is listed and that the source is the one you meant. Do not use
`--allow-unsigned-dev` on a system that installs release sets.

**Exit 3, "the plan is not the one that was approved".** The catalog or the
generation changed between the plan and the run. Run `daemonarchy-pkg plan` again,
review it, and run it again.

**Exit 5, the sources could not be read.** Run `daemonarchy-pkg repos` and check
the sources, the `cafile` for https, and that the host resolves. A 404 for every
source means the set or catalog is not published there for this architecture.

**"nothing to do" or "is not installed".** The name is not in the catalog for
this architecture, or it is already in the current generation. Use
`daemonarchy-pkg list --installed`.

**"farmd is not running on this host".** Mutating commands run as farmd jobs on
the running system. Start farmd, then run the command again. A command with
`--root` pointing elsewhere does not use farmd.

**"verify" reports a missing file or a wrong mode.** The tree was changed outside
the package manager. Restore it from the store: a generation's files are the
store paths listed in its `nix-support/paths`.

**Rollback says a store path is missing.** `gc` removed it. Unpack the set of the
target generation again with `daemonarchy-pkg install` of its applications, then
roll back.

**"not supported by the dnix shim".** The verb belongs to the builder, or to a
`pkg(8)` feature with no Nix equivalent (`repo`, `fetch`, `rquery`,
`query -F`). Use the `daemonarchy-pkg` verb in the table above.

**`which` reports "was not found in the database".** The path is not owned by an
installed package, or the generation records are out of date. Run
`daemonarchy-pkg verify` first.

**`--json` output for scripts.** Parse with `daemonarchy-pkg <verb> --json` and
check the exit status. Exit `3`, `4` and `5` mean nothing was changed.
