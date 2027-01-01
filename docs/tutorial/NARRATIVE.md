# Daemonarchy newcomer tutorial: narration script

This is the readable script for [`course.json`](course.json), the editable source of the movie. Edit the manifest, then rebuild (see [README.md](README.md)). Cast: **Imp**, a small daemon who guides; **Robin**, a newcomer from Windows and a little Linux. Terminal lines on screen are inert text and are never run. Each scene lists where its claims come from. The behaviour described is specified in the [Daemonarchy Handbook](../handbook/README.md).

## 1. Meet Daemonarchy

Visual: [`assets/desktop.png`](assets/desktop.png)

**Robin:** I have used Windows and a bit of Linux. Someone told me to try Daemonarchy. What actually is it?

**Imp:** Daemonarchy is a complete system: an operating system, a kernel, a desktop and the applications on it, all built from one source tree. I am Imp, a small daemon, and I am your guide.

*Source: handbook `building.md` section 1; profiles in `profiles/`.*

## 2. Where it comes from

- On screen: The kernel and base system are derived from FreeBSD
- On screen: The build, the package system and the desktop are Daemonarchy's own
- On screen: Every component is a Bazel package in one tree

**Robin:** So is it FreeBSD, or is it something else?

**Imp:** The kernel and the base system are derived from FreeBSD, and they keep its licences. Everything built on top is Daemonarchy: the build system, the package system with its signed sets, the installer, and the desktop. Every component lives in one tree, and one command builds any of them.

*Source: handbook `building.md` section 1 and `packages.md` 'The model'. The FreeBSD derivation is the licence statement in `licenses/`.*

## 3. Generations, with a way back

- On screen: Each change to the system is a complete generation
- On screen: Boot environments are kept on ZFS
- On screen: Any earlier generation can be switched back to

Visual: [`assets/freebsd.png`](assets/freebsd.png)

**Imp:** Daemonarchy keeps the whole system as numbered generations. Installing, removing, upgrading or rolling back each produce a complete new generation, or nothing at all. The base profile also keeps ZFS boot environments. You can always go back to a generation that worked.

*Source: handbook `packages.md` 'Generations and rollback'; `profiles/base.manifest.json` (ZFS boot environments). The screenshot shows an earlier menu label.*

## 4. What you need

- On screen: Base system: 16 GiB of disk and 2 GiB of RAM
- On screen: Desktop: 32 GiB of disk and 4 GiB of RAM
- On screen: Images for amd64 and aarch64

**Robin:** What do I need before I start?

**Imp:** For the console system, you need at least 16 gigabytes of disk and 2 gigabytes of memory. For the desktop, you need 32 gigabytes of disk and 4 gigabytes of memory. Both come in amd64 and aarch64 versions. The installer also needs a network connection, because it fetches packages from the package sources. Writing the image erases the stick, and the installer erases the disk you choose.

*Source: `profiles/base.manifest.json` and `profiles/desktop.manifest.json` (`installer` and `arches`).*

## 5. Get and check the image

- On screen: Download the image and its checksum from the release
- On screen: Compare the checksum before you write anything

```sh
$ sha256sum IMAGE
```

**Imp:** Get the image and its checksum from the same release. Compute the SHA-256 of the file you downloaded and compare it with the published value. On macOS, use `shasum -a 256` instead. A mismatch means the download is damaged, so download it again.

*Source: the standard sha256sum and shasum utilities. The release location is a placeholder.*

## 6. Write it to a USB stick

- On screen: Copying the file onto the stick like a document does not work
- On screen: Check the device name before you write
- On screen: dd overwrites whatever you point it at

```sh
$ lsblk
$ xz -dc IMAGE.xz | sudo dd of=/dev/DEVICE bs=1M conv=fsync
```

**Robin:** Can I just drag the file onto the stick?

**Imp:** No. The image is copied byte for byte. Find your stick with lsblk, then decompress while writing. Replace DEVICE with the stick you found. Check it twice, because dd overwrites whatever you point it at.

*Source: standard lsblk, xz and dd usage. Device names are placeholders.*

## 7. Boot the installer

- On screen: Choose the boot menu key for your machine
- On screen: Start the installer from the stick

**Imp:** Start the machine with the stick inserted, and open its boot menu. The key differs by manufacturer. Choose the stick, and the installer starts.

*Source: the installer is started from the image; see `release/` for the media.*

## 8. The installer

- On screen: Welcome, account and disk screens
- On screen: A warning before anything is erased
- On screen: Install Daemonarchy, then the stages, then the result

**Robin:** And then?

**Imp:** The installer asks for your account and the disk to use. It warns you before anything is written, and it writes only after you confirm on the last screen. Then it installs the system in stages, and it tells you when the install has finished. Do not remove the stick until the installer reports the result.

*Source: `system/installer-ui/` (the Welcome, Account and Disks screens, the disk warning and the commit sound).*

## 9. Profiles: base, desktop and everything

- On screen: Base: a console system with the tools to operate and rebuild it
- On screen: Desktop: the base system plus the Hyprland desktop, a browser and GPU and wireless support
- On screen: Everything: every component

```sh
$ daemonarchy-pkg list
```

**Imp:** A profile is a named set of the system. The base profile is a console system with the tools to rebuild it, and it has no desktop. The desktop profile adds the desktop, a browser, and the graphics and wireless support. You can add applications to a system later with the package manager.

*Source: `profiles/base.manifest.json`, `profiles/desktop.manifest.json`, handbook `building.md` section 1.*

## 10. Architectures

- On screen: amd64 and aarch64 are built from the same tree
- On screen: The build selects the architecture with a config flag

**Imp:** Both architectures come from the same source tree. On an arm64 machine, the build uses the aarch64 configuration. Each architecture has its own results, so the two never share a cache entry by mistake.

*Source: handbook `building.md` section 2 (`--config=freebsd-aarch64`, `--config=freebsd-amd64`).*

## 11. Your first login

- On screen: Log in with the account you made in the installer
- On screen: The desktop starts with the profile you chose

Visual: [`assets/network.png`](assets/network.png)

**Imp:** Log in with the password you chose. The first login takes a little longer while the desktop is set up. Windows tile themselves, so there is nothing to drag.

*Source: desktop profile (`profiles/desktop.manifest.json`). The screenshot's names are blurred in the original.*

## 12. Installing, upgrading and rolling back

- On screen: daemonarchy-pkg install, upgrade and remove
- On screen: A plan is shown before anything changes
- On screen: Rollback switches to an earlier generation

```sh
$ daemonarchy-pkg search editor
$ doas daemonarchy-pkg install -n NAME
$ doas daemonarchy-pkg upgrade
$ doas daemonarchy-pkg generations
$ doas daemonarchy-pkg rollback
```

**Robin:** What if an update breaks something?

**Imp:** Each upgrade makes a new generation, and the old one stays. Run install with the dash n flag to see the plan without changing anything. To go back, run rollback, or name a generation with the to flag. The switch is atomic, so the system is either at the old generation or the new one. Run verify afterwards to check the installed files.

*Source: handbook `packages.md` 'Planning, installing, removing, upgrading', 'Generations and rollback' and 'Upgrades'.*

## 13. Sources and trusted keys

- On screen: Every set and catalog is signed
- On screen: Unsigned or altered packages are refused
- On screen: The trusted keys are in one file

```sh
$ daemonarchy-pkg repos
```

**Imp:** A package source is trusted only for the keys it is signed with. The system refuses a catalog or a set that is unsigned, altered, or signed by a key it does not trust. The repos command shows the sources and the keys. The file holds public keys only.

*Source: handbook `packages.md` 'Repositories and trusted keys'.*

## 14. Developers: one tree, built with Bazel

- On screen: The monorepo is at /opt/daemonarchy on an installed system
- On screen: Each component is a package under pkgs/
- On screen: bazel and farmctl build a component

```sh
$ cd /opt/daemonarchy
$ bazel build --config=freebsd-amd64 //pkgs/core/ls
$ farmctl build //pkgs/core/ls
```

**Robin:** I know Unix a little. Do I just run the usual make commands from the upstream handbook?

**Imp:** You can still use the familiar names. The /usr/src and /usr/ports directories are views of the one tree, and make in either view builds the matching package. The build itself always runs in /opt/daemonarchy, under Bazel. Build one component with bazel, or with farmctl, which shows each step as it runs.

*Source: handbook `building.md` sections 1 and 2, and section 6 ('Using make and pkg as a way in').*

## 15. Where a change goes

- On screen: The kernel, base, drivers, desktop and packages share one tree
- On screen: system/ holds the native services and tools
- On screen: profiles/ holds the three manifests

**Imp:** Ask first which component the change belongs to. Package sources are under pkgs, grouped by category. Native services such as farmd and farmctl are under system. Bazel rules are under build, and the three manifests are under profiles. A change is made once, in the tree, and built from there.

*Source: handbook `building.md` section 1 (source tree table).*

## 16. Build on the farm

- On screen: farmctl build --farm runs the labels on the build farm
- On screen: farmctl list finds components
- On screen: Builds run as jobs, and a detached job can be reattached

```sh
$ farmctl list --all
$ farmctl build --farm //pkgs/core/ls //pkgs/core/cat
```

**Imp:** The same labels can run on the farm instead of this machine. Add --farm, and the build runs on the workers the farm configuration names. Jobs keep running when you detach from them.

*Source: handbook `building.md` sections 2 and 3, and `farm.md`.*

## 17. Add a component

- On screen: A component is one Bazel package with one rule
- On screen: The rule depends on where the source comes from

**Imp:** Adding a component means adding a package under pkgs, with a rule that says how it is built. Software with upstream sources uses the upstream build rules, and native code uses the native rules. The handbook's chapter on adding components shows the rules, with complete examples.

*Source: handbook `adding-components.md` 'Choosing a rule' and the worked examples.*

## 18. Test it

- On screen: bazel test runs a package's tests
- On screen: Tests run with the same configuration as the build

```sh
$ bazel test --config=freebsd-amd64 //pkgs/archivers/gzip/...
```

**Imp:** Before you trust a change, test it. The test command takes the same configuration as the build, and it runs the tests of every package under the path you give.

*Source: handbook `building.md` section 2.*

## 19. Where the facts live

- On screen: The handbook describes the finished system
- On screen: The chapters: building, farm, packages, adding components

**Robin:** Where do I check how something is supposed to work?

**Imp:** The handbook. Each chapter describes one part of the system in the present tense. Building covers the tree and the build, farm covers the build farm, packages covers installs, upgrades and rollback, and adding components covers new software.

*Source: [`handbook/README.md`](../handbook/README.md).*

## 20. Where next

- On screen: Handbook: docs/handbook/README.md
- On screen: Report a problem with what you ran and what you saw

**Imp:** Read the handbook for the part you need. If something goes wrong, say what you ran and what you saw. Welcome to Daemonarchy.

**Robin:** Thanks, Imp.

*Source: [`handbook/README.md`](../handbook/README.md).*
