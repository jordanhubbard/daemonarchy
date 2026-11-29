# Platform-selected ARM installer media

`scripts/assemble-arm-media.py` stages a complete ARM installer ISO and the selected platform's boot container in a fresh directory. It accepts regular files and creates regular files. Use a pinned ISO from a native build or release record and an independently recorded checksum. It does not write a device or enroll an Apple OS.

The first profiles are the RTX Spark N1X laptop and the Mac mini with M2 Pro (J474s/T6020). This is ARM-005 implementation work. Native boot, installation, desktop and recovery qualification remain open; assembling an image or booting an ARM VM does not close them.

The controller needs Python 3.11 or later, libarchive `tar` with ISO9660 support, and mtools `mtype`. The FreeBSD kernel and EFI loader are built on their allocated native worker. This assembler does not compile or substitute either one.

The assembler accepts both the normal ISO layout and the experimental
[RAM-root layout](arm-ram-installer.md). Packed UFS2 roots additionally require
Sleuth Kit's `ifind`, `istat` and `icat` (override with `--ifind`, `--istat` and
`--icat`). Inspection expands the actual zlib/LZMA UZIP payload in private
scratch space without mounting it. Allow room for the compressed payload,
cluster-rounded expanded root and the largest inspected file. The controller's
64 GiB expanded-root and 1 MiB cluster processing budgets do not cap target RAM
or CPU discovery.

For a packed root, the tool checks loader configuration, allocated regular
installer files, the FreeBSD 16 AArch64 ABI, matching inner/outer kernel and EFI
loader, the complete installation kernel set, and both installation archives'
MANIFEST hashes. The output binds their actual bytes; it does not trust a
producer sidecar as proof. Unknown codecs, corrupt clusters, absent payloads and
mismatched boot sets are refused. The [handoff checkpoint](../verification/arm-ram-handoff-20261109.json)
records successful RTX Spark and M2 Pro assembly from the boot-tested RAM image.
It does not establish physical boot or installation. The tested repack fits the raw-media budget but fails the compressed release-asset limit.

```sh
python3 scripts/assemble-arm-media.py \
  --platform rtx-spark-n1x \
  --installer /inputs/daemonarchy-aarch64.iso \
  --installer-sha256 "$INSTALLER_SHA256" \
  --output /outputs/rtx-spark-candidate
```

RTX Spark uses the laptop's UEFI firmware. This profile is separate from DGX Spark/GB10 desktops. It does not impose a CPU or RAM cap, substitute a diagnostic root, or establish graphics-driver support. The existing secondary-CPU bring-up and physical desktop gates remain in SPARK-001.

```sh
python3 scripts/assemble-arm-media.py \
  --platform apple-m2-pro-mini \
  --installer /inputs/daemonarchy-aarch64.iso \
  --installer-sha256 "$INSTALLER_SHA256" \
  --bootstrap-zip /inputs/pinned-uefi-bootstrap.zip \
  --bootstrap-sha256 "$BOOTSTRAP_SHA256" \
  --output /outputs/m2-pro-mini-candidate
```

The Apple input is an upstream ESP bootstrap ZIP, or its CI ZIP wrapper, containing `esp/m1n1/boot.bin`. The selected DTB must identify both `apple,j474s` and `apple,t6020`; another Mac's bootstrap is refused. The [published v1.9.9 release](https://github.com/AsahiLinux/m1n1/releases/tag/v1.9.9)
asset `ci-uefi-only-v1.9.9-asahi-7.1.9-1.zip` contains that DTB. Its publisher
SHA-256 is `e7ca644649bc4989abef005250cd606937111c4da7701d90a85d885a36cf5cd9`;
the checkpoint independently checks the downloaded bytes against it. Keep its download identity, source/license records and producer limitations with the build inputs; a binary hash does not establish compiler provenance or FreeBSD driver compatibility.

The output includes the complete installer ISO plus the unchanged `owned-esp/m1n1/boot.bin`. Apple requires an enrolled OS stub and its matching OS-owned ESP before this payload can run. Initial provisioning and owner authorization in Recovery are separate host-local operations. Preserve macOS and Recovery. The assembler neither provisions those partitions nor chooses an ESP for the operator. See the upstream [open OS interoperability contract](https://asahilinux.org/docs/platform/open-os-interop/) for the boot layout.

Before assembly, the tool verifies the input hashes, installer filesystem and payloads, AArch64 ELF/PE identities, FreeBSD 16 kernel banner, GPT header/table checksums, and the removable-media EFI loader's equality with the installer's loader. It checks the complete FDT structure and root compatible property before enrolling the Apple board. The copied ISO is read back and the input is rechecked. The manifest records artifact hashes and keeps physical boot, installation, desktop and recovery status false.

An initial assembly check using the published 1.5.1 ARM installer proves the container path only. It is not the final current-Omarchy or native Apple candidate. APPLE-001 still needs a matched FreeBSD kernel, including the M2 controller/storage dependency closure, before requesting a physical boot. A matching upstream DTB is not a FreeBSD driver implementation.

Run `python3 tests/arm-media.py` for damaged-input and wrong-board refusal. Set `DAEMONARCHY_APPLE_BOOTSTRAP_ZIP` to the pinned published asset to include the real bootstrap/FDT control. Record full-image assembly and actual per-target boot/install results separately.

Run `python3 tests/arm-ram-inspect.py -v` with Sleuth Kit available for packed-root decoder and real UFS2 refusal controls. These tiny synthetic filesystem fixtures are parser inputs, not bootable OS products.

For candidates that fit the raw-media budget but exceed the single compressed
asset limit, the [development split transport](split-media.md) preserves the
complete raw-image identity in bounded XZ parts. Publication integration and
final artifact acceptance remain separate required work.


## Separate-root EFI USB images

For USB media, the native producer can place the read-only CD9660 root and
DATRACE in distinct GPT partitions. Select it explicitly on FreeBSD:

```sh
LIVE_ROOT_LAYOUT=partitioned scripts/make-efi-iso.sh \
  /inputs/world.txz LIVEUSB /outputs/installer.img /outputs/new-work BOOTAA64.EFI efi
```

This layout is for EFI USB boot. The default producer still emits the existing
whole-disk ISO layout, and BIOS mode refuses partitioned-root selection. To
convert an already assembled, initialized EFI/DATRACE image without changing
its input:

```sh
python3 scripts/make-partitioned-root.py \
  /inputs/traced.iso /outputs/installer.img /outputs/new-conversion-work
```

The ESP and filesystem payload remain byte-identical. The root's old system
area is cleared and its obsolete El Torito descriptor becomes a terminator.
Native mkimg supplies a fresh GPT; DATRACE moves intact except for its raw block
map. Input identity, both GPT copies, root bounds and FAT allocation/map are
checked before and after conversion. Existing output/work paths are refused.
The source must include initialized normal trace slots and installation identity.
Pinned platform firmware must already be present in its ESP; conversion does
not add Pi or Apple firmware.

The [native producer record](../verification/partitioned-root-native-producer-development-20261129.json)
qualifies regular-file conversion and the complete shell pipeline using dummy,
non-executable EFI/kernel fixtures. Independent Linux readback verifies actual
output hashes, metadata and retained bytes. It does not establish a full ARM
image build, boot, real trace payload writes, automatic capture, installation,
desktop or physical acceptance. See the [root admission record](../verification/partitioned-root-admission-source-development-20261129.json)
for the separately implemented consumer/mount/session guards.

The initial [R5 engineering record](../verification/pi4-r5-native-image-default-init-development-20261129.json)
adds a full native ARM image through this producer with actual owned helpers,
unchanged pinned Pi firmware and independent raw/gzip custody. A native ARM USB
boot reached the installer welcome and automatically persisted a complete
kernel-console frame through clean shutdown. Installer events, full R5
installation/desktop, interrupted writes and physical Pi acceptance remain open.

For a partitioned USB image, select the USB transport explicitly when running
the installation harness:

```sh
ARCH=aarch64 INSTALL_MEDIA=usb WORK=/path/to/fresh/qa \
  ./test-qemu.sh /path/to/installer.img
```

This creates `installer-usb.qcow2` over the regular input image and attaches it
through USB storage. The delivered input stays unchanged while normal trace
writes go to the test child. The blank installation target and CIDATA remain
separate drives. Installation and installed-system assertions and timeouts are
the same as optical mode, which remains the default. VM results do not qualify
physical Pi firmware, Ethernet or native SD.

The later [R5 installation record](../verification/pi4-r5-native-installation-trace-development-20261129.json)
passes the full native ARM USB installation/desktop test with unchanged original
assertions and timeouts. Independent readback verifies automatic kernel and
installer logs, all 1,166 installed-package records and terminal success through
clean shutdown, with changes confined to reserved trace slots. Actual renders
and installed kernel/loader/shell/libc hashes were checked. Reset/interruption,
physical Pi firmware/Ethernet/native SD and release admission remain open.
Those R5 results retain their original desktop selection; the later R10 record
below covers the planned 1.6 engineering desktop in a generic UEFI VM.

The [virtual reset/power control](../verification/pi4-r5-virtual-reset-power-development-20261129.json)
retains earlier committed startup records across a host-requested reset,
ungraceful QEMU termination and recovery boot from the same source child.
Independent readback verifies three complete kernel logs, fresh boot identities,
unchanged prior records and writes confined to the expected reserved slots.
The corrected offline-reader failure and original deadline remain recorded.
Physical cold-power durability and interruption during an actual native write
still require separate evidence.

## Pi4 target ESP firmware handoff

The development `platform-boot.py` helper stages the Pi4 UEFI first-stage files
from an explicitly SHA256-pinned regular ESP image. Run it on an owned extracted
aarch64 live root **before archiving that root**:

```sh
python3 overlay/usr/local/libexec/daemonarchy-installer/platform-boot.py stage \
  --root /outputs/prepared-root --esp /inputs/pi4-esp.fat --sha256 "$ESP_SHA256"
```

Staging needs `mdir` and `mcopy` from mtools. It freezes the input bytes, checks
the AArch64 EFI loader against the live root, and preserves the non-EFI firmware,
configuration, DTBs, overlays and included license files byte for byte. Its
manifest binds every payload file, the original ESP, loader and both installer
implementations. Keep the original firmware provenance and license records with
the input; this operation neither acquires redistribution rights nor rebuilds
the firmware. The original ESP is unchanged.

After creating the world archive, supply that same ESP explicitly to the native
producer. The archived payload and complete outer ESP must be selected together:

```sh
PLATFORM_BOOT_ESP=/inputs/pi4-esp.fat PLATFORM_BOOT_ESP_SHA256="$ESP_SHA256" \
  LIVE_ROOT_LAYOUT=partitioned scripts/make-efi-iso.sh \
  /inputs/staged-world.txz LIVEUSB /outputs/pi4.img /outputs/new-pi4-work BOOTAA64.EFI efi
```

The producer refuses a missing half, mismatched source/code/loader or non-ARM
selection, then copies and reads back the exact complete ESP. The ordinary
loader-only producer path remains the default when no platform payload is
selected. Trace identity hashes the archive containing the target payload.

At runtime the selected installer validates the complete payload before disk
layout changes. After installing the generic EFI loaders, it copies the non-EFI
Pi files to the fresh whole-disk target ESP and reads back each file. Existing
EFI subtrees are preserved. Corruption, unsafe paths, loader mismatch and
preexisting platform files fail; the original installer retains failure evidence.
Shared-ESP installation with this payload is refused before disk layout writes
and remains required, unfinished work. No EEPROM update is performed.

Run `python3 tests/platform-boot.py -v` with mtools for real FAT extraction and
regular-file preservation/refusal cases. These controls use a nonbootable loader
fixture. They do not establish native installation, Pi firmware boot, Ethernet,
SD operation or release acceptance. R7 predates this handoff and its installed
target remains unqualified for independent Pi boot.
The separate [R10 native image record](../verification/pi4-r10-native-image-development-20261129.json)
now passes fresh whole-disk installation and generic UEFI installed boot, with
all 16 firmware files and the EFI loader checked on the actual target ESP.
Its original desktop test and complete automatic kernel/installer trace pass.
Physical Pi4 boot, Ethernet, native SD and shared-ESP acceptance remain open.

Verify deep firmware paths through a read-only native CD9660 mount of the
actual image root, comparing every canonical path and file hash with the staged
manifest. The [R10 payload control](../verification/pi4-r10-native-payload-development-20261129.json)
checks all 16 files this way. Its small ISO control reproduces an archive-reader
discrepancy: the kernel resolves the canonical Rock Ridge paths, while `tar`
exposes relocation paths or reports a listing error. `allow-deep-trees` does not
repair that reader behavior. Keep failed archive-reader checks recorded
separately from the native mounted-filesystem result.

The [8 GB virtual-media record](../verification/pi4-r5-expanded-usb-development-20261129.json)
boots R5 with the backup GPT retained at its original image boundary, and
persists the automatic startup log through clean shutdown. Both raw GPT copies
and the FAT allocation/map remain valid and unchanged; all measured data changes
are within reserved trace slots. FreeBSD's backup-location warning is retained
in the evidence. This observed path needs no GPT repair. The result covers
virtual boot/startup tracing; physical controller and Pi acceptance remain open.
