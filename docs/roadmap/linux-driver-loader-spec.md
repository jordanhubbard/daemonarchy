# Linux device driver loader and KBI specification (`//pkgs/kernel/linuxdrv`, MONO-001)

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending physical hardware qualification. In-kernel/dual-mode ELF64 `.ko` binary loader (`//pkgs/kernel/linuxdrv/loader`, `//pkgs/linux-compat/linuxdrv_loader`), `linux_init_module` / `linux_finit_module` / `linux_delete_module` syscall wiring (`//pkgs/kernel/linuxabi`), digest-pinned Raspberry Pi `6.12.96+rpt-rpi-v8` VideoCore binary drivers (`//pkgs/drivers-gpu/rpi-videocore-linux`: `vc4.ko`, `v3d.ko`, `drm_shmem_helper.ko`, `drm_dma_helper.ko`), aarch64 Mesa `vc4,v3d` (`kmsro`) support (`//pkgs/graphics/mesa`), and live AArch64 relocation + execution tests (`//pkgs/kernel/linuxdrv/loader:rpi_videocore_binary_test`) landed on 2026-12-24; bare-metal Pi 4 and Pi 5 display/3D qualification remains open.
- **Method:** inventory of `pkgs/kernel/linuxdrv/common/` (formerly `daemonarchy-src/sys/compat/linuxkpi/`: 51 source files in `common/src/` and 251 headers in `common/include/linux/`, driving `pkgs/linux-compat/linuxkpi`) compared against Linux `v6.12` LTS driver imports and unmodified Raspberry Pi `6.12.96+rpt-rpi-v8` `arm64` `.ko` binaries (`vc4.ko`, `v3d.ko`) for target Daemonarchy hardware (Raspberry Pi 4/5 VideoCore, AMD/Intel/NVIDIA/VirtIO DRM, Broadcom/Intel Wi-Fi), coupled with the versioned `KernelKbiInfo` contract in `build/rules/kbi.bzl`.

## Goal and architectural boundary

Daemonarchy 1.7 keeps a heavily modified FreeBSD kernel (`//pkgs/kernel/core`) while enabling Linux device drivers to load cleanly for hardware where Linux is the primary driver ecosystem—notably **Raspberry Pi 4/5 VideoCore (`vc4`/`v3d`/RP1)**, **DRM/KMS GPUs (`amdgpu`, `i915`/`xe`, `virtio-gpu`, NVIDIA open-gpu-kernel-modules)**, and **wireless NICs (`brcmfmac`, `iwlwifi`)**.

To avoid the fragility of unversioned out-of-tree driver shims, `//pkgs/kernel/linuxdrv` separates driver loading into two explicit tiers:

### Tier A (Primary 1.7 target) — Source-compiled Linux drivers (`kmod_linux_pkg`)
- Linux driver sources (either in-tree under `//pkgs/drivers-<class>/<name>` (planned as `//drivers/linux/<name>`; that directory does not exist) or fetched hermetically by SHA-256 via `//build/fetch`) compile inside the Daemonarchy monorepo using Bazel's `kmod_linux_pkg` rule (`build/rules/kbi.bzl`) against `//pkgs/kernel/linuxdrv:kbi`.
- Every compiled driver `.ko` stamps the exact SHA-256 `linuxdrv:<kbi.digest>` into its Nix package metadata (`nix-support/meta.json` and `requires`). `//build/nix:nix_system_index` and `nix-install` refuse any kernel/driver combination whose KBI digest does not match.
- **Why Tier A comes first:**
  - Full compiler type-checking across both `amd64` and `aarch64` with zero silent `struct` layout corruption.
  - Clean integration with Daemonarchy's kernel security changes, `mac_veriexec`, and remote Secure Boot signing (`SIGN-001`).
  - Atomic kernel + driver updates in one monorepo PR and one `bazel test` run.

### Tier B (Active 1.7 binary `.ko` loader; VideoCore `vc4` + `v3d` as first test targets) — Binary Linux `.ko` ELF loader (`init_module` / `finit_module`)
Loading unmodified, pre-compiled binary Linux `.ko` modules is constrained because Linux has no stable internal kernel ABI (`struct` layouts, inline helpers, and `CONFIG_*` flags vary per kernel build). In Daemonarchy 1.7, Tier B is a **general-purpose** binary `.ko` loader (`//pkgs/kernel/linuxdrv/loader` and `//pkgs/linux-compat/linuxdrv_loader`) supporting both `aarch64` and `amd64` without narrowing or changing the scope of any other planned Linux driver targets (`amdgpu`, `i915`/`xe`, `virtio-gpu`, NVIDIA open-gpu-kernel-modules, `iwlwifi`, `rtw88`, `rtw89`, `ath10k`, `brcmfmac`, `rp1`, and vendor binary modules). Its **first immediate application and test targets** are the two Raspberry Pi OS `6.12.96+rpt-rpi-v8` (`arm64`, 4K pages) VideoCore drivers: **`v3d.ko` (Broadcom V3D 4.2 / 7.1 3D render node) and `vc4.ko` (Broadcom VC4/VC5/VC6 KMS display controller)**, together with their helper modules `drm_shmem_helper.ko` and `drm_dma_helper.ko` (`//pkgs/drivers-gpu/rpi-videocore-linux`):

1. **Pinned Linux ABI profile & page-size gate:** Targets a declared Linux LTS profile (`6.12.x` across `amd64` and `aarch64`). On `aarch64`, `.modinfo` `vermagic` inspection rejects `16k_pages` (`-rpt-rpi-2712`) and `64k_pages` modules (`LINUXDRV_ERR_NOEXEC`) before mapping memory on FreeBSD's 4K-page kernel, while admitting 4K-page `-rpt-rpi-v8` modules (`brcm,2711-v3d` / `brcm,bcm2711-vc5` on Pi 4 and `brcm,2712-v3d` / `brcm,bcm2712-vc6` on Pi 5).
2. **In-kernel ELF64 relocator & AArch64 ABI bridge (`//pkgs/kernel/linuxdrv/loader`):**
   - Relocates `EM_AARCH64` and `EM_X86_64` `ET_REL` `.ko` objects into contiguous W^X `RX`/`RO`/`RW` arenas with co-allocated BTI PLT veneers and alignment-preserving data mirrors for arbitrary 64-bit KVA-to-DMAP address distances.
   - Preserves FreeBSD `arm64`'s `-ffixed-x18` (`pcpu`) register across both inbound calls (`linuxdrv_call0..3`) and outbound kernel PLT veneers (`mrs x18, tpidr_el1`), and rewrites Linux `mrs xRt, sp_el0` (`current` / stack canary at `+0x590`) and `mrs xRt, tpidr_el1` / `tpidr_el2` per-CPU reads at load time so FreeBSD `PERTHREAD_SSP` and `pcpu` state are never clobbered.
   - Exports inter-module `PREL32` `__ksymtab` / `__ksymtab_gpl` symbols (`drm_shmem_helper.ko` -> `v3d.ko`, `drm_dma_helper.ko` -> `vc4.ko`, and general multi-`.ko` stacks), enforces `EXPORT_SYMBOL_GPL` license checks, and wires `linux_init_module` (`175` / `arm64 105`), `linux_finit_module` (`313` / `arm64 273`), and `linux_delete_module` (`176` / `arm64 106`) through `//pkgs/kernel/linuxabi` (`PRIV_KLD_LOAD`) to `//pkgs/linux-compat/linuxdrv_loader`.
3. **Mandatory trust gate:** Binary `.ko` loading is **fail-closed by default** (`compat.linuxdrv.allow_unsigned=0`): only verified/allowlisted SHA-256 digests (pre-seeded with the pinned `//pkgs/drivers-gpu/rpi-videocore-linux/SOURCE.json` VideoCore digests via `linuxdrv_videocore_allow_rpi612_digests()`, and extensible to additional verified driver packages via `linuxdrv_loader_allow_sha256()` / `compat.linuxdrv.allow_sha256`) are admitted unless an operator explicitly enables developer mode.

## Current `linuxkpi` baseline vs. target Linux 6.12 drivers

`daemonarchy-src/sys/compat/linuxkpi/` (now `pkgs/kernel/linuxdrv/common/`) already provided 52 implementation files and 251 headers covering PCI (`linux_pci.c`), USB (`linux_usb.c`), 802.11 (`linux_80211.c`, `linux_80211_macops.c`), I2C (`linux_i2c.c`), RCU (`linux_rcu.c`), folios/pages (`linux_folio.c`, `linux_page.c`, `linuxkpi_page_pool.c`), workqueues/kthreads/hrtimers, `sk_buff`/`netdev`, `kobject`/`devres`, firmware loading, HDMI, and DRM aperture helpers.

Auditing target Linux 6.12 LTS drivers against those 251 headers reveals four concrete gap areas that `//pkgs/kernel/linuxdrv` must close:

1. **ARM SoC / Device Tree / Platform Driver Facet (`kbi_platform_of`) — required for Pi 4/5 VideoCore (`vc4`, `v3d`, `rp1`):**
   - Immediate missing headers observed in Linux 6.12 `vc4_drv.c` and `v3d_drv.c`: `linux/clk.h`, `linux/reset.h`, `linux/component.h`, `linux/of_device.h`, `linux/of_platform.h`.
   - Required kernel backing over FreeBSD `newbus`/`simplebus`/`fdt`/`clk`/`hwreset`:
     - `platform_driver` / `platform_device` registration and resource/IRQ/MMIO mapping (`platform_get_resource`, `devm_platform_ioremap_resource`, `platform_get_irq`).
     - OpenFirmware / Device Tree property & phandle helpers (`of_match_device`, `of_property_read_*`, `of_parse_phandle`, `of_find_compatible_node`, `fwnode`/`linux/property.h`).
     - Clock, reset, regulator, mailbox (`mbox_*` for Pi VideoCore firmware mailbox), and `pm_runtime_*` power-domain hooks.
     - Component master/subdevice aggregation (`component_master_add_with_match`, `component_bind_all`) used by `vc4` to bind HDMI, HVS, pixelvalve, DSI, and VEC sub-drivers.
2. **DRM / KMS / DMA-BUF Facet (`kbi_drm`) — required for `vc4`, `v3d`, `amdgpu`, `i915`/`xe`, `virtio-gpu`, NVIDIA:**
   - Synchronize `dma_buf`, `dma_fence`, `dma_resv`, `drm_sched`, `ttm`, and `drm_gem_dma_helper` to Linux 6.12 semantics (unified under the Linux driver loader instead of the separate drm-kmod port; the current import is `//pkgs/drivers-gpu/drm-612-kmod`).
   - Expose `/dev/dri/card*` and `/dev/dri/renderD*` with Linux `drmIoctl` parity for both native Wayland/Hyprland and Linuxulator Vulkan/CUDA workloads.
3. **Wireless & Bus Facet (`kbi_net80211`) — required for `brcmfmac` (MacBook / Pi Wi-Fi) & `iwlwifi`:**
   - Missing header observed in Linux 6.12 `brcmfmac/core.c`: `linux/property.h` (unified `device_property_*` over ACPI/DT).
   - Complete SDIO/PCIe bus bindings and `cfg80211`/`mac80211` 6.12 ops bridging cleanly into FreeBSD `net80211` without breaking T2/BCM4364 firmware handoff.
4. **Core Driver Runtime Facet (`kbi_core`):**
   - Formalize exported symbols from `linuxkpi` (`kmalloc`/`kvalloc`, `devm_*`, `rcu_*`, `workqueue`, `xarray`, `idr`, `firmware`, `dma_alloc_coherent`, `iommu`/`swiotlb`, `seq_file`, `debugfs`) into versioned symbol manifests.

## Modular `//pkgs/kernel/linuxdrv` KBI layout

Expand the initial `//pkgs/kernel/linuxdrv:kbi` target (landed in Phase 1) into composable facets as Phase 2 imports the kernel (now `//pkgs/kernel/core`; the `//kernel` root was never created). All five facet targets exist in `pkgs/kernel/linuxdrv/BUILD.bazel` (verified 2026-12-24):

- `//pkgs/kernel/linuxdrv:kbi_core` — memory, locking, RCU, workqueues, kobject, devres, firmware, DMA.
- `//pkgs/kernel/linuxdrv:kbi_pci` — PCI/MSI-X/aperture/ACPI helpers (extends `kbi_core`).
- `//pkgs/kernel/linuxdrv:kbi_platform_of` — `platform_driver`, Device Tree (`of_*`), `clk`, `reset`, `regulator`, `mbox`, `component`, `pm_runtime` (extends `kbi_core`).
- `//pkgs/kernel/linuxdrv:kbi_drm` — DRM/KMS/GEM/TTM/`drm_sched`/`dma_buf`/`dma_fence` core.
- `//pkgs/kernel/linuxdrv:kbi_net80211` — `sk_buff`, `netdev`, `cfg80211`/`mac80211`, SDIO/PCIe Wi-Fi helpers.
- `//pkgs/kernel/linuxdrv:kbi_loader` — binary `.ko` ELF64 loader, SHA-256 trust allowlist, and Raspberry Pi 4/5 VideoCore KBI runtime (`linuxdrv_loader.h`, `linuxdrv_videocore.h`).

Each facet exposes a `KernelKbiInfo` target with explicit headers and a checked-in `*.symbols` file. Any kernel change that alters an exported header or symbol changes `kbi.digest`, automatically invalidates dependent driver targets in Bazel, and bumps `//build/sysroot:fingerprint`.

## Verification gates

1. **KBI contract tests (host + FreeBSD):** `//build/tests:unified_pipeline_test` already proves KBI digest pinning and fail-closed rejection on kernel/driver KBI mismatch.
2. **Compile & symbol verification (`amd64` + `aarch64`):** Every Linux-ABI driver module (planned `//drivers/linux/*`) builds via `kmod_linux_pkg` with zero undefined kernel symbols outside its declared `kbi_*.symbols` list.
3. **QEMU load/unload & fault tests:** Boot a freshly built `//pkgs/kernel/core` + virtio-gpu driver image in QEMU, load/unload the driver, verify `/dev/dri/renderD128`, and check `kldstat` + dmesg for clean teardown.
4. **Physical hardware qualification:** Separate native acceptance on Raspberry Pi 4 & Pi 5 (`vc4`/`v3d`), MacBookPro16,1 (`brcmfmac`/T2/DRM), and AMD/NVIDIA/Intel desktop GPUs before claiming hardware support.
