# Linux T2 compatibility and native audio

Status: implementation in progress, 2026-12-26. Work ID HW-T2-001, under
MONO-001. Physical speaker, headphone, camera and transport acceptance is open.

The operator authorizes evaluating the Linux T2 stack across transport, USB,
camera and audio because the native FreeBSD stack is incomplete and slow. A
working native driver is a fallback, not a requirement to preserve its internal
implementation. Success means a usable MacBook desktop, with measured behavior
and recoverable driver selection.

## Implemented boundary

`pkgs/kernel/linuxdrv/kbi_providers/linuxdrv_pci_kbi.c` represents Linux PCI
objects separately from FreeBSD LinuxKPI objects. Its FreeBSD backend uses
newbus, native BAR resources, PCI configuration operations, bus mastering,
MSI/MSI-X allocation and interrupt teardown. It skips devices already attached
to a native driver. Module unload first asks the provider to detach owned
devices; a busy device keeps the Linux module's code and context alive.

`linuxdrv_alsa_kbi.c` implements card and PCM lifetimes and invokes the foreign
PCM operations. `linuxdrv_alsa_freebsd.c` publishes PCM streams through sound(4),
uses the driver's external DMA buffer, and routes period notifications to native
channels. It exposes one supported interleaved S16, S32 or float format per
channel and fixed hardware geometry. It is an initial adapter, not a complete
ALSA implementation: jack reporting, stream synchronization and additional
formats/constraints remain open. The ioctl and mmap exports return ENOSYS.

The amd64 profile uses numeric layouts measured from published
`6.12.6-1-t2-bookworm` headers. The loader rejects a provider's wrong machine
architecture, absent/mismatched genksyms CRC, or an attempt to bypass its CRC
check with IGNORE_MODVERSIONS. All providers must be rebuilt against loader
provider ABI version 2. FreeBSD MODULE_DEPEND also requires loader version 2,
so old provider binaries cannot register with the new loader. No Linux structure is cast to a FreeBSD LinuxKPI
structure. `linuxdrv_t2_abi_check.c` independently checks the measured constants
when compiled against those upstream headers; it is not linked into the kernel.

## Retained upstream input

`pkgs/drivers/t2-linux/SOURCE.json` pins the upstream Linux image archive and its
source-tree digest. `modules.tsv` pins the extracted, unmodified `apple-bce.ko`:

- Linux image archive SHA-256:
  `eca5e100466b813c65b86c4744e2283f691ca60c3d1089507a912b6226babd0e`.
- Driver SHA-256:
  `295a2aaf415db3359387a2919b0efee79dac90677163d854a6f7793048bb1834`.
- Header package SHA-256:
  `18e982bbe7983a4d432d9128e8e9094a113f5a1e9452c297a0597cb88bff9e2e`.

The image and header packages are from the
[t2linux v6.12.6-1 release](https://github.com/t2linux/T2-Debian-and-Ubuntu-Kernel/releases/tag/v6.12.6-1).
The header package is `linux-headers-6.12.6-1-t2-bookworm_6.12.6-1_amd64.deb`.
The baseline matches the compatibility layer's Linux 6.12 scope; it is not a
claim that this is the latest upstream driver. The combined driver includes BCE
transport, VHCI and audio. Its audio initialization requires its Linux BCE
transport; loading only audio alongside native `apple_bce` is insufficient.
Newer upstream split drivers need a separate pinned ABI qualification.

GPL modules remain separate binary inputs. No GPL driver source or binary is
compiled into the BSD kernel, and this test input has no package installation
or autoload rule.

## Reproducible checks

On a native FreeBSD amd64 worker with the project's pinned Bazel:

```sh
bazel build --config=freebsd --jobs=2 \
  //pkgs/linux-compat/linux_common:linux_common \
  //pkgs/linux-compat/linuxdrv_loader:linuxdrv_loader \
  //pkgs/linux-compat/linuxdrv_pci:linuxdrv_pci \
  //pkgs/linux-compat/linuxdrv_alsa:linuxdrv_alsa \
  //pkgs/linux-compat/linuxdrv_core:linuxdrv_core \
  //pkgs/linux-compat/linuxdrv_platform_of:linuxdrv_platform_of \
  //pkgs/linux-compat/linuxdrv_drm:linuxdrv_drm \
  //pkgs/linux-compat/linuxdrv_rpi_fw:linuxdrv_rpi_fw
bazel test --config=freebsd --jobs=2 \
  //pkgs/kernel/linuxdrv/loader:linuxdrv_elf_loader_test \
  //pkgs/kernel/linuxdrv/kbi_providers:linuxdrv_pci_alsa_test \
  //pkgs/kernel/linuxdrv/loader:t2_binary_compat_test \
  //build/tools:debkmods_test
```

The retained execution used direct native `cc`/`c++` for the test programs,
`-Wall -Wextra -Werror`, and AddressSanitizer/UndefinedBehaviorSanitizer for the
three C tests (`UBSAN_OPTIONS=halt_on_error=1`). Kernel modules used Bazel 9.3.3,
`--config=freebsd --jobs=2 --lockfile_mode=off`. The commands above describe
Bazel test entrypoints; they are not a claim that the complete Bazel test
invocation was executed.

For ABI layout verification, compile `linuxdrv_t2_abi_check.c` with
`clang --target=x86_64-linux-gnu -D__KERNEL__ -DMODULE -nostdinc`, the compiler's
builtin include directory, the pinned headers' `include`, `include/uapi`,
`include/generated/uapi`, `arch/x86/include`, `arch/x86/include/generated`,
`arch/x86/include/uapi` and `arch/x86/include/generated/uapi` directories, and
`-include include/linux/kconfig.h -fsyntax-only`. Compare new export CRCs with
that header package's `Module.symvers`; a different kernel configuration needs
its own measured profile.

## Observed results and limits

On the physical MacBookPro16,1 running FreeBSD 16.0-CURRENT amd64,
`kern.osreldate=1600032`:

- The eight kernel modules above compile and link successfully. All four test
  entrypoints also pass native Bazel analysis (`--nobuild`), including the pinned
  T2 archive reference.
- PCI/ALSA lifecycle, failed-probe cleanup, PCM callbacks and busy-state tests
  pass with sanitizers. Loader execution, version rejection and refused-unload
  tests pass with sanitizers on both the macOS arm64 controller and native
  FreeBSD amd64.
- The unmodified T2 binary has 126 undefined imports. 22 PCI/ALSA imports match
  published ABI CRCs, with zero CRC errors; 58 imports are absent, 25 resolve to
  core placeholders, and 21 other core imports still need T2 qualification.
  Counts are not a claim of functional coverage: the 22 include the explicit
  ENOSYS ioctl/mmap entries.
- At the initial checkpoint the real binary dry load returned
  `LINUXDRV_ERR_RANGE` (-34) on both hosts.
  The binary was not initialized. Import coverage and relocation placement are
  separate blockers; the test currently verifies that this unsupported binary
  is rejected, not that the loader can execute it.
- Initial runtime loading of the candidate loader failed because the installed
  `linux_common` lacks `linux_kmod_register_backend`. A normal unload of the
  installed common module returns `Device busy`. It was left loaded; no force
  unload or persistent boot-file change was made. A matching boot environment
  was required. The matching kernel now boots; the follow-up below clears this
  initial loader-registration blocker.
- The five extractor tests pass, including uncompressed modules and refusal of
  a wrong digest. Extraction from the real upstream image matches the pinned
  driver SHA-256 on the controller.

No Linux T2 initializer, speaker/headphone playback, native-device takeover,
input regression, suspend/resume or performance trial has run. Builds, byte
layout checks and import resolution do not demonstrate working hardware.

`litai project validate`, `litai work record`, and lifecycle verification are
not passing release evidence. At this checkout the existing BOOT-001 completion
prerequisite is not a valid work ID, and the previously identified release-lock
and native-receipt gates remain open. No receipt was manufactured.

## Native runtime follow-up, 2026-12-26

The [source-built kernel trial](kernel-desktop-boot.md) provides a matching
`linux_common`. Rebuilding the loader, core, PCI and ALSA providers against its
corrected option headers passed. Those four KLDs then loaded and unloaded on
the physical machine: three providers registered, no foreign module was live,
and unsigned-loading permission stayed disabled. Native Apple BCE retained
the device; this was provider registration, not T2 takeover.

The amd64 foreign-module arena now follows FreeBSD's native ELF placement
policy above `KERNBASE`, with a wired VM object, initially non-executable RW
mapping and final RX/R permissions. The previous general allocator could place
Linux kernel-model code outside its signed 32-bit address range. Normal VM-map
removal frees the new arena. Other architecture allocation paths are unchanged.

`//pkgs/linux-compat/linuxdrv_loader:linuxdrv_native_test` is a manual,
test-only KLD. It embeds only a self-authored BSD fixture compiled as Linux
ELF, with a checked `R_X86_64_32S` relocation. Thirty-two relocation,
initialization and unload cycles passed first in a private x86 UEFI guest and
then on the physical kernel. The existing host loader test also passed with
address/undefined-behavior sanitizers. This proves the tested placement and
call path, not T2 object layouts, scheduling or device behavior.

`//pkgs/linux-compat/linuxdrv_loader:linuxdrv_t2_audit` is a separate manual
test-only KLD. It reads the separately retained binary from the temporary
`debug.linuxdrv.t2_audit_path` kernel environment value and requires the exact
pinned driver digest. Missing-path and wrong-digest negative cases passed.
With the pinned binary, native dry loading now reaches
`LINUXDRV_ERR_NOENT` (-2) for unresolved imports, rather than the previous
placement range error. It uses `LINUXDRV_LOAD_DRY_RUN`, never invokes the T2
initializer and leaves no foreign module live. The test KLD and providers
unloaded normally, and the temporary path was removed. No GPL driver bytes
are embedded into either test KLD.

These targets have no package or autoload rule. Build them explicitly with
the same native kernel headers:

```sh
bazel build --config=freebsd --jobs=2 \
  //pkgs/linux-compat/linuxdrv_loader:linuxdrv_native_test \
  //pkgs/linux-compat/linuxdrv_loader:linuxdrv_t2_audit
```

Run the fixture in a disposable matching guest before a physical trial. The
real-binary audit requires the matching loader/core/PCI/ALSA providers already
loaded and a temporary absolute input path set with `kenv`. Remove that path
and unload only modules owned by the test afterward. It deliberately rejects
the still-unsupported binary; eventual T2 initialization and hardware
acceptance remain required.

Latest physical follow-up unsigned artifact identities (the initial guest and
first physical fixture used an earlier build of the same loader source):

| Artifact | SHA-256 |
| --- | --- |
| Loader, also passing a further physical 32-cycle fixture test | `b12f21e2f519d7d33a5dcd63a7eb782b9e87053119f36c0d6e95d76bd1aae37b` |
| Native fixture KLD | `b44ec5f73ca0fd6e6ab8328c76922e7999c12c164c96eb43c71a58126a215f2c` |
| Native T2 rejection-audit KLD | `25b1f5c547f1206246fc2c6a47cf5dfa03a31a6929a22a02c9aee73acf99c621` |

The known 58 missing imports, 25 core placeholders and 21 unqualified core
imports still need implementation/qualification; those counts have not been
replaced with a symbol-name success claim. The native rejection audit must
evolve into hardware acceptance once that runtime is complete. Speaker,
headphone and camera acceptance remain open. The
[Literate AI 1.6.0 update](literate-ai-1.6-upgrade.md) is complete independently
of those hardware requirements.

## Remaining implementation and acceptance

1. Replace core placeholders with real LinuxKPI-backed synchronization,
   completions, workqueues, timers and lifetime handling. Qualify x86 call
   thunks and per-CPU/current state. The amd64 arena placement now has native
   fixture and real-binary rejection evidence above. No symbol-name
   fallback to a zero-return stub can qualify the T2 initializer.
2. Implement PCI region reservation, sibling lookup/refcounts, and ALSA stream
   locks and jack state. Complete streaming DMA/scatter-gather mapping against
   the owning PCI device and its DMA constraints.
3. Add a Linux USB HCD to native USB bridge for T2 VHCI, including URB lifetime,
   cancellation, endpoint state, interrupt ordering and disconnect. This is
   required for a full BCE replacement and native input/camera clients.
4. Matching `linux_common` and rebuilt provider load/unload are tested in a
   recoverable environment. Keep the existing boot entry and native driver files. Select
   one owner for each PCI function and verify detach/rollback before takeover.
5. Verify keyboard, trackpad, camera frames, speaker and headphone output and
   jack routing, recording/microphone where exposed, suspend/resume and repeated
   attach/detach. Use a low-volume diagnostic signal, then real listening.
   Measure camera frame latency/rate, transport throughput, CPU usage and audio
   underruns against the existing native stack under equivalent conditions.

This is 1.7 monorepo development. The archived sibling repositories and their
1.6.x release branches are not changed; the upstream Omarchy mirror has no
applicable change. The earlier Omabooth/T2 camera branch remains separate and
unmerged because its physical camera test did not produce frames.

## Native build artifact identities

SHA-256 of the initial 2026-12-25 unsigned native module outputs (build evidence only;
these modules were not installed or successfully loaded):

| Artifact | SHA-256 |
| --- | --- |
| `linux_common.ko` | `7c3940d5802216c62169ca61a4c5a714d38e31ea7d771ea638fae47b7be79b84` |
| `linuxdrv_loader.ko` | `5af5b26a92a2149bacdb8101005902b57290563f7869a1a2939cfc5df1d4bfa8` |
| `linuxdrv_pci.ko` | `b3ebaa6898d2d8bdcf5284184ed21324a0f80a5b94780852f099b8475be5b558` |
| `linuxdrv_alsa.ko` | `9964048fc57df26eaf4f16f740937d3b5d812c1e6e571d0bce69c7d88628c4e8` |
| `linuxdrv_core.ko` | `b336eb8dc5f1508e610e14029890a6d08b7d88346322cdd94787f366ab9db53d` |
| `linuxdrv_platform_of.ko` | `ccc2fc4f5842d96cb5c57badd77d17379633f7ec8bd9b4781296d4246290da1b` |
| `linuxdrv_drm.ko` | `ce959c41a6f64cd92a71acbf9415abb5fea2e6fcdc5f3ad45bddb823d1ac2ad5` |
| `linuxdrv_rpi_fw.ko` | `120792b6f4af6b31883f3f949c1a88bf72f8bc30a77e392178f283484a693188` |
