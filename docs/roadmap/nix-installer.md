# The installer's Nix backend (NIX-001, 1.7)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goals NIX-001, NIX-003 and CACHE-001
- **Completion / archival evidence:** pending. The set reader, the layout and the generation links are implemented and tested on scratch directories; no disk was installed with it and no 1.7 image carries a set yet.
- **Method:** read of the 1.6 installer and of `nix/install.bzl`, `nix/builder.sh` and `nix/install-world.sh` in daemonarchy-src on 2026-12-19; `tests/nix-install.sh` on Linux (aarch64 and amd64, `NO_NIX=1`) and FreeBSD amd64; `tests/nix-install-builder.sh` on a FreeBSD amd64 builder with Nix.

## Scope

1.6.x stays on FreeBSD pkg and does not change behaviour: `package_backend` defaults to `pkg`, and every pkg step of
`install` runs as before. 1.7 adds `package_backend=nix`, chosen in the install configuration (never a default), which
replaces only the package stage. The disk layout, the ZFS pool, the base and kernel release sets, the boot loader, the
account and the network are the same code. A Nix install adds one ZFS dataset, `zroot/nix` mounted at `/nix`, outside the
boot environments, because the store only grows and every boot environment shares it.

## The package set

The set is what //nix:world builds, written as a directory by `scripts/nix-set-export.sh` on a builder (a binary cache
is a source of such a directory, see below):

```
set.conf        root <store path>   one or more roots; nix <store path>: the package that provides Nix itself
store/<hash>-<name>/   the package as built: files at store modes (setuid and write bits off) and
                       nix-support/install-manifest (f <store mode> <real mode> <dest> | o <owner> <group> <dest> | h <dest> <target> | s <dest> <target>)
                       nix-support/requires (the store paths it needs, from the DT_NEEDED closure)
registration    optional: `nix-store --dump-db` of the closure (hashes and references for Nix's database)
```

`nix-install` (a POSIX `sh` script, `overlay/usr/local/libexec/daemonarchy-installer/nix-install`) has three commands.

- `check --set SET`: computes the closure (roots, plus `requires` transitively), and refuses a set with a missing or
  malformed store path or manifest. The installer runs it before any partition write, so an incomplete set never costs a disk.
- `install --set SET --target ROOT`:
  1. copies each store path of the closure not already in `ROOT/nix/store` (to a temporary name, then renamed, so a
     path is whole or absent);
  2. lays the packages out: every `f` entry is copied from its store path to its place in `/usr`, `/etc` and so on
     and given its **real mode** (setuid, 0600 and the like); then `h` and `s` entries are made;
  3. refuses a destination that is not relative, has `..`, or lies below a symbolic link; refuses a file installed by two
     packages (`--allow-overwrite` lets the later one win and says so);
  4. records the closure and the files with their modes under `/var/db/daemonarchy/nix-install`;
  5. creates the profiles as Nix does: `/nix/var/nix/profiles/system-N-link` points at a store path
     `<hash>-daemonarchy-system` (the set's roots and closure, in `nix-support`) and `system` at the newest link;
     `default-N-link` points at the Nix package. A re-install of the same set changes nothing and adds no generation; a
     different set adds one and keeps the old.
  6. with a Nix package in the set: `/etc/nix/nix.conf`, the `nixbld` users where `pw` and a base system exist, and an
     rc job that loads `registration` into Nix's database on the first boot, then renames it.
- `verify --target ROOT`: every recorded file is there at its recorded mode and every store path of the closure is present.
  The installer runs it where it ran `pkg check` before.

### What the installer environment needs

Nothing but POSIX `sh` and `cp ln mv rm mkdir chmod chown sed cat id md5` (and `stat` for `verify`): the static `/rescue`
provides them, so `env -i PATH=/rescue /rescue/sh nix-install install ...` works on a live system with no Nix and no
package, and the test does exactly that on FreeBSD. A host `nix` is needed only on the builder (the exporter) and to read a
binary cache (below).

### How a new system gets Nix

Nix is a package of the set like any other (`nix` in `set.conf`). Its install manifest lays `nix`, `nix-store` and their
libraries into `/usr/local`, its closure comes with it, and the registration job makes the store paths known to it on the
first boot. The first thing a new system can do is `nix-store --verify` and then build and install more packages. Nothing
of the installer environment's own Nix is copied.

### Sources

- A directory on the medium (`nix_set`, default `/usr/local/share/daemonarchy-installer/nix-set` on the ISO): implemented.
- A binary cache, upstream or on the LAN (CACHE-001): **not implemented.** The plan is to materialize the closure of the
  roots into a staging directory of this same layout (peer discovery and verified fetch are `peer-discover.py` and
  `peer-fetch.py`, whose phase 1 exists), or on a live system that has Nix, `nix copy --from CACHE --to 'local?root=ROOT'`
  before `install`, which then finds every path present. Signature checking of the cache (`trusted-public-keys`, keys
  not on build hosts) belongs to that step; `nix-install` itself trusts the medium it reads, as the 1.6 installer trusts
  the ISO's repository.

## Boot

The loader, `loader.conf`, the kernel and the ZFS bootfs are the 1.6 ones, laid down from the release sets before the
packages. The generation links are what a later boot environment or `nixos-rebuild`-like tool switches. No rc job yet
starts services from the profile: services still come from the base system.

## Tests

- `tests/nix-install.sh` (Bazel `//tests:nix_install_sh`): a hand-built set of four packages plus one outside the
  closure. Checks closure completeness (a missing dependency is refused and leaves the target empty), real modes
  (4755, 0600, 0555), links, the orphan not installed, the profiles and generations, idempotence, damage found by
  `verify`, refusals (path traversal, absolute path, bad mode, collision, write through a symbolic link), the pkg path
  still present in `install`, and on FreeBSD an install by `/rescue` tools alone. No Nix, no network, no root.
- `tests/nix-install-builder.sh` (`//tests:nix_install_builder_sh`): on a FreeBSD builder with Nix, builds the packages
  with the same derivation shape as `nix/install.bzl`, exports the set and installs it. Skips elsewhere and with `NO_NIX=1`.

## What remains

1. **No disk install was run.** The `install` wiring (`package_backend`, the `zroot/nix` dataset, the skipped pkg
   steps) parses and is covered by the tests only through scratch-directory runs of `nix-install`; it needs a QEMU
   install of a base image with a real set. Secure Boot module locking and the integrity trace are pkg-only today.
2. **A real set.** `//nix:world` has 1083 packages; export it, time the copy, and fix whatever the full set shows
   (the name collision policy was proven on fixtures only). Writing the set on the image needs `build-iso.sh` and
   the docs below.
3. **Base and kernel from the set.** The release sets are still extracted; the set should replace them (the kernel
   keeps the FreeBSD base, [the 1.7 kernel decision](release-1.7.0.md)).
4. **The binary cache and p2p source,** with signature checks (above).
5. **Upgrades and removal.** A new set adds files and a generation; files of a package that left the set are not
   removed. Needs the recorded `files` list diffed against the new one.
6. **The desktop profile** is not a Nix set; the nix backend refuses it.
7. **Nix's own database** is loaded on first boot from `registration`; registering during the install in the target's
   chroot, with the target's `nix-store`, would make the first boot independent of it.
8. **Release docs** must follow the media: when an image carries a set, the standard ISO's and the hwtrace image's release
   notes, `docs/installer-reference.md` (the new `package_backend` and `nix_set` options) and `docs/getting-started.md`
   change with it. Neither is changed here because no 1.6 medium changes.
9. **Group repositories:** daemonarchy-src should call `scripts/nix-set-export.sh` from a //nix:set target (so the
   set is a Bazel output); daemonarchy-ports, daemonarchy-desktop, omarchy and omarchy-freebsd have no set yet, and
   nothing in this change applies to them beyond that.

## The 1.7 installer (INSTALL-001)

The shell backend above was the first step (a set directory, `nix-install`, the 1.6 installer around it). INSTALL-001 replaces
the 1.6 installer entirely with a Nix-only installer written in Python (standard library only) in `pkgs/sysutils/daemonarchy-install`
(`daemonarchy_install`). `bsdinstall`, the distribution sets and `package_backend=pkg` are not carried over; the sources of a
set are local peers, S3 and GitHub in the [DIST-001](distribution-format.md) format.

**Plan first.** A plan is data: an ordered list of steps (`exec` with an argv list, or `action` performed by the library),
each with the install phase and stage the install screen already knows (`progress-model.py`), a `destructive` mark and the
commands that undo it. `daemonarchy-install plan ...` prints it as text or JSON without touching a disk or the network.

What exists (PR 1, plan model):

- `config`: one JSON configuration, validated. Password hashes only (a plain password is refused), public SSH keys only, no
  unknown fields. The dry run shows hashes as `<set>`. The two CRASH-001 opt-ins are fields, off by default.
- `catalog`: profile catalog (`daemonarchy-profiles/1`: id, architecture, the set digest, ABI, minimum disk and memory) and the
  summary of a set manifest. A set that mixes ABIs is refused.
- `layout`: whole-disk GPT with stable numbers (1 ESP, 2 swap, 3 ZFS), no BIOS boot partition, a 1 GiB ESP by default (the
  entries, kernels and modules of every generation live there: the size and garbage collection are an open BOOT-001
  decision), a pool with `ROOT/<be>` and the datasets that every boot environment shares (`nix`, `home`, `tmp`, `var/*`). It refuses the install
  medium, a disk with mounted partitions, a disk below the profile's minimum, and a whole-disk erase that was not confirmed by name.
- `bootentry`: one entry per generation, `daemonarchy-boot-entry/1`, a line-oriented format a freestanding loader can read.
  **Provisional**: the BOOT-001 specification (P0) does not exist yet and may change it.
- `plan`: refuses a wrong architecture, too little memory or disk, a set that is not the one the catalog names, a set whose
  signature was not verified (an unsigned development set only with `allow_unsigned_dev`, and marked), and a pool too small for the set.
  It writes the **interim** 1.6 loader to the ESP, marked as such, with the entry for the BOOT-001 loader beside it.

What PR 2 adds (`apply`, `verify`, `ed25519`, `pkglayout`, `capacity`, `distlib`), all tested on a scratch target directory:

- `Runner.run(plan)`: executes the steps. Disk commands are `exec` steps (argv lists, no shell); the rest are handlers.
  A failed step runs the undo commands of the completed steps in reverse (destroy the pool, remove the partition table) and
  raises `InstallFailed` naming the step; an undo command that fails is reported, not hidden. `keep_on_failure` undoes nothing and
  keeps a state file (bound to the plan's digest) so that `run(plan, resume=True)` continues after the last good step without
  erasing the disk again. An interrupted fetch resumes by itself: `dist.unpack` skips every path already verified into the store
  and the half-written `.dist-*` leftovers are removed first.
- **Signatures.** Public keys only (`trusted_keys`, `name:base64`). Every path manifest's Nix fingerprint signature must verify under
  a trusted key before any chunk is fetched, and so must the set manifest (message `daemonarchy-dist-set/1 <digest>`; **provisional**,
  SIGN-001 has not fixed the set-signature message). Ed25519 verification is pure Python (RFC 8032, checked against the RFC vector);
  the installer holds no signing code and reads no key. An unsigned set installs only with `allow_unsigned_dev`, and is marked.
- **Fetch and unpack** go through `build/dist/dist.py` (the one implementation of DIST-001): several sources in order, `discover` for
  local peers, every chunk and every narHash checked.
- **Modes and owners (2026-12-21)**: a package declares `modes = ["dest:mode[:owner:group]"]` on `upstream_build` (e.g. `usr/bin/sudo:4111:root:wheel`); `build/nix/stage.py` writes the real mode into the `f` row and an `o <owner> <group> <dest>` row after it. The store keeps neither (no setuid, no ownership); `pkglayout.lay_out` and `install-world.sh` apply the owner when run as root (`chown`, then the mode again because chown clears setuid) and refuse an `o` row for a file no package installs. `daemonarchy_pkg` already carries real modes in its stage spec (`dest:mode`). `pkg_root` has no `modes`.
- **File layout** (`layout-files`): the `install-manifest` format of `nix-install` (real modes, links; refuses `..`, absolute names,
  symbolic-link parents, a file installed by two packages), written atomically, with records for `verify`.
- **Generation 1**: a `<hash>-daemonarchy-system-<profile>` store path naming the set's paths, `system-1-link` and `system`.
  Installing the same set again adds no generation.
- **Boot**: the kernel and the ZFS modules copied from the set's `boot/kernel` to `EFI/.../nix/gen-1` on the ESP, the entry and the
  default file, and the 1.6 loader from the medium as the interim loader. A set without a kernel is refused.
- **Configuration**: `etc/rc.conf.local`, `boot/loader.conf.local`, `etc/fstab`, resolver, time zone, `nix.conf` with the trusted public
  keys; the CRASH-001 choices and a `0700` review queue directory (nothing is filed); accounts through `pw -R` with the password hash
  passed on standard input, never on a command line, and SSH keys in `authorized_keys` at `0600`.
- **Counterfeit-capacity check** ported from the 1.6 installer.

What PR 3 adds (`inventory`, `frontend`, the `install` and `interactive` commands, `python3 -m daemonarchy_install`):

- **Unattended**: `install --config FILE` resolves the catalog (`--catalog FILE`, or `profiles.json` at the first source), summarises the set
  from the sources (manifests only) with its signature **checked**, builds the plan and runs it; `--dry-run` prints it. Exit status 0 installed,
  1 failed (after rollback, or with the target kept under `--keep-on-failure`, resumable with `--resume`), 2 refused before anything was
  written, 3 cancelled. The catalog is not signed itself: it can only point to a set, and a set is installed only if a trusted key signed it.
- **Interactive**: `interactive` asks for profile, disk (only a disk that is not mounted, not in a pool and not the medium is offered, and the
  erase is confirmed by typing its name), host name, account, passwords (no echo; hashed with `openssl passwd -6` on standard input; only
  the hash is kept), time zone, network, and the two CRASH-001 opt-ins after the privacy statement (both default to no, and nothing is
  filed). Plain prompts, or `--bsddialog` (the optional UI library). `--save-config` writes the answers to a `0600` file.
- **Disks** (`inventory`): parsers for `geom disk list`, `geom label status`, `mount` and `zpool status`; labels are mapped to disks. A mounted
  device that maps to no disk is reported. Removable media are not detected yet.
- **Progress**: the runner emits `@@target`, `@@phase`, `@@step`, `@@plan` and `@@progress` lines, and the tests feed them to `progress-model.py`
  itself: no warnings, the phases in order, the counter reaching its total. The counters are bytes of the set as unpacked.

What PR 4 adds: the first real installs, with `scripts/installer-e2e.py` (verbs `mkset`, `install`, `boot`).

- `mkset` builds three store paths (`kernel`, `boot-files`, `base`) **from the running FreeBSD machine** (`mkset.py`: a content-derived store name,
  `d`/`s`/`h`/`f` manifest lines; the `d <mode> <dest>` directory entry is an installer extension that the shell `nix-install` does not read),
  packs them with `dist.py` and signs them with a throwaway Ed25519 key made for the run (the secret is never written; only the public key is kept).
  This is a test set, not a distribution: it carries no packages of the 1.7 world.
- `install` makes a sparse image, attaches it with `mdconfig`, runs `daemonarchy-install install` against it and detaches it.
- `boot` starts QEMU on the image (UEFI, serial console to a log) and waits for the login banner.

Running it found four defects that the recorded-command tests could not, all fixed:

1. `gpart destroy -F` fails on a blank disk (`Invalid argument`): the step now destroys a scheme only if `gpart show` finds one.
2. `zfs create` mounts the dataset when it is created, so the later per-dataset mounts failed (`filesystem already mounted`) and `nix` would
   have been mounted under the mount point before the root. Datasets are now created with `-u` and mounted one by one, the root first.
   (`zfs mount -a`, used in the first version, is not safe on a live system: it mounts other pools' datasets too.)
3. `pw -R` updates the password databases with `pwd_mkdb -u`, which needs them to exist: the accounts step now builds them from `master.passwd` first.
4. The boot test looked for `FreeBSD/aarch64`; the banner says `FreeBSD/arm64`.

Known gaps seen in the boot logs: `/var/at/jobs` is missing from the skeleton (`atrun` complains every five minutes); the root password is a
placeholder hash that matches no password, so the booted systems cannot be logged into; the boot uses the **interim 1.6 loader** from the build host's
`/boot/loader.efi`, and the kernel is the host's kernel, not a 1.7 kernel.

What does not exist yet: the `bsddialog` prompter was tested against a fake, not on a terminal; removable media are not detected; the install
was run only from a machine that already had a set built from itself, not from an installer medium; `//tests:installer_*` were not run under Bazel.
The kernel and modules on the ESP assume the BOOT-001 decisions (preloaded ZFS modules, entry size) that are still open.

### Image assembly: the thinnest path to a bootable 1.7 image (plan, 2026-12-21; nothing below is built yet)

Where it stands: the e2e boots (aarch64 and amd64) install a set made by `installer-e2e.py mkset` from an **installed host tree**, with the
host's 1.6 kernel and loader. The 1.7 pieces that exist as Bazel outputs are the native `//:world` members, `dnix`, the C++ installer engine,
and the C++ visual and extension binaries (`system/visual`, `system/extensions`, `system/installer-ui`, `system/gpu-report`). What is missing is
a Bazel path from those outputs to a set the installer reads, and a boot substrate. The plan keeps the installer and set format as they are and
replaces only the input of `mkset`.

1. **Package the C++ outputs (small).** Wrap each of `dnix`/`dnix_cli`, `daemonarchy-install`, the `davisual` programs, the extension tools and the
   installer UI in `daemonarchy_pkg` (`build/rules/pkg.bzl`), with the destination modes and `owner` rows (`o` rows, #894) they need. They then flow
   through `nix_pkg` (`build/nix/defs.bzl`) like every other package. No new rule.
2. **A set from Bazel outputs, not from Nix (the thin part).** `//:world` members and the packages from step 1 already carry `install-manifest`
   rows. Add one Bazel rule, `dist_set`, that reads the `PkgOutputInfo` closure of a profile's manifest and writes the set the installer expects
   (store directories plus the signed index) by reusing the set writer that `installer-e2e.py mkset` uses (`mkset.make_package` plus the set packer), with an
   unsigned development mode (dnix already accepts `unsigned-dev` sets) and a signing step kept outside the build (keys never enter Bazel). This replaces `scripts/nix-set-export.sh` and
   needs no Nix on the builder; Nix store paths stay the naming scheme, so dnix and the installer are unchanged.
3. **Boot substrate: reuse before replacing.** Take the loader, `loader.conf` and the 1.6 kernel and modules from the existing release set, exactly
   as the e2e already does, and install the 1.7 set over it. That gives a bootable 1.7 userland first. Replacing the kernel with `//:world`'s
   kernel and the loader with `pkgs/boot` outputs is a second, separate step (BOOT-001 decisions still open), taken only after step 4 is green.
4. **Prove it with the existing e2e.** `installer-e2e.py install --source set` and `boot` on aarch64 (Linux/KVM host) and amd64 (madmax VM), with
   `--engine` the C++ binary built by Bazel. Acceptance: login banner, the installed files verify clean against the recorded manifests, the visual and extension binaries present with the
   right modes and `davisual` runnable on the serial console, `dnix generations` shows one generation.
5. **Order and size.** Step 1 and 2 are each one PR; step 3 is wiring in the e2e (no new code in the installer); step 4 is the receipt. The full
   default closure (about a thousand packages) is run only after the small profile boots; image size and copy time are measured then.

**Status (2026-12-21).** Steps 1 and 2 are built. Step 1 needed one layout entry (the installer engine, #925) and a regeneration of `build/nix/world/comp_generated.bzl`, which was stale: `system/extensions`, the rest of `installer-ui` and `platform-boot` had no Nix component. Step 2 is `build/dist/mkindex.py` plus the `dist_set` rule (`build/dist/defs.bzl`); `//build/nix/world:cxx_set` packs the installer, dnix, visual, extension and installer-UI programs into an unsigned, partial `base` set (build it with `--config=freebsd`; the action calls `python3`). Receipts: on FreeBSD amd64 (msibsd) and arm64 (VM) the set builds, `dnix verify` reads it back, `dnix install --allow-unsigned-dev` into a scratch root makes generation 1 with 6 packages and `dnix check` reports the install whole. The programs appear under `usr/bin` and `usr/sbin` with their store modes. Steps 3 and 4 (operator, 2026-12-21: the first image may carry the 1.6 kernel and loader): `dist_set` also writes its store directories (`cxx_set/store`), and `installer-e2e.py mkset --extra-store DIR` adds those packages to the host-made base set (kernel, boot files, base) as `bazel://extra/...` refs. `install --check` then looks for every regular file of those packages on the target with its real mode and, when the host has the target's architecture, runs the **installed** `dnix_cli check --root` against it. Receipts, both with the C++ engine built by Bazel and a set signed with the throwaway e2e key, as before: **aarch64** (FreeBSD arm64 VM, 20 GiB `mdconfig` image): `CHECK OK`, 16 of 16 Bazel-built files present with their modes, installed dnix `ok: the install is whole`; the image booted under QEMU/KVM + AAVMF on Linux aarch64 to the `login:` banner (`BOOT OK`). **amd64** (FreeBSD amd64 VM on a Linux amd64 host, 20 GiB `mdconfig` image in the VM): the same `CHECK OK`, 16 of 16, dnix whole; booted under QEMU/KVM + OVMF to `login:` (`BOOT OK`). The boot test only reads the login banner: it does not log in, so that the installed 1.7 programs run in the guest is shown by the host-side dnix check, not by the boot. The set is still partial (the manifest's other roots are not built).

Not in this plan: the desktop profile, the binary cache and p2p source, upgrades and removal, installer-medium boots, bsddialog on a real terminal.
Open question for the operator: whether the first bootable 1.7 image may keep the 1.6 kernel and loader (step 3) or must carry the 1.7 kernel.

### Installs as farmd jobs: cancel and resume (operator directive 2026-12-22)

Every 1.7 host is a farmd worker, and package installation, on the host itself too, is an asynchronous farmd job: the `pkg` shim submits it, streams its log, cancels it on Ctrl-C and can detach and reattach. The farmd side (kinds `dinst-install` and `dinst-pkg`, per-kind `run_as: root` with a fixed executable, verbs and argument pattern, per-kind `kill_grace_seconds`, the unix-socket peer check, `attach_task` in `client.hpp`) is the farmd agent's; this is the installer side of the contract.

- **Cancel.** farmd cancels with SIGTERM to the task's process group and SIGKILL after `kill_grace_seconds` (60 for installs). `daemonarchy-install` handles SIGTERM and SIGINT: the running step ends (its child process gets the same signal), the cancellation is checked between steps and between the paths of a fetch or unpack, `@@cancelled STEP` is written to the event stream and the exit status is 3. A cancelled install is not a failed one: there is no `@@failed`, no automatic rollback.
- **Journal.** The state file (`--state`, default `/tmp/daemonarchy-install-state.json`; a farmd job should pass one under the target) records the plan digest, the steps done and the step that was running (`current`). It is written before each step starts.
- **Resume.** `install --resume` (same config) skips the steps done, undoes the interrupted step with its own undo commands, then runs it again. A state of another plan is ignored. This also covers a killed or crashed run, not only a cancelled one.
- **Rollback.** `install --rollback` undoes the steps done and the interrupted one, newest first, removes the journal and writes `@@rolledback N`; exit 1 with the failed undo commands if one failed.
- **Retries.** A resubmission needs a new `request_id` (farmd replays a finished task with the same one); the logical job is a label `job=KEY`, and the journal path is derived from the key, so every attempt finds the same journal.
- **Tests.** `apply_test` cancels in the middle of a step (`zpool create`) and checks the journal, `@@cancelled`, the resume (journal removed, boot entry present), a cancel before the first step, a cancel late in the plan followed by `--rollback` (the last command is `gpart destroy`, a second rollback does nothing) and real SIGTERM and SIGINT. The test disks are 17 GiB sparse files, removed after each scenario, so the suite runs as a farmd task (a task has a file-size limit and counts apparent size against its disk quota).
- **Receipts (2026-12-22).** `//pkgs/sysutils/daemonarchy-install:all` and `//pkgs/sysutils/daemonarchy-pkg/dnix:all` ran as farmd `bazel` jobs, `farmctl`-submitted, on the FreeBSD amd64 worker and the FreeBSD arm64 worker: succeeded, all 13 test targets pass. Linux aarch64: `apply_test` and `frontend_test` pass.

- **The job client (step b).** `daemonarchy-install job VERB --job KEY [--endpoint URL] [--token-file F] [--rollback] [-- ARGS]` submits the verb as a `dinst-install` task and attaches with farmd's `attach_task`: the log streams, Ctrl-C cancels and waits for farmd to settle the task, the detach key leaves it running. `daemonarchy-install attach --job KEY` reattaches to the newest attempt. The endpoint defaults to `$FARMD_ENDPOINT`, then `http://127.0.0.1:7391`; `unix:/path` works. A job KEY (`A-Za-z0-9._-`, 64 at most) names one logical install: each submission is an attempt (labels `job=KEY`, `attempt=N`, `request_id` KEY-N). The same command again after a cancelled or failed attempt submits attempt N+1 with `--resume`; while an attempt is queued or running it joins that one and submits nothing; after a success it reports "already done"; `--rollback` submits the undo. Exit status: 0 done, 3 cancelled (continue with the same command), 7 detached, 1 failed or farmd unreachable (there is no local fallback), 2 refused, 5 unknown job on attach. The decisions are in `run_job()` over a `JobBackend`, tested with a fake (`job_test`); the real backend is `FarmClient` from `//system/farmd-cpp:farmd_core`. The `pkg` shim stays thin: submit (`dinst-pkg`) plus `attach_task`.
- **Running the suite as a farmd job.** Tests that make 17 GiB sparse disks count against a task's disk quota: submit with `resources: {"disk_bytes": 21474836480}` and `--local_test_jobs=1`, and a fresh `--output_user_root` (a running Bazel server keeps the file-size limit of the job that started it).

- **The interactive installer submits its install (step d).** After the interview `daemonarchy-install interactive` writes the answers to a file only root reads (`--save-config`, else `/var/db/daemonarchy-install/config-KEY.json`), prints the plan and submits `install --config FILE ...` as the job `--job KEY` (default `install`; `--endpoint`, `--token-file` as for `job`), then streams it; `--dry-run` still only prints the plan. The `pkg` shim does the same for packages (`dinst-pkg`). The `install` verb itself stays the engine that the job runs.
- **End to end through farmd, 2026-12-22, aarch64.** `scripts/installer-e2e.py install --farmd unix:SOCK --job KEY --cancel-after-steps N` runs the install as a job and interrupts the client once N steps have started. On the FreeBSD arm64 VM, driven by an `sh` task on its farmd node (`farmctl task submit sh ...`) and a second, root farmd on a root-only unix socket (kind `dinst-install` from `system/farmd-cpp/etc/kinds.d`, only `argv` pointing at the engine built by Bazel there; the farmd built from main): cancel after 4 steps: the engine stopped inside `unpack-set` (`@@cancelled unpack-set`), the client exited 3 (the job cancelled by SIGTERM, journal kept); the same command submitted attempt 2 with `--resume`, which finished with exit 0 (`partition pool fetch packages` ran once, `packages` again after the resume, then `loader config account finish`); `install --check` printed `CHECK OK` (16 of 16 Bazel-built files, installed dnix `ok: the install is whole`); the image booted under QEMU/KVM + AAVMF on Linux aarch64 to the `login:` banner (`BOOT OK`). An earlier run cancelled after 2 steps (during `pool`) gave the same result. **amd64 (2026-12-23):** the same flow on the amd64-freebsd farm worker (a FreeBSD 16.0-CURRENT amd64 KVM guest; engine, `cxx_set` and farmd built there by a farmctl `bazel` task; `mkset`, a root farmd on a root-only unix socket and the install as `sh` tasks; per-run directory, 20 GiB `mdconfig` image, pool `e2eamd64`). Cancel after 4 steps: `@@cancelled unpack-set`, client exit 3; same command: attempt 2 with `--resume`, exit 0; `install --check` `CHECK OK` (16 of 16 Bazel-built files, dnix whole). The image booted to `FreeBSD/amd64 (e2e-test) (ttyu0)` and `login:` (`BOOT OK`) under QEMU/OVMF on the Linux aarch64 host with **TCG emulation** (the worker has no `/dev/kvm`, and an x86 KVM boot on a real amd64 host is still to be done). The unit suites (`daemonarchy-install:all`, `daemonarchy-pkg/dnix:all`) pass through farmd on amd64-msibsd and arm64-cxw.

Next: the kinds, `pkg` and farmd in the medium's base image (the farmd/defaults side), and an amd64 boot under KVM.

### Distribution manifests (operator directive 2026-12-21; schema DIST-002)

Manifests are first-class: a release engineer defines any manifest and its set, and the installer consumes it at install time
(`pkgs/sysutils/daemonarchy-install/daemonarchy_install/manifests.py`). The schema, composition and the manifest-to-set tool are
[distribution-manifests.md](distribution-manifests.md) (`build/closure`); this is the consumer.

- **Two objects.** The *choice list* (catalog, `daemonarchy-profiles/1`, written by `mkdist.py catalog`: `id` `NAME-ARCH`, `set`, `manifest`
  digest, `default`, size hints) and the *manifest* (`daemonarchy-manifest/1`: title, description, hints). The catalog parser now reads `manifest` and
  `default` (zero or one default per architecture; older catalogs without them still work). The set manifest's `manifest` field is read into
  `SetInfo.manifest`.
- **Sources.** The medium (`usr/local/share/daemonarchy-installer/manifests/`: `catalog.json` and manifest files); a download from the DIST-001 sources
  (`catalog.json`, else `profiles.json`, and `manifests/<digest>.json`, which `mkdist.py set` writes next to the chunks); a catalog or manifest given
  as a path or `http(s)` URL.
- **Selection.** The spec's rule: exactly one profile for the architecture: it is used; one marked `default`: preselected, the user may change it;
  several and none: the user picks; none, or the user asks: download the list from the sources or name one by path or URL (a failed download returns to
  the menu). Unattended: `profile` is an id; `manifest` (a digest, a name on the medium, or a path or URL of a manifest file) may name the profile
  instead (`profile` may be left out then); with neither, the single or default profile is used. `--manifest` overrides the config.
- **Trust: the spec's model applies, the standalone signature is kept as an option.** The root of trust is the **signed set**. A manifest is displayed and never
  believed: its bytes must hash to the digest the catalog names (otherwise it was changed and the install is refused), and the set must carry a trusted
  signature **and** name the same digest (`plan._check` refuses a set that was not made from the catalog's manifest). A manifest bound that way is `bound-by-set`.
  A manifest may also carry its own Ed25519 signature over `daemonarchy-dist-manifest/1 <digest>` (the spec's message; PROVISIONAL, SIGN-001): `signed` if a trusted key
  made it; a trusted key's signature that does not match is a changed manifest and is refused. A manifest that is neither bound nor signed (for example
  with an unsigned development set, or a manifest given by path) needs the operator's explicit confirmation: the interactive UI warns in words
  and asks, and unattended needs `confirm_unverified_manifest`. The previous version's standalone-signature-over-a-catalog scheme (`daemonarchy-manifest/1 <digest>`) is gone.
- **Record.** The installed system gets `var/db/daemonarchy/distribution.json` (profile, set digest, manifest digest, name, version). A set named `*-partial` is flagged in the plan.
- **Tests.** `tests/installer-manifests.py` (47 tests): parsing, digests (equal to `dist.manifest_digest`), the repository's own `profiles/*.manifest.json` and a catalog made by `mkdist.catalog`
  parse, binding, the medium, fetching by digest and a tampered download, selection (single, default, none, download, failed download, by path), unattended
  resolution through `frontend.prepare` with a real signed set (by catalog, by digest, by path or URL, from the medium, a set naming another manifest, an unsigned
  set, a tampered or missing download, an older catalog) and the CLI. `tests/installer-plan.py` (30) covers the manifest match, the record and partial sets.
- **End to end, 2026-12-21, both architectures.** `scripts/installer-e2e.py mkset` builds the set of `profiles/base.manifest.json` with `build/closure/mkdist.py`:
  three packages made from the build host (kernel, boot files, base) stand for `world:members`; the other 15 roots (Nix, the installer, the shims and the ports) are not
  built, so the set is made with `--partial` and named `base-partial`; the throwaway key signs the paths and the set; `mkdist catalog` writes the choice list. The install
  config names only the manifest's digest. Results:
  - **Tampered manifest**, amd64 and aarch64 (FreeBSD VMs): other bytes served under the digest were refused before any disk was touched: `install refused: cannot download manifest
    7e2e2afc9059: ... its digest is 7196ad430d8b, not the 7e2e2afc9059 that was asked for: it was changed` (exit 2).
  - **amd64**: installed `base-amd64` onto a 20 GiB `mdconfig` disk on a FreeBSD amd64 VM; QEMU/KVM + OVMF on Linux booted it to `FreeBSD/amd64 (e2e-amd64) (ttyu0)` and `login:`.
  - **aarch64**: installed `base-aarch64` on a FreeBSD arm64 VM; QEMU/hvf + edk2 on a Mac booted it to `FreeBSD/arm64 (e2e-arm64) (ttyu0)` and `login:`.
  - The manifest digest is the same on both architectures (one manifest, two sets).
- **End to end with the C++ engine, 2026-12-21 (aarch64 only so far).** `installer-e2e.py install|migrate-test --engine PATH` runs the `daemonarchy-install` binary (built with `--config=freebsd` on the FreeBSD arm64 VM) in place of `python3 -m daemonarchy_install`; the same set, key and checks as above. `install --check` (no source): exit 0, `CHECK OK`. `install --source set --check`: `e2epool/monorepo` mounted at `/usr/src`, 463 compatibility links, clean `git status`, `CHECK OK`. `migrate-test` (the C++ `migrate-source`, dry run first): `usr-src.pre-mono` and `usr-ports.pre-mono` read-only under `/usr/old`, both `@pre-mono` snapshots, local work intact, new `monorepo`, `MIGRATION CHECK OK`. The migrated image booted under QEMU/KVM + AAVMF on Linux aarch64 to `FreeBSD/arm64 (e2e-test) (ttyu0)` and `login:`, and so did the plain install. `mkset` no longer reads the build host's `/etc/master.passwd`: the system accounts come from `/etc/passwd` with locked passwords.
- **End to end with the C++ engine on amd64, 2026-12-21.** The same three runs on a FreeBSD 16.0-CURRENT amd64 VM (20 GiB `mdconfig` vnode images inside the VM only; the C++ binary built with `--config=freebsd` on another FreeBSD amd64 host): `install --check` `CHECK OK`; `install --source set --check` `CHECK OK` (463 links, clean `git status`); `migrate-test` `MIGRATION CHECK OK`. The migrated image booted under QEMU/KVM + OVMF on a Linux amd64 host to `FreeBSD/amd64 (e2e-test) (ttyu0)` and `login:` (`BOOT OK`). With both architectures passing, **the Python installer engine was removed** (`apply`, `cli`, `config`, `catalog`, `layout`, `plan`, `render`, `bootentry`, `capacity`, `frontend`, `inventory`, `manifests`, `migrate`, `model`, `pkglayout`, `source`) together with `tests/installer-{plan,apply,frontend,manifests,source}.py`; their coverage is in the C++ tests (`unit_test`, `plan_test`, `apply_test`, `frontend_test`, `interview_test`, `manifests_test`, `migrate_test`, and dnix's tests for the layout). What stays in Python is the builder and test-host side: `distlib`, `ed25519`, `mkset`, `verify`, `installer-e2e.py`, `mkdist` and the fixture generators (`cc/testdata/fixturelib.py`, `gen_install_fixture.py`; the `plan` goldens are frozen output of the removed engine).
- **Not done.** Components (`when: hardware:ID`, `user`) are not offered or detected, and every set is the whole closure; the manifest does not carry its own set sources;
  the interactive flow was tested with the plain prompter, not `bsddialog`; no medium carries a catalog or manifests yet; the booted system is the base-partial test set (host kernel, interim 1.6 loader).

## Source tree selection and migration to the monorepo (operator requirement, 2026-12-21)

Every existing Daemonarchy machine offers, at install time, to unpack `src` and `ports` into `/usr/src` and `/usr/ports`, each on its own ZFS dataset. With one monorepo these two trees are one view, so the installer changes in two ways.

1. **New installs.** The source option installs the monorepo only. The separate `ports` option is retired. The monorepo lives on a third, dedicated ZFS dataset (name and mount point: see open decisions), created with `-u` and mounted in order like the other shared datasets, and shared by all boot environments.
2. **Existing machines (migration).** The installer (and an upgrade path for installed systems) must migrate the old `/usr/src` and `/usr/ports` trees to the single monorepo view: create the monorepo dataset, populate it, and leave the machine with one source tree.

### Decisions (operator, 2026-12-21) and what is implemented

Builds still write nothing into this tree: outputs and logs go to `/usr/obj` and the Bazel output root, never to the source dataset.

| Question | Decision | Where |
|---|---|---|
| Dataset | `<pool>/monorepo`, mounted at `/usr/src` (the monorepo is the single source view), shared by every boot environment, created with `-u` and mounted in order. Offered only when the source option is chosen. The ports option is retired: no `/usr/ports` dataset on new installs. | `layout.py` (`datasets(..., source=True)`), `plan.py` |
| Compatibility | Generated from `build/fetch/taxonomy-map.tsv` inside the installed tree (never from a layout written into the installer): `/usr/ports/<category>/<name>` -> `/usr/src/pkgs/...` for every `port` row (in the boot environment, outside the dataset), and the old `/usr/src` paths from `src:<path>` origins as links **inside** `/usr/src` (`/usr/src/bin/ls` -> its taxonomy location). A path below another link (`sys/compat/linux` under `sys`), an identity row and rows with no destination (`pruned`, `port-pending`) get none. **Git stays clean:** when the checkout has a `.git`, every generated link is listed in an installer-managed block of `.git/info/exclude` (not a tracked `.gitignore`); a signed-set install without `.git` needs nothing. A link is **never** made over an existing path: anything tracked by git (even if deleted from the work tree), any existing file or directory, or a path whose parent is not a directory is skipped and reported as a conflict (`compatibility link NOT made, <why>: <link>` in the log, and in `var/db/daemonarchy/compat-links.json`); tracked files are never written. **Regeneration** when the taxonomy map changes: `daemonarchy-install compat-links --root R` (R is `/` on a running system) removes only symlinks recorded by the previous run, makes the new ones and rewrites the exclude block; `--dry-run` lists what would be made and the conflicts against the tree as it is now. The install plan cannot list conflicts in advance, because the new tree is not in place at plan time; it names the step, and `compat-links --dry-run` reports the conflicts for an existing tree. | `source.py` (`compat_links`, `regenerate`), step `compat-links`, verb `compat-links` |
| Existing trees | Never destroyed. They are surveyed (git status when there is a `.git`, else a checksum scan: no pristine source to compare with, so the tree is reported as possibly modified), snapshotted (`@pre-mono`), renamed to `<pool>/usr-src.pre-mono` and `<pool>/usr-ports.pre-mono` (`zfs rename -u`), set read-only and mounted at `/usr/old/src` and `/usr/old/ports`; a tree that is a plain directory is moved there. Destroying anything is a separate operator-confirmed action that no migration step performs (the plan's only `destroy` commands are undo commands for what the run itself made). | `migrate.py` |
| Content | A signed DIST-001 set from the install sources / medium by default (`source: "set"`, `source_set` or the catalog profile's optional `source_set`); network option: a git clone (`source: "git"`, https only, **not signature-checked**, and the plan says so). No shipped snapshot. | `config.py`, `source.py`, `frontend.source_info_for` |

Both paths exist. **New machines**: `source` in the install configuration (the interactive installer asks "Install the Daemonarchy source tree (the monorepo) in /usr/src", default no). **Installed machines**: `daemonarchy-install migrate-source --config FILE [--root /] --dry-run`; the dry run surveys the old trees, prints what it found (modified and untracked paths, or the checksum) and the plan; nothing is changed. The migration config is `{"pool", "source", "source_set" | "source_git", "sources", "trusted_keys", "allow_unsigned_dev"}`; the pool is only ever the named one, or the one that holds the root file system (other pools' datasets at the same mount points are ignored). Refused: a machine that already has `<pool>/monorepo`; an old tree whose `pre-mono` copy already exists. **Interactive:** `migrate-source --interactive [--source DIR|URL] [--trusted-key K] [--bsddialog] [--root /]` needs no file: it surveys the machine and shows what it found, asks where the monorepo comes from (signed set digest, or an https git URL), shows the plan, and changes nothing unless the operator answers yes (declining, or end of input, exits 3 with nothing changed). It builds the same configuration and runs the same plan as `--config`.

Two ZFS behaviours the first real run showed (both fixed): `zfs rename` and `zfs set mountpoint` remount a dataset on their own, so the rename uses `-u` and the final mount is conditional; and `zfs list` shows every mountpoint under the altroot, so the survey compares against `root + path`. The first attempt also saw the VM's own `zroot/usr/src` (same mount point, another pool) and started to snapshot and unmount it before ZFS refused the cross-pool rename; the undo restored it, and the survey now ignores datasets outside the pool.

Tests: `tests/installer-source.py` (36 tests: the compatibility links from synthetic and from the repository's own map, a source install on a scratch target with a real signed source set, the plan, refusals, the survey with git and checksum, the migration plan with no destroy step, a real run of a directory migration and its undo, the dry run, the interview), plus the plan, apply, frontend and manifests tests.

### Revised (operator, 2026-12-23): the monorepo is /opt/daemonarchy; /usr/src and /usr/ports are views

This replaces the 2026-12-21 rows above for the dataset, the compatibility links and the dialog. Their history stays as written.

- **One dialog.** The interactive installer asks "Install daemonarchy sources" (default no) and nothing after it. Yes means: (a) the monorepo is
  installed into `/opt/daemonarchy`, in a dataset the installer creates for it (`<pool>/opt` holds the mountpoint, `canmount=off`, as `usr` does;
  `<pool>/opt/daemonarchy` is mounted at `/opt/daemonarchy`, `setuid=off`, shared by every boot environment); (b) `/usr/src` and `/usr/ports` are
  symlink trees into `/opt/daemonarchy`; (c) shim Makefiles exist in those trees. Where the source comes from is not asked: the signed source set of
  the chosen profile when it has one, else a clone of the public repository (`DEFAULT_SOURCE_GIT`, https, not signature-checked, and the plan says so).
- **The views come from the monorepo's own tool.** The plan ends with one step, `source-views`, that runs `tools/mkviews/mkviews.sh` from the tree just
  installed (`--root <target>/opt/daemonarchy --as /opt/daemonarchy --src <target>/usr/src --ports <target>/usr/ports`), so the links point at the
  installed path and not at the target root. mkviews reads the import provenance (not the taxonomy map the old `compat-links` step read), makes each
  old component directory a real directory of links, and generates a `Makefile` in it (`all`, `check`, `clean`, `install`, `package`, the world
  targets at the top). The Makefiles exist only in the views: the monorepo carries no compatibility files. The `compat-links` step, verb and
  generator (`source.cc`) are gone. `mkviews.sh` finds the base system's `flua` on the install medium.
- **Migration** (`migrate-source`) follows the same layout: old trees are renamed aside as before (never destroyed), `create-opt` and
  `create-monorepo` make the datasets, the clone or set goes to `/opt/daemonarchy`, `source-views` builds the views, and `verify-migration` checks the
  tree and both view markers (`.daemonarchy-view`).
- **A signed source set** must carry the tree under `opt/daemonarchy`; the installer lays out whatever the set holds.
- Tested by the installer's unit tests (interview, plan goldens, migration) and by `tools/mkviews/mkviews_test.sh`; shown on a real FreeBSD host
  in [usr/src and usr/ports views](usr-src-ports-views.md).

QEMU end to end, 2026-12-21, amd64 (FreeBSD amd64 VM, QEMU/KVM) and aarch64 (FreeBSD arm64 VM, QEMU/hvf on a Mac), disks are `mdconfig` vnodes of images made for the run:
- **New install with the monorepo** (`installer-e2e.py install --source set --check`): `dtest/monorepo` mounted at `/usr/src` (`zfs list`: canmount on, mounted), `README` and `build/fetch/taxonomy-map.tsv` from the signed source set present, 463 links under `/usr/ports` (for example `usr/ports/security/opendoas -> /usr/src/pkgs/security/opendoas`, `usr/src/usr.bin/apply -> /usr/src/pkgs/sysutils/apply`, a link inside the tree), `var/db/daemonarchy/distribution.json` present; the e2e source set carries a committed `.git`: `git status --porcelain --untracked-files=all` in the installed `/usr/src` is empty and the exclude block is present; `CHECK OK`; no ports dataset. The image booted to the login banner on both architectures.
- **Migration** (`installer-e2e.py migrate-test`): an image installed without source was given the old layout (`dtest/usr/src` with a file of local work, `dtest/usr/ports`), then `migrate-source` ran (the dry run first). Result: `dtest/usr-src.pre-mono` and `dtest/usr-ports.pre-mono` read-only at `/usr/old/src` and `/usr/old/ports`, both `@pre-mono` snapshots, the local file intact, `dtest/monorepo` at `/usr/src` with the new content and none of the old, links in place (including the in-tree link and a clean `git status` in the new checkout): `MIGRATION CHECK OK`; the migrated image booted to the login banner on both architectures.
- **After #749, boot and the real-size set (2026-12-21):** new install with source and migration were re-run on FreeBSD amd64 and aarch64 VMs (`CHECK OK`, `MIGRATION CHECK OK`, in-tree link present, `git status --porcelain` empty with the exclude block). All four images (install with source; migrated) booted to the login banner under QEMU on a Linux host (aarch64 with KVM, amd64 with TCG). **Real-size source:** `mkset --monorepo PATH` packs this repository (checkout and `.git`, 50,683 tracked files) as the signed source set (636 chunks); `install --source set --real --check` installed it (about a minute on the amd64 VM) and generated 1176 compatibility links from the real taxonomy map (463 under `/usr/ports`, the rest in-tree), no conflicts, `git status` clean. **Git clone:** `install --source git` cloned `https://github.com/jordanhubbard/daemonarchy.git` with `--depth 1` into `dtest/monorepo`: same 1176 links, `git status` clean, `CHECK OK`, on both architectures. The clone is not signature-checked (the plan says so). Boot of the real-size and clone images was not run.
- **Default-enabled closure and later packages (checked 2026-12-21):** the installer installs exactly what the chosen manifest's set contains, and does not offer a selection of optional parts; those belong to the app installation workflow. Against the shipped manifests: `check_targets.py --tree .` reports 35 default entries, 4 with a build target, 31 pending (`build/closure/pending-targets.txt`), so a full default `base` or `desktop` set cannot be built yet and **the installer has not been run on one**; every e2e set so far is a `--partial` `base` (3 of 18 refs: the kernel, boot files and base of the build host). What is shown instead: a new test (`test_a_non_default_package_can_be_added_after_the_install`) adds a package that is not in the installed set to an installed target through the installer's own verified fetch, unpack and layout: the new store path appears, installed paths are skipped, no generation is made, the files are recorded, and a set signed by an untrusted key adds nothing. **Gap, stated plainly:** the existing app installation tool, `daemonarchy-pkg` (CLI and window), is built on pkg(8) (`pkg install|upgrade|delete -n`, pkg's cache and database) and has no Nix or DIST-001 backend, and `nix-install` has only `check`, `install` and `verify` for a whole set; nothing yet lets a user add a package to a 1.7 Nix system from either front end. That needs an owner decision (a DIST-001 backend for `daemonarchy-pkg`, or a new verb of this installer package that wraps the same steps, plus the profile/registration step once `sysutils/nix` is converted).
- The source set in these runs is a tiny test monorepo (README plus the real taxonomy map), not the monorepo; the migrated trees were fabricated files, not a real `/usr/src` (no git tree was surveyed on a real system: the git path is tested against a fake `git` only).

Not done: the interactive installer has no migration front end (the verb is a command); a real-size monorepo set and a git clone were not exercised; `bsddialog` was not used; "snapshot then destroy" for the old trees is deliberately not implemented; compatibility links for the old paths inside `/usr/src` are not generated (see the deviation).

## Licence limits on media and caches (operator decision 2026-12-23)

Ports carry `LICENSE_PERMS` words into the package metadata (`license_perms`: `pkgs/x11/nvidia-driver`, `pkgs/drivers-gpu/nvidia-kmod`, `nvidia-drm-612-kmod` and `linux-nvidia-libs` have `dist-mirror no-dist-sell pkg-mirror no-pkg-sell auto-accept`). What the build and the installer do with them:

- **`no-pkg-mirror` / `no-dist-mirror` (no redistribution).** `build/closure/mkdist.py set|apps` leave these packages out of a set unless `--include-restricted` (a private set, named `-private`, for the builder's own storage). The set's signed manifest says what it left out: `"license": {"withheld": [{"ref", "name"}], "no_sell": [refs]}`. An application whose whole closure is restricted is left out of `apps.json` and named in its top-level `"withheld"`. `mkdist.py restricted --index FILE` prints the store names that a cache publisher or a medium builder must not copy (`--no-sell` lists the other kind). An index entry gets the words from the `license_perms` of `nix_install` (eighth column of `mkindex.py`'s list, by `dist_set`), or from `no_redistribute` / `no_sell` ref lists in the index itself.
- **`no-pkg-sell` / `no-dist-sell`.** Packed (they may be mirrored free) and marked: `license.no_sell` in the set manifest and `"no_sell": true` on the `apps.json` entry, so release metadata shows what must not be sold.
- **The installer.** It reads `license.withheld` from the verified set manifest: the plan carries a warning that names the packages ("NOT on this medium ... fetch them from your own source after the install"), and `fetch-set` logs it and emits `@@withheld {"schema":"daemonarchy/install-withheld@1","packages":[...]}`. The user then fetches them with `pkg install` from their own source (for NVIDIA, the blobs are fetched at build time or by the user, as in 1.6).
- **What this does not reach.** The shared build cache (bazel-remote, MinIO) and any public Nix cache are published by tools outside this repository: they must filter with `mkdist.py restricted` (or the unified index's `no_redistribute` list, `build/nix/index.py`). Not done here.

## Distribution builds: base and desktop sets from //:world (2026-12-22)

`//build/nix/world:base_set` and `:desktop_set` (`dist_set` over every //:world component, plus `farmd_install`, `shims_install`
and `//pkgs/core/etc:etc_install`) are built as farmd `bazel-big` jobs on the amd64 builder. Components that cannot be built for
amd64 (45: the arm SoC drivers and `lib_libclang_rt_asan_dynamic`) are listed in `build/nix/world/incompat.bzl`; the aarch64 list
is empty until the aarch64 build has been run.

Contents (amd64): 2027 packages, 13 878 installed files, about 295 MB compressed dist, 551 MB store, 982 MB unpacked. Both sets are
identical in content, because the extra roots of `desktop` are ports that are not built yet. No restricted (NVIDIA) package is in
either set, so `license_perms` has nothing to withhold today; mkdist still would.

Manifest roots missing from both: the three `bazel://` ref names that differ from the `_install` targets (their content is in the
set), and the ports git, curl, lua54, ca_root_nss, sudo, bash, nix, tmux and jq. Missing from `desktop` as well: chromium, quickshell,
hyprland, aquamarine, aether, owe, omarchy, udiskie, python3, ia-writer-fonts, the NVIDIA driver/kmod/libs/DRM and the
gpu/wifi firmware and brcmfmac kmods.

Blockers found by installing the real media:

- 33 pairs of //:world components install the same paths (legacy taxonomy duplicates such as `share-*` and `pkgs-core-data-share_*`,
  `contrib-libedit` and `lib-libedit`); 1306 paths collide and 669 of them have different bytes. `mkindex` keeps the first owner and
  lists them in the index (`conflicts`) and the log. They must be fixed at the source.
- //:world has no `/etc` defaults (master.passwd, group, shells): `etc_install` supplies them.
- //:world has no boot loader (`boot/loader.efi`, `boot/lua/*`, `boot/defaults`): the kernel is there, but the installed system stops at
  the loader prompt (`cannot open /boot/lua/loader.lua`). The `stand` import is the blocker for a bootable base set.

End to end on the real amd64 base media (amd64-freebsd worker, root farmd): install job cancelled after 4 steps (during `unpack-set`,
exit 3), resumed (attempt 2), `install --check` OK (13 878 of 13 878 files present with their modes). Boot under OVMF/TCG reached the
loader and failed on the missing loader files, as above.
