# 1.6.1 amd64 QEMU results (release image r9)

Run on madmax on 2026-12-16 against the published `daemonarchy-1.6.1-amd64.iso.xz`. The xz is `5ee3fafa…`
and the raw ISO `4ada7a34…`; both hashes were checked on madmax. The harness was the unmodified
`test-qemu.sh` and `tests/` from `2b746dea`, with `EXPECTED_PACKAGE_REPOSITORY_TAG=packages-16-amd64-1.6.1-r4`.
The retained evidence (commands, environment, serial logs and screenshots) is outside the repository.

madmax had no usable host GPU driver (its NVIDIA module was built for another kernel), so there was no
VirGL render node. Every install ran with QEMU's standard VGA, and the desktop checks could not pass there.

| Run | Parity items | Result |
| --- | --- | --- |
| Q1: UEFI from CD, whole disk, `INSTALL_PORTS=true INSTALL_SRC=true` | boot.amd64.cd (UEFI), install.whole-disk, install.checkouts, install.offline-packages | Installed in 58 minutes and booted under UEFI, then logged in over SSH. The ports checkout was clean, owned and depth-1 at `233fbf92`; src was the same at `6cbe1e6a`. `pkg -vv` lists `Daemonarchy-ISO` (`file:///var/db/daemonarchy/repo`). The kernel-bound packages came from the ISO's own repository, which held 268 packages at install time. The harness exited 1 for two reasons. `sddm running` failed because there was no GPU driver in the VM, as expected without VirGL. And `tests/installed-desktop.sh` still expected the 1.5.0 OctoPkg menu entry; 1.5.1 replaced it with `daemonarchy-pkg gui`, so the test is stale and is fixed after `2b746dea`. |
| Q2: BIOS (SeaBIOS) from CD | boot.amd64.cd (BIOS), install.whole-disk | Installed in 55 minutes and booted with BIOS firmware (`ok booted using bios firmware`, `ok BIOS boot partition present`). The two non-boot failures are the same as Q1's. |
| Q3: UEFI, GELI-encrypted | install.geli | Still running at the time of writing. |
| Q4a: the ISO as a USB disk, UEFI (OVMF, `usb-storage` on xHCI) | boot.amd64.uefi-usb, boot.loader-menu | OVMF booted "QEMU USB HARDDRIVE". The menu showed "Welcome to Daemonarchy" and the countdown "Autoboot in 10 seconds" to 0. `login:` appeared on ttyu0 at 55.8 s, with root on `cd9660:/dev/iso9660/DAEMONARCHY161AMD64` from the USB disk. |
| Q4b and Q4c: the ISO as a USB disk, BIOS (SeaBIOS) | boot.amd64.bios-usb | The image booted to the branded menu, mounted its root from the USB disk and showed the installer splash (VGA screenshots). Under BIOS the console defaults to video, so there was no serial output. With the menu's console set to serial (Q4c), `login:` appeared on ttyu0 at 49.4 s with root on the USB disk. |
| Q5 and Q5b: Extensions on the live installer | install.extensions | Run as `/usr/local/bin/python3.12 daemonarchy-extensions list`, the way the install screen's binding runs it, it fetched and verified the signed `extensions-16-amd64-1.6.1` index. It listed hordeshot, rockdrift, shatter, wyrm and fishtank. Run directly, it fails with `env: python3: No such file or directory`, and the configurator's pre-install Extensions step calls it that way. 1.5.1 has the same shebang, the same call and no `python3`, so this is a known issue in both releases, not a regression. |
| Q6: `sudo bash tests/shared-disk.sh` (2b746dea) on the installed Q1 guest | install.replace-partition, install.free-space | Exit 0. All 8 cases passed: partition and free space, on 512- and 4096-byte sectors, plain and encrypted. "Windows/recovery data and EFI loaders preserved", and every unsafe plan was refused before any write. |
| Q7: the installed Q1 guest without a GPU, plus `tests/rescue-console.sh` | desktop.rescue | The rescue console took over ttyv0. It showed "No supported desktop graphics driver was found…" and then the Daemonarchy rescue menu; `daemonarchy-rescue monitor` was running and SDDM was not. The unit test passed. |
