# Linux driver priorities for installation hardware

- **Status:** active
- **Owning queue item:** [HW-T2-001](active-work.md#hw-t2-001-qualify-linux-t2-transport-usb-and-native-audio-support)
- **Completion / archival evidence:** Read-only PCI, USB, native attachment and source-table observations below. New driver execution and installation acceptance remain open.

Read-only investigation, 2026-12-27.

The operator requested inspection of five machines. Three answered: an MSI
Core Ultra 9 285HX laptop running FreeBSD 16-CURRENT, an HP 24-cb1xxx all-in-one
running Linux, and an NVIDIA DGX Spark running aarch64 Linux. The T2 MacBook and
the fifth machine were unreachable. No hardware was detached, rebound or
reconfigured. Raw inventories and private machine addresses remain outside
committed authority.

These observations identify follow-up work independently of the
[T2 audio/camera acceptance](t2-linux-compatibility.md). A matching ID in source,
a loaded module, a published PCM device and successful physical I/O are distinct
levels of evidence.

## Installation priorities

| Machine / device | Observation | Work needed before claiming support |
| --- | --- | --- |
| MSI: Realtek RTS5264 SD Express reader, `10ec:5264` | Unattached PCI function. This tree's native `rtsx` table ends at other chip revisions and does not contain 5264. | Qualify the reader as installation media. The Linux implementation includes a chip-specific RTS5264 backend; a binary-driver route needs an SD/MMC host bridge in addition to PCI/DMA/IRQ support. |
| MSI: JHL9580 Thunderbolt 5 NHI, `8086:5781` | NHI is unattached; its PCI bridges and separate xHCI controller are attached. | Test dock storage/network cold-plug and hot-plug separately. Controller connection management, tunnels, runtime PM and IOMMU integration need their own qualification. Enumerated bridges alone do not establish working Thunderbolt hot-plug. |
| HP: RTL8821CE Wi-Fi, `10ec:c821` | Linux uses `rtw88_8821ce`; the existing FreeBSD `rtw88` source matches this ID. | Prioritize firmware, association/scan reliability and measured throughput in the existing LinuxKPI wireless path. The retained manual documents a low-32-bit buffer tunable on machines above 4 GB, association problems and limited wireless modes. A new PCI binding alone will not fix those gaps. |
| Spark: MT7925 Wi-Fi, `14c3:7925`, and USB wireless device `13d3:3630` | Linux uses `mt7925e`; imported MT7925 source exists under kernel contrib, but no corresponding native package target was found in the wireless package directory. | Qualify module/firmware packaging and the wireless stack first. A binary route needs a measured arm64 ABI and wireless/network interfaces; Bluetooth firmware and attachment need separate verification. |
| Spark: GB10 GPU, `10de:2e12` | Linux uses `nvidia`; this tree's packaged NVIDIA 595.104.02 kernel driver is amd64-only. | Treat arm64 platform/graphics bring-up as a separate work item. Boot console, PCIe/interrupt/DMA operation and basic installation must precede a desktop claim. The T2 amd64 profile does not qualify this Linux arm64 GPU stack. |

Linux's [card-reader build description](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/refs/heads/master/drivers/misc/cardreader/Makefile)
includes the RTS5264 backend. Its [Thunderbolt documentation](https://docs.kernel.org/admin-guide/thunderbolt.html)
describes connection managers and tunnel management. FreeBSD's
[rtw88 manual source](https://github.com/freebsd/freebsd-src/blob/main/share/man/man4/rtw88.4)
records the wireless limitations; the retained local
[manual](../../pkgs/core/share/man/man4/rtw88.4) is the implementation-side
reference for this tree. NVIDIA's [hardware overview](https://docs.nvidia.com/dgx/dgx-spark/hardware.html)
identifies the Spark's Arm/Blackwell platform. These references describe driver
or platform boundaries; they are not installation test receipts.

## Existing paths to test and retain

The MSI has an attached VMD PCI bridge and NVMe disk, `rge` Ethernet and
`iwlwifi`. Its native module inventory includes i915, NVIDIA DRM and NVIDIA
kernel modules; device enumeration shows their graphics children. Sound(4)
publishes Realtek ALC274 analog playback/recording and headphone devices, plus
NVIDIA HDMI/DP streams. These facts establish existing driver paths; they do
not establish Wi-Fi throughput, rendered frames or listening tests. Optional
DTT, GNA and NPU functions were unattached and are lower priority than usable
installation storage, input and network access.

The Spark's Realtek `10ec:8127` NIC uses Linux `r8127`, but this tree already
[recognizes RTL8127 in rge](../../pkgs/kernel/core/dev/rge/if_rge.c). It needs an
arm64 hardware test before adding a duplicate Linux network driver. Its Samsung
NVMe and xHCI controllers should likewise be evaluated through existing driver
families. The observed PCI inventory did not show a ConnectX function; vendor
specifications cannot substitute for an observed device.

USB inspection found an MSI Bison FHD camera, SteelSeries devices and Goodix
USB MISC function, and an HP TrueVision camera (`30c9:0039`), wired input and
Realtek Bluetooth (`0bda:b00e`). Camera frame capture, Bluetooth firmware and
the exact Goodix interface remain untested. Device descriptors alone do not
justify inventing a new kernel driver requirement.

Implementation references: [rtsx device table](../../pkgs/kernel/core/dev/rtsx/rtsx.c),
[RTL8821CE ID table](../../pkgs/kernel/core/contrib/dev/rtw88/rtw8821ce.c),
[imported MT7925 PCI source](../../pkgs/kernel/core/contrib/dev/mediatek/mt76/mt7925/pci.c),
and [the NVIDIA package's architecture boundary](../../pkgs/drivers-gpu/nvidia-kmod/BUILD.bazel).
This is 1.7 monorepo investigation; no archived sibling, 1.6.x branch or upstream
Omarchy mirror requires a corresponding code change.
