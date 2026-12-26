# Source-built kernel to MacBook desktop

Status: in progress, 2026-12-25. Work ID HW-KERNEL-001, under MONO-001.
The requested end state is a physical boot of the candidate kernel into a usable
desktop. A successful compile, module load or VM boot alone does not satisfy it.

## Required evidence

1. The source-built amd64 kernel and matching ZFS, graphics, networking and input
   modules build from identified sources. The generated kernel plan matches the
   retained GENERIC configuration.
2. The candidate kernel loads the rebuilt ZFS module, mounts a ZFS root and
   reaches userspace in an isolated smoke guest.
3. A separate, recoverable physical boot environment contains the exact candidate
   kernel/modules and preserves the existing boot environment and firmware. A
   one-boot selection boots the physical MacBook from its installed ZFS pool.
4. After reboot, kernel identity, boot time, boot environment and on-disk hashes
   bind the running system to the staged candidate. Native graphics and the
   desktop compositor run, and a test client visibly renders. Storage, input
   attachment and the network used for control remain available.

The existing EFI loader and userland are retained inputs for this kernel trial.
This is not full 1.7 release qualification or BOOT-001 loader acceptance. The
[Linux T2 implementation](t2-linux-compatibility.md) remains separately open;
booting the desktop does not establish speaker playback or Linux T2 takeover.

## Implementation and observed results

The MacBook inventory identifies 34 non-firmware modules. Graphics and Wi-Fi
modules load from `/boot/modules`, while most base modules load from
`/boot/kernel`. `profiles/macbookpro16-1-kernel.bzl` records that explicit module
set and the paths; `//profiles:macbookpro16_1_module_manifest` builds its artifacts
and emits the mapping. Firmware-only modules stay separate, with retained
installed identities.

The ZFS module component previously exported headers only, so it could not
supply a rebuilt `zfs.ko` for the machine's ZFS root. It now has a native `kmod`
target and KBI-bound package. Its source/flag data derives from the retained
`contrib/openzfs/module/Makefile.bsd`, with FreeBSD's existing static nvpair
namespace header. The upstream implementation is unchanged. Initial native
qualification is amd64; arm64 remains explicitly incompatible pending native
assembly/build qualification.

The new ZFS target compiled and linked on the physical FreeBSD 16.0-CURRENT
amd64 worker (`kern.osreldate=1600032`) with Bazel 9.3.3. The successful native
build took about 175 seconds. Its initial unsigned output SHA-256 was
`cd32350240326e649f2615d6123be771c4b48f44f21c782c0c2f05d5afa2d310`.
This is compile/link evidence, not a loaded-module or filesystem-runtime result.

At this checkpoint the full kernel/tool build and the 34-module profile build
are running under farmd with bounded concurrency. The profile has reached the
AMD GPU build. No smoke guest or physical candidate boot has run yet. Native
jobs and raw logs are retained privately; re-poll the existing job handles
before deciding that a build stopped or starting a replacement.

The [boot-test tools](../../tools/kernel-boot/README.md) include a read-only
loaded-module inventory and an image builder which creates its own temporary
md-backed ZFS disk. The inventory compiled and ran on the physical worker and
recorded the loaded paths/hashes. The image builder has passed shell syntax
checking; its first runtime qualification is pending the candidate artifacts.

`litai work record HW-KERNEL-001` was attempted and failed on the existing
BOOT-001 completion-prerequisite syntax. No passing lifecycle receipt is claimed.
All changes are 1.7 monorepo development; the archived sibling repositories and
1.6.x branches have no applicable change.

## Additional pre-boot checks

The read-only artifact preflight compiles on macOS arm64 and FreeBSD amd64. Its
native test accepts the installed kernel/module/firmware set with the actual
FreeBSD local-symbol lookup setting, rejects an object with a deliberately
missing required symbol, and rejects an unsafe installation path. These are
checks of the verifier, not a passing candidate boot receipt.

Comparing the independent full-kernel and module generated option headers
revealed two differences: the module headers omitted `HAMMER=1` and
`MAXUSERS=0`. The amd64 module header data is corrected to match GENERIC, and a
follow-up module-set build waits for the original job to terminate before
changing its inputs. The ZFS target also follows the installed module's private
export convention. The final rebuilt ZFS digest and module set must replace the
initial compile-only identities before boot qualification.
