# What `desktop_set` must contain (2026-12-29)

## State on 2027-01-02

`desktop_set` on aarch64 now packs the desktop: the roots listed in `_DESKTOP_AARCH64` of `build/nix/world/BUILD.bazel`, each with everything its
`deps` name (`nix_closure_aspect`). The set build fails when a run-time dependency (`rdeps`) has no package, or when a root of the manifest is
neither packed nor named in `DESKTOP_GAPS`. The amd64 set has no desktop packages yet; `DESKTOP_GAPS["amd64"]` names each missing root.

Not in the aarch64 set, because no package exists in the monorepo (omarchy and daemonarchy declare no run-time dependencies, so the check above
does not catch these): a display manager (x11/sddm), WirePlumber, xdg-desktop-portal and its backends, UPower,
ConsoleKit2, xdg-utils, xdg-user-dirs, the GNU userland (coreutils, findutils, getopt), gnugrep (ignored in `.bazelignore`),
flock, inotify-tools, gum, gnome-keyring, hyprpicker, hyprsunset, slurp, wtype, and the Nerd and Font Awesome fonts.

The terminal is foot (`pkgs/x11/foot`), Omarchy's first preference; `xdg-terminal-exec` and `setsid`, which the Super+Return binding needs, are small
stand-ins in `pkgs/x11-wm/daemonarchy-session`. The session starts from a console login (same package). On a Pi booted by UEFI/ACPI the display is the firmware framebuffer
(`efifb_drm`, software rendering). The VideoCore modules are in the set but nothing loads them: ACPI gives them no device to probe, and there is no
userland loader for Linux modules. The sections below are the 2026-12-29 analysis.

- **Status:** active
- **Scope / notes:** the intended contents of `desktop_set` against `base_set`; a statement of shape, no rule changes. Evidence: rebuild of both release blockers at 8d8bcf632b.
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd)
- **Completion / archival evidence:** `desktop_set` report lists no missing desktop root that has a target (not yet true).

Finding of the rebuild of the two release blockers at 8d8bcf632b (amd64 and aarch64, all four set builds exit 0): `//build/nix/world:desktop_set` is not a
desktop set. `build/nix/world/BUILD.bazel` makes `base_set` and `desktop_set` in one loop over the same package list (`//:world` components minus
`INCOMPATIBLE`, farmd, shims, etc, kernel, `zfs.ko`, loader.conf, skeleton). Only the manifest name differs, which the report uses. Measured: both sets
have 2,042 packages on amd64 (1,870 on aarch64) and the set report lists the desktop roots as missing: `//pkgs/www/chromium:chromium`, the nvidia kmods,
`if_brcmfmac`, `hyprland-preview-share-picker`, and every `port:` root. A desktop image built from it is a base system.

This page states the intended shape. It changes no rule.

## How the desktop set differs from base

`profiles/desktop.manifest.json` is `base` plus roots. Resolving both with `farmctl build world --manifest NAME --list` (the labels of the closure, per ABI)
and subtracting gives exactly these labels that only the desktop closure builds (the rest of the closure is shared with base):

amd64 (20):
- compositor and shell: `pkgs/x11-wm/{hyprland,omarchy,daemonarchy,hyprland-preview-share-picker}`, `pkgs/x11-toolkits/aquamarine`, `pkgs/x11/{quickshell,owe,owe-lockfeed}`, `pkgs/x11-themes/aether`, `pkgs/x11-fonts/ia-writer-fonts`, `pkgs/sysutils/udiskie`
- browser: `pkgs/www/chromium:chromium` (the Chromium 154 recipe, #1177)
- interpreter the desktop components need at run time: `pkgs/lang/python312`
- kernel modules and firmware: `pkgs/drivers-gpu/nvidia-kmod`, `pkgs/drivers-gpu/nvidia-drm-612-kmod`, `pkgs/x11/{nvidia-driver,linux-nvidia-libs}`, `pkgs/drivers-wireless/if_brcmfmac:pkg`, `pkgs/graphics/gpu-firmware-kmod`, `pkgs/net/wifi-firmware-kmod`

aarch64 (21): the same shell and fonts, `pkgs/www/epiphany` in place of Chromium, `python312`, `gpu-firmware-kmod`, `wifi-firmware-kmod`, and for the Raspberry Pi
`pkgs/drivers-gpu/rpi-videocore-linux` and `pkgs/linux-compat/linuxdrv_{core,drm,loader,platform_of,rpi_fw}` (all `*_nix`). No nvidia, no brcmfmac, no Chromium.

So `desktop_set` = the `base_set` package list plus, per ABI, the packages above. Their run-time dependencies are packages of base or of the shared closure
(the `port:` roots of base and the 137-package closure of the desktop roots counted in `docs/roadmap/installer-media.md`), and the set packer packs the
closure of the manifest roots.

## What has to change for it to be one

1. `dist_set` takes only `nix_install` packages (`build/nix/world/install.bzl` `NixPkgInfo`: pname, needs, provides, version, tree, manifest). The desktop
   components are `upstream_build`, `daemonarchy_pkg` or kmod targets; the repository has two other packagers for them: `nix_pkg` (`build/nix/defs.bzl`, a
   different `NixPkgInfo` with meta/tarball and no tree or version field) and `nix_port` (`build/nix/ports/nix_port.bzl`, `NixPortInfo`). Pick one provider
   for `dist_set` (the least change: give `nix_pkg`'s provider `version`, `tree` and `license_perms`, and let `dist_set.pkgs` accept it) and make the packers
   emit what `disttool dist-set` reads (`--list`: ref, pname, version, tree, manifest, needs, provides, license perms).
2. A `nix_pkg` target for each label above that has none. As measured at 8d8bcf632b only the six `linuxdrv`/`rpi` labels have one; the others are
   `NONIX`: hyprland, aquamarine, quickshell, owe, owe-lockfeed, aether, omarchy, daemonarchy, ia-writer-fonts, udiskie, epiphany, chromium, the nvidia
   packages, `if_brcmfmac:pkg`, `gpu-firmware-kmod`, `wifi-firmware-kmod`, hyprland-preview-share-picker. The `farm-nix-run` branch already adds `_nix` targets for
   ports by generator; the desktop labels should come from the same generator, not by hand.
3. `desktop_set.pkgs` = the base list + those targets, selected per CPU as `base_set` already selects the kernel (`select` on `@platforms//cpu:aarch64`), so the
   aarch64 set has no Chromium, no nvidia and the amd64 set has no `linuxdrv_*`/`rpi` packages.
4. Respect redistribution flags (`LICENSE_PERMS`; nvidia blobs are fetched at build time, operator decision 2026-12-23): `dist_set` already withholds a package
   whose `license_perms` forbid it and the report says so.
5. Acceptance: `desktop_set` report has no `missing` entry for a desktop root that has a target; the set's package count exceeds base by the labels above and
   their new closure; `dnix verify` reads it; the amd64 set contains `usr/local` or `usr` Chromium files and the Hyprland binaries.

## Known build failures in the desktop closure (same run)

- `//tools/installer-e2e:installer-e2e`: missing TLS libraries at link (fix in PR `fix/dnix-tls-link-users`).
- aarch64 `linuxdrv_core.ko` (and the other `kbi_providers`): `read_rflags()` is x86-only, in about a dozen files of `pkgs/kernel/linuxdrv/kbi_providers`; the Pi
  needs an arm64 interrupt-state primitive (`daif`) behind one helper before `linuxdrv_*` can be part of an aarch64 desktop set.
