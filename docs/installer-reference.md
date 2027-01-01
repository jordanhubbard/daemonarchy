# Installer reference

What the Daemonarchy installer does, how to drive it without a keyboard, and the optional extras it offers. The
installer is `daemonarchy-install`, a C++ program (`pkgs/sysutils/daemonarchy-install`). It installs a profile from the
Bazel-built Nix package sets into a ZFS pool and writes the system's generations. For the step-by-step first install,
read the [getting-started guide](getting-started.md) first.

## Running the installer

`daemonarchy-install interactive` runs the screens. `daemonarchy-install interactive --answers SPEC` takes its answers
from a file, as described in [the unattended install](installer-answers.md). The installation writes its log to
`/var/log/daemonarchy-install.log` and its trace to `/tmp/daemonarchy-install-trace.jsonl` while it runs
([install-trace.md](install-trace.md)). The installed system keeps the record of the installation under
`/var/db/daemonarchy/install`.

The installer's screen is a tmux session with a progress view, the log, diagnostics and remote-debugging windows. Its
keys are in [the installer progress page](installer-progress.md).

## The interview

The screens ask, in order:

- the **profile**: `base`, `desktop` or `everything`, from `profiles/`;
- the **keyboard layout** (the console uses it from the first boot), then locale, timezone and hostname;
- the **disk**: one whole disk is chosen. Every partition on it is erased, including any other operating system. The
  installer makes its own EFI system partition and puts its boot entry first in the firmware's boot order. Naming the
  disk means typing its name to confirm;
- the **swap** size, from the sizes that fit the disk;
- the **account** and its password, and whether root takes the same password;
- whether to **turn on SSH logins** (`ssh_enable`);
- whether to **use DHCP for the network**;
- whether to **install daemonarchy sources** (the monorepo; see [install-sources.md](install-sources.md));
- whether to **offer to file an issue** if the installation fails, and whether to also offer one when the hardware
  installs successfully;
- a **review** of the choices, then the install.

The interview's answers and the answers file both become one configuration, `daemonarchy-install-config/1` (a JSON
object). The installer checks it and names the field that is wrong. The configuration keys include `disk`, `profile`,
`hostname`, `timezone`, `locale`, `keyboard`, `pool` (default `zroot`), `boot_environment` (default `default`),
`esp_mib` (at least 260, default 1024), `swap_mib` (default 4096), `compression` (`off`, `lz4`, `zstd` or `zstd-3`,
default `lz4`), `accounts`, `root_password_hash`, `network`, `sources`, `manifest`, `source`, `source_set`,
`source_git`, `trusted_keys`, `ssh_enable` and `crash_reporting`.

## The stages

The installer runs these phases, which the progress view and the trace name: `disk`, `partition`, `base`, `loader`,
`config`, `fetch` (the package download), `packages`, `install`, `user`, `verify` and `finish`.

The accounts are in the `wheel` group, and each account takes its `ssh_keys`.

## Boot environments and generations

The installed system's root dataset is the pool's `bootfs`, named by `boot_environment`, so the installer's boot
environment is the one the firmware starts. Each package change makes a new generation of the system.
`daemonarchy-pkg rollback --to N` returns the system to generation N.

## Network

The network step uses DHCP by default. Before it touches the disk, the installer checks the network: it probes
each cabled port for DHCP, checks DNS with direct lookups and checks the clock with network time. It uses a wireless
network only when no cable works. A wired network with a static address is given in the answers file
(`net_mode=static`; see [the answers file](installer-answers.md)). If there is no connection, no working DNS server
or no clock, the installation stops before any disk change, says why, and points to `/tmp/daemonarchy-network/log`.

A wireless network is joined with its pre-shared key (`net_mode=wifi`), or, for an enterprise network, from the
installer's wireless screen with **Enterprise (802.1X)**, as described in [enterprise Wi-Fi](enterprise-wifi.md). The
installer carries the wireless network's settings over to the installed system, so the machine joins that network at
its first boot.

## Remote debugging

`daemonarchy-debug listen [PORT]` starts an sshd on the port (2222 by default) with this machine's own host key and
shows its addresses and key fingerprint. Every key an agent presents waits for a `y` at the console; nothing is let in
without that answer. `daemonarchy-debug background` keeps the listener running behind the installer's screens, and
`pending`, `approve FINGERPRINT` and `deny FINGERPRINT` decide a key from any root shell. `daemonarchy-debug bundle`
gathers the log, trace and journal of a failed installation. The installer's remote-debug window is opened with
`C-b R`.

## Recovery console

The installation sets up a recovery console, in the step "Set up the recovery console" (`rescue_plan.cc`). It offers
the installation log, a local shell, and the same console-approved remote debugging. Recovery actions require the
password chosen during installation. See [the rescue console guide](rescue-console.md).

## Unattended installs without a keyboard

With a CIDATA drive, the installer needs no keyboard. Its file is described in [the answers file](installer-answers.md).
A successful unattended install powers off when it finishes.

## Optional extras

**CUDA.** On a machine with a supported NVIDIA display GPU the installer offers CUDA 13.5 and the cudalab demos,
selected by default. They are downloaded over the network during the installation, not carried on the media, and need
about 16 GiB of extra space. A failed download does not fail the installation; the CUDA step can be run again after the
first boot. An unattended install takes the default, and `install_cuda=false` skips it. Without an NVIDIA GPU the
option is not shown and `install_cuda=true` is refused. Unified Memory (`cudaMallocManaged`) is not supported.

cudalab has no package of its own: it is a Linux program built with CUDA. The Cudalab entry in Apps is the launcher
`daemonarchy-cudalab`, which works as a virtual app. It builds a pinned cudalab under the Linuxulator for the user the
first time it is needed, and every launch after that opens the built app directly. `daemonarchy-cudalab --update`
moves to the tip of upstream's default branch if the checkout has no local changes, rebuilds, and keeps that build; a
failed update leaves the previous build working. `daemonarchy-cudalab --status` says which commit is built. The app's
output is kept in `~/.local/state/cudalab/app.log`.

**Hardware bring-up trace.** A separate image, `daemonarchy-hwtrace-VERSION-ARCH.img` (not the install ISO), records each
startup step for machines that hang or reset during kernel startup. Its construction is in `build-hwtrace-image.sh`,
and the trace is described in [boottrace.md](boottrace.md).

**Sound.** Sound cues are optional. `DAEMONARCHY_SOUND=on|quiet|off` sets them, and the [progress page](installer-progress.md)
describes them. Sound never delays or fails the installation.

**Extensions.** Extensions (games and tools) are downloaded from the feed when chosen, and the installer's extension menu
is `C-b e` in its tmux session. See [installer-extensions.md](installer-extensions.md).
