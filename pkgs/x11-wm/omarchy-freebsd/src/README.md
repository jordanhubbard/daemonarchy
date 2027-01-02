# omarchy-freebsd

The FreeBSD compatibility layer for the [Omarchy](https://omarchy.org) desktop, installed by the FreeBSD port [`x11-wm/omarchy`](https://github.com/jordanhubbard/daemonarchy-ports/tree/main/x11-wm/omarchy) together with Omarchy's own sources. Omarchy is written for Arch Linux; this is what lets it run, unchanged apart from these adaptations, on FreeBSD.

## Contents

- `freebsdize.in`: the adaptation of Omarchy's sources, as one script. The port runs it on the release it packages, and `omarchy dev link` runs it on a git checkout, so both get the same result: Arch paths to FreeBSD ones, pacman to pkg(8), GNU tools where Omarchy needs them, and the rest.
- `compat/`: stand-ins for the systemd and Linux tools Omarchy calls: `systemctl` (user units under daemon(8), system units through rc(8)), `uwsm`, `journalctl`, `timedatectl`, `brightnessctl`, `powerprofilesctl`, and others.
- `freebsd-bin/`: FreeBSD versions of Omarchy commands built on pacman, `/sys`, NetworkManager or BlueZ, among them `omarchy-wifi` (wpa_supplicant) and `omarchy-bluetooth` (FreeBSD's Bluetooth stack), which drive the shell's network and Bluetooth panels.
- `systemd-user/`: the session's PipeWire and keyring units, and the default-sound-device oneshot.
- `seed-user`, `profile-omarchy.sh`, `env-freebsd`, `audio-default`: session setup.
- `pdeathsig.c`, `session-reaper.c`: small helpers that stand in for systemd's process supervision.
- `omarchy-bluetooth-le.c`: bounded BLE active-scan helper for `omarchy-bluetooth`, printing addresses and local names.
- `polkit-omarchy.rules`, `pulse-client.conf`: system configuration.
- `freebsd/pkgmap`, `freebsd/pkg.sh`: Arch package names mapped to FreeBSD ports, for Omarchy's install commands.

Files carry `%%PREFIX%%`, `%%LOCALBASE%%` and `%%DATADIR%%` placeholders, which the port fills in. Changes to Omarchy's own files stay patches in the port.

Releases use [semantic versioning](https://semver.org) on their own; the port records which Omarchy release each one is for.

This is not an official Omarchy project.

## Bluetooth audio development

The native Bluetooth backend detects the A2DP Audio Sink service and starts
FreeBSD's base `virtual_oss` with `audio/virtual_oss_bluetooth`. The desktop
account creates a PipeWire OSS adapter named `daemonarchy.bluetooth`, which
appears in the normal audio output selector. Connecting selects it; disconnect,
forget and power-off remove it. The last connected backend is restored at
login without overriding a different saved output choice. HID-only devices
keep their existing path. No Linux/BlueZ service is involved.

The intended profile is stereo A2DP/SBC playback, with one Bluetooth output
active at a time. Microphone/HFP, AAC and simultaneous Bluetooth outputs are
not implemented. Backend diagnostics are root-only at
`/var/run/omarchy-bluetooth/audio.log`.

`bash tests/bluetooth-audio.sh` checks HID isolation, A2DP detection, startup
failures, user-session routing, discovery name merging and power/address
parsing. On FreeBSD, run
`bash tests/bluetooth-audio-native.sh` as the logged-in desktop user with sudo
available and `virtual_oss_bluetooth` installed. It exercises real virtual OSS,
PipeWire default-output selection, a PCM write and cleanup, replacing only
the Bluetooth transport with `/dev/null`. This bridge test passed on the
selected October 12 snapshot; it does not qualify radio audio. Real headset
pairing, playback/volume, disconnect/reconnect and reboot tests remain pending.

Daemonarchy installations expose `daemonarchy` as the desktop command center
(`daemonarchy --help`, `daemonarchy commands`, `daemonarchy update`). Its
routes and help use Daemonarchy's name while retaining the upstream command
metadata and internal `omarchy-*` binaries. `daemonarchy version` reports the
installed Daemonarchy package version. The upstream router stays available
for compatibility.

`daemonarchy wifi enterprise 'Network name'` configures PEAP/MSCHAPv2 or
EAP-TLS using a trusted CA and authentication-server DNS domain. The desktop
panel opens that form for unfamiliar enterprise networks. Passwords travel
through stdin and the private supplicant socket; certificate imports and
profile files are root-only. The same helper validates and transfers the live
installer's enterprise profile to the target. Native profile/parser and
rollback tests are included; real access-point/EAP and reboot qualification
remain separate acceptance requirements.

The FreeBSD browser launcher uses XDG desktop application lookup, including
`/usr/local/share/applications`, and defaults to `chromium-browser.desktop`.
First-session setup supplies missing MIME defaults without overwriting user
choices. The stock local-Docker launcher and Docker setup menu entries are
omitted: this desktop configures neither a Docker VM nor a remote engine.

Omarchy 4.5's translation layer retains the FreeBSD menu captions. Native
captions use English until reviewed translations are available. The default
indicators include Reminder, NightLight, Dnd and StayAwake. Linux dictation,
recording, gliff remote-session probes and passwordless-sudo grant/expiry
hooks remain unqualified and are excluded from defaults, settings choices
and retained indicator lists; other user plugin choices are preserved.
The Linux passwordless-sudo command is hidden and fails before granting access.

For desktop policy tests, point `OMARCHY_TEST_ROUTER` at the selected upstream
`bin/omarchy`, `OMARCHY_TEST_MENU` at its `default/omarchy/omarchy-menu.jsonc`,
and `OMARCHY_TEST_BINDINGS` at its `default/hypr/bindings/applications.lua`.
Run `python3 -m unittest discover -s tests -v` in the selected native package
environment. Browser launch tests need functional PyGObject/GIO; the QML
settings and translation logic checks need Node and explicitly skip without it.

The native session-helper tests build `pdeathsig.c` and `session-reaper.c`
with the base compiler and exercise parent-death delivery, exit statuses,
signal forwarding and cleanup of detached, SIGTERM-resistant descendants.
Run them separately with `python3 -m unittest discover -s tests -p 'test_session_helpers.py' -v`. Runtime controls run
without root, inside their own reaper scope, and check that an unrelated
same-user sibling survives. Set `OMARCHY_TEST_ARTIFACTS` to an existing,
traversable directory to retain binaries, the compiled ABI probe and per-case
records. These controls do not qualify a graphical desktop session.

Firmware setup uses FreeBSD's `efibootmgr` capability and request handling.
The exit worker checks support before closing applications; a firmware request
failure cannot fall back to an ordinary reboot. If shutdown is rejected, only
a newly made firmware request is cleared, preserving a request already pending.
The EFI loader environment controls menu visibility on both amd64 and arm64.
The restricted helper needs root for `/dev/efi`; an active local wheel session
may invoke it through polkit, while terminal callers use sudo. Command-routing
and failure controls do not qualify a real firmware-UI reboot or graphical
session; those still require a disposable native EFI guest.

Transient workers honor `RuntimeMaxSec` using the native `timeout` process
group. The power worker's 30-second bound includes children in that group,
with a five-second kill grace if they ignore TERM. Numeric durations
with optional seconds, minutes, hours or days suffixes are supported; unsupported
duration syntax fails before the worker starts. The native regression checks
actual daemon supervision, deadline exit, child termination and pidfile cleanup.
This process control does not establish graphical OSD/session acceptance.

Omarchy 4.6 theme changes retain FreeBSD loader and SDDM configuration. The
Linux boot-splash color hook is inactive on FreeBSD, so signing in and changing
a desktop theme require no administrator prompt for boot-splash credentials.

## License

This repository is part of the Daemonarchy project. See [LICENSE](LICENSE) and [licenses/README.md](licenses/README.md) for which files are under which license.
