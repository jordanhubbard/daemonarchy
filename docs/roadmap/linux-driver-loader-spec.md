# Linux device driver loader and KBI specification (`//pkgs/kernel/linuxdrv`, MONO-001)

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending. Grounded in direct inspection of `daemonarchy-src/sys/compat/linuxkpi/` (now `pkgs/kernel/linuxdrv/common/` in the monorepo, 51 source files and 251 headers counted 2026-12-24; the `linuxkpi` kernel module is `pkgs/linux-compat/linuxkpi`) and Linux `v6.12` LTS reference drivers (`vc4`, `v3d`, `brcmfmac`) on 2026-12-20; kernel implementation and native driver load tests on `amd64` and `aarch64` remain open.
- **Method:** inventory of `daemonarchy-src/sys/compat/linuxkpi/common/src/` (52 modules, now `pkgs/kernel/linuxdrv/common/src/`) and `common/include/linux/` (251 headers, now `pkgs/kernel/linuxdrv/common/include/linux/`) compared against Linux `v6.12` LTS driver imports for target Daemonarchy hardware (Raspberry Pi 4/5 VideoCore, AMD/Intel/NVIDIA/VirtIO DRM, Broadcom/Intel Wi-Fi), coupled with the versioned `KernelKbiInfo` contract in `build/rules/kbi.bzl`.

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

### Tier B (Scoped / later) — Binary Linux `.ko` ELF loader (`init_module` / `finit_module`)
Loading unmodified, pre-compiled binary Linux `.ko` modules is far more constrained than source-compiled drivers because Linux has no stable internal kernel ABI (`struct` layouts, inline helpers, and `CONFIG_*` flags vary per kernel build). If Tier B is enabled for specific vendor-only binary modules:

1. **Pinned Linux ABI profile:** Declare one fixed target Linux LTS profile (e.g., `6.12.x`, fixed `CONFIG_*` layout, `amd64` and `aarch64` separately) with generated `modversions` CRC tables.
2. **In-kernel ELF64 relocator (`//pkgs/kernel/linuxdrv/loader`):** Parse relocatable Linux `.ko` ELF objects, resolve `EXPORT_SYMBOL` / `EXPORT_SYMBOL_GPL` against an explicit trampoline table (wrapping opaque Linux structs like `struct device`, `struct pci_dev`, `struct net_device`, `struct sk_buff`, `struct file`), and wire `linux_init_module` / `linux_finit_module` / `linux_delete_module` to it.
3. **Mandatory trust gate:** Binary `.ko` loading is **disabled unless signed** under the system's verified-boot trust anchor (or explicitly enabled in a developer-mode boot profile); unsigned arbitrary kernel code loading is never enabled by default.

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

Each facet exposes a `KernelKbiInfo` target with explicit headers and a checked-in `*.symbols` file. Any kernel change that alters an exported header or symbol changes `kbi.digest`, automatically invalidates dependent driver targets in Bazel, and bumps `//build/sysroot:fingerprint`.

## Verification gates

1. **KBI contract tests (host + FreeBSD):** `//build/tests:unified_pipeline_test` already proves KBI digest pinning and fail-closed rejection on kernel/driver KBI mismatch.
2. **Compile & symbol verification (`amd64` + `aarch64`):** Every Linux-ABI driver module (planned `//drivers/linux/*`) builds via `kmod_linux_pkg` with zero undefined kernel symbols outside its declared `kbi_*.symbols` list.
3. **QEMU load/unload & fault tests:** Boot a freshly built `//pkgs/kernel/core` + virtio-gpu driver image in QEMU, load/unload the driver, verify `/dev/dri/renderD128`, and check `kldstat` + dmesg for clean teardown.
4. **Physical hardware qualification:** Separate native acceptance on Raspberry Pi 4 & Pi 5 (`vc4`/`v3d`), MacBookPro16,1 (`brcmfmac`/T2/DRM), and AMD/NVIDIA/Intel desktop GPUs before claiming hardware support.
