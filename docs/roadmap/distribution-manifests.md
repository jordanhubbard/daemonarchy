# Distribution manifests (DIST-002)

- **Status:** active
- **Owning queue item:** [DIST-002](active-work.md#dist-002-distribution-manifests-are-first-class-and-drive-every-distribution-closure)
- **Completion / archival evidence:** pending; schema, validator, resolver and manifest-to-set tool exist with tests (`build/tests/test_manifest.py`), and `base`/`desktop` manifests are read by the installer (INSTALL-001; see [the closure](monorepo-closure.md))
- **Owner decision (operator, 2026-12-20):** distribution manifests are first-class citizens. A release engineer defines any manifest and its distribution set, and the installer consumes it at installation time. If the ISO has no default manifest the installer prompts for one, and manifests can be downloaded at install time. All distribution closures are manifest driven: nothing is listed by hand anywhere else.
- **Files:** `build/closure/manifest.py` (validate, digest, resolve), `build/tools/mkdist.cc` (`disttool resolve|closure|set|apps|restricted|catalog|dist-set`: manifest to DIST-001 set; C++ since 2026-12-24, with its own resolver that reads the same manifests as `manifest.py`), `build/closure/manifest.schema.json` (the same schema for other tools), `profiles/*.manifest.json`, `build/tests/test_manifest.py` (the manifest rules) and `build/tools/disttool_test.cc` (resolve, closure, set, apps, catalog; `//build/tools:disttool_test`).

A manifest answers one question: *what is in this distribution, and what does the installer say about it?* The set (DIST-001, [distribution format](distribution-format.md)) is the answer in bytes; the manifest is the answer in names. The manifest is the source, the set is derived from it by a tool, and a set records which manifest made it.

## The manifest file

A manifest is one JSON file named `NAME.manifest.json`, format `daemonarchy-manifest/1`. Unknown keys are refused, so a typo is an error and not a silent no-op. Integers only, no floats (the same canonical JSON as every DIST-001 object).

```json
{
  "format": "daemonarchy-manifest/1",
  "name": "desktop",
  "version": "1.7.0",
  "title": "Daemonarchy Desktop",
  "description": "The base system plus the Hyprland-based Omarchy desktop.",
  "default": true,
  "arches": ["amd64", "aarch64"],
  "includes": ["base"],
  "installer": {"min_disk_gib": 32, "min_ram_mib": 4096, "desktop": true},
  "roots": [
    {"ref": "port:x11-wm/hyprland"},
    {"ref": "port:www/chromium", "arch": ["amd64"], "note": "no aarch64 package"}
  ],
  "components": [
    {"id": "nvidia", "title": "NVIDIA graphics", "default": true, "when": "hardware:nvidia",
     "arch": ["amd64"], "roots": [{"ref": "port:x11/nvidia-driver"}]}
  ],
  "exclude": [],
  "build_dependencies": [],
  "signatures": []
}
```

| Key | Meaning |
|---|---|
| `name`, `version` | Label of the distribution (`[a-z0-9][a-z0-9._-]*`, dotted version). The identity is the digest, not the label. |
| `title`, `description` | What the installer prompts with. `title` is required. |
| `default` | This manifest is the one to install without asking, when several are offered on one medium. At most one default per architecture on a medium; two is an error when the choice list is made. |
| `arches` | `amd64` and/or `aarch64`. A set is built per architecture. |
| `includes` | Names of other manifests this one is composed from (see below). |
| `installer` | Hints for the installer: `min_disk_gib`, `min_ram_mib`, `size_mib` (an estimate, shown to the user), `desktop`. |
| `roots` | The default set: what this distribution requires and enables by default. Each is a `ref` with `"default": true`, optionally restricted by `arch`, with a free-text `note`. |
| `optional` | What can be installed later by the app installation workflow; never part of the set. Each is a `ref` with `"default": false` and a `note`. |
| `components` | Optional parts the installer can offer or choose by hardware (see below). |
| `exclude` | Refs to remove from the composition, including ones an included manifest contributes. |
| `build_dependencies` | What a build worker needs to *make* this distribution: Bazel, the JDK, toolchains. Never part of the runtime closure and never installed by the installer unless a worker manifest asks for them as roots. |
| `signatures` | `keyname:base64` strings, added at the release step; never part of the identity. |

### References

A `ref` names one thing to install. There are three forms and no others:

- `bazel://pkgs/core/echo` or `bazel://pkgs/core/echo:echo`: a package of this repository (a Bazel label).
- `port:category/name`: a port origin, mapped to its package by `build/ports/ports_index.json`.
- `world:members`: every member of `//:world` for the architecture (the base system, the kernel and the modules).

A manifest names roots only. What a root needs at run time is the closure tool's job (it reads the Bazel graph and the Nix `needs`/`provides` data) and is never guessed: a dependency the tool cannot see is reported as unresolved.

### Composition

`includes` composes manifests: `desktop` includes `base`. Resolution is depth first, each manifest once, in this order: included manifests (in the order listed), then the manifest itself. Roots are the union, each ref once, filtered by `arch`. `exclude` removes refs, including those an included manifest contributed. A cycle, a missing manifest, or an included manifest that does not support the requested architecture is an error that names the chain. Installer hints merge by taking the larger minimum, and `desktop` is true if any manifest says so. Build dependencies are collected separately, in the same order, and stay separate.

Manifests are found by name in an ordered list of directories (the first match wins), so a release engineer's own directory can shadow or extend the shipped `profiles/`.

### Components

A component is an optional part of a manifest: `id`, `title`, `description`, `default`, `when`, `arch`, `roots`. `when` says who decides: `user` (the installer offers it), `always`, or `hardware:ID` (the installer includes it when it detects that hardware, for example `hardware:macbook-bcm4364`). `default` says whether it is included when nobody chooses. Component ids are unique across a composition. A request for an id that no manifest in the composition defines is an error. The 1.6 files `desktop.cuda.packages` and `desktop.macbook.packages` are components in 1.7.

## Identity, signing and reference

- **Identity.** A manifest is identified by its digest: SHA-256 of its canonical JSON without `signatures` (`manifest.py digest`, the same rule as `dist.manifest_digest`). Two manifests with equal bodies are the same manifest whatever their file names or key order, and signing one never changes who it is.
- **Reference by a set.** `disttool set` records the manifest in the set manifest as `"manifest": {"name", "version", "digest"}` and stores the manifest file in the chunk store as `manifests/<digest>.json`, served next to `chunks/`, `paths/` and `sets/` (so local peers, S3 and GitHub serve it the same way, and the dnix sources can fetch it). Because the set digest covers that field, a signed set binds the manifest it was made from: the installer can show the title and description it got from the manifest, knowing the set really contains what that manifest says.
- **Trust.** The root of trust is the signed set. A manifest that arrives alone (downloaded to choose from) is **untrusted data**: the installer may display it and use it to find a set, but it installs only a set whose signature verifies against a trusted key, and refuses a set whose `manifest.digest` differs from the manifest it showed the user. A manifest may also carry its own signature (`daemonarchy-dist-manifest/1 <digest>`, Ed25519, ASCII message). The installer shows signed and unsigned manifests differently and asks the user to confirm an unsigned one. **PROVISIONAL:** the manifest and set signature messages are proposals until SIGN-001 fixes them, and a change touches only the signer and `pkgs/sysutils/daemonarchy-install/daemonarchy_install/verify.py`. Builders make unsigned manifests and sets; keys stay with the key holder.

## Making a distribution from a manifest

A release engineer writes `profiles/mine.manifest.json` (or keeps it in any directory or URL) and runs, on a host with the built packages:

```sh
python3 build/closure/manifest.py validate mine.manifest.json
bazel run //build/tools:disttool -- resolve mine --arch amd64 --dir .
bazel run //build/tools:disttool -- closure mine --arch amd64 --dir . --index index.json
bazel run //build/tools:disttool -- set mine --arch amd64 --dir . --index index.json --out STORE --abi ABI
bazel run //build/tools:disttool -- catalog --out catalog.json --dir . mine:amd64:SETDIGEST:MANIFESTDIGEST
```

`disttool` finds manifests only in the `--dir` directories (repeatable, first wins) and in `$DAEMONARCHY_PROFILES`; unlike the Python tool it has no default `profiles/` next to the script, so pass `--dir profiles` for the shipped ones. The `dist_set` rule (`build/dist/defs.bzl`) runs `disttool dist-set`, which makes the package index and the set in one process. The C++ resolver is a port of `manifest.py`'s `problems_of`, `resolve` and `digest`: the two are kept equal by hand, the shipped `profiles/` are resolved by both in their tests.

`set` writes the DIST-001 chunk store and prints the set digest. `index.json` (`daemonarchy-index/1`) maps each ref to the store path its build produced and to the refs it needs at run time; the closure tool ([closure doc](monorepo-closure.md)) produces it from the Bazel and Nix outputs. A ref the index does not describe is an error: the set would be incomplete. `--partial` builds what it can, reports the rest and names the set `NAME-partial` so no installer mistakes it for a release. The tool signs nothing and reads no key.

## The installer's contract

The installer ([nix-installer.md](nix-installer.md), `pkgs/sysutils/daemonarchy-install`) is the consumer. It works from a **choice list** and a **source** and never from a hand-written package list.

1. **Medium.** An ISO or boot image ships a `manifests/` directory with zero or more manifest files, a set store (or a pointer to one), and a choice list `catalog.json` in the existing `daemonarchy-profiles/1` format, written by `mkdist.py catalog`. Each profile entry has `id`, `title`, `description`, `arch`, `set` (the set digest), `manifest` (the manifest digest), `default`, `min_disk_gib`, `min_ram_mib` and `desktop`. Extra keys are ignored by older readers.
2. **Zero or one default.** The installer chooses by this rule for the machine's architecture: exactly one profile and no choice to make: install it; one profile marked `default`: preselect it (the user may change it); several profiles and no default: prompt with `title`, `description` and the size hints; none: prompt for a source (step 4).
3. **Choose.** The user picks a profile; the installer then lists the manifest's components, includes those `when: hardware:ID` it detects, offers those `when: user`, and builds the plan from the resolved composition. The plan model already takes a profile and a set digest; the components select which set the installer asks for (a distribution with optional parts is published as one set per tested combination, or as the base set plus component sets, which the release engineer chooses with `mkdist.py`).
4. **Download at install time (optional).** If the medium has no suitable manifest, or the user asks, the installer accepts a manifest URL or directory (or a catalog URL), downloads it through the same sources as sets (`--from`, `--discover`), validates it with the rules of `manifest.py`, shows it as untrusted, and finds its set by digest (`sets/<digest>.json` in the same sources). The user confirms an unsigned manifest; the set must still verify. A downloaded manifest cannot add packages to an already verified set.
5. **Verify.** Set signature, path signatures and `narHash` as today (INSTALL-001); then the check that the set's `manifest.digest` equals the digest of the manifest shown.
6. **Record.** The installed system records the manifest digest and set digest, so an upgrade or a support report knows which distribution is installed.

## What the installer does today

Implemented (as written 2026-12-21 in `pkgs/sysutils/daemonarchy-install/daemonarchy_install/manifests.py` and `frontend.prepare`; the Python engine was removed in #912 and the same logic is the C++ `pkgs/sysutils/daemonarchy-install/cc/manifests.cc` with `frontend.cc` and `manifests_test.cc`), with receipts in [nix-installer.md](nix-installer.md):
steps 1, 2, 4, 5 and 6 above (medium catalog and manifests; the default rule; download of a catalog and of `manifests/<digest>.json` from the sources, or a catalog or
manifest by path or URL; the set check and the check that the set's `manifest.digest` equals the catalog's; the install record `var/db/daemonarchy/distribution.json`).
**Trust applies as written**: the signed set is the root; a manifest is fetched by digest and must hash to it; the standalone `daemonarchy-dist-manifest/1` signature is optional;
an unbound, unsigned manifest needs explicit confirmation (`confirm_unverified_manifest` unattended). Not implemented: step 3's components (`when` and `user` parts), and
`--from`/`--discover` spellings (the sources are the installer's `sources` list). Receipts, 2026-12-21: the set of `profiles/base` made by `mkdist.py set --partial` (now `disttool set --partial`) (the three
packages standing for `world:members` were made from the build host; 15 roots not built) was installed from its manifest digest onto virtual disks and booted to the login banner on
amd64 (QEMU/KVM) and aarch64 (QEMU/hvf); a manifest changed under its digest was refused.

## Default and optional (operator, 2026-12-21)

The default set of a distribution is only what the distribution **requires and enables by default**. Everything that can be installed later is an *optional* component and is handled by the existing app installation workflow (CLI or desktop), not by the distribution set.

- `roots` is the default set. Every entry carries `"default": true`, so the audit is visible in the file; `"default": false` in `roots` is a validation error. A ref listed in both `roots` and `optional` is an error.
- `optional` lists what a user may add later, each with `"default": false` and a `note` saying why it is not default. Optional entries are not in the resolved roots, the closure, the set or the catalog; `resolve` reports them separately (`optional`) so the app installation workflow can offer them. An including manifest may promote an optional entry of the manifest it includes by listing it in its own `roots`.
- A component is default when `"default": true` (for example the hardware components, included when the hardware is detected); its roots are default entries and need targets. A component with `"default": false` is optional.
- Build dependencies are separate (see above) and are neither default nor optional.

Audit of the shipped manifests (judgment; operator to confirm): `base` keeps the Bazel `world:members`, Nix, the installer, the shims, farmd, git, lua54, jq, curl, ca_root_nss, bash, sudo and tmux, each used by the installer, the visual SDK or the checkout tools (verified 2026-12-24 against `profiles/base.manifest.json`: python3, python312 and py-sqlite3, listed here on 2026-12-21, are no longer base roots; the `overlay/` tree named then was removed from `main`, #1131). `net/rsync` is optional: only the 1.6 package list names it. `desktop` keeps the Hyprland/Omarchy session (hyprland, aquamarine, omarchy, daemonarchy, quickshell, the share picker, owe, owe-lockfeed, aether, the fonts, udiskie), the browser (chromium on amd64, epiphany on aarch64) and the firmware modules; the editors, utilities and viewers (cliamp, tobi-try, usage, omarchy-nvim, omawrite, omasnap, tensaku, omacalc, ttfx, omacut, herdr, lazydocker, tzupdate, tigervnc-viewer with fltk, 7-zip) are optional.

### The target check

`//build/closure:check_targets` (C++, `build/closure/check_targets.cpp`; test: `//build/closure:check_targets_test`) resolves `base` and `desktop` for both architectures, takes the default roots and the roots of default components, and requires each to have a target: `world:members` needs `build/world_members.bzl` to list members; a `bazel:` ref needs its BUILD file and target; a `port:` ref must be converted and its package present in the tree (state `imported` or `src-wins`; the ref evaluation is `build/closure/closure.cpp`, see [monorepo-closure](monorepo-closure.md)). The check **fails** on any default entry with no target.

Gaps that exist today are listed with a reason in `build/closure/pending-targets.txt`, so the gate is on from the start. That list only shrinks: the check also fails when a listed entry gains a target, or is no longer a default entry, so a line is deleted in the same change that lands the package. `check_targets --write-pending` regenerates it for review. Run on a checkout: `bazel run //build/closure:check_targets -- --tree .`; in the Bazel sandbox `pkgs/` is not test data, so the checkout-wide test skips itself there and the synthetic cases still run.

### No local MTA, share/mk optional (operator, 2026-12-21)

No MTA (sendmail, dma or any other) is in a default set; it is an optional component installed later by the app installation workflow. `share/mk` (`bsd.*.mk`) is optional too. `check_targets` fails on a default ref that names either, on a //:world member that is one (`dma`, `dma-mbox-create` and `mailwrapper` are in `build/world_exclusions.txt`, so they stay in the tree as optional packages but are not in //:world), and on a default `rc.conf`, `periodic.conf` or `rc.d/inetd` that enables a sendmail or mail-queue job, mails periodic output, or passes `-w`/`-W` (tcp_wrappers) to inetd. Defaults now: `sendmail_*_enable` NO, periodic output to `/var/log/{daily,weekly,monthly}.log` and `/var/log/security`, the mailq, queuerun, hoststat, aliases and mail-rejects periodic jobs off, cron logs job output through syslog when `/usr/lib/sendmail` is not executable (mail delivery is unchanged once an MTA is installed), `rc.d/virecover` keeps recovery files and logs when there is no `sendmail`.

### tcp_wrappers

tcp_wrappers is not part of 1.7 (no libwrap, no `hosts.allow`; the access controls are `sshd_config` and the packet filter). The same check fails if any manifest ref (default, optional, component, exclude or build dependency) names tcp_wrappers, libwrap or tcpd, or if a default configuration under `overlay*`, `profiles` or `release` contains a file or a line that expects `hosts.allow`/`hosts_access`/libwrap. None does today.

## What exists and what does not

- Exists and tested (30 tests): the schema and validator, digests, composition, components, arch filtering, build-dependency separation, the closure over an index, set creation with the manifest recorded (and a real unpack of the result), the catalog (checked against the installer's own parser) and the two shipped manifests.
- Not done: the closure tool that builds `index.json` from Bazel and Nix outputs ([closure doc](monorepo-closure.md)); installer support for components; manifest signing; a signature scheme beyond the provisional message; a Bazel rule that builds a set from a manifest.
- The 1.6 files `overlay/usr/local/share/daemonarchy-installer/profiles/*.packages` are the ancestors of these manifests; they stay for 1.6.x only (the `overlay/` tree is not on `main`).


Python (operator, 2026-12-21): the base manifest has no Python root and the check fails on one; the desktop manifest lists `port:lang/python3` as a root only while `build/closure/python-allowlist.txt` (default desktop components that need Python at run time, each with a reason) is not empty. Python is optional otherwise.
