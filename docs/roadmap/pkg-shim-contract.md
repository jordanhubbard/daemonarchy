# The `pkg` shim contract for NIX-001

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goal NIX-001
- **Completion / archival evidence:** pending. This lists what the repository asks of `pkg` today, so a Nix-backed `pkg` shim can be specified and tested against it. The shim is now `daemonarchy-pkg` (`pkgs/sysutils/daemonarchy-pkg`, `usr/bin/pkg` in `//:world`, mutating verbs as `dinst-pkg` farmd jobs, see [local jobs through farmd](local-jobs-through-farmd.md)); the earlier shell shim `overlay-1.7/usr/sbin/pkg` is not packaged and is slated for removal (it is deleted on the unmerged branch `review/1.7-architecture-shims-and-consolidation`, which also removes `tests/make-pkg-shims.sh`); the builder-side verbs (`repo`, `query -F`) and the installer's `-r` flow are not covered by it.
- **Implemented (INSTALL-001, [dnix](dnix.md)):** the user and script verbs of part 4: `install`, `delete`/`remove`, `upgrade`, `search`, `info` (`-e`), `query %n %v %n-%v`, `update`, `version`, over the Nix client; every other verb fails with a message.
- **Method:** a search of the installer (`overlay/`), `build-iso.sh`, `live-post.sh`, `pkg-repo.sh` and `scripts/` at `origin/main` on 2026-12-16 for `pkg` command lines. It is a count of call sites, not a line-by-line audit; the graphical package manager (`daemonarchy-pkg gui`) and the test fixtures were not read.

## What calls `pkg`, by verb

| Verb | Call sites | Where |
| --- | --- | --- |
| `query` | 21 | Mostly `pkg query -F <file.pkg> '<format>'`: build and check scripts reading a package archive. A few runtime lookups (`pkg query %v nvidia-driver`). |
| `repo` | 17 | `pkg repo -q <dir> [<signing key>]`: builds the signed catalogue of a feed or of the ISO's package set. |
| `install` | 16 | The installer's target installs, `install -n` to plan, and `install -y`. |
| `fetch` | 7 | `fetch -d -y` into the target, with a progress pipe. |
| `update`, `info`, `upgrade`, `version`, `delete`, `bootstrap` | 4, 3, 2, 1, 1, 1 | Catalogue refresh (`update -f`), `info -e` existence checks, and a few maintenance commands. |

## The contract, in four parts

### 1. Reading a package file (`pkg query -F <file>`)

Used by `build-iso.sh`, `pkg-repo.sh`, `check-*.sh` and `build-release-packages.sh` to ask an archive about itself. The formats in use are:

| Format | Meaning | Used for |
| --- | --- | --- |
| `%n`, `%v`, `%n-%v` | name, version | feed checks, release notes |
| `%o` | port origin | install-resolution check, `pkg-repo.sh` |
| `%q` | ABI string | GPU package checks |
| `%Fp` | files in the package | checking that a kernel module (`/boot/modules/*.ko`) is present |
| `%dn` | dependency names | finding the live Python version from the `omarchy` package |
| `%U` | the package's checksum or uid field | `build-iso.sh` (I did not confirm which) |
| `%At %Av` | annotation tag and value | the `FreeBSD_version` a package was built for |
| `%n %v %q` | name, version, ABI together | `gpu-config` |

A shim has to answer these from Nix metadata (a derivation or a `narinfo`). Nix has no origin, no ABI string and no `FreeBSD_version` annotation, so each one needs a defined stand-in or a decision to drop its consumer.

### 2. Building and signing a feed (`pkg repo`)

`pkg repo -q <dir> [key]` writes the catalogue (`packagesite`, `meta`, checksums) that clients verify. Five scripts (`build-iso.sh`, `check-install-resolution.sh`, `checkout-arm64-run.sh`, `feeds-arm64-run.sh`, `pkg-repo.sh`) and `package-feed-stage.py` use it; the two arm64 run scripts check that it did not change the payload. The release signing key is only ever passed to this command (SIGN-001). A Nix feed's equivalent is a signed `narinfo` set and a binary cache index; the shim, or its replacement, must sign without the key leaving its holder.

### 3. Installing into the target (`installer/install`)

The installer drives `pkg` as:

```
env ASSUME_ALWAYS_YES=yes IGNORE_OSVERSION=yes \
  pkg -r "$TARGET" -o REPOS_DIR="$repos" -o ABI="$ABI" <verb> ...
```

with these steps: `update -f`; `rquery -r Daemonarchy-Dependencies '%n' omarchy`; `install -y bash`; `install -n -y <packages>` to plan (the output is parsed by `parallel-fetch`, which needs `{id, name, version, repo}` per package); `-o EVENT_PIPE=<fifo> fetch -d -y <packages>` with `FETCH_TIMEOUT=60`; and `install -y <packages>`. The installer declares its repository as `pkg+https://…`; `PUBKEY` appears in seven places in the scripts (I did not trace each), and `PKG_DBDIR` and `PKG_CACHEDIR` are set for the target. Three behaviours are load-bearing for the installer UI, not just for correctness:

- the **event pipe** (`EVENT_PIPE`, read by `pkg-events`) carries fetch progress that `installer-measurements.py` and the progress model turn into byte counts and rates;
- the **plan output** ("Number of packages to be …", read by `progress-model.py`) decides whether the screen says fetching or installing;
- a **dry run** (`install -n`) that lists exactly what a real install would fetch.

### 4. Runtime and user commands

`pkg info -e <name>` (is it installed, by exit status), `pkg query %v <name>` and `%n-%v` (daemonarchy-wine, daemonarchy-linux-cuda, network-bringup), and the graphical package manager's transactions. These are the verbs users and scripts will keep typing, so they are the shim's visible surface.

## Rules for the shim

1. **Exit statuses and stdout formats are the API.** `info -e` is a status check; `query` output is split by awk and grep in the callers. The shim matches them exactly, or each caller changes with it.
2. **Progress is part of the contract.** Without an event stream and a plan summary the installer's progress screen cannot work; the shim must emit both, or the progress model must read Nix's own progress.
3. **Signing stays outside the build.** Whatever replaces `pkg repo` takes a signing request, not a key file in the build tree.
4. **Verbs outside this list may remain unsupported**, but must fail with a clear message, not silently.

## What is not known yet

- Which of `%U` and the annotations matter once packages are Nix packages.
- What the graphical package manager (`daemonarchy-pkg gui`) calls; it needs its own survey.
- How `-r <root>` (install into a target directory) maps to a Nix store in a target, and how the target's profile and generations work with the installer's one-shot flow.
- The test fixtures for `pkg` output (the GUI and installer tests): they are the first thing a shim must pass, and I did not read them.

## Proposed next steps

1. Survey the graphical package manager and the test fixtures, and extend this list.
2. Write the shim's tests from this contract: each row above becomes a test that runs the real call against the shim and compares status and output with a recorded `pkg` run.
3. Prototype the read-only half first (`query -F`, `info -e`, `rquery`), which needs no store changes, against a small Nix package set.
