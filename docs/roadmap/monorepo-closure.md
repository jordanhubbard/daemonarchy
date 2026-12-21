# The 1.7 required closure

- **Status:** defined; `build/closure/closure.py` computes where it stands; the first status table and the proposed import order are below.
- **Decision (operator, 2026-12-20):** the required closure for 1.7 is the union of the `base` and `desktop` manifests (`profiles/base.manifest.json`, `profiles/desktop.manifest.json`); `desktop` includes `base`. All distribution closures are manifest driven ([distribution manifests](distribution-manifests.md)). The `worker`, `docker-host`, `rescue` and hardware-overlay profiles are optional manifests and add nothing to the required closure or to the priorities. Anything a build worker needs (Bazel, the JDK, toolchains) is a build dependency, listed apart from the runtime closure.
- **Everything below the decision is a proposal** until the operator confirms it.

## Definition

For each architecture (amd64, aarch64) resolve `base` and `desktop` with `build/closure/manifest.py`. The required closure is the union of:

1. every root the two manifests name: `bazel:<label>` and `port:<origin>` refs, and
2. every member of `//:world` (the `world:members` root), as classified in [monorepo-world-member-classification.tsv](monorepo-world-member-classification.tsv). The list a member is on (`WORLD_MEMBERS`, `_AMD64`, `_AARCH64`) decides which architectures need it.

Build dependencies (`port:devel/bazel9`, `port:java/openjdk21`) are reported on their own. Optional components (`cuda`, `nvidia`, `macbook-bcm4364`) are not part of the required roots.

## The tool

```
python3 build/closure/closure.py --tree <monorepo checkout> [--ports-tree /usr/ports] \
    [--pending <provenance dir or tsv of an open pull request>]... [--graph deps.json] [--format text|json|tsv]
```

It reads the manifests, the importer provenance (`build/fetch/provenance`), the converted ports index (`build/ports/ports_index.json`), the path map (`build/fetch/freebsd-path-map.json`: exclusions and prefix rules) and the world-member classification. Per root or member it reports one state:

| State | Meaning |
|---|---|
| `imported` | on main: the provenance names it and the file is in the tree |
| `src-wins` | a port origin that a source component already provides ("source wins over ports") |
| `in-open-pr` | in the provenance TSV of an open pull request given with `--pending` |
| `slice-not-landed` | a path rule or the ports index maps it, nothing imports it yet |
| `unconverted` | the port exists in the ports tree, not in the converted index |
| `missing` | provenance or a manifest names it, the tree does not have it |
| `left-behind` | excluded from the monorepo on purpose (reason from the path map, for example `stand`, `rescue`) |
| `unresolved` | no input knows it. Never reported as imported |

Members under a `tests/` directory count as validation, not world, whatever the classification says (a heuristic; the tool reports the tier). `test-only` is validation. `drop-candidate` and `replace-by-intent` are operator decisions.

What it cannot see is printed at the end of every run: Bazel dependencies between targets (give `--graph` a `bazel query` dump to add them), whether an imported package builds or matches the old tree (that is the stagecmp check), open pull requests unless given, ports outside the index unless `--ports-tree` is given, and run-time dependencies of ports. The graph collector was not run for this first table (the tree is a sparse clone; no full Bazel load), so the closure below is roots and world members, not their transitive dependencies.

Tests: `build/tests/test_closure.py` (synthetic tree; also run on msibsd). Deriving sets and the installer catalog from a manifest is `build/closure/mkdist.py` ([distribution manifests](distribution-manifests.md)): `mkdist.py resolve|closure|set|catalog`. A set needs an index (`daemonarchy-index/1`) of built store paths; building that index is the job of the nix slice once packages exist, so a real set can only be made for the part of the closure that builds.

## Status at 2026-12-20

Recorded output: [monorepo-closure-status.txt](monorepo-closure-status.txt) (main at ebe9f8f5, open PRs #696, #719, #726, run on msibsd with `/usr/ports`).

| Group | imported | in open PR | not landed | left behind | other |
|---|---|---|---|---|---|
| `//:world` members, world tier (2,048) | 632 | 954 | 404 | 58 | |
| world members, validation tier (1,088) | 9 | 2 | 1,075 | 2 | |
| world members, operator decision (51) | | | | 51 | |
| manifest roots (51) | 3 | 0 | 0 | 0 | 47 unconverted, 1 missing |
| build dependencies (2) | 0 | 0 | 0 | 0 | 2 unconverted |

World-tier members not yet on main, by source directory: kernel modules 944 (all in PR #696), `lib` 181, `sbin` 89, `usr.bin` 41, `bin` 37, `krb5` 33, `cddl` 18 (4 in PR #726), `secure` 5, `sys` 4 and `usr.sbin` 2 (PR #696 and #719).

The 51 manifest roots: three are on main (the installer, the shims, `textproc/jq`). One is missing: `bazel://pkgs/core/nix:nix`, the Nix package manager itself (the Nix layer for world components exists, the tool does not; `sysutils/nix` is in the ports tree). The other 47 are ports present in the ports tree and absent from the converted index. That includes git, python, lua, tmux, curl, rsync, sudo, bash, ca_root_nss, the omarchy and hyprland stack, chromium, epiphany, firmware and the NVIDIA kernel modules. These, not `//:world`, gate the first installer closure.

## Proposed import order

1. **First world build** (needed before either cold build can run): finish the open PRs (kernel #696 with CTF #726, hostapd #719), then `lib` (181; includes libpam, libcasper, libalias, ofed), `sbin` (89), `usr.bin` (41), `bin` (37), `krb5` (33), `cddl` (18), `secure` (5), `usr.sbin` (2). That is 404 members plus the 954 in open pull requests. Hermetic libc and the LLVM slice stay on the existing lists.
2. **First installer closure, base** (needed to install and rebuild on a new system): `bazel://pkgs/core/nix:nix`, then the 11 base ports: git, python3, python312, py-sqlite3, lua54, tmux, curl, rsync, ca_root_nss, sudo, bash. Proposal: convert them with the same ports pipeline, in that order of dependency, starting with ca_root_nss and curl (git and python need them).
3. **Build tooling for the builders:** `devel/bazel9` and `java/openjdk21`. Workers already have them from the base images, so this is not on the path to the first ISO; it is on the path to a worker that is built from the monorepo.
4. **First desktop closure:** 36 desktop roots. Proposal for order: omarchy ports and quickshell first (small, ours), then hyprland, aquamarine and their libraries, then fonts and utilities, then chromium (amd64) and epiphany (aarch64), then firmware and kernel-module ports. Kernel-module ports (`nvidia-kmod`, `nvidia-drm-612-kmod`, `if_brcmfmac-kmod`, `gpu-firmware-kmod`, `wifi-firmware-kmod`) belong under `//drivers`, not `//pkgs`; that is a proposal.
5. **Validation only:** 1,075 test members. They validate the import and the world build; neither the first world build nor the first installer needs them. Run them once the world builds.
6. **Operator decisions:** the 51 `drop-candidate` and `replace-by-intent` members are already left behind; confirm. Decide whether the first desktop closure ships chromium and epiphany, which are the largest ports to convert. Confirm that `ports-mgmt/daemonarchy-pkg` and octopkg are replaced by the shims and not imported.

What the cold amd64 and aarch64 world builds need: item 1 in full, plus the Nix layer lists regenerated after each slice (`build/gen_world_members.py`). They do not need items 2 to 6.

## Re-running

Run the tool after each import slice lands and replace the recorded status file. A member that moves from `slice-not-landed` to `imported` is evidence only that its files are on main; a green stagecmp and a world build are the evidence that it is correct.
