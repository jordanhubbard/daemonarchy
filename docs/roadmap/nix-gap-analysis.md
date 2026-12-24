# Nix on Daemonarchy: what upstream already has (NIX-001 to NIX-003)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goals NIX-001, NIX-002 and NIX-003
- **Completion / archival evidence:** pending. This is a survey of public upstream repositories. Nix was not installed, built or run, and no package was built.
- **Verification (2026-12-24):** a dated survey (2026-12-16) of upstream repositories; the upstream paths (`src/libstore/freebsd/`, `src/libutil/freebsd/freebsd-jail.cc`, `packaging/scripted-installer/install-freebsd-multi-user.sh`, `pkgs/os-specific/bsd/freebsd`) are in `NixOS/nix` and `NixOS/nixpkgs`, not in this repository, and were not re-checked. Since then the kernel question was decided (1.7 keeps a modified FreeBSD kernel, 2026-12-16), the Nix 2.37 trial ran ([nix-freebsd-trial-20261217.md](nix-freebsd-trial-20261217.md)) and `pkgs/sysutils/nix` is in the tree. The "66 `pkg` command lines in 19 files under `overlay/`" count is of the 1.6 tree; `overlay/` is no longer on `main` (#1131) and the shims are C++ (#1157). Step 1 to 4 below are not "none started" any more.
- **Method:** the public `NixOS/nix` and `NixOS/nixpkgs` repositories, read through the GitHub API on 2026-12-16. Statements about behaviour are what the file names, headers and commit messages show; I did not read the implementations in full.

## Findings

1. **Upstream Nix has FreeBSD code, and it builds in jails.** `NixOS/nix` master (active in December 2026) has a `src/libstore/freebsd/` derivation builder (`freebsd-derivation-builder.cc` and a chroot variant), `src/libutil/freebsd/freebsd-jail.cc` (a jail that is removed, with its mounts unmounted, when the build ends), and `packaging/scripted-installer/install-freebsd-multi-user.sh`. The builder includes the netlink and `net/if.h` headers, which suggests it also sets up a network interface for the jail; I did not read that code. This is the sandbox NIX-002 ("Nix integrated fully with jails") asks for, and it already exists upstream.
2. **nixpkgs has a FreeBSD package set.** `pkgs/os-specific/bsd/freebsd` builds FreeBSD userland and kernel pieces as Nix packages from FreeBSD source (changed as recently as November 2026), and `release-cross.nix` has an `x86_64-freebsd` target and a FreeBSD bootstrap-tools job. I did not find an `aarch64-freebsd` target in the files I checked, which matters for the Pi images.
3. **FreeBSD support in nixpkgs is a work in progress.** There are open nixpkgs issues for FreeBSD build failures, including a FreeBSD 15.1 port with a bootstrap libc++ incompatibility. NIX-003 ("every component is a Nix package") is therefore a large job even where a base exists.
4. **Nix is not installed on sparky** (`which nix` finds nothing), so nothing here was tried.

## What this means for the goals

| Goal | Reading |
| --- | --- |
| NIX-001 (Nix replaces `pkg`; `pkg` becomes shims) | Upstream Nix runs on FreeBSD, so the main work is the packaging (NIX-003) and the shim layer, not a port of Nix itself. The shim contract (which `pkg` verbs and exit codes the installer, GUI and scripts rely on) is drafted in [the `pkg` shim contract](pkg-shim-contract.md), from the installer and scripts only; 66 `pkg` command lines in 19 files under `overlay/`, `scripts/` and the top-level build scripts (a count of `pkg install|add|delete|fetch|query|info|…` matches, not an audit). |
| NIX-002 (Nix and jails) | The jail builder exists upstream. The work left is integrating it with Daemonarchy's own jail use and testing it on our kernels. |
| NIX-003 (everything is a Nix package) | The largest item. Ports are about 36,000 make files (see the Bazel scale note in [the 1.7 plan](release-1.7.0.md)); nixpkgs's FreeBSD set covers the base system, not the ports we ship. |

## A tension in the plan that needs your decision

The 1.7 plan says 1.7 is "no longer compatible with FreeBSD", but NIX-002 asks for **jails** and DOCKER-001 asks for the **Linuxulator**. Both are FreeBSD kernel features, and Nix's jail sandbox is written against them. If 1.7 keeps the FreeBSD kernel and drops only the FreeBSD ABI, ports and `pkg` compatibility, these goals are largely buildable on upstream work. If 1.7 replaces the kernel, jails and the Linuxulator do not exist and NIX-002 and DOCKER-001 would have to be redefined. This is the open "identity" question in the plan, and it decides how much of the Nix and Docker work is integration and how much is invention.

## Proposed first steps (none started)

1. Decide the kernel question above.
2. On a FreeBSD worker, install upstream Nix and build one small package with its jail sandbox, on amd64 and aarch64, to find out whether the upstream FreeBSD support works on our kernel and what the Pi 4 and Pi 5 need.
3. Write the `pkg` shim contract from the installer's real uses of `pkg`.
4. Pick one slice of the system (the installer and its dependencies) as the first set of Nix packages.
