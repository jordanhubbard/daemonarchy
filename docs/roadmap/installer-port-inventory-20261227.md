# Porting the rest of the 1.6.x installer to 1.7: inventory, dispositions and work slices

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd)
- **Completion / archival evidence:** proposal (docs only); nothing is ported by this document.
- **Scope / notes:** the base image and its manifest. The desktop installer comes later; what only the desktop needs is marked slice I and deferred.
- **Method:** every file of `overlay/` of the 1.6.2 tree (`origin/release/1.6.2`, 104 files) was listed with its size and its header read; the 1.6.2 top level (`build-iso.sh`, `live-post.sh`, `apps/`, `extensions/`, `native/`, `scripts/`, `tools/`, `secureboot/`) was listed; what 1.7 already has was found in `system/`, `pkgs/sysutils/daemonarchy-install`, `pkgs/sysutils/daemonarchy-debug`, `release/live`. Efforts are estimates, not measurements: one "agent-day" is a focused working day of one agent including its farm builds and tests.
- **Rules applied:** all of it is our own code, so it is rewritten, not wrapped. C++17 in the style of `system/farmd-cpp` or Lua; sh only for rc(8)/UX glue that FreeBSD needs as a script; no new Python; the superseded code is deleted in the change that replaces it (on 1.7 that mostly means "was never imported"; the 1.6.x tree keeps its own copies). poudriere, pkg and make-era pieces stay behind. No USB device is written and omarchy.local is not touched by any of the testing.

## What 1.7 already has (so these are not "ports")

| 1.6.2 | 1.7 today |
| --- | --- |
| `install` (995 lines of bash) and its pkg-based flow | `pkgs/sysutils/daemonarchy-install` (C++17): catalog, manifests, plan, apply, farmd job, verification, UEFI boot entry, stage summary, bsddialog interview |
| `progress-model.py`, `progress-dashboard.py`, `charm.py`, `sound.py`, `debug-events.py` | `system/installer-ui` (progress model, dashboard, fullscreen, charm, sound player, debug events), C++17 |
| the visual SDK (`daemonarchy_visual/*.py`, 20 modules) | `system/visual` (C++17 with Lua scenes) |
| `daemonarchy-extensions`, the games | `system/extensions`, `extensions/` Lua games |
| `daemonarchy-gpu-report` | `system/gpu-report` |
| `platform-boot.py` | `system/platform-boot` |
| `remote-debug` (listen, approve, ssh) | `pkgs/sysutils/daemonarchy-debug`: the pairing core only (see slice F) |
| the loader | `pkgs/boot/stand`, `//secureboot` brand and hook |
| `daemonarchy-pkg` (Python GUI) | `pkgs/sysutils/daemonarchy-pkg` (dnix, `pkg` shim) |

What is not there is everything that makes the 1.6.x installer feel like one product: the configurator's screens as they were, the live session that starts them (today a 20-line `release/live/live-session` that runs `daemonarchy-install interactive --bsddialog`), the network bring-up, the first-boot services, rescue, and the diagnostics.

## Slices

Each slice owns its files; no two slices edit the same file. Where a slice needs a hook in another's file, it asks for a named function and stops there (the interface is listed). Estimates are for the base image only.

### A. Live session and console UX (`daemonarchy-live`)
- **Replaces:** `launch`, `install-screen`, `dashboard`, `install-views`, `install-failed`, `live-power`, `install-tmux.conf`, `keymap`, `logo.txt`, `usb-first.lua`, and today's `release/live/live-session`, `live-shell`, `ttys`, `gettytab`.
- **What:** one C++17 program started by getty on the first console and the serial console: console keymap and font, the welcome (logo, optional charm), the CIDATA unattended-install check, the choice install / shell / debug / rescue, the installer under `system/installer-ui`'s dashboard (full screen when the terminal can, plain lines on serial), the failure screen (retry, shell, `daemonarchy-debug listen`, what to send), power without reading the medium (`live-power`), the loader hook that prefers the medium.
- **Files it owns:** new `pkgs/sysutils/daemonarchy-live/**`; `system/installer-ui/**` (adds the install-event adapter); `release/live/{live-session,live-shell,ttys,gettytab,loader.conf,rc.conf}` (deleted or rewritten); `pkgs/boot/stand/lua/usb-first.lua` (new file in the loader's Lua directory); `tests/installer-media/**` gets the cases for the screens.
- **Interface:** reads the `@@progress`/`@@phase` events and the summary that `daemonarchy-install` already writes (`/var/log/daemonarchy-install.log.events`); calls `daemonarchy-install interactive` and `daemonarchy-net` (slice C).
- **Effort:** 6 to 8 agent-days (the dashboard and charm exist; the work is the session, the event adapter, serial/vt100 behaviour and the acceptance cases).

### B. Configurator and first boot
- **Replaces:** `configurator` (1325 lines: greeter, keyboard, account, hostname, timezone, disk step), the answers-file/autoinstall path, `checkout-options`, `daemonarchy_clock`, `daemonarchy_greeting` (the chime half is slice D), `sound-setup` (slice D), `daemonarchy-checkouts` (the monorepo at /opt/daemonarchy already replaces it).
- **What:** the interview screens as the 1.6.x configurator showed them (keyboard layout with live preview, locale, time zone by region, account with password strength and an optional SSH key, hostname, swap size, disk with a plain-words summary), with `--bsddialog` and a charm skin; an unattended answers file (`daemonarchy-install.conf` on a CIDATA drive or the URL of one); the first-boot steps as one C++ program `daemonarchy-first-boot` run by a 10-line rc.d glue: set the clock before ntpd on machines without a battery clock, apply the answers that must wait for the running system (accounts' keys, locale), print the welcome.
- **Files it owns:** `pkgs/sysutils/daemonarchy-install/cc/{interview,frontend,config,manifests}.{cc,h}` and their tests; new `pkgs/sysutils/daemonarchy-first-boot/**`; `pkgs/sysutils/daemonarchy-install/BUILD.bazel`; the `etc/rc.d` glue file for first boot; `profiles/*.manifest.json` only for fields the interview needs (no schema change without the manifest owner).
- **Effort:** 8 to 10 agent-days (the largest user-visible slice; the engine side exists).

### C. Network and Wi-Fi (`daemonarchy-net`)
- **Replaces:** `network-bringup` (1245 lines, NET-001), `network-addresses`, `netselect/daemonarchy-netselect` (NET-002), `daemonarchy-t2link`, their `.conf`/`rc.conf`/dhclient hook files.
- **What:** a C++17 program and library: detect interfaces, bring up Ethernet by DHCP, USB tethering, Wi-Fi (scan, choose, WPA2/WPA3 personal and open, a saved profile kept with the debug grant, regulatory domain, firmware load for the chips the tree supports), pick the default route and `resolv.conf` when several links are up (NET-002), the Apple T2 internal link left IPv6 link-local, and the screens (bsddialog and plain) for the live session and for first boot. It is used by the installer (source fetch, signed set over the network), by `daemonarchy-debug`, and by the installed system's rc.
- **Files it owns:** new `pkgs/net/daemonarchy-net/**`; the dhclient hook data files in `pkgs/net/dhclient/` (`dhclient-enter-hooks`, `dhclient-exit-hooks`, `daemonarchy-netselect.conf`); the rc.conf.d fragments it installs; `pkgs/core/etc` only for the network lines of `etc_system_install`.
- **Interface:** `daemonarchy-net up [--interactive]`, `daemonarchy-net addresses` (what `daemonarchy-debug listen` shows), `daemonarchy-net wifi save|restore`.
- **Effort:** 8 to 10 agent-days (Wi-Fi under QEMU can only be shown with a virtual access point; real hardware is needed for the drivers, which is the operator's test).

### D. Sound and audio
- **Replaces:** `sound.py`, `sound`, `sound-setup`, the chime half of `daemonarchy_greeting`.
- **What:** `system/installer-ui/sound.*` already plays the cues; left: choosing the output device and volume, the quiet/normal setting from the interview, the cue calls from the live session and the engine events, and the boot chime and first-boot welcome.
- **Files it owns:** `system/installer-ui/sound*.{cc,h}`, `sound-cues.lua`, new `pkgs/sysutils/daemonarchy-first-boot/chime.*` (shared with slice B through one function, `play_cue(name)`).
- **Effort:** 2 to 3 agent-days.

### E. Hardware detection and platform
- **Replaces:** `secureboot-options`, `apple-firmware`, the base-image half of `gpu-config` (display driver choice without the desktop), the PCI id table `gpu-ids` (data), disk detection beyond `geom disk list` (removable media, NVMe namespaces, RAID metadata, "this disk has Windows" notice).
- **What:** `daemonarchy-hwprobe`, a C++17 program that prints a JSON inventory (CPU, RAM, disks with their partition tables and what is on them, firmware Secure Boot state, TPM, network and Wi-Fi chips, GPU, Apple T2, Raspberry Pi board) that the installer, the live session and the debug tool consume; Secure Boot and Apple firmware staging become preflight steps of `daemonarchy-install`.
- **Files it owns:** new `pkgs/sysutils/daemonarchy-hwprobe/**`; `pkgs/sysutils/daemonarchy-install/cc/{inventory,preflight}.{cc,h}` (the `inventory` file moves to this slice; B no longer touches it); `system/platform-boot/**`; `system/gpu-report/**`.
- **Effort:** 5 to 7 agent-days.

### F. Remote debug, diagnostics and tracing
- **Replaces:** the rest of `remote-debug` (status publishing, retained grant across reboot, resume at boot, Wi-Fi profile retention, snapshot/observe, activity lines), `debug-observe`, `daemonarchy_debug` (rc.d), `install-diagnostics`, `install-trace`, `install-trace-sampler`, `login-trace`.
- **What:** extend `daemonarchy-debug` with `snapshot`, `observe`, `resume`, `status` published to `/var/run/daemonarchy-debug.status`, and a retained grant that survives reboot with the same host key; an installation trace (microsecond JSON lines, fixed labels, counters) written by the engine and sampled by a small C++ sampler; a failed install's bundle (log, trace, inventory) that the live session offers to send over the debug link.
- **Files it owns:** `pkgs/sysutils/daemonarchy-debug/**`; new `pkgs/sysutils/daemonarchy-trace/**`; the rc.d glue file for the debug resume; `pkgs/sysutils/daemonarchy-install/cc/{apply,job}.cc` only for the trace hook (no behaviour change).
- **Effort:** 5 to 6 agent-days.

### G. Replaced or dropped (pkg-era)
`install` (the bash installer), `parallel-fetch`, `pkg-events`, `package-repository`, `fix-ownership`, `rebuild-caches`, `install-integrity`, `profiles/*.packages`, `daemonarchy-checkouts`, `checkouts.json`, `checkout-options`: not ported. The 1.7 engine installs a signed Nix set, verifies it by digest, and the monorepo is a dataset; these exist to work around `pkg` and stay on 1.6.x. A short note in `docs/roadmap/nix-installer.md` records the disposition. **Effort:** 0.5 agent-day (the note, plus checking that nothing in the 1.7 tree refers to them).

### H. Rescue
- **Replaces:** `daemonarchy-rescue` (ttyv0 fallback console with login-gated actions), `rescue-setup`.
- **What:** `daemonarchy-rescue` in C++17: the menu on the first console when the desktop (or the base system's login) is unavailable: boot an older generation or boot environment (BOOT-001 entries), reset a password, a root shell after login, network and `daemonarchy-debug listen`; the installer step that makes the recovery accounts.
- **Files it owns:** new `pkgs/sysutils/daemonarchy-rescue/**`; a step in `daemonarchy-install/cc/plan.cc` (that file is edited only by this slice and B for different functions: this slice adds `rescue_steps()` in a new `rescue_plan.cc`).
- **Effort:** 4 to 5 agent-days.

### I. Desktop-only (deferred)
`gpu-config` (desktop half), `cuda-options`, `daemonarchy-linux-cuda`, `uvm_ioctl_override.c`, `daemonarchy-cudalab`, `daemonarchy-wine`, `daemonarchy-steam`, `windows-apps`, `graphics-service`, `omarchy-menu.jsonc`, the `.desktop` and `.svg` files, `apps/daemonarchy-pkg` GUI: part of the desktop installer. **Effort:** not estimated here.

### J. Build and release glue (nothing to port)
`build-iso.sh`, `live-post.sh`, `build-hwtrace-image.sh`, `native/*.py`, `scripts/**` of the 1.6 release engineering: replaced by `release/media.bzl`, `//release:installer_image_*`, farmd and `farmctl`; the hardware trace stick is BOOT-001's (`boottrace`). Nothing to do except deleting references.

## Order and total

Independent: B, C, D, E, F, H can start now in separate worktrees; A integrates the others and should start with the session and event adapter, then take the screens from B and C as they land. G is a documentation change. Total for the base image: A 6-8, B 8-10, C 8-10, D 2-3, E 5-7, F 5-6, H 4-5, G 0.5: about 40 to 50 agent-days, or 8 to 10 calendar days with six agents in parallel and the farm as the build host. Acceptance for every slice: the interactive path of `//tests/installer-media:acceptance` (blank disk, Windows disk, too small, debug), extended with that slice's screens, run on the final image under QEMU/OVMF; hardware behaviour (Wi-Fi chips, T2, Pi, sound devices) needs the operator's machines and is reported as "not verified on hardware" until then.

## Appendix: every file of `overlay/` in the 1.6.2 tree

Slices are those above; "-" means nothing to do (already ported or superseded).

| File (overlay/) | bytes | Disposition | Slice | What it does |
| --- | ---: | --- | --- | --- |
| `usr/local/bin/daemonarchy-cudalab` | 21058 | defer to the desktop installer (apps) | I | virtual apps and CUDA |
| `usr/local/bin/daemonarchy-gpu-report` | 10823 | drop: already ported (system/gpu-report) | - |  |
| `usr/local/bin/daemonarchy-steam` | 606 | defer to the desktop installer (apps) | I | virtual apps and CUDA |
| `usr/local/bin/daemonarchy-wine` | 26045 | defer to the desktop installer (apps) | I | virtual apps and CUDA |
| `usr/local/etc/rc.d/daemonarchy_debug` | 727 | port: rc.d script stays as the 1.7 compat glue (one small sh file) calling daemonarchy-debug resume | F | resume the debug listener at boot |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/__init__.py` | 2232 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/ansi.py` | 899 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/arcade.py` | 2890 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/audio.py` | 3711 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/bundle.py` | 20069 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/canvas.py` | 7146 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/caps.py` | 4897 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/effects.py` | 3088 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/glyphs.py` | 834 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/inline.py` | 2383 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/input.py` | 4654 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/layout.py` | 1334 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/lua.py` | 13079 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/palette.py` | 3321 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/plugin.py` | 16552 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/plugin_child.py` | 6263 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/sandbox.lua` | 3563 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/scene.py` | 5526 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/timeline.py` | 2797 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/window_view.py` | 2902 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/lib/daemonarchy-visual/daemonarchy_visual/windows.py` | 20738 | drop: already ported (system/visual, C++17, Lua scenes) | - | the visual SDK; the Python modules are superseded |
| `usr/local/libexec/daemonarchy-installer/apple-firmware` | 7041 | port to C++17 (hardware slice; MacBook T2 firmware, base image optional) | E | verified Apple recovery firmware staged privately |
| `usr/local/libexec/daemonarchy-installer/charm` | 493 | drop: already ported (system/installer-ui, C++17) | - | progress model, dashboard, charm, sound player exist in C++ |
| `usr/local/libexec/daemonarchy-installer/charm.py` | 15605 | drop: already ported (system/installer-ui, C++17) | - | progress model, dashboard, charm, sound player exist in C++ |
| `usr/local/libexec/daemonarchy-installer/checkout-options` | 1460 | drop: pkg-era; replaced by dnix and the set verification of daemonarchy-install | G | poudriere/pkg/make-era, stays behind on 1.6.x |
| `usr/local/libexec/daemonarchy-installer/configurator` | 53472 | port to C++17 (interview screens on bsddialog and charm) | B | greeter, keyboard, account, hostname, timezone, disk step, autoinstall answers |
| `usr/local/libexec/daemonarchy-installer/cuda-options` | 3780 | defer to the desktop installer; port to C++17 then | I | NVIDIA/DRM selection |
| `usr/local/libexec/daemonarchy-installer/daemonarchy-extensions` | 22092 | drop: already ported (system/extensions) | - | optional extras feed |
| `usr/local/libexec/daemonarchy-installer/dashboard` | 1037 | replace: system/installer-ui (progress_dashboard, fullscreen, charm); glue in daemonarchy-live | A | the tmux session around the dashboard |
| `usr/local/libexec/daemonarchy-installer/debug-events.py` | 2899 | drop: already ported (system/installer-ui, C++17) | - | progress model, dashboard, charm, sound player exist in C++ |
| `usr/local/libexec/daemonarchy-installer/debug-observe` | 6030 | port to C++17 (extend pkgs/sysutils/daemonarchy-debug) | F | status publishing, observe/snapshot, wifi resume, boot resume |
| `usr/local/libexec/daemonarchy-installer/disk-layout` | 13421 | replace: layout and plan in daemonarchy-install (done); shared-disk modes not ported | B | whole-disk is done; install next to another OS is a later feature |
| `usr/local/libexec/daemonarchy-installer/fix-ownership` | 1628 | drop: pkg-era; replaced by dnix and the set verification of daemonarchy-install | G | poudriere/pkg/make-era, stays behind on 1.6.x |
| `usr/local/libexec/daemonarchy-installer/gpu-config` | 10610 | defer to the desktop installer; port to C++17 then | I | NVIDIA/DRM selection |
| `usr/local/libexec/daemonarchy-installer/graphics-service` | 5468 | defer to the desktop installer | I | virtual apps, graphics service |
| `usr/local/libexec/daemonarchy-installer/install` | 43785 | replace: daemonarchy-install engine (C++, done) + dnix | G | the pkg-based installer; the 1.7 engine installs a signed Nix set |
| `usr/local/libexec/daemonarchy-installer/install-diagnostics` | 1947 | port to C++17 (engine events + a trace writer in daemonarchy-install) | F | installation trace and diagnostics for LLM readers |
| `usr/local/libexec/daemonarchy-installer/install-failed` | 4365 | port to C++17 (part of `daemonarchy-live`; the failure screen exists in daemonarchy-install) | A | explain a failed install, offer retry, shell, debug, report |
| `usr/local/libexec/daemonarchy-installer/install-integrity` | 1289 | drop: pkg-era; replaced by dnix and the set verification of daemonarchy-install | G | poudriere/pkg/make-era, stays behind on 1.6.x |
| `usr/local/libexec/daemonarchy-installer/install-screen` | 5471 | replace: system/installer-ui (progress_dashboard, fullscreen, charm); glue in daemonarchy-live | A | the tmux session around the dashboard |
| `usr/local/libexec/daemonarchy-installer/install-trace` | 6924 | port to C++17 (engine events + a trace writer in daemonarchy-install) | F | installation trace and diagnostics for LLM readers |
| `usr/local/libexec/daemonarchy-installer/install-trace-sampler` | 9165 | port to C++17 (engine events + a trace writer in daemonarchy-install) | F | installation trace and diagnostics for LLM readers |
| `usr/local/libexec/daemonarchy-installer/install-views` | 7468 | replace: system/installer-ui (progress_dashboard, fullscreen, charm); glue in daemonarchy-live | A | the tmux session around the dashboard |
| `usr/local/libexec/daemonarchy-installer/launch` | 7521 | port to C++17 (`daemonarchy-live`, replaces release/live/live-session) | A | start the session, CIDATA unattended install, failure screen, power |
| `usr/local/libexec/daemonarchy-installer/live-power` | 1385 | port to C++17 (part of `daemonarchy-live`) | A | reboot/halt without reading the medium |
| `usr/local/libexec/daemonarchy-installer/login-trace` | 6807 | port to C++17 (small program) or drop with the desktop | F | login-time trace; desktop-oriented |
| `usr/local/libexec/daemonarchy-installer/network-addresses` | 610 | port to C++17 (`daemonarchy-net`) | C | NET-001: bring a network up (ethernet, wifi, USB tethering) before and during install |
| `usr/local/libexec/daemonarchy-installer/network-bringup` | 47393 | port to C++17 (`daemonarchy-net`) | C | NET-001: bring a network up (ethernet, wifi, USB tethering) before and during install |
| `usr/local/libexec/daemonarchy-installer/package-repository` | 8000 | drop: pkg-era; replaced by dnix and the set verification of daemonarchy-install | G | poudriere/pkg/make-era, stays behind on 1.6.x |
| `usr/local/libexec/daemonarchy-installer/parallel-fetch` | 23086 | drop: pkg-era; replaced by dnix and the set verification of daemonarchy-install | G | poudriere/pkg/make-era, stays behind on 1.6.x |
| `usr/local/libexec/daemonarchy-installer/pkg-events` | 7814 | drop: pkg-era; replaced by dnix and the set verification of daemonarchy-install | G | poudriere/pkg/make-era, stays behind on 1.6.x |
| `usr/local/libexec/daemonarchy-installer/platform-boot.py` | 19654 | drop: already ported (system/platform-boot) | - | Raspberry Pi first-stage payload |
| `usr/local/libexec/daemonarchy-installer/progress-dashboard.py` | 63995 | drop: already ported (system/installer-ui, C++17) | - | progress model, dashboard, charm, sound player exist in C++ |
| `usr/local/libexec/daemonarchy-installer/progress-model.py` | 58643 | drop: already ported (system/installer-ui, C++17) | - | progress model, dashboard, charm, sound player exist in C++ |
| `usr/local/libexec/daemonarchy-installer/rebuild-caches` | 1935 | drop: pkg-era; replaced by dnix and the set verification of daemonarchy-install | G | poudriere/pkg/make-era, stays behind on 1.6.x |
| `usr/local/libexec/daemonarchy-installer/remote-debug` | 43156 | port to C++17 (extend pkgs/sysutils/daemonarchy-debug) | F | status publishing, observe/snapshot, wifi resume, boot resume |
| `usr/local/libexec/daemonarchy-installer/rescue-setup` | 2108 | port to C++17 (daemonarchy-install step) with daemonarchy-rescue | H | recovery accounts and menu support |
| `usr/local/libexec/daemonarchy-installer/secureboot-options` | 6656 | port to C++17 (daemonarchy-install preflight; verified-boot component) | E | firmware Secure Boot state before partition writes |
| `usr/local/libexec/daemonarchy-installer/sound` | 493 | drop: already ported (system/installer-ui, C++17) | - | progress model, dashboard, charm, sound player exist in C++ |
| `usr/local/libexec/daemonarchy-installer/sound-setup` | 1554 | port to C++17 (daemonarchy-install config step) | D | boot chime and sound setting |
| `usr/local/libexec/daemonarchy-installer/sound.py` | 51853 | drop: already ported (system/installer-ui, C++17) | - | progress model, dashboard, charm, sound player exist in C++ |
| `usr/local/libexec/daemonarchy-installer/windows-apps` | 2107 | defer to the desktop installer | I | virtual apps, graphics service |
| `usr/local/sbin/daemonarchy-checkouts` | 6857 | replace: the monorepo at /opt/daemonarchy and its views (done) | G | pinned source checkouts |
| `usr/local/sbin/daemonarchy-debug` | 149 | done: pkgs/sysutils/daemonarchy-debug (C++17) | F |  |
| `usr/local/sbin/daemonarchy-linux-cuda` | 12165 | defer to the desktop installer (apps) | I | virtual apps and CUDA |
| `usr/local/sbin/daemonarchy-rescue` | 10544 | port to C++17 (`daemonarchy-rescue`) | H | ttyv0 fallback console with login-gated actions |
| `usr/local/share/daemonarchy-installer/brand-daemonarchy.lua` | 2744 | keep as data (move to the owning package) | A | console keymap table, logo, tmux config, loader brand (already in //secureboot) |
| `usr/local/share/daemonarchy-installer/checkouts.json` | 2141 | replace: the monorepo at /opt/daemonarchy and its views (done) | G | pinned source checkouts |
| `usr/local/share/daemonarchy-installer/clock/daemonarchy_clock` | 1724 | port: first-boot clock step (rc.d compat glue or a daemonarchy-first-boot C++ program) | B | set the clock before ntpd on machines without an RTC |
| `usr/local/share/daemonarchy-installer/cudalab.desktop` | 343 | defer to the desktop installer (apps) | I | virtual apps and CUDA |
| `usr/local/share/daemonarchy-installer/cudalab.svg` | 1319 | defer to the desktop installer (apps) | I | virtual apps and CUDA |
| `usr/local/share/daemonarchy-installer/daemonarchy-steam.desktop` | 305 | defer to the desktop installer (apps) | I | virtual apps and CUDA |
| `usr/local/share/daemonarchy-installer/daemonarchy-steam.svg` | 468 | defer to the desktop installer (apps) | I | virtual apps and CUDA |
| `usr/local/share/daemonarchy-installer/daemonarchy-wine.desktop` | 337 | defer to the desktop installer (apps) | I | virtual apps and CUDA |
| `usr/local/share/daemonarchy-installer/daemonarchy-wine.svg` | 541 | defer to the desktop installer (apps) | I | virtual apps and CUDA |
| `usr/local/share/daemonarchy-installer/daemonarchy.pub` | 800 | keep as data / desktop | I |  |
| `usr/local/share/daemonarchy-installer/extensions.json` | 95 | keep as data / desktop | I |  |
| `usr/local/share/daemonarchy-installer/gpu-ids` | 54728 | keep as data for the hardware slice (generate from the PCI id list at build time) | E | 54 KB table of GPU ids |
| `usr/local/share/daemonarchy-installer/greeting/daemonarchy_greeting` | 2112 | port: first-boot greeting and chime (C++ in system/installer-ui sound + rc glue) | D | welcome on first boot |
| `usr/local/share/daemonarchy-installer/install-tmux.conf` | 6295 | keep as data (move to the owning package) | A | console keymap table, logo, tmux config, loader brand (already in //secureboot) |
| `usr/local/share/daemonarchy-installer/keymap` | 2780 | keep as data (move to the owning package) | A | console keymap table, logo, tmux config, loader brand (already in //secureboot) |
| `usr/local/share/daemonarchy-installer/login-trace/daemonarchy_login_trace` | 1448 | port to C++17 (small program) or drop with the desktop | F | login-time trace; desktop-oriented |
| `usr/local/share/daemonarchy-installer/logo.txt` | 2430 | keep as data (move to the owning package) | A | console keymap table, logo, tmux config, loader brand (already in //secureboot) |
| `usr/local/share/daemonarchy-installer/netselect/daemonarchy-netselect` | 13069 | port to C++17 (`daemonarchy-net`: netselect, t2link) and keep the rc/dhclient hooks as small data files | C | NET-002: one owner of the default route and resolv.conf; Apple T2 link |
| `usr/local/share/daemonarchy-installer/netselect/daemonarchy-netselect.conf` | 371 | port to C++17 (`daemonarchy-net`: netselect, t2link) and keep the rc/dhclient hooks as small data files | C | NET-002: one owner of the default route and resolv.conf; Apple T2 link |
| `usr/local/share/daemonarchy-installer/netselect/daemonarchy-t2link` | 5450 | port to C++17 (`daemonarchy-net`: netselect, t2link) and keep the rc/dhclient hooks as small data files | C | NET-002: one owner of the default route and resolv.conf; Apple T2 link |
| `usr/local/share/daemonarchy-installer/netselect/daemonarchy-t2link.conf` | 532 | port to C++17 (`daemonarchy-net`: netselect, t2link) and keep the rc/dhclient hooks as small data files | C | NET-002: one owner of the default route and resolv.conf; Apple T2 link |
| `usr/local/share/daemonarchy-installer/netselect/daemonarchy-t2link.rc.conf` | 680 | port to C++17 (`daemonarchy-net`: netselect, t2link) and keep the rc/dhclient hooks as small data files | C | NET-002: one owner of the default route and resolv.conf; Apple T2 link |
| `usr/local/share/daemonarchy-installer/netselect/dhclient-enter-hooks` | 1664 | port to C++17 (`daemonarchy-net`: netselect, t2link) and keep the rc/dhclient hooks as small data files | C | NET-002: one owner of the default route and resolv.conf; Apple T2 link |
| `usr/local/share/daemonarchy-installer/netselect/dhclient-exit-hooks` | 943 | port to C++17 (`daemonarchy-net`: netselect, t2link) and keep the rc/dhclient hooks as small data files | C | NET-002: one owner of the default route and resolv.conf; Apple T2 link |
| `usr/local/share/daemonarchy-installer/omarchy-menu.jsonc` | 2411 | keep as data / desktop | I |  |
| `usr/local/share/daemonarchy-installer/profiles/base.packages` | 450 | drop: pkg package lists; replaced by profiles/*.manifest.json | G |  |
| `usr/local/share/daemonarchy-installer/profiles/desktop.aarch64.packages` | 97 | drop: pkg package lists; replaced by profiles/*.manifest.json | G |  |
| `usr/local/share/daemonarchy-installer/profiles/desktop.amd64.packages` | 82 | drop: pkg package lists; replaced by profiles/*.manifest.json | G |  |
| `usr/local/share/daemonarchy-installer/profiles/desktop.cuda.packages` | 98 | drop: pkg package lists; replaced by profiles/*.manifest.json | G |  |
| `usr/local/share/daemonarchy-installer/profiles/desktop.macbook.packages` | 95 | drop: pkg package lists; replaced by profiles/*.manifest.json | G |  |
| `usr/local/share/daemonarchy-installer/profiles/desktop.packages` | 215 | drop: pkg package lists; replaced by profiles/*.manifest.json | G |  |
| `usr/local/share/daemonarchy-installer/usb-first.lua` | 3904 | port: loader Lua (boot slice): prefer the medium when booting | A | a loader hook; Lua stays Lua |
| `usr/local/share/daemonarchy-installer/uvm_ioctl_override.c` | 2585 | defer to the desktop installer (apps) | I | virtual apps and CUDA |

## Appendix: the rest of the 1.6.2 top level that touches the installer

| Path | Disposition |
| --- | --- |
| `build-iso.sh` (449 lines), `live-post.sh` (143), `build-hwtrace-image.sh` | slice J: replaced by `release/media.bzl` and the world; not ported |
| `apps/daemonarchy-pkg/**` (Python GUI and helper) | slice I / replaced by `pkgs/sysutils/daemonarchy-pkg` |
| `extensions/games/**` (Python games) | the Lua games live in `extensions/`; the Python ones are not ported |
| `secureboot/*.py`, `scripts/key-windows/**` | release signing (SIGN-001), not the installer |
| `tests/fixtures/installer-progress/**`, `tests/fixtures/gpu-report/**` | fixtures of the ported C++ components (already used by their tests) |
| `tools/boottrace/**`, `tools/hwtrace/**` | BOOT-001 hardware trace, not the installer |
| `native/*.py`, `native/release-graph/**`, `scripts/aarch64-reroll/**`, `tools/worker/**` | 1.6.x release engineering; replaced by the farm |
