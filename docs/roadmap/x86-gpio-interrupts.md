# 1.7 plan: x86 GPIO pin interrupts (`gpio_intr`, ACPI `GpioInt`, `amdgpio`, and Intel follow-on)

- **Status:** active
- **Owning queue item:** [GPIO-INTR-001](active-work.md#gpio-intr-001-adopt-and-harden-x86-gpio-pin-interrupts-for-daemonarchy-17)
- **Completion / archival evidence:** pending — native FreeBSD `amd64`/`arm64` Bazel kernel and kmod builds, KVM smoke boot, and physical AMD (`AMDI0030`) and Intel (`intelgpio`) I2C-HID / `gpioaei` hardware trials are not yet recorded.

## Origin and upstream attribution

This work adopts ShengYi Hung's (`@aokblast`) x86 GPIO interrupt patch series
from FreeBSD Phabricator Reviews D63444–D63447 (`aokblast/freebsd-src@x86/gpio/finish`),
retaining original authorship and BSD-2-Clause attribution while incorporating
concurrency, interrupt-semantics, resume-ordering, and detach-safety fixes for
Daemonarchy 1.7 and upstream feedback.

The underlying design adds a secondary x86 `struct pic` (`gpio_intr_pic`) that
reserves a contiguous block of x86 IRQ numbers after the MSI and Xen blocks
(`machdep.gpio_intr.num_irqs`, default 64) and maps `(controller, pin)` pairs
to standard FreeBSD `SYS_RES_IRQ` resources. That lets existing consumers such
as `acpi_iicbus` / `iichid`, `gpioaei`, and `gpiobus` children use normal
`bus_alloc_resource_any(..., SYS_RES_IRQ, ...)` and `bus_setup_intr()` paths
without porting x86 to full `INTRNG`.

## Monorepo source layout (Daemonarchy 1.7)

| Layer | Monorepo path | Role |
| --- | --- | --- |
| x86 GPIO PIC | `pkgs/kernel/core/x86/include/gpio_intr.h`, `pkgs/kernel/core/x86/x86/gpio_intr.c` | Secondary `struct pic`, IRQ block reservation, controller registration, dispatch, and resume restore |
| x86 interrupt wiring | `pkgs/kernel/core/x86/include/intr_machdep.h`, `pkgs/kernel/core/x86/x86/intr_machdep.c`, `pkgs/kernel/core/x86/x86/local_apic.c`, `pkgs/kernel/core/conf/files.amd64`, `pkgs/kernel/core/conf/kplan_amd64.bzl` | `gpio_intr_init()` reservation at `SI_ORDER_FOURTH + 1` (after the I/O APIC, MSI, Xen and ISA ranges; `gpio_intr.c` is built on `amd64` only), and Bazel kernel build plan |
| ACPI `GpioInt` mapping | `pkgs/kernel/core/dev/acpica/acpi_resource.c`, `pkgs/kernel/core/dev/acpica/acpivar.h`, `pkgs/kernel/core/dev/iicbus/acpi_iicbus.c` | Shared `acpi_gpio_convflags()`, `acpi_map_gpioint()`, and I2C child `GpioInt` -> `SYS_RES_IRQ` translation |
| GPIO bus interface | `pkgs/kernel/core/dev/gpio/gpio_if.m`, `pkgs/kernel/core/dev/gpio/gpiobusvar.h`, `pkgs/kernel/core/dev/gpio/gpiobus.c`, `pkgs/kernel/core/dev/gpio/acpi_gpiobus.c`, `pkgs/kernel/core/dev/gpio/gpioaei.c` | `pin_intr_*` kobj methods, `gpiobus_intr_ops`, `gpiobus_intr_dispatch()`, `gpio_alloc_intr_resource()`, detach ordering, and Daemonarchy `gpiobus_quarantine()` compatibility |
| AMD FCH GPIO controller | `pkgs/kernel/core/dev/amdgpio/amdgpio.h`, `pkgs/kernel/core/dev/amdgpio/amdgpio.c`, `pkgs/drivers-platform/amdgpio/BUILD.bazel` | `pin_intr_*` implementation, `WAKE_INT_STATUS_REG0/1` demux filter, early pass registration, and suspend/resume delegation |

## Fixes integrated on top of D63444–D63447

These changes are built directly into the Daemonarchy 1.7 tree and shared back
with `@aokblast` as concrete patches rather than theoretical review notes:

1. **Stale-status EOI before unmask on level-triggered pins (`gpio_intr.c`):**
   On AMD FCH (and similar latched GPIO controllers), a level-triggered pin can
   re-latch `UNSERVICED_INTERRUPT_MASK` while delivery is masked before an
   ithread consumer (`iichid`) finishes reading and deasserting the device.
   `gpio_intr_enable_source()` and `gpio_intr_program_locked()` now invoke
   `gio_eoi()` before `gio_unmask()` for `GPIO_INTR_LEVEL_LOW` /
   `GPIO_INTR_LEVEL_HIGH`, eliminating spurious double-interrupts while
   preserving edges latched while masked on edge-triggered pins.
2. **Spin-lock synchronization and UAF-free deregistration/dispatch (`gpio_intr.c`):**
   Added `gpio_intr_pic_lock` (`MTX_SPIN`, ordered `gpio_intr_lock (sx)` ->
   `gpio_intr_pic_lock (MTX_SPIN)` -> controller spinlock) guarding
   `gpio_ctlrs` membership, `gc_pins[]`, `gi_ctlr`, `gi_enabled`, `gi_masked`,
   and `gi_mode`. `gpio_intr_dispatch()` verifies `gc` is still on `gpio_ctlrs`
   under `gpio_intr_pic_lock` before reading `gc_pins[pin]`, and
   `gpio_intr_deregister()` checks `gi_enabled`, detaches all `gi_ctlr`
   pointers, and removes `gc` from `gpio_ctlrs` under the spinlock before
   `free(gc)`. `gpio_intsrc` also records `gi_devname` alongside `gi_dev` so a
   freed and reallocated `device_t` cannot rebind an orphaned IRQ source from a
   different controller.
3. **Suspend/resume ordering via `.pic_resume` (`gpio_intr.c`):**
   `gpio_intr_pic` now implements `.pic_resume = gpio_intr_pic_resume`, which
   runs inside `intr_resume()` before sibling-bus device resume (e.g., PCI ->
   `ig4` -> `acpi_iicbus` -> `iichid`). `gpiobus_resume()` still calls the
   idempotent `gpio_intr_restore()` after controller resume as a second
   backstop.
4. **Shared-pin trigger/polarity conflict check (`gpio_intr.c`):**
   `gpio_intr_map()` refuses conflicting trigger/polarity requests on an
   already-mapped pin with `EBUSY` instead of silently overwriting `gi_mode`,
   and skips redundant `gio_config()` calls on active pins whose mode is
   already set.
5. **Bounded spin-lock settle, attach ordering, and W1C-safe RMW (`amdgpio.c`):**
   - `amdgpio_attach()` now calls `bus_setup_intr()` *after* masking/disabling
     all exposed pins and issuing `amdgpio_eoi(sc)` so firmware-pending status
     bits cannot fire before `sc_gpio_pins` and `sc_busdev` are ready.
   - `amdgpio_pin_intr_config()` bounds its status-enable settle poll to 100 us
     max (`100 * DELAY(1)`) instead of up to 10 ms under `MTX_SPIN`.
   - `amdgpio_pin_rmw_locked()` and `amdgpio_pin_{setflags,set,toggle}()` strip
     write-1-to-clear `UNSERVICED_INTERRUPT_MASK` bits before writing back.
   - `AMDGPIO_PIN_REGISTER(pin)` parenthesizes `((pin) * 4)`.
6. **ACPI I2C `GpioInt` validation and fallback (`acpi_iicbus.c`, `acpi_resource.c`):**
   `acpi_iicbus_parse_resources_cb()` guards `PinTableLength > 0` and only
   returns `AE_CTRL_TERMINATE` when `acpi_map_gpioint()` succeeds, so firmware
   tables that provide an additional `ExtendedIrq` or alternate resource can
   still be walked if the GPIO controller is not yet attached.
7. **`amd64` build consistency and `gpiobus_quarantine()` preservation (`conf/files.amd64`, `kplan_amd64.bzl`, `acpi_gpiobus.c`):**
   `gpio_intr.c` is compiled on `amd64` only (matching `gpiobus.c` and
   `acpi_resource.c` `#ifdef __amd64__` guards, keeping `arm64` and `i386`
   builds clean), and `acpi_gpiobus_detach()` preserves Daemonarchy's
   `gpiobus_quarantine()` failure handling while detaching children and
   deregistering pin IRQs before `AcpiRemoveAddressSpaceHandler()`.

## Daemonarchy 1.7 deployment plan

### Boot-pass ordering and module preloading

`acpi_map_gpioint()` requires the target ACPI GPIO controller to be attached
*before* `acpi_iicbus` walks child `_CRS` tables during `BUS_PASS_DEFAULT`.
Because `amdgpio` (and future x86 GPIO drivers) registers with
`EARLY_DRIVER_MODULE(..., BUS_PASS_INTERRUPT + BUS_PASS_ORDER_LATE)` and
`acpi_gpiobus` is already at `BUS_PASS_BUS + BUS_PASS_ORDER_MIDDLE`, attach
ordering works automatically **provided the controller module is loaded before
the kernel enters the default attach pass**:

1. **Built-in or loader-preloaded x86 GPIO controllers for 1.7 images:**
   `amdgpio.ko` (`//pkgs/drivers-platform/amdgpio`) and `gpiobus.ko`
   (`//pkgs/drivers-bus/gpio/gpiobus`) are already part of `WORLD_MEMBERS` /
   `boot/modules`. For 1.7 `amd64` installer and installed images
   (`release/live/loader.conf` and `release/live/installed-loader.conf`),
   preload `gpiobus` and `amdgpio` (and Intel GPIO modules once Phase 2 lands),
   or compile `device gpio` / `device amdgpio` into the 1.7 `amd64` kernel
   config once hardware trials confirm zero regressions on non-AMD systems.
2. **Runtime diagnostics and tunables:**
   - `machdep.gpio_intr.first_irq` / `machdep.gpio_intr.num_irqs` (loader
     tunable, default `64`) expose the reserved GPIO IRQ range.
   - `bootverbose` logs `<ctlr>: pin <N> is irq <IRQ>` and `acpi_iicbus`
     `GPIO IRQ pin:` / `IRQ:` mappings, letting operators verify whether
     `iichid` bound a real `SYS_RES_IRQ` instead of falling back to
     `Using sampling mode`.
3. **Rollback safety:**
   Setting `machdep.gpio_intr.num_irqs=0` at the loader prompt cleanly disables
   x86 GPIO IRQ registration and restores prior polling fallback behavior
   (`iichid` sampling mode) without needing a different kernel.

## Supported devices and phased rollout

| Phase | Controllers & buses | Target device classes | Daemonarchy 1.7 target machines | Status |
| --- | --- | --- | --- | --- |
| **Phase 1 (this change)** | `gpio_intr` PIC + `acpi_gpiobus` + `acpi_iicbus` + `gpioaei` + `amdgpio` (`AMDI0030`, `AMD0030`) | AMD FCH I2C-HID touchpads & touchscreens (`iichid`), ACPI GPIO Event Interface (`gpioaei`: lid/power/dock/hotkeys), GPIO-connected bus children | AMD Ryzen laptops (Framework 13/16 AMD, ThinkPad Z/T/P AMD, Asus/HP Ryzen laptops) and Daemonarchy's **HP All-in-One 24-cb1xxx (Ryzen 3 5425U, trial H-05)** | Code integrated on `feat/x86-gpio-intr`; native FreeBSD build & physical hardware trial pending |
| **Phase 2 (Intel PCH GPIO)** | `pkgs/kernel/core/dev/gpio/intel/intelgpio.c` (`adlngpio` Alder Lake-N, `tglhgpio` Tiger Lake-H, plus new Arrow Lake-S PCH pad table) wired to `gpio_pin_intr_*` and `EARLY_DRIVER_MODULE(..., BUS_PASS_INTERRUPT + BUS_PASS_ORDER_LATE)` | Intel PCH I2C-HID touchpads & touchscreens behind `ig4` (`iichid`), Intel ACPI `gpioaei` | Daemonarchy's **MSI Raider 18 HX (Core Ultra 9 285HX + Arrow Lake-S PCH, ELAN 04F3:31FD behind `ig4` `8086:7f4c`, trial H-01 / [hardware-quirks.md](../hardware-quirks.md))** — eliminates `Interrupt setup failed` / `Using sampling mode`; plus Alder Lake-N and Tiger Lake-H laptops | Planned next after Phase 1 builds & passes AMD hardware trial |
| **Phase 2b (older Intel SoC GPIO)** | `bytgpio` (Bay Trail) and `chvgpio` (Cherryview) | Older x86 tablets, Chromebooks, and ultrabooks with `iichid` touchpads/touchscreens | Community x86 laptops/tablets | Planned after `intelgpio` |
| **Phase 3 (broader consumers & late-load)** | ACPI `spibus` (`GpioInt` for SPI touchscreens / fingerprint sensors), generic ACPI `_CRS` `GpioInt` consumers, and optional late-load re-binding when a GPIO controller kmod loads via `devmatch` after `acpi_iicbus` | SPI HID / fingerprint / sensor peripherals; hot-loaded GPIO controller modules | Broad 1.7 x86 laptop coverage | Deferred until Phases 1–2 are hardware-verified |

## Qualification gates (open)

No build or hardware execution claim is made from this branch alone. Closing
`GPIO-INTR-001` requires recorded evidence on a FreeBSD build worker and real
hardware for:

1. **Native Bazel builds (amd64 + arm64):**
   `//pkgs/kernel/core:kernel_amd64`, `//pkgs/kernel/core:kplan_check_amd64`,
   `//pkgs/kernel/core:kplan_check_arm64`, `//pkgs/drivers-platform/amdgpio`,
   `//pkgs/drivers-bus/gpio/gpiobus`, `//pkgs/drivers-bus/gpio/gpioaei`, and
   `//pkgs/drivers-bus/i2c/iicbus`.
2. **KVM/QEMU amd64 boot regression:**
   Verify clean boot with `machdep.gpio_intr.first_irq` / `num_irqs=64` (and
   `num_irqs=0` rollback) under `WITNESS` and `INVARIANTS` with zero lock-order
   reversals.
3. **Physical AMD hardware trial (`AMDI0030`):**
   Boot with preloaded `amdgpio` + `gpiobus` + `ig4` + `iichid`; verify
   interrupt-driven `iichid` (no `Using sampling mode`), `vmstat -i` IRQ counts
   advancing on touch without double-firing on level-triggered pins, S3/S0ix
   suspend/resume recovery, and `kldunload amdgpio` returning `EBUSY` cleanly
   while `iichid` holds the pin IRQ (and succeeding cleanly once `iichid`
   unloads).
4. **Physical Intel hardware trial (Phase 2 — MSI Raider 18 HX):**
   Verify `ELAN 04F3:31FD` behind `ig4` (`8086:7f4c`) transitions from polling
   (`Using sampling mode`) to interrupt-driven `iichid` and update
   [hardware-quirks.md](../hardware-quirks.md).
