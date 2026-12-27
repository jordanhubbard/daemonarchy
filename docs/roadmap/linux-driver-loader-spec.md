# Linux device driver loader and KBI specification (`//pkgs/kernel/linuxdrv`, MONO-001)

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending physical hardware qualification. Hardware-agnostic ELF64 `.ko` binary loader (`//pkgs/kernel/linuxdrv/loader`, `//pkgs/linux-compat/linuxdrv_loader`), modular FreeBSD KBI provider kmods augmenting `linuxkpi` and `linuxkpi_video` (`//pkgs/kernel/linuxdrv/kbi_providers`, `//pkgs/linux-compat/{linuxdrv_core,linuxdrv_platform_of,linuxdrv_drm,linuxdrv_rpi_fw}`), `linux_init_module` / `linux_finit_module` / `linux_delete_module` syscall wiring (`//pkgs/kernel/linuxabi`), digest-pinned Raspberry Pi `6.12.96+rpt-rpi-v8` VideoCore binary drivers (`//pkgs/drivers-gpu/rpi-videocore-linux`: `vc4.ko`, `v3d.ko`, `drm_shmem_helper.ko`, `drm_dma_helper.ko` + signed `videocore.sha256` manifest), aarch64 Mesa `vc4,v3d` (`kmsro`) support (`//pkgs/graphics/mesa`), and live AArch64 relocation + execution + DRM UAPI ioctl tests (`//pkgs/kernel/linuxdrv/loader:rpi_videocore_binary_test`) landed on 2026-12-24; bare-metal Pi 4 and Pi 5 display/3D qualification and additional physical Daemonarchy hardware driver validation remain open.
- **Method:** inventory of `pkgs/kernel/linuxdrv/common/` (formerly `daemonarchy-src/sys/compat/linuxkpi/`: 51 source files in `common/src/` and 251 headers in `common/include/linux/`, driving `pkgs/linux-compat/linuxkpi`, `pkgs/drivers-gpu/linuxkpi_video`, and `pkgs/drivers-wireless/linuxkpi_wlan`) compared against Linux `v6.12` LTS binary `.ko` imports across physical Daemonarchy hardware (Raspberry Pi 4/5 VideoCore, MacBook `brcmfmac`/T2, AMD/Intel/NVIDIA/VirtIO DRM, Intel/Realtek/Qualcomm Wi-Fi), coupled with the versioned `KernelKbiInfo` contract in `build/rules/kbi.bzl`.

## Operator policy & architectural principles (decision of 2026-12-24)

1. **Native FreeBSD driver priority:** Where FreeBSD already supports a device natively with full feature and performance parity (for example `nvme`, `xhci`, `ix`/`ice`/`igc`, `genet` Ethernet on Pi 4, `vtnet`, OpenZFS), the native FreeBSD driver **must** be used or improved directly. Linux binary drivers are used strictly to fill gaps in hardware coverage or replace FreeBSD fallback drivers that provide only minimal or low-performing hardware coverage (for example replacing unaccelerated `efifb` + CPU `llvmpipe` on Raspberry Pi 4 / Pi 5 with `vc4.ko` + `v3d.ko`, or closing modern GPU/Wi-Fi gaps on physical Daemonarchy hardware).
2. **Zero-compilation binary loading as primary architecture (Tier B primary):** Daemonarchy loads unmodified, pre-compiled upstream Linux `.ko` binaries from separate signed driver packages at runtime via user/profile driver selection (`init_module` / `finit_module` / `delete_module`), with **zero compilation of GPL driver sources** in the Daemonarchy kernel build:
   - **Clean GPL boundary:** External GPL-2.0 `.ko` files live in separate Nix packages (`/boot/linuxdrv/...`), are never statically or build-time linked with the BSD-2-Clause FreeBSD kernel (`//pkgs/kernel/core`), carry zero per-driver C wrapper files, and can be loaded/unloaded dynamically by user action and hardware profile selection.
   - **Keeps KBI shims honest:** Executing unmodified upstream `.ko` binaries directly prevents per-driver `#ifdef __FreeBSD__` hacks from creeping into driver forks and forces our KBI providers to match real Linux 6.12 binary semantics across physical Daemonarchy hardware.
3. **Augment `linuxkpi` — never duplicate it:** FreeBSD's existing BSD-2-Clause `linuxkpi.ko` (`pkgs/linux-compat/linuxkpi`), MIT `linuxkpi_video.ko` (`pkgs/drivers-gpu/linuxkpi_video`), and `linuxkpi_wlan.ko` (`pkgs/drivers-wireless/linuxkpi_wlan`) already implement slab/vmalloc (`lkpi_kmalloc`, `lkpi_kvmalloc`, `lkpi_kfree`), RCU (`linux_rcu_read_lock`, `linux_rcu_read_unlock`, `linux_synchronize_rcu`), PCI, USB, I2C, pages/folios, workqueues, `cfg80211`/`mac80211` bridges, HDMI InfoFrames (`hdmi_*_infoframe_*`), and framebuffer handoff (`aperture_remove_conflicting_devices`). The `linuxdrv_*` KBI provider modules **delegate directly to `linuxkpi`, `linuxkpi_video`, and `linuxkpi_wlan`** via `MODULE_DEPEND` and implement only the missing binary ABI glue and bus/subsystem facets absent from base `linuxkpi`.

## Driver loading tiers

### Primary — Zero-compilation binary Linux `.ko` loader (`linuxdrv_loader` + modular KBI providers)
1. **Hardware-agnostic ELF64 loader (`//pkgs/kernel/linuxdrv/loader`, `//pkgs/linux-compat/linuxdrv_loader`):**
   - Supports `EM_AARCH64` and `EM_X86_64` `ET_REL` `.ko` objects in contiguous W^X `RX`/`RO`/`RW` arenas with co-allocated BTI PLT veneers and alignment-preserving data mirrors for arbitrary 64-bit KVA-to-DMAP distances.
   - Carries **zero driver-specific code and zero compiled-in driver SHA-256 hashes**.
   - Preserves FreeBSD `arm64`'s `-ffixed-x18` (`pcpu`) register across both inbound calls (`linuxdrv_call0..3`) and outbound kernel PLT veneers (`mrs x18, tpidr_el1`), and rewrites Linux `mrs xRt, sp_el0` (`current` / stack canary at `+0x590`) and `mrs xRt, tpidr_el1` / `tpidr_el2` per-CPU reads at load time so FreeBSD `PERTHREAD_SSP` and `pcpu` state are never clobbered.
   - Enforces 4K page-size compatibility via `.modinfo` `vermagic` inspection (rejecting `-rpt-rpi-2712` `16k_pages` and `64k_pages` `.ko`s with `LINUXDRV_ERR_NOEXEC`), resolves inter-module `PREL32` `__ksymtab` / `__ksymtab_gpl` exports (`drm_shmem_helper.ko` -> `v3d.ko`, `drm_dma_helper.ko` -> `vc4.ko`), enforces `EXPORT_SYMBOL_GPL` checks, and refcounts both helper `.ko` dependencies and FreeBSD KBI providers (`EBUSY` while in use).
2. **Signed manifest digest verification (fail-closed):**
   - `compat.linuxdrv.allow_unsigned` defaults to `0`.
   - Every `kmod_linux_pkg` (`build/rules/kbi.bzl`) emits a read-only `<module>.ko.sha256` manifest sidecar inside its signed Nix package. At driver-selection time, userland registers the verified `.ko` digests via `compat.linuxdrv.allow_sha256` before invoking `finit_module` / `init_module` (`PRIV_KLD_LOAD`).
3. **First hardware validation target — Raspberry Pi 4 & Pi 5 VideoCore (`//pkgs/drivers-gpu/rpi-videocore-linux`):**
   - Extracts unmodified `drm_shmem_helper.ko`, `drm_dma_helper.ko`, `v3d.ko` (Broadcom V3D 4.2 on Pi 4 / V3D 7.1 + SMS on Pi 5), and `vc4.ko` (VC4/VC5/VC6 KMS across 9 component sub-drivers + `vc4-drm` master) from SHA-256-pinned `linux-image-6.12.96+rpt-rpi-v8` (`arm64`, 4K pages).

### Secondary — Source-compiled `linuxkpi` drivers (`kmod` / `kmod_linux_pkg` under `//pkgs/drivers-<class>/<name>`)
- Retained only where FreeBSD or Daemonarchy already ships BSD/MIT/dual-licensed `linuxkpi` source modules in-tree (such as `//pkgs/drivers-wireless/iwlwifi`, `rtw88`, `rtw89`, or `//pkgs/drivers-gpu/drm-612-kmod`), stamped with `KernelKbiInfo` digests in `build/rules/kbi.bzl`. Never used to compile GPL-only Linux drivers into the Daemonarchy build.

## Modular KBI provider stack (augmenting `linuxkpi`)

All composable KBI facet targets live in `pkgs/kernel/linuxdrv/BUILD.bazel` and map to independent BSD-2-Clause FreeBSD kernel modules under `//pkgs/linux-compat/*` backed by `//pkgs/kernel/linuxdrv/kbi_providers/*`, loaded on demand according to the hardware buses and subsystems required by the selected binary `.ko` drivers:

- **`linuxdrv_loader.ko` (`//pkgs/linux-compat/linuxdrv_loader`, `//pkgs/kernel/linuxdrv:kbi_loader`):** Pure ELF64 relocator, W^X arena manager, AArch64 `x18`/`sp_el0` ABI bridge, SHA-256 allowlist gate, and refcounted KBI provider broker (`MODULE_DEPEND: linux_common`).
- **`linuxdrv_core.ko` (`//pkgs/linux-compat/linuxdrv_core`, `//pkgs/kernel/linuxdrv:kbi_core`):** Core Linux 6.12 binary symbol ABI (`__kmalloc_noprof`, `__kvmalloc_node_noprof`, `kfree`, `__rcu_read_lock/unlock`, `synchronize_rcu`, `request_firmware`/`release_firmware`, `dma_alloc_attrs`/`dma_free_attrs`, usercopy `copyin`/`copyout`, clocks/timers, IRQ trampolines). Delegates slab/vmalloc and RCU directly to **`linuxkpi.ko`**, firmware to FreeBSD `firmware(9)`, and coherent DMA to `contigmalloc(9)` + `pmap_kextract(9)`.
- **`linuxdrv_platform_of.ko` (`//pkgs/linux-compat/linuxdrv_platform_of`, `//pkgs/kernel/linuxdrv:kbi_platform_of`):** Generic SoC `platform_driver` / `platform_device`, OpenFirmware / Device Tree (`of_*` backed by FreeBSD `OF_getencprop` under `FDT`), `clk`, `reset_control`, `pm_runtime`, and `component` master/sub-driver aggregation, backed in `_KERNEL` by FreeBSD `newbus` (`device_t`, `bus_alloc_resource_any` `SYS_RES_MEMORY` / `SYS_RES_IRQ`, `rman_get_virtual`). Reusable across Raspberry Pi (`vc4`, `v3d`, `rp1`) and other ARM64 SoC drivers.
- **`linuxdrv_drm.ko` (`//pkgs/linux-compat/linuxdrv_drm`, `//pkgs/kernel/linuxdrv:kbi_drm`):** Generic Linux 6.12 DRM / KMS / GEM / `drm_sched` / `dma_fence` KBI provider. Delegates `drm_aperture_remove_conflicting_framebuffers` and all `hdmi_*_infoframe_*` symbols directly to **`linuxkpi_video.ko`**, creates real FreeBSD `/dev/dri/card%u` and `/dev/dri/renderD%u` character devices via `make_dev_s(9)` / `destroy_dev(9)`, and dispatches standard Mesa/Wayland UAPI ioctls (`DRM_IOCTL_VERSION`, `DRM_IOCTL_GET_CAP`, `DRM_IOCTL_SET_CLIENT_CAP`, and `0x40..0x9f` driver ioctls with `DRM_RENDER_ALLOW` enforcement on `renderD*`).
- **`linuxdrv_rpi_fw.ko` (`//pkgs/linux-compat/linuxdrv_rpi_fw`, `//pkgs/kernel/linuxdrv:kbi_rpi_fw`):** Thin Raspberry Pi SoC mailbox KBI provider (`rpi_firmware_*`) and BCM2711 / BCM2712 board glue; loaded only on Pi 4 / Pi 5 targets.
- **Planned physical-hardware KBI facets (`//pkgs/kernel/linuxdrv:kbi_pci`, `//pkgs/kernel/linuxdrv:kbi_net80211`):** Augment `linuxkpi` (`linux_pci.c`) and `linuxkpi_wlan` (`linux_80211.c`) for PCIe GPUs and Broadcom/Intel/Realtek Wi-Fi binary `.ko` validation on physical Daemonarchy machines where native FreeBSD drivers lack coverage or performance parity.

## Verification gates

1. **KBI contract & manifest tests:** `//build/tests:unified_pipeline_test` and `//pkgs/sysutils/daemonarchy-install:manifests_test` verify KBI digest pinning, `.ko.sha256` manifest generation, and desktop profile resolution.
2. **FreeBSD 16 `_KERNEL` `amd64` + `arm64` `-Werror` compilation:** All five `linuxdrv_*.ko` kernel modules (`linuxdrv_loader`, `linuxdrv_core`, `linuxdrv_platform_of`, `linuxdrv_drm`, `linuxdrv_rpi_fw`) and `linux_common.ko` compile and link cleanly against `//pkgs/kernel/core` + `linuxkpi` + `linuxkpi_video` with `-nostdinc -Werror`.
3. **Unmodified upstream `.ko` relocation, refcounting & live execution (`//pkgs/kernel/linuxdrv/loader/...`):** `linuxdrv_elf_loader_test` and `rpi_videocore_binary_test` verify fail-closed SHA-256 & `16k_pages` gates, provider/module `EBUSY` refcounting, zero-unresolved-symbol relocation of unmodified `drm_shmem_helper.ko`, `drm_dma_helper.ko`, `v3d.ko` (2,394 relocs), and `vc4.ko` (8,256 relocs), live AArch64 execution of `init_module` / `probe` / Mesa UAPI `DRM_IOCTL_VERSION` + `DRM_IOCTL_GET_CAP` + `DRM_IOCTL_V3D_GET_PARAM` / `remove` / `cleanup_module`, and clean provider teardown.
4. **Physical Daemonarchy hardware qualification:** Bare-metal acceptance on Raspberry Pi 4 & Pi 5 (`vc4.ko` + `v3d.ko` replacing `efifb` + `llvmpipe`), MacBookPro16,1 (`brcmfmac` / T2), and desktop GPU/Wi-Fi gap hardware before claiming production hardware support.

## T2 PCI and ALSA implementation work, 2026-12-25

The amd64 binary PCI and sound(4) PCM adapters now have a scoped native build
and sanitizer result. The unmodified Linux T2 binary still fails its dry load;
core placeholders, missing USB/DMA interfaces and the running host's older
`linux_common` block hardware initialization. See the [T2 implementation and
acceptance record](t2-linux-compatibility.md) for exact limits and the broader
transport/USB/audio replacement authorized by the operator. Earlier Pi results
above do not qualify this T2 work.

## Owned PCI and coherent-DMA user mappings, 2026-12-27

The manual amd64 `linuxdrv_vm.ko` facet (`//pkgs/kernel/linuxdrv:kbi_vm`)
provides the measured Linux 6.12.6 `vm_iomap_memory` and `dma_mmap_attrs`
interfaces. It depends on Loader 3, Core 4 and PCI 8, with strong imports for
new ownership and pager APIs. The previous Core `dma_mmap_attrs` placeholder
is removed. This facet and its native process fixtures remain unpackaged.

A native frontend binds the device, foreign callback and argument after
successful driver initialization. Each request receives a transient, private
176-byte Linux VMA image with logical start zero, the requested length and
page offset. Only its invoking thread may use it. A successful callback must
prepare exactly one mapping without changing the admitted range, ownership
or initial permissions. These operations do not implement Linux address
spaces or accept arbitrary native VM structures.

Mappings require a retained managed PCI device. Coherent mappings additionally
require the exact live allocation, foreign owner, device, CPU/DMA pair, size,
page bounds, zero attributes and write-back cache mode. BAR mappings require
the existing reservation and mapped memory span, the probe owner's identity,
and matching uncached or write-combining attributes. Cross-module BAR owners,
I/O ports, arbitrary physical ranges and unsupported cache modes are refused.
CPU addresses are translated through the native pmap; DMA handles are never
used as physical addresses. Requests are page aligned and limited to 64 MiB.

The mapping retains its foreign arena and PCI/DMA resources through the last
native pager reference, including after descriptor close, fork and logical
DMA free. The VM provider's priority-127 prepare hook refuses owner unload
before foreign exit while requests or mappings remain. Owner tombstones close
admission through exit and cleanup, including a race with the first request.
The caller must directly import the VM provider; a callback lease alone pins
code but cannot prevent the Loader from entering foreign exit.

Core owns the native pager dispatcher and counts references through return
from the facet's resource-release callback. Its final destructor keeps the
gate locked until a compiler-enforced tail transfer into resident kernel
unlock code; no Core continuation executes after the last reference becomes
visible as zero. Facet unload must quiesce and unregister the dispatcher.
Initial executable mappings are refused. Later `mprotect` and private/shared
mapping policy remain native; this interface does not promise permanent NX
or a complete Linux MM policy.

Native and hardware qualification is recorded separately in the
[T2 compatibility evidence](t2-linux-compatibility.md). Resolving both imports
is not full T2 initialization, an ALSA mmap frontend, physical audio/camera
acceptance or authorization to replace the running hardware driver.
