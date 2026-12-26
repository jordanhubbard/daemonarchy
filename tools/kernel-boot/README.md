# Kernel boot qualification helpers

These are developer test tools, not installed product commands. The boot image
uses the host's existing EFI loader and static rescue userland to test a selected
kernel and ZFS module. This does not qualify the planned BOOT-001 loader or a new
1.7 userland. The physical desktop boot is a separate required result.

Build on a native FreeBSD amd64 worker, with the pinned Bazel and bounded jobs:

```sh
bazel build --config=freebsd --jobs=2 \
  //pkgs/kernel/core:kernel_amd64 //pkgs/kernel/core:kplan_check_amd64
bazel build --config=freebsd --jobs=1 //profiles:macbookpro16_1_module_manifest
```

`//profiles:macbookpro16_1_kernel` is the combined target. The manifest maps every
rebuilt native module to its boot path; the current MacBook profile has 34
modules. Existing firmware-only modules are separate binary inputs whose exact
identities must be retained. This profile is a hardware qualification set, not a
replacement for the complete base/desktop release manifests.

On that worker, create a new private work directory and pass the actual kernel
file and `zfs.ko` output to the image helper:

```sh
workdir=$(mktemp -d /tmp/daemonarchy-kernel-boot.XXXXXXXX)
sudo sh tools/kernel-boot/make-zfs-smoke-image.sh \
  /absolute/build/output/kernel_amd64/kernel \
  /absolute/build/output/zfs.ko "$workdir"
```

The helper allocates its own vnode-backed md device, creates GPT/EFI/ZFS only
inside the new image, and exports the pool and detaches the device on exit. It
refuses an existing image or staging root. It does not write an installed disk,
change a boot environment, or activate a boot entry. The guest serial console
must print `KERNEL_ZFS_VM_BOOT_PASS` after mounting the guest ZFS root, running
init/rc, remounting the root writable and writing, syncing and reading a test
marker. Capture the guest's kernel identity and artifact hashes with that result.
The pool uses baseline ZFS features; the later physical boot tests the actual
installed pool and its enabled features.

An optional fourth argument selects a staged root whose kernel and ZFS module
must match the first two arguments. The helper copies its `boot/kernel/*.ko`,
`boot/modules/*.ko` and linker hints into the private image. The guest loads
every listed module before printing `KERNEL_MODULE_VM_LOAD_PASS`. This checks
loader dependencies and initialization without claiming that hardware absent
from the VM has attached or performed I/O. The physical boot remains required.

Compile the read-only inventory on FreeBSD to record actual loaded paths and
on-disk artifact hashes before and after the physical boot:

```sh
cc -std=c11 -Wall -Wextra -Werror tools/kernel-boot/inventory.c -lmd -o /tmp/kernel-inventory
/tmp/kernel-inventory > /private/test/directory/modules.tsv
```

The inventory contains local paths and stays private. A file's digest alone does
not identify the bytes already loaded in RAM. Bind the after-boot inventory to
the candidate boot environment, changed kernel version, boot time and staged
artifact identities. Check graphics, a real desktop session and a rendered test
client before accepting the physical boot. Keep the old environment available
and use a one-boot candidate selection for the trial.

Before staging, check ELF architecture and native module symbol closure with the
preflight helper. It records hashes and rejects unsafe/duplicate destinations:

```sh
c++ -std=c++20 -Wall -Wextra -Werror -iquote . \
  tools/kernel-boot/check-artifacts.cc build/tools/util.cc \
  pkgs/sysutils/daemonarchy-pkg/dnix/json.cc \
  pkgs/sysutils/daemonarchy-pkg/dnix/hash.cc -o /tmp/kernel-preflight
/tmp/kernel-preflight --leak-locals /absolute/kernel \
  /absolute/macbookpro16_1_modules.json /absolute/build/execroot \
  /private/test/directory/modules.tsv > /private/test/directory/preflight.json
```

Use `--leak-locals` only when it matches the intended FreeBSD kernel's
`debug.link_elf_obj_leak_locals` setting. The kernel's own private symbols are
always excluded. FreeBSD supplies `__this_linker_file` during module relocation;
this exact loader-provided symbol is accounted for. The optional inventory adds
and rechecks retained AMD firmware inputs. This is symbol-availability evidence,
not function-signature, module initialization, complete dependency-order or boot
qualification. Keep the result private because it contains build paths.
