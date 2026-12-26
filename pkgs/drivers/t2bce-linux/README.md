# Split T2 diagnostic candidate

This is a separate Linux build input for HW-T2-001. It has no install package,
boot profile or autoload rule. It is not linked into the FreeBSD kernel.

`SOURCE.json` retains the complete t2linux/linux-t2-patches archive at commit
`dac1c80e6d318a90eac39fffb1c564f1b04370ea` and the complete published
`6.12.6-1-t2-bookworm` header package. The upstream archive's
`1001-Add-t2bce-driver-stack.patch` supplies the complete driver source, including
AVE; only DMA, core, VHCI and audio are built. The integration patch for a full
Linux kernel is retained in the archive but is not needed for external Kbuild.

On a Linux amd64 farmd worker, place the two retained files in an input directory
using their `SOURCE.json` names, then submit this bounded shell command:

```sh
sh pkgs/drivers/t2bce-linux/build-candidate.sh INPUT_DIRECTORY NEW_OUTPUT_DIRECTORY
```

The script verifies input hashes, extracts the complete source, applies the
explicit local Linux 6.12 workqueue backport and invokes external Kbuild with two
jobs. It performs no download, installation or module loading. The output must
be new; repeated builds use separate directories. GCC, make, binutils, patch, tar
and xz must already be available. Run it with the farm's memory and wall limits;
the script's job count is not a substitute for resource admission.

`modules.sha256` records the GCC 16.2.1 diagnostic artifacts from two matching
builds on 2026-12-26. It is evidence for that toolchain, not a promise of identical
bytes from other compilers. The headers were built upstream with GCC 12.2.0;
Kbuild reports that difference. Compiler instrumentation, stack canaries,
per-CPU state and foreign callback semantics still require qualification.

The source backport expresses `WQ_PERCPU` as flags `0`, the bound default in
Linux 6.12. These are **locally built, patched diagnostic binaries**. The primary
unmodified upstream binary policy and hardware acceptance gates remain in force.
The old combined `apple-bce.ko` stays pinned under `../t2-linux` for regression.

For a non-initializing import/CRC audit, build the manual test-only target
`//pkgs/kernel/linuxdrv/loader:linuxdrv_module_audit`, then run:

```sh
linuxdrv_module_audit --audit EXPECTED_SHA256 MODULE.ko
```

This compares imports with the current Core/PCI/ALSA providers and attempts only
a dry load, requiring rejection. Imports supplied by sibling Linux modules are
reported as missing because this command does not register or initialize those
modules. Their generated `Module.symvers` and each module's `__versions` must be
checked separately. CRC agreement alone does not qualify function semantics or
inlined memory accesses. See the [qualification record](../../../docs/roadmap/t2-linux-compatibility.md#current-split-stack-candidate-2026-12-26)
for scoped results and remaining work.
