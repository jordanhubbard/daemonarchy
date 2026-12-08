# Pi4 disk discovery and root live workflow, December 5

Status: partial investigation and source implementation; new native image qualification pending.

The [investigation record](../verification/pi4-disk-live-investigation-20261205.json)
binds the observations and their limits. The operator confirms that flickering
is resolved and that the microSD card was present at boot.

The running engineering kernel initially exposes only the 8 GB USB boot stick.
Both ACPI SD controllers attach, but both MMC probes report no compatible card.
The installer correctly excludes its own boot medium and devices below its
minimum installation size; its empty list is not evidence that no card is
physically inserted. Reattaching the unused eMMC2 controller through its ACPI
hardware path discovers the 64 GB card as `mmcsd0`, using the same kernel and
driver. The backend then offers it as a target. Its existing MBR/Linux partitions
remain present; no filesystem or block-write operation is issued to the card.
The logging setting is restored. This recovers the current boot, but does not
identify or qualify a permanent cold-boot fix. The first reattach using the old
unit name fails; the ACPI-path reattach restores the controller.

The original GTK installer takes its disk list only at startup. The candidate
adds read-only **Refresh disks**, an explanation when no target is eligible,
and refusal to advance without a selected target. Closing/reopening the
existing installer also reloads the recovered card's inventory. The original
boot-medium exclusion, identity checks and explicit erasure confirmation stay
in force.

Live mode is a separate root session in RAM. Its candidate startup verifies a
RAM-backed root and keyboard/pointer availability, asks for keyboard, timezone
and locale, and validates networking. It reuses localization choices on a
restart and revalidates input and network. It asks for no account, personal
identity, development checkout or installation disk. Hyprland enters the
desktop directly; Super+I explicitly opens installation. Exit or failure returns
to a live root console. The fixed EFI redraw selection is preserved.

Controller checks exercise the root/RAM/input gates and existing live/backend
behavior. A real GTK event-loop test under Xvfb exercises empty, recovered and
removed disks, then returns to the desktop without any install or write-conf
request. On the actual Pi4, the RAM-root guard correctly rejects its old
CD-backed root, and libinput identifies its keyboard and pointer devices.
These do not qualify a new root live image. The old physical desktop is not
restarted or converted; a new exact image still needs RAM/UID/input/network,
rendering and cold-boot SD acceptance. Disposable-disk tests require their
actual FreeBSD worker and are not claimed from Linux.
