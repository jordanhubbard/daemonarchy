# Windows programs and Steam

On amd64, Daemonarchy provides an Apps menu entry for **Steam** (the Windows client, running under Wine) and one
for **Windows Programs** (Wine itself, with a generic way to install and run any Windows program you supply). They
follow the pattern of the [Cudalab](freebsd-application-policy.md) virtual app: nothing of Wine's, Valve's or any other
vendor's is on the image or in the default package set, so the installation and the ISO stay the same size. Steam is
the one platform entry; no individual game or publisher has one.

## How it works

`daemonarchy-steam` and `daemonarchy-wine` are launchers in `/usr/local/bin`. The installer places them, their
desktop entries (`Steam`, `Windows Programs`), their icons, and the System > Daemonarchy Tools menu entries in the new
system **on amd64 only**. On aarch64 the entries are absent and the launchers refuse to run.

The first launch opens a window (no terminal needed) that:

1. installs `wine-devel`, `wine-gecko-devel`, `winetricks`, `xwayland` and `vulkan-tools` from the system's configured
   signed repositories (one password prompt, in that window, and a network connection), then runs the
   [graphics checks](#the-graphics-checks);
2. creates a **64-bit** Wine prefix in `~/.local/share/daemonarchy-wine/prefix` with no display and with Mono and Gecko
   off for that first boot (`WINEDLLOVERRIDES="mscoree,mshtml=" wineboot -i`, then `wineserver -w`), so Wine's download
   prompts cannot stop it;
3. installs **Wine Mono 10.4.1** from WineHQ's MSI (`wine msiexec /i wine-mono-10.4.1-x86.msi /qn`), downloaded over HTTPS
   and checked against the pinned sha256;
4. installs **DXVK 3.1.1** (Direct3D 8 to 11 on Vulkan), downloaded over HTTPS from its GitHub release and checked against the
   pinned sha256: the 64-bit DLLs go into `system32`, the 32-bit ones into `syswow64`, and `d3d8`, `d3d9`, `d3d10core`,
   `d3d11` and `dxgi` are set to `native` in the registry;
5. for Steam, downloads Valve's own `SteamSetup.exe` over HTTPS at that moment, prints its sha256, runs it silently in the
   prefix, and records that Steam is installed.

A download whose sha256 is not the pinned one is refused and not used. Wine Mono and DXVK are downloaded at the first run
from their authors; nothing of theirs is in the repository.

DXVK needs native Vulkan on NVIDIA (DXVK 3.x needs Vulkan 1.4). By default (`DAEMONARCHY_DXVK=auto`) it is installed only when
the checks find that, and otherwise skipped with the reason; games then use Wine's built-in OpenGL translation.
`DAEMONARCHY_DXVK=yes` installs it anyway, and `DAEMONARCHY_DXVK=no` never does. To change the choice later, run
`DAEMONARCHY_DXVK=yes daemonarchy-wine --rebuild`.

Every later launch goes straight to Wine or Steam: no window, no sudo, no download. Steam updates itself, as it does on
Windows. If the first run fails, usually because the machine is offline, the window says why and waits for Enter. The log
is `~/.local/state/daemonarchy-wine/setup.log`, and the next launch tries again.

```
daemonarchy-wine install SETUP.exe [ARG...]  run an installer you supply, in the prefix, and wait for it
daemonarchy-wine run PROGRAM.exe [ARG...]    run a Windows program (a path in the prefix works too)
daemonarchy-wine [PROGRAM.exe | PROGRAM.msi] the same by file type (no argument: Wine's file manager)
daemonarchy-steam [steam://URL | ARG...]     open Steam
daemonarchy-wine --steam ...                 what daemonarchy-steam runs
daemonarchy-wine --check                     the graphics checks only
daemonarchy-wine --status                    what is set up
daemonarchy-wine --setup                     set up now and open nothing
daemonarchy-wine --rebuild                   forget the setup record and set up again
daemonarchy-wine --reset [--yes]             delete the Wine prefix and everything in it
```

`daemonarchy-steam` accepts `--status`, `--setup`, `--rebuild` and `--reset` too. Steam starts with `-no-cef-sandbox`, the
flag commonly used in documented Wine setups. `DAEMONARCHY_STEAM_ARGS` replaces that list, for example to add
`-cef-disable-gpu` when the Steam window stays blank.

`wine-devel` is built for both 32-bit and 64-bit Windows programs (Wine's WoW64 mode), so no 32-bit FreeBSD libraries are
installed. It is the upstream FreeBSD `wine-devel` port, not `wine-proton`.

### Any other Windows program: `install` and `run`

`install` and `run` are the generic mechanism. You supply the installer or the executable; Daemonarchy downloads and ships
nothing for it. The rules are the same for every program:

- What the program prints goes to a **log file** (`~/.local/state/daemonarchy-wine/programs/NAME.log`, one per program,
  trimmed at 1 MiB). Its input is `/dev/null`: the launcher runs it as `wine PROGRAM ARGS >> log 2>&1 < /dev/null`. Some
  launchers die on a pipe, and a terminal pipeline or the first-run window is a pipe, so the program never inherits one.
  Read the log rather than piping the program's output.
- Extra arguments reach the program unchanged. An Electron or CEF based launcher usually needs `--no-sandbox` under Wine
  (`daemonarchy-wine run launcher.exe --no-sandbox`).
- `install` waits for the installer and says where its log is. A `.msi` goes through `msiexec /i`. `run` detaches when started
  from a terminal, so the terminal is free; set `DAEMONARCHY_WINE_FOREGROUND=1` to keep it attached.
- A path that is not a file on this system is taken as a Windows path inside the prefix:
  `daemonarchy-wine run 'C:\Program Files\Some Game\game.exe'`.
- The first call sets Wine up as above, so `install` and `run` work from a fresh install.

### The graphics checks

`daemonarchy-wine --check` (and the setup) reports problems and never refuses:

- the kernel (`uname -v`) and its OSVERSION. The checks refer to the image's own kernel;
- that the `nvidia` and `nvidia-drm` kernel modules are loaded, and that the installed `nvidia-kmod` and
  `nvidia-drm-612-kmod` packages were built for this kernel (their versions end in its OSVERSION). The ISO builds both for
  its own kernel (`ISO_ORIGINS` in `origins.sh`). A module built for another kernel does not load;
- native Vulkan on NVIDIA (`vulkaninfo --summary` names an NVIDIA driver, and the API version is 1.4 or later, which DXVK 3.x needs);
- that Xwayland is installed (the Hyprland session gives Windows programs an X server through it).

Each problem is a `WARNING:` line saying what will not work. It appears in the window, in the log and in `--check`'s exit
status (1).

## What Daemonarchy does not do

- It does **not** ship, host or mirror Wine, Mono, Gecko, DXVK, Steam or any Windows program. The packages come from the
  repositories the installed system already uses; Wine Mono and DXVK come from their authors at the first run. The
  application feed, the closure feed and the ISO do not change.
- It does **not** ship Valve's client, installer, logos or marks. The Steam entry uses its own icon. The Steam Subscriber
  Agreement and Valve's installer terms apply to the downloaded client and to the games, between the user and Valve.
- It has no entry, setting or special case for any single game or publisher. A program you install keeps whatever terms its
  vendor gives it.
- Linux Steam through the Linuxulator (`games/linux-steam-utils`) is not offered. The [application policy](freebsd-application-policy.md)
  requires a retained, version-specific Linuxulator receipt before a Linux application is a default.
- DXVK is not a package (there is no `dxvk` or `vkd3d` package for FreeBSD), which is why it is fetched as above.

## Licences and the source offer

| Component | Licence | Source |
| --- | --- | --- |
| `wine-devel` | LGPL 2.1 / LGPL 3 | https://dl.winehq.org/wine/source/ and the FreeBSD port `emulators/wine-devel` |
| Wine Mono 10.4.1 (MSI from WineHQ) | MIT, GPL 2, LGPL 2 | https://dl.winehq.org/wine/wine-mono/ and the FreeBSD port `emulators/wine-mono` |
| `wine-gecko-devel` | MPL 2, GPL 2/3, LGPL 2.1/3 | FreeBSD port `emulators/wine-gecko-devel` |
| `winetricks` | LGPL 2.1 | FreeBSD port `emulators/winetricks` |
| DXVK 3.1.1 | zlib | https://github.com/doitsujin/dxvk |
| Steam client, games, any program you install | Valve's and the publishers' terms | not distributed by Daemonarchy |

Daemonarchy distributes none of these, so it carries no source obligation for them. The packages are built and redistributed
by the FreeBSD project; their corresponding source is the port's distfiles. The launchers and icons in this repository are
under the repository's licence.

## Example: a .NET and DirectX 11 game launcher

This worked example shows the generic mechanism with a game launcher that needs .NET and Direct3D 11. Daemonarchy has no entry
for that game, ships nothing of its or its publisher's, and the user supplies the publisher's installer.

1. Upstream `wine-devel`, not Valve's Proton fork of Wine.
2. Wine Mono, because the publisher's installer is a .NET program: the MSI from WineHQ, version 10.4.1, installed with
   `wine msiexec /i wine-mono-10.4.1-x86.msi /qn`.
3. DXVK 3.1.1 for Direct3D 11 on Vulkan: its release DLLs, 64-bit into `system32` and 32-bit into `syswow64`, with `d3d8`,
   `d3d9`, `d3d10core`, `d3d11` and `dxgi` set to `native`.
4. A 64-bit prefix created with no display and `WINEDLLOVERRIDES="mscoree,mshtml=" wineboot -i` followed by `wineserver -w`,
   so the Mono and Gecko download prompts do not block.
5. The publisher's installer, then the launcher it installs, started with its output going to a **file**, because the
   launcher dies on a pipe.
6. Underneath: the NVIDIA DRM and kernel modules built for the exact kernel, native Vulkan on NVIDIA's FreeBSD driver, and
   Xwayland on Hyprland.

With Daemonarchy, steps 2 to 4 are the first-run setup above, and the rest is:

```
daemonarchy-wine install ~/Downloads/the-publishers-setup.exe      # download it from the publisher first
daemonarchy-wine run 'C:\path\to\the\launcher.exe' --no-sandbox     # if it is an Electron launcher
```
