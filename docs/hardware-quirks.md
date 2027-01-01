# Hardware quirks

Entries describe observed behaviour on specific hardware and firmware. Each entry says which behaviour is handled by the
system, which is a known limitation, and which settings are temporary diagnostics. A diagnostic setting is not a
validated workaround and is never applied automatically.

## MSI Raider 18 HX AI (A2XWIG)

| Identification | Tested configuration |
| --- | --- |
| Model / SKU | Raider 18 HX AI A2XWIG / 1824.3 |
| Motherboard | MS-1824 |
| CPU | Intel Core Ultra 9 285HX (Arrow Lake-HX, Arrow Lake-S PCH) |
| GPU | Intel integrated graphics (8086:7d67) and NVIDIA GeForce RTX 5080 Laptop GPU (10de:2c19) |
| RAM | 32 GiB |
| Firmware | UEFI, American Megatrends E1824IMS (E1824IMS.317 or later) |
| Secure Boot | Off; the RAID (Intel VMD) storage mode is the tested mode |

Daemonarchy installs on this configuration and runs the desktop. The built-in keyboard works, the Intel Wi-Fi firmware
(`iwlwifi`) loads, and the NVIDIA driver loads and `nvidia-smi` reports the GPU.

### Handled by the system

| Symptom | Cause | Handling |
| --- | --- | --- |
| The image resets early in kernel startup and returns to Windows. | The legacy VGA probe (`probe vga0@isa1`) resets this firmware. The FADT boot flags do not announce "no VGA". | The kernel skips the legacy VGA probe on every amd64 UEFI boot. |
| The image resets or hangs during the AT RTC attach. | `acpi0` owns I/O port `0x70` as a single byte, and `atrtc` requests `0x70-0x71`, so that allocation cannot succeed. The stock driver then programs the RTC anyway. | On amd64 UEFI boots the RTC is left alone when its ports cannot be allocated, and EFI's RTC (`efirtc0`) provides the time of day. `hw.atrtc.force_on_conflict=1` restores the stock behaviour. |
| The installer reports no disk to install on. | With VMD enabled, the NVMe drive is hidden behind the VMD controller (8086:ad0b). Setting 3 of the VMD bus offset is refused, while Linux treats it like setting 2. | The VMD bus-offset setting 3 maps to bus 224, as setting 2 does. The drive appears and installs in RAID mode. |
| The screen stays black after installation. | `i915kms` resolved `enable_guc` to 0 on this Arrow Lake graphics block, which wedges the GPU (`GT0: Enabling uc failed`). Hyprland then aborts in `initEGL` and takes the SDDM greeter with it. | The installer sets `compat.linuxkpi.i915_enable_guc=3` for Meteor Lake and Arrow Lake graphics, which loads `mtl_guc_70.bin`. |
| The touchpad does not move the pointer. | The touchpad (ELAN 04F3:31FD, I2C-HID) sits behind PCH I2C controller 0 (8086:7f4c), which `ig4(4)` has an entry for. | The driver recognises the ID. The touchpad attaches as a five-contact click-pad. |

### Known limitations

- The touchpad's I2C-HID interrupt is not wired through. The driver reports `Interrupt setup failed` and `Using sampling mode`
  and polls the device. It works, at a polling cost.
- Linux's ARL004 interrupt-ordering workaround for the VMD controller is not ported.
- **CUDA and cudalab** are offered on this machine, as on any system with a supported NVIDIA GPU (see
  [the application policy](freebsd-application-policy.md)). CUDA runs kernels on the RTX 5080 through the Linuxulator with
  the UVM shim. Unified Memory (`cudaMallocManaged`) crashes and is not supported.

### Boot diagnostics

Filming the screen cannot show what runs after the last message. The [hardware trace stick](boottrace.md) records each
startup step in a UEFI variable before it runs, files each boot's trace on the stick, and boots the next queued experiment.
With the stick first in the boot order, the loop is unattended.

For a single verbose boot at the loader prompt, these settings keep panic output and show every probe:

```text
set kern.panic_reboot_wait_time=-1
set debug.trace_on_panic=1
boot -v
```

The following are temporary comparisons for a boot that is being investigated. They are not workarounds, and they apply only to
that boot; they are not written into the installed configuration:

```text
set hw.atrtc.enabled=0            # rejects the AT RTC probe
set debug.acpi.disabled="spmc"    # bypasses the System Power Management Controller driver only
set hint.acpi.0.disabled=1        # disables ACPI entirely
set kern.smp.disabled=1           # one CPU
```

Record whether a boot reaches later device probes or the installer, hangs, or resets again, and keep the final line of its
output. Change one setting per boot so that the comparison isolates it. See also the [FreeBSD acpi(4) manual](https://man.freebsd.org/cgi/man.cgi?query=acpi&sektion=4).

## Apple T2 MacBook Pro (MacBookPro16,1)

The image carries the MacBookPro16,1 support: Navi14 graphics (Radeon Pro 5500M), the built-in T2 keyboard and trackpad,
and BCM4364 Wi-Fi. The Wi-Fi firmware is obtained from Apple recovery media or local media; the installer stages and verifies
it before the disk is changed. A signed Secure Boot boot profile stages and verifies that firmware. Firmware-enforced Secure
Boot is not part of this support.

| Item | Detail |
| --- | --- |
| Wi-Fi | BCM4364 is PCI `14e4:4464`, Apple subdevice `106b:07bf`. |
| Wired | USB Ethernet works. |
| Sound | The built-in speakers, microphones and headphone jack have no driver. Only HDMI audio outputs and USB audio devices appear. See the [MacBook application note](application-note-macbookpro16-1.md#sound). |
| Built-in keyboard | The keyboard's synchronous LED-output reports blocked the desktop input path. A targeted quirk bypasses the LED output, and typing and the desktop work with it. Sustained input and reliable pointer clicking are a known limitation. |
| Suspend (S3) | Suspend does not resume cleanly on this model. The screen stays black, and ACPI PCIe power-method timeouts, temporary input loss and a Broadcom firmware failure may follow. Suspend is not supported. |
| Wireless default route | When Wi-Fi goes down, the wired default route is selected. |

### The internal SSD

The internal T2 SSD (ANS2, `106b:2005`) can raise a fatal controller status under concurrent writes. The fault is in the order
in which the driver acknowledges completions. Kernels without that fix can avoid most failures with `hw.nvme.io_trackers=4`.
This is a workaround, not a fix: queue depths of 4 and 8 still fault under raw-write tests.

### Recovery after a reset

A reset during package installation does not mean the installation finished. Inspect the retained state and package integrity
before you retry the installation. Do not repartition over an existing installation merely to resume the packages.

Use named sysctl keys on this machine. A broad `sysctl -a` enumeration has triggered a LinuxKPI `sysctl_handle_attr()` general
protection fault.

The [rescue guide](rescue-console.md) covers clearing stale pairing state, and the
[continuous diagnostics guide](remote-agent-debug.md#continuous-diagnostics) explains what can be retained while approved SSH
access is available.
