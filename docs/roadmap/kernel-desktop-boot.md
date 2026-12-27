# Source-built kernel to MacBook desktop

- **Status:** completed
- **Owning queue item:** [HW-KERNEL-001](active-work.md#x-hw-kernel-001-boot-the-source-built-kernel-into-the-macbook-desktop)
- **Completion / archival evidence:** [Physical trial, desktop and recovery evidence](kernel-desktop-boot.md#physical-result-and-recovery); later kernel changes require their own qualification.

Status: physical kernel trial passed, 2026-12-25. Work ID HW-KERNEL-001,
under MONO-001. The candidate booted the physical MacBookPro16,1 from its
installed ZFS pool and rendered a native Wayland client with AMD acceleration.

## Acceptance scope

| Required result | Observed evidence |
| --- | --- |
| Build the kernel and matching storage, graphics, network and input modules from identified sources | Native amd64 kernel build, GENERIC plan check and explicit 34-module profile passed with Bazel 9.3.3; all 210 shared option headers match. |
| Boot the exact kernel and rebuilt ZFS module in isolation | UEFI bhyve guest reached init, remounted its ZFS root writable, wrote/synced/read a marker and powered off. A further guest loaded all 47 staged modules/firmware and printed both success markers. |
| Preserve recovery and boot the physical installed pool | A separate boot environment received the exact artifacts, with the old module directories outside normal search paths. One-boot activation selected the candidate while preserving the original default and EFI inputs. |
| Verify the running kernel, root and desktop | Changed kernel version and boot time, candidate root dataset, matching disk/module hashes, native AMD renderer, visible test client and an inspected screenshot bind the physical result to the staged set. Wired SSH and input attachment remained available. |

The existing EFI loader and installed userland are retained inputs for this
kernel trial. This is not full 1.7 release qualification or BOOT-001 loader
acceptance. The [Linux T2 implementation](t2-linux-compatibility.md) remains
separately open: the physical trial uses native Apple BCE, not Linux T2 takeover.
Speaker playback, camera capture, Wi-Fi association and Bluetooth operation
were not established by this test.

## Implementation and artifact identities

The ZFS component previously exported headers only. It now has a native `kmod`
target and KBI-bound package, using source/flag data from the retained OpenZFS
`module/Makefile.bsd` and FreeBSD's existing static nvpair namespace header.
Upstream implementation sources are unchanged. Initial native qualification is
amd64; arm64 remains explicitly incompatible pending native build qualification.

[`profiles/macbookpro16-1-kernel.bzl`](../../profiles/macbookpro16-1-kernel.bzl)
records the 34 non-firmware modules and their installation paths. Most load from
`/boot/kernel`; graphics and Wi-Fi modules load from `/boot/modules`.
`//profiles:macbookpro16_1_module_manifest` builds that mapping. Thirteen existing
AMD firmware modules are retained separately with checked hashes. This hardware
profile does not replace the complete base/desktop release manifests.

On the physical FreeBSD 16.0-CURRENT amd64 worker (`kern.osreldate=1600032`):

- The full kernel and GENERIC plan check passed in 2,387.8 seconds with two
  build jobs (17,575 actions).
- The final ZFS module build passed in 169.0 seconds.
- The final matching module profile passed in 1,898.3 seconds with one build job.

The native source tree was based on `558db723795a`, with the tracked source
delta through `c40f894ad3`. A post-boot comparison of all 75 changed
non-documentation build/source files in the applied archives found zero byte
differences against this branch. Test-helper changes are recorded separately
in the subsequent commits; no kernel/module source changed during the final
build or physical trial.

| Unsigned artifact | SHA-256 |
| --- | --- |
| Kernel | `45d4d50dd34b8c1b508297b50d05de5c88fce146a120511d9ccd1b92b4639c53` |
| ZFS module | `66cfcd0bca8b375679569cfe00423113f3120a4c3cd79f606c254d85c3cad954` |
| Retained EFI loader | `48dc912d7d6e819ac98602890ab34511a18dea869376d1ef58abf10bff5e245f` |

The generated kernel version is `FreeBSD 16.0-CURRENT GENERIC`, distinct from
the previously installed revision-bearing kernel. The physical reboot changed
that running version and boot time. The EFI loader hash stayed unchanged.
Raw source inventories, module hashes, job records, serial logs and screenshots
are retained privately; none is a synthesized framework receipt.

## Preflight and guest qualification

The [boot-test tools](../../tools/kernel-boot/README.md) include a native
read-only module inventory, artifact preflight and private md-backed ZFS image
builder. Native preflight tests accepted the installed module set and rejected
a deliberately missing strong symbol and an unsafe destination. Candidate
preflight then passed for all 47 modules/firmware with zero unresolved strong
imports and rechecked the retained firmware hashes.

Comparing independent kernel/module option generation found missing `HAMMER=1`
and `MAXUSERS=0` definitions in the amd64 module headers. Those are corrected;
the final 210-header comparison has zero macro differences. ZFS follows the
installed module's private export convention. The checker uses FreeBSD's actual
local-symbol lookup setting and accounts for the loader-supplied
`__this_linker_file`; it does not exempt arbitrary unresolved symbols.

The first image creation attempt exposed an unsuitable FAT32 cluster default
for the 64 MiB ESP. Selecting one sector per cluster fixed it. A two-vCPU guest
booted the exact final kernel/ZFS pair, mounted root writable and completed the
write/sync/read check. The final two-vCPU, 2 GiB guest also loaded every staged
module and firmware module, printing `KERNEL_MODULE_VM_LOAD_PASS` and
`KERNEL_ZFS_VM_BOOT_PASS` before powering off. Hardware absent from that guest
was qualified only by the later physical trial where explicitly noted.

## Physical result and recovery

The one-boot trial reached the installed ZFS root read/write. All 47 staged
module hashes matched, and all 45 actually loaded modules matched the staged
artifacts. The two staged netgraph modules were not needed by the physical
session; both had loaded in the guest. ZFS reported healthy pools. Native AMD DRM created the display and
render nodes, and Wayland EGL reported `AMD Radeon Graphics` with
`radeonsi, navi14, ACO, DRM 3.61`, without a software renderer.

The SDDM greeter ran on native graphics. The desktop test then started the
existing user's normal Omarchy/Hyprland session through authenticated SSH,
ConsoleKit and seatd. It did not change login policy or exercise SDDM password
entry. A native `foot` client was mapped and visible on the physical display;
a screenshot showing its kernel/root identities was captured and inspected.
The compositor remained responsive to IPC. An existing Bluetooth authorization
prompt appeared during session startup; that request was canceled rather than
using credentials or claiming Bluetooth acceptance.

USB wired networking stayed up and carried the control connection. Native Apple
BCE attached the internal keyboard and trackpad pointer; libinput listed those
capabilities. Physical key/gesture interaction was not sampled. This preserves
the distinction between attached input and complete peripheral qualification.

The trial's ten-minute userspace rollback timer was acknowledged after the
checks and disabled for future starts. The candidate remains running; the
original environment remains the persistent default for the next reboot. The
trial can be selected again without overwriting that original environment.
After the trial, a read-only mount of the original environment confirmed that
all 48 baseline kernel/module files still matched their pre-trial hashes.
No firmware boot entry or trust setting was changed. The timer cannot recover
a hang before userspace, and this successful boot is not a rollback-fault test.

`litai work record HW-KERNEL-001` was attempted but rejected the pre-existing
BOOT-001 completion-prerequisite syntax. After these changes, `litai project
validate` still reports that prerequisite error, and `litai verify` fails its
authority/receipt gates plus the existing stale release lock. No passing
lifecycle receipt is claimed. All changes are 1.7 monorepo development; archived
sibling repositories and 1.6.x branches have no applicable change.
