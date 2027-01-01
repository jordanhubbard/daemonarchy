# Getting started with Daemonarchy

This guide takes you from an installer medium to a working desktop, and through the things
you will do in your first hour: get online, play sound, pair a keyboard, keep the system up to
date, and use the system tools. You do not need to know the systems Daemonarchy derives from.

Daemonarchy 1.7 is built from one source tree and delivered as Nix store paths grouped into
system generations. Packages are installed with `daemonarchy-pkg`, and every change to the
system is a complete generation that you can switch back to. If you are curious how it is put
together, or want to change it, read the [hacking guide](https://github.com/jordanhubbard/daemonarchy/blob/main/HACKING.md)
when you are done here, and the [Daemonarchy Handbook](handbook/README.md) for the reference.

![The network panel](images/network.png)

## What you need

- A 64-bit x86 PC with UEFI firmware. Use UEFI for Secure Boot.
- A USB stick of 4 GB or more. Writing the installer medium erases it.
- A disk or installation region of 40 GB or more. Whole-disk mode erases the selected disk. You can
  instead replace a selected GPT partition or use existing free space. The installer does not shrink
  filesystems; create space from the other operating system first.
- A network connection during installation. Wired Ethernet or personal Wi-Fi is the simplest path.
  On a MacBookPro16,1 the Broadcom Wi-Fi needs Apple firmware, which the installer acquires from
  Apple's recovery image or from local media before it changes the disk. The
  [enterprise Wi-Fi configuration](enterprise-wifi.md) covers enterprise networks.
- Graphics supported by the packaged drivers. The system includes NVIDIA drivers, and with an
  NVIDIA GPU the installer offers CUDA and cudalab (selected by default; they are downloaded during
  the installation). Read the [hardware quirks](hardware-quirks.md), especially the ASRock and T2
  MacBook notes, before choosing hardware.

## 1. Make the installer stick

The installer medium is a raw disk image. Build it on a native amd64 worker:

```sh
bazel build --config=freebsd-amd64 //release:installer_image_amd64_base
```

The build writes `installer_image_amd64_base.img` and a manifest with the image's SHA-256. Copy
the image to the stick byte for byte; copying the file onto the stick like a document does not work.

- **Linux:** find the stick with `lsblk` (say `/dev/sdb`), then
  `sudo dd if=installer_image_amd64_base.img of=/dev/sdb bs=1M status=progress conv=fsync`.
- **macOS:** find the stick with `diskutil list` (say `/dev/disk4`), then
  `diskutil unmountDisk /dev/disk4` and
  `sudo dd if=installer_image_amd64_base.img of=/dev/rdisk4 bs=1m`.

Be sure of the device name: `dd` overwrites whatever you point it at.

## 2. Boot from the stick

1. Plug the stick in and turn the machine on, pressing its boot menu key (often F12, F11, F10 or
   Esc; on Macs hold Option).
2. Turn Secure Boot off, or [manually enroll the project certificate](secure-boot.md) for enforced
   Secure Boot, preserving existing OEM and Windows keys. Factory keys alone reject the project loader.
3. Choose the USB stick in UEFI mode.

The loader menu that appears for a few seconds at boot starts the text installer. Nothing is written
to a disk until you confirm the installation.

## 3. Install

The installer asks a handful of questions, then installs on its own. Use the arrow keys, Tab and Enter.

1. **Welcome.** Press Enter to begin.
2. **Keyboard.** Pick your keyboard layout.
3. **Your account.** Your name, a user name, a password (you will log in with it, and give it when the
   system asks for your permission), a name for the computer, and your time zone.
4. **Network.** The installer lists your network adapters. A plugged-in cable is usually already
   connected; otherwise pick **Join Wi-Fi**, choose your network and type its password. You can also set
   an address by hand if your network has no DHCP. If the clock is wrong, choose **Set date and time**
   and enter the current UTC date and time; this works offline. **Synchronize time over network** tries
   NTP for up to 30 seconds. After either action the installer checks package access again. Package
   downloads require internet access.

   The installer checks the network for you first, and each check takes at most a short, fixed time:
   - It lists every wired, USB-tethering and Wi-Fi adapter.
   - It asks all cabled ports for an address at once and uses the one whose gateway answers.
   - It checks DNS by looking up the package repository host directly: first with your network's own
     servers, then with Cloudflare (1.1.1.1), Google (8.8.8.8) and Quad9 (9.9.9.9). It does not ping
     them, because some block ping.
   - It sets the clock from network time if the clock is wrong.
   - It loads any Wi-Fi firmware your adapter still needs.

   With no working cable, it gets Wi-Fi ready first and asks you to join a network. The results are
   listed on the **Network** screen.
   - **Use … as the primary connection** switches to another port that got an address.
   - **Enter a DNS server** is for networks that block public DNS. The installer uses the server only if
     it answers a lookup.
   - **Join Wi-Fi** lets you choose your network and type its password. **Set up … by hand** sets an
     address for networks without DHCP.
   - **Run network checks again** repeats the whole check.

   If your network's own DNS did not work, the installed system keeps the DNS servers that did. The
   check's log is in `/tmp/daemonarchy-network/log` (choose **Open debug shell** to read it).
5. **Remote access.** Say yes only if you want to log in to this machine from another one over SSH.
6. **Storage.** Pick the disk and installation mode, review the selected region, and choose whether to
   **encrypt** it. Encryption requires your password each time the machine starts.
7. **Ready.** Check the summary and confirm. Writes to the selected disk, partition or free region begin
   after confirmation.

The installer also offers optional `/usr/ports` and `/usr/src` checkouts. These are views of the
monorepo at `/opt/daemonarchy`, made by `mkviews`; see [installing the sources](install-sources.md).
Leave them off if you only want to run the desktop.

The desktop has roughly 1,200 packages; download and installation time depend on the selected
release and connection. Wait for the explicit successful completion screen before removing the stick
and restarting. An unexpected reboot is not that completion signal.

### While the installer works: extensions and games

The installer's options include an **Extensions** menu (also `x` on the progress screen, and `C-b e` in
any tmux window). It lists what the signed Daemonarchy extension feed offers, with each entry's size and
source, and downloads one only when you choose it. Four original arcade games (Hordeshot, Shatter,
Rockdrift, Wyrm) are the first extensions. They run at low priority in their own window and stop at once
when the installation finishes or fails or needs you. Nothing from the Extensions menu is installed onto
your disk. The details are in [installer extensions](installer-extensions.md).

Extensions may also be written in Lua and run inside a sandbox ([sandboxed Lua extensions](sandboxed-extensions.md)).
The first is a fish tank.

## 4. Log in

At the login screen, type your password and press Enter. An encrypted installation can open the desktop
automatically after the boot-time unlock. The first login takes a few seconds longer while your desktop
is set up.

## 5. Find your way around

Everything starts from the keyboard. The key with the Windows or Command logo is called **Super**.

| Keys | What it does |
|---|---|
| Super + Space | The Daemonarchy menu: apps, settings, setup, updates, Daemonarchy Tools |
| Super + K | Every keyboard shortcut, searchable |
| Super + Return | Terminal |
| Super + Shift + B | Web browser |
| Super + Shift + F | Files |
| Super + W | Close the window |
| Super + 1 ... 9 | Switch workspace (Super + Shift + number moves the window there) |
| Super + T | Float or tile the window |
| Super + F | Full screen |
| Print Screen | Screenshot |
| Super + Ctrl + L | Lock the screen |
| Super + Escape | Log out, restart, shut down |

Windows tile themselves side by side as you open them; there is nothing to drag. The bar at the top shows
your workspaces, the time, and icons for network, sound and Bluetooth: click one to open its panel.

## 6. Get online

Open the network panel with **Super + Ctrl + W**, or click the network icon in the bar.

- With a cable plugged in you are already online.
- For Wi-Fi, turn **Wi-Fi** on (the first time, this sets up your Wi-Fi card), pick a network, and type its
  password. Daemonarchy remembers it and reconnects by itself.
- To forget a network, highlight it and choose **Forget**.

A cable is enough. If a wireless card is present and no Wi-Fi switch appears, the system has no driver for
that card.

The installed system waits at most 10 seconds for a network at startup (5 seconds when nothing is plugged
in or joined) and uses the first connection whose router answers, preferring one whose DNS server also
answers. A cable plugged in or a Wi-Fi network joined later is used as soon as it gets an address. If the
connection in use goes down, another working one takes over. `daemonarchy-netselect status` shows which
connection is in use, and `/var/log/daemonarchy-net.log` records each connection's result with the seconds
since startup.

## 7. Sound

Open the sound panel with **Super + Ctrl + A**, or click the speaker icon. Pick where sound plays (speakers,
headphones, HDMI) and which microphone records, and set the volume. The volume keys on your keyboard work as
well.

## 8. Bluetooth devices

Open the Bluetooth panel with **Super + Ctrl + B**, or click the Bluetooth icon.

1. Turn Bluetooth on.
2. Put your keyboard or mouse into pairing mode (usually by holding its connect button until a light blinks).
3. Pick it from the list of devices found. Once paired it reconnects by itself.

Classic Bluetooth input devices are supported, and the desktop has a native A2DP/SBC audio backend with output
selection. LE Audio and headset microphone profiles are outside this implementation. See the
[Bluetooth evidence](testing-1.1-bluetooth-audio.md) for the recorded results.

## 9. Keep it up to date

Every change to the system is a new generation. Open the menu (**Super + Space**) and choose **Update**, or run
`doas daemonarchy-pkg upgrade` in a terminal. The upgrade plans the change, then switches to a new generation.
The previous generation stays available, so an update that goes wrong can be reverted (see
[Generations](#11-daemonarchy-tools) below).

```sh
doas daemonarchy-pkg upgrade            # every installed application
doas daemonarchy-pkg generations        # the generations and their sets
doas daemonarchy-pkg rollback           # back to the generation before the current one
```

Application upgrades do not change the base system's boot files; those come with a new installer medium. The
package model, trusted keys and garbage collection are described in [the packages chapter](handbook/packages.md).

## 10. Install applications

Open **Install > Packages** or **Remove > Packages** from the menu to search, install or remove packages in the
graphical package manager. The package manager shows the plan for each change before it runs, and asks for
administrator authentication when it needs it. The same operations are available in a terminal:

```sh
daemonarchy-pkg search editor
doas daemonarchy-pkg install -n NAME    # show the plan and stop
doas daemonarchy-pkg install NAME
doas daemonarchy-pkg remove NAME
```

Use `daemonarchy --help` or `daemonarchy commands` to discover desktop commands.

The desktop includes Chromium. Install available coding tools through **Install > Packages** or
`daemonarchy-pkg`. Daemonarchy does not download Linux agent tools automatically. Linux-only versions must pass
version-specific Linux compatibility testing before they become defaults.

The desktop does not configure a local Docker engine, so it omits the Docker application and Docker database
and setup entries. Docker needs a Linux VM or a separately configured remote engine.

## 11. Daemonarchy Tools

Open the menu and go to **System > Daemonarchy Tools**.

- **Generations:** every change to the system is a complete generation. If something breaks, pick an earlier
  one in the boot menu, or run `doas daemonarchy-pkg rollback --to N`, and restart into it. The boot menu shows
  each generation as an entry.
- **Restore Files:** your home folder is snapshotted every hour and every day. Browse a snapshot and copy back a
  file you deleted or changed by mistake.
- **Jails:** lightweight containers, each with its own packages, for trying things out without touching your
  system.
- **Virtual Machines:** run Linux, Windows or another BSD in a window, with bhyve.
- **Trace the System:** live views of what programs, files, disks and the network are doing, with DTrace.
- **Hack on Daemonarchy:** run the desktop from your own copy of its source code, at `/opt/daemonarchy` (see the
  [hacking guide](https://github.com/jordanhubbard/daemonarchy/blob/main/HACKING.md)).

## 12. Windows programs and Steam (x86-64)

The Apps menu has **Steam** and **Windows Programs** on x86-64. These are virtual apps, like Cudalab, that install
Wine and its helpers from the system's repositories on first launch and download Valve's installer or Wine's Mono
and DXVK components at that moment. Nothing of theirs is on the installer medium. See
[Windows programs and Steam](windows-apps.md), whose Wine Mono and DXVK recipe was contributed by Sam Sheridan.

## When something goes wrong

- **The machine will not boot the stick:** check the firmware mode and the
  [Secure Boot enrollment requirements](secure-boot.md). Check the [known hardware blockers](hardware-quirks.md).
- **The install stopped or restarted itself:** use the [rescue console](rescue-console.md) to read the retained
  installation log before retrying. An unexpected reset is not evidence of a completed installation.
- **No rescue menu after boot messages:** the rescue console waits briefly for late probes and then draws the menu
  automatically.
- **A black screen after login in a VM:** the tested desktop path is QEMU with VirtIO/VirGL (in virt-manager, set
  the video model to Virtio). VirtualBox and QEMU's standard VGA or QXL adapters have no supported desktop driver.
  The installed system keeps the desktop off there and shows the [rescue menu](rescue-console.md) with the reason.
  See the [VM graphics record](testing-1.1-vm-graphics.md).
- **An update broke something:** restart, choose an earlier generation in the boot menu, and you are back where you
  were.
- **Anything else:** [open an issue](https://github.com/jordanhubbard/daemonarchy/issues) with what you did and what
  you saw.

## Going further

- [The Daemonarchy Handbook](handbook/README.md): building, the farm, packages and adding components.
- [The hacking guide](https://github.com/jordanhubbard/daemonarchy/blob/main/HACKING.md): how Daemonarchy is built,
  how to change it, and how to build your own medium.
- [The application and menu policy](freebsd-application-policy.md) for platform-specific software and commands.
- [The FreeBSD Handbook](https://docs.freebsd.org/en/books/handbook/) for the operating system underneath.

## Derivation and sources

Daemonarchy is an independent project, not affiliated with or endorsed by FreeBSD, the FreeBSD Foundation or Omarchy.
It derives its kernel and base system from FreeBSD and much of its desktop from Omarchy; those projects' licences and
copyright notices travel with the code. The historical source repositories
[daemonarchy-desktop](https://github.com/jordanhubbard/daemonarchy-desktop) and
[omarchy-freebsd](https://github.com/jordanhubbard/omarchy-freebsd) retain the earlier desktop and compatibility source.
