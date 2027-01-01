# Application and menu policy

The Daemonarchy base system is FreeBSD, and Daemonarchy uses FreeBSD's own software where it is suitable. Applications and
packages come from the signed Daemonarchy repositories through `daemonarchy-pkg`, which plans and runs every
install, upgrade and removal as a new system generation (see the [packages chapter](handbook/packages.md)).
Install and Remove > Packages open the graphical package manager, `daemonarchy-pkg`. Chromium is a required
desktop dependency, including when the optional application bundle is not installed.

The Daemonarchy menu is the one the desktop shows. It is built from the upstream default menu (derived from
Omarchy) with the upstream Linux-only entries removed, and it adds the Daemonarchy tools: boot environments
and generations, jails, bhyve, development and DTrace tools. The port's `freebsdize` pass adapts the upstream
menu when the desktop is installed and when a development checkout is linked. The menu is named
**System > Daemonarchy Tools**. User extensions remain under the user's control.

| Upstream surface | Daemonarchy behaviour |
| --- | --- |
| AUR and individual browser, editor, service, game, AI and development installers | Removed; browse the repositories in the package manager |
| Docker application, database installer and passwordless Docker setup | Removed; no local Docker Engine is configured |
| Docker buildx, Compose and lazydocker desktop dependencies | Removed from the default development bundle |
| Arch development package-test and ydotool/uinput service installers | Hidden from command help and rejected before running; use native FreeBSD ports and input tools |
| AUR, Linux boot and hibernation, Linux OS upgrade and reinstall, and service subcommands | Hidden and rejected before any package, service or disk operation; ordinary package updates remain available |
| Unqualified agent and dictation setup, and fingerprint invitations | Not offered at first login; native packaged command-line tools remain available |
| Dictation and GPU screen-recording bar indicators | Removed from defaults and editor choices; filtered out of older layouts without changing saved user settings |
| Arch documentation and upstream release and community links | FreeBSD Handbook and Daemonarchy documentation and issue tracker |
| Upstream stable, RC, edge and dev selectors | Removed; system packages come from the configured signed repositories |
| Plymouth, direct boot, factory reset, firmware updater and the LUKS password action | Removed; these target Linux boot and storage tools |
| Upstream fingerprint, FIDO, SSH and security setup | Removed; use native system administration |
| NetworkManager DNS and QR, and Linux hardware restart actions | Removed; Wi-Fi uses Daemonarchy's FreeBSD wireless backend |
| Network panel DNS, band and QR controls, and speed-test buttons | Hidden on FreeBSD; their NetworkManager and Linux-counter helpers are disabled |
| Network and disk benchmark menu items | Removed; the upstream implementations depend on `/sys`, `findmnt` and other Linux interfaces |
| GPU screen recording, LocalSend sharing and crash capture | Removed; no native implementation is shipped |
| Linux-only browser and editor defaults, dead application shortcuts, and automatic agent selection and download | Removed; nothing is treated as qualified for the Linux compatibility layer |
| Browser web applications | Retained, using the FreeBSD Chromium desktop entry through GIO |
| Browser theme enterprise-policy writer | Disabled; changing a user theme does not request root access or change administrator-managed browser policies |
| Foot, imv, mpv, Disk Usage and the ported Omarchy applications | Native packages |
| Windows programs and Steam (amd64 only) | Virtual apps: launchers and menu entries only. Wine and Valve's client are installed on first launch, from the system's repositories and Valve's own download; see [Windows programs and Steam](windows-apps.md) |
| Unknown new upstream bundled application entries | Excluded until reviewed |

Native editor defaults use FreeBSD's `hx` and `zedit` executables. Dead Docker, Spotify, 1Password, Signal,
agent and screen-recording shortcuts are removed.

Removed menu actions become hidden, failing compatibility commands where possible. They report that the action
is unsupported before performing any upstream service, disk or download operation. Internal `omarchy-*` names
remain for ported components; the public command is `daemonarchy`.

A web service entry (Discord, WhatsApp, Zoom and the other bundled sites) opens its website; it does not install
the vendor's Linux desktop client. The launch path preserves desktop-entry options and URL argument boundaries
without shell interpretation.

## Linux-only software

Linux-only software runs only through a version-specific native FreeBSD Linuxulator receipt, which is required
before it is included as a default: the exact package or artifact and its checksum, the FreeBSD and Linux userspace
versions, the actual launch and core-function results, and any GPU, audio or network dependencies. A download, a
package origin, a compatibility wrapper or a mocked test is not sufficient. Moving `latest` Linux downloads are not
defaults. Cursor and OpenCode first-run Linux downloaders are disabled until they are qualified in the same way.

With a supported NVIDIA GPU, the installer offers CUDA and cudalab, selected by default, downloaded over the network
during installation. The default desktop package alone neither installs nor advertises them. Unified Memory is not
supported.

cudalab is a virtual app, not a package, because it is compiled with CUDA inside the Linuxulator on the user's
machine. The stable launcher `daemonarchy-cudalab`, run as the desktop user with no sudo, chroot or mount, checks
out a pinned cudalab commit into the user's own `~/.local/share/cudalab` (cudalab compiles in its source path and
saves demo edits into `examples/`), builds the Release preset with nvcc and SDL 3.2 in a first-run window, records
the build, and chain-launches it. Later launches open the built app directly. The installer's CUDA step runs the same
builder, and a failed build leaves the virtual app in place to retry.

The Linux SDL cannot reach FreeBSD sound devices, and cudalab refuses to start without an audio device, so the
launcher runs it with `SDL_AUDIODRIVER=dummy`. `LD_PRELOAD` of the UVM shim is given only to the Linux executable,
never to a native FreeBSD program. The same preload carries a small fallback library, built by the launcher under the
Linux gcc, that answers `cudaMallocAsync` with `cudaMalloc` when CUDA reports the stream-ordered allocator
unsupported, as it does without the UVM layer. The Choreograph demo needs it. Audio uses SDL's
`pulseaudio,pipewire,dummy` driver list and falls back to the silent driver, so a missing sound path never costs the
user the app.

## Verification

Tests cover the menu as shipped, the router dispatch and exit status, the unsupported-command guards, MIME and Docker
migration for existing users, and real native FreeBSD GIO process launches with quoted options and URLs containing
percent, quote, dollar and backtick characters. Package manifests and full installed desktop checks are separate release
gates; the tests alone are not a GUI or Linuxulator acceptance claim. The [verification records](../verification/)
hold the results for each release.
